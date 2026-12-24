// nexigen::exec — COM-enabled suite control host
// (change unify-exec-suite-control-path).
//
// Compiled only into `nexigen_exec_control` when NEXIGEN_ENABLE_COM=ON. The
// suite supervisor owns ChildProcess/artifacts/restarts; this host owns the
// StateClient, readiness listeners, process table, and transition engine.
#include <chrono>
#include <cstdio>
#include <ctime>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <nexigen/contracts/application_lifecycle_event.hpp>
#include <nexigen/app/run_identity.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/exec/control/control_host.hpp>
#include <nexigen/exec/control/execution_manager.hpp>
#include <nexigen/exec/control/execution_manager_logging.hpp>
#include <nexigen/exec/detail/sys_helpers.hpp>
#include <nexigen/exec/state/execution_state_tracker.hpp>
#include <nexigen/exec/control/function_group_registry.hpp>
#include <nexigen/exec/control/root_function_group.hpp>
#include <nexigen/contracts/root_state_query.hpp>
#include <nexigen/exec/process/process_lifecycle.hpp>
#include <nexigen/exec/control/recovery_handler.hpp>
#include <nexigen/exec/state/state_client.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/suite/suite_status_snapshot.hpp>

namespace nexigen::exec {

namespace {

using RootQueryServer =
    com::Server<std::monostate, nexigen::contracts::InitialRootStateTransitionResultResponse>;
using LifecyclePublisher = com::Publisher<ProcessLifecycleEvent>;

/// @brief Last lifecycle state published for one application.
struct PublishedLifecycle {
    std::string app{};
    std::string instance{};
    std::string function_group{};
    core::AppId app_id{};
    ProcessState last{ProcessState::Idle};
    ProcessLifecycleState lifecycle{ProcessLifecycleState::Running};
    std::uint32_t pid{0};
    std::uint32_t attempt{0};
    std::uint32_t restarts_used{0};
    std::uint64_t start_ticks{0};
    std::uint64_t last_phase_sequence{0};
};

/// @brief One typed application phase subscription (EM/State/<app>).
struct PhaseChannel {
    std::string app{};
    com::Subscriber<nexigen::contracts::ApplicationLifecycleEvent> subscriber;
};

[[nodiscard]] std::uint64_t raw_mono_now_ns() noexcept {
    ::timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
        return 0U;
    }
    return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

class ComControlHost final : public ControlHost {
public:
    ComControlHost(com::Node node, const SuiteManifest& manifest, const app::RunIdentity& identity)
        : node_(std::move(node)), registry_(manifest), identity_(identity) {
        if (auto scope = com::RunScope::create(manifest.run_id); scope) {
            scope_.emplace(std::move(*scope));
        }
        detect_machine_group(manifest);
        init_published(manifest);
        init_status_field(manifest);
        init_phase_subscribers();
        init_lifecycle_channels();
        init_root_query();
        init_recovery(manifest);
        open_health_channel();
        init_state_client();
    }

    /// @brief Whether the StateClient was created successfully.
    [[nodiscard]] bool valid() const noexcept { return scope_.has_value() && client_.has_value(); }

    void poll() noexcept override {
        if (health_event_) {
            static_cast<void>(health_event_->notify_with(com::EventId{1}));
        }
        serve_root_query();
        if (recovery_) {
            static_cast<void>(recovery_->serve_once());
            static_cast<void>(recovery_->run_pending());
        }
        if (client_) {
            static_cast<void>(client_->serve_once());
        }
        drain_application_phases();
        publish_lifecycle_changes();
        sync_status_rows();
        const auto now = std::chrono::steady_clock::now();
        const bool heartbeat_due = last_status_publish_.time_since_epoch().count() == 0 ||
                                   now - last_status_publish_ >= std::chrono::seconds(1);
        if (status_dirty_ || heartbeat_due) {
            publish_status_snapshot();
        }
    }

    [[nodiscard]] nexigen::contracts::StateResult
    request_state(std::string_view group, std::string_view state) noexcept override {
        if (!client_) {
            return nexigen::contracts::StateResult::InvalidArgument;
        }
        // The suite supervisor is the EM-internal caller: it may request the
        // EM-owned RootFG Off state. External SetState still rejects it.
        if (has_machine_group_ && is_root_function_group(group) && state == k_root_state_off) {
            client_->shutdown_machine();
            if (!initial_machine_settled_) {
                initial_machine_result_ = nexigen::contracts::StateResult::Success;
                initial_machine_settled_ = true;
            }
            return nexigen::contracts::StateResult::Success;
        }
        const nexigen::contracts::StateResult result = client_->request_state(group, state);
        if (has_machine_group_ && !initial_machine_settled_ && is_root_function_group(group) &&
            result != nexigen::contracts::StateResult::InProgress) {
            initial_machine_result_ = result;
            initial_machine_settled_ = true;
        }
        return result;
    }

    [[nodiscard]] std::string_view group_state(std::string_view group) const noexcept override {
        return client_ ? client_->group_state(group) : std::string_view{};
    }

    [[nodiscard]] bool transition_active(std::string_view group) const noexcept override {
        return client_ ? client_->transition_active(group) : false;
    }

    void reset_groups() noexcept override {
        if (client_) {
            client_->reset_groups();
        }
        initial_machine_settled_ = false;
        initial_machine_result_ = nexigen::contracts::StateResult::InvalidArgument;
    }

    void shutdown_machine() noexcept override {
        if (client_) {
            client_->shutdown_machine();
        }
    }

    void set_start_handler(ProcessHandler handler) override {
        start_handler_ = std::move(handler);
        if (client_) {
            client_->set_process_handlers(start_handler_, stop_handler_);
        }
    }

    void set_stop_handler(ProcessHandler handler) override {
        stop_handler_ = [this, handler = std::move(handler)](
                            std::string_view app, std::string_view state) -> core::Status {
            mark_terminating(app);
            return handler(app, state);
        };
        if (client_) {
            client_->set_process_handlers(start_handler_, stop_handler_);
        }
    }

    void set_restart_handler(RestartHandler handler) override {
        restart_handler_ = std::move(handler);
        if (recovery_) {
            recovery_->set_restart([this](std::string_view app) { return restart_process(app); });
            recovery_->set_validate([this](std::string_view app) { return admit_recovery(app); });
        }
    }

    void set_recovery_admission(RecoveryAdmissionFn fn) noexcept override {
        recovery_admission_ = std::move(fn);
        if (recovery_ && restart_handler_) {
            recovery_->set_validate([this](std::string_view app) { return admit_recovery(app); });
        }
    }

    /// @brief Side-effect-free admission check for one recovery restart.
    [[nodiscard]] nexigen::contracts::RecoveryReason admit_recovery(std::string_view app) noexcept {
        if (!restart_handler_) {
            return nexigen::contracts::RecoveryReason::SystemError;
        }
        if (recovery_admission_) {
            const nexigen::contracts::RecoveryReason verdict = recovery_admission_(app);
            if (verdict != nexigen::contracts::RecoveryReason::None) {
                return verdict;
            }
        }
        const ProcessState tracked = process_state(app);
        const PublishedLifecycle* entry = published_for(app);
        const ProcessState published = entry != nullptr ? entry->last : ProcessState::Idle;
        if (tracked == ProcessState::Starting || published == ProcessState::Terminating) {
            return nexigen::contracts::RecoveryReason::AlreadyRestarting;
        }
        return nexigen::contracts::RecoveryReason::None;
    }

    [[nodiscard]] core::Status restart_process(std::string_view app) noexcept override {
        if (!restart_handler_) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        const ProcessState tracked = process_state(app);
        const PublishedLifecycle* entry = published_for(app);
        const ProcessState published = entry != nullptr ? entry->last : ProcessState::Idle;
        if (tracked == ProcessState::Starting || published == ProcessState::Terminating) {
            return std::unexpected(core::ErrorCode::Conflict);
        }
        // PHM sees a Terminating/Starting pair for the forced restart, so the
        // supervision window is suspended instead of looking like a fault.
        mark_terminating(app);
        return restart_handler_(app);
    }

    [[nodiscard]] bool ready(std::string_view app) const noexcept override {
        return tracker_.ready(app);
    }

    [[nodiscard]] ProcessState process_state(std::string_view app) const noexcept override {
        return tracker_.process_state(app);
    }

    [[nodiscard]] nexigen::contracts::AppState
    app_state(std::string_view app) const noexcept override {
        return tracker_.state(app);
    }

    void on_launched(std::string_view app) noexcept override {
        tracker_.on_launch(app);
        if (PublishedLifecycle* entry = published_for(app); entry != nullptr) {
            entry->last = ProcessState::Starting;
            if (entry->pid == 0U) {
                entry->pid = static_cast<std::uint32_t>(::getpid());
            }
        }
        sync_status_rows();
        publish_status_snapshot();
    }

    void update_application(std::string_view app, std::uint32_t pid, std::uint32_t attempt,
                            std::uint32_t restarts_used,
                            std::uint64_t start_ticks) noexcept override {
        PublishedLifecycle* entry = published_for(app);
        if (entry == nullptr) {
            return;
        }
        entry->pid = pid;
        entry->attempt = attempt;
        entry->restarts_used = restarts_used;
        entry->start_ticks = start_ticks;
        sync_status_rows();
        publish_status_snapshot();
    }

    void on_exited(std::string_view app, int exit_code) noexcept override {
        static_cast<void>(tracker_.on_exit(app, exit_code));
        publish_lifecycle_changes();
        if (PublishedLifecycle* entry = published_for(app); entry != nullptr) {
            entry->pid = 0U;
            entry->lifecycle = ProcessLifecycleState::Terminated;
        }
        sync_status_rows();
        publish_status_snapshot();
    }

    void on_failed(std::string_view app) noexcept override {
        publish_lifecycle(ProcessLifecycleState::Failed, app);
        if (PublishedLifecycle* entry = published_for(app); entry != nullptr) {
            entry->lifecycle = ProcessLifecycleState::Failed;
        }
        sync_status_rows();
        publish_status_snapshot();
    }

private:
    /// @brief Derive a service name, using the standalone unscoped convention
    /// when no run scope could be created.
    [[nodiscard]] std::string service_name(std::string_view stream_path) const {
        const std::string scoped = channel(stream_path);
        if (!scoped.empty()) {
            return scoped;
        }
        return "Nexigen/" + std::string(stream_path);
    }

    /// @brief Build the initial status snapshot and create the EM/Status Field.
    void init_status_field(const SuiteManifest& manifest) {
        snapshot_ = SuiteStatusSnapshot{};
        snapshot_.version = kSuiteStatusVersion;
        snapshot_.owner = core::AppId::create(manifest.exec_manager.empty()
                                                  ? std::string_view("exec_manager")
                                                  : std::string_view(manifest.exec_manager))
                              .value_or(core::AppId{});
        snapshot_.set_run_id(manifest.run_id);
        snapshot_.pid = static_cast<std::uint32_t>(::getpid());
        snapshot_.suite_state = SuiteState::Running;
        snapshot_.start_ticks = nexigen::exec::detail::proc_start_ticks(::getpid());
        snapshot_.heartbeat_seq = 1U;
        snapshot_.mono_ns = raw_mono_now_ns();
        const std::size_t count = std::min(published_.size(), kMaxSuiteStatusApps);
        snapshot_.app_count = static_cast<std::uint16_t>(count);
        for (std::size_t i = 0; i < count; ++i) {
            SuiteStatusApp& row = snapshot_.apps[i];
            const PublishedLifecycle& entry = published_[i];
            row.set_app(entry.app);
            row.set_instance(entry.instance);
            row.app_id = entry.app_id;
            row.lifecycle = entry.lifecycle;
            row.state = nexigen::contracts::AppState::Unknown;
            row.phase = nexigen::contracts::ApplicationPhase::Created;
            row.last_change_mono_ns = snapshot_.mono_ns;
        }
        const std::string service = service_name("EM/Status");
        const auto name = com::ServiceName::create(service.c_str());
        if (!node_.has_value() || !name.has_value()) {
            status_field_failed_ = true;
            report_status_degraded("field_name_invalid");
            return;
        }
        auto field = com::Field<SuiteStatusSnapshot>::create(*node_, *name, snapshot_);
        if (!field.has_value()) {
            status_field_failed_ = true;
            report_status_degraded("field_create_failed");
            return;
        }
        status_field_.emplace(std::move(*field));
        last_status_publish_ = std::chrono::steady_clock::now();
    }

    /// @brief Open typed phase subscribers for every manifest application.
    void init_phase_subscribers() {
        if (!node_.has_value()) {
            return;
        }
        for (const PublishedLifecycle& entry : published_) {
            const std::string service = service_name("EM/State/" + entry.app);
            const auto name = com::ServiceName::create(service.c_str());
            if (!name.has_value()) {
                continue;
            }
            auto subscriber =
                com::Subscriber<nexigen::contracts::ApplicationLifecycleEvent>::create(*node_,
                                                                                       *name);
            if (!subscriber.has_value()) {
                continue;
            }
            phase_channels_.push_back(PhaseChannel{entry.app, std::move(*subscriber)});
        }
    }

    void report_status_degraded(std::string_view detail) {
        record_suite_status_failure();
        if (!status_degraded_reported_) {
            status_degraded_reported_ = true;
            warn_execution_manager(std::format("event=suite_status_degraded detail={}", detail));
        }
    }

    /// @brief Drain typed lifecycle phase events and update matching rows.
    void drain_application_phases() noexcept {
        for (PhaseChannel& channel_entry : phase_channels_) {
            for (;;) {
                auto received = channel_entry.subscriber.receive();
                if (!received.has_value() || !received->has_value()) {
                    break;
                }
                const auto& event = (*received)->payload();
                PublishedLifecycle* entry = published_for(channel_entry.app);
                if (entry == nullptr) {
                    continue;
                }
                if (event.app_text() != entry->app || event.app_id != entry->app_id ||
                    event.pid == 0U || event.pid != entry->pid) {
                    continue;
                }
                if (event.sequence <= entry->last_phase_sequence) {
                    continue;
                }
                entry->last_phase_sequence = event.sequence;
                const auto row_index = static_cast<std::size_t>(entry - published_.data());
                if (row_index < snapshot_.app_count && row_index < kMaxSuiteStatusApps) {
                    SuiteStatusApp& row = snapshot_.apps[row_index];
                    row.phase = event.phase;
                    row.last_phase_mono_ns = event.mono_ns;
                    row.set_phase_reported(true);
                    row.last_change_mono_ns = raw_mono_now_ns();
                }
                log_execution_manager(
                    core::LogLevel::Info,
                    std::format("event=app_phase app={} app_id={} phase={} detail={}", entry->app,
                                entry->app_id.to_string(),
                                nexigen::contracts::to_string(event.phase), event.detail_text()));
                status_dirty_ = true;
                publish_status_snapshot();
            }
        }
    }

    /// @brief Copy tracker/published values into snapshot rows and mark changes.
    void sync_status_rows() noexcept {
        const std::size_t count =
            std::min(published_.size(), static_cast<std::size_t>(snapshot_.app_count));
        for (std::size_t i = 0; i < count && i < kMaxSuiteStatusApps; ++i) {
            const PublishedLifecycle& entry = published_[i];
            SuiteStatusApp& row = snapshot_.apps[i];
            const ProcessLifecycleState lifecycle = entry.lifecycle;
            const nexigen::contracts::AppState state = tracker_.state(entry.app);
            const std::uint32_t pid = entry.pid;
            const std::uint32_t attempt = entry.attempt;
            const std::uint32_t restarts = entry.restarts_used;
            const std::uint64_t ticks = entry.start_ticks;
            if (row.lifecycle != lifecycle || row.state != state || row.pid != pid ||
                row.attempt != attempt || row.restarts_used != restarts ||
                row.start_ticks != ticks) {
                row.lifecycle = lifecycle;
                row.state = state;
                row.pid = pid;
                row.attempt = attempt;
                row.restarts_used = restarts;
                row.start_ticks = ticks;
                row.last_change_mono_ns = raw_mono_now_ns();
                status_dirty_ = true;
            }
        }
    }

    /// @brief Set the status Field on transitions or heartbeat.
    void publish_status_snapshot() noexcept {
        if (!status_field_.has_value()) {
            const std::string service = service_name("EM/Status");
            const auto name = com::ServiceName::create(service.c_str());
            if (node_.has_value() && name.has_value()) {
                auto field = com::Field<SuiteStatusSnapshot>::create(*node_, *name, snapshot_);
                if (field.has_value()) {
                    status_field_.emplace(std::move(*field));
                    status_field_failed_ = false;
                    status_degraded_reported_ = false;
                }
            }
            if (!status_field_.has_value()) {
                report_status_degraded("field_unavailable");
                status_dirty_ = false;
                last_status_publish_ = std::chrono::steady_clock::now();
                return;
            }
        }
        ++snapshot_.heartbeat_seq;
        snapshot_.mono_ns = raw_mono_now_ns();
        snapshot_.suite_state = SuiteState::Running;
        const com::Status published = status_field_->set(snapshot_);
        status_dirty_ = false;
        last_status_publish_ = std::chrono::steady_clock::now();
        if (!published.has_value()) {
            report_status_degraded("field_set_failed");
        }
    }

    /// @brief Detect whether the manifest has a machine (root) function group.
    void detect_machine_group(const SuiteManifest& manifest) noexcept {
        for (const FunctionGroupConfig& group : manifest.function_groups) {
            if (is_root_function_group(group.name)) {
                has_machine_group_ = true;
                return;
            }
        }
    }

    /// @brief Seed the per-application published lifecycle rows.
    void init_published(const SuiteManifest& manifest) {
        published_.reserve(manifest.apps.size());
        for (const AppSpec& app : manifest.apps) {
            PublishedLifecycle entry{};
            entry.app = app.app;
            entry.instance = app.instance;
            entry.function_group = app.function_group;
            const std::string_view id_text =
                app.app_id.empty() ? std::string_view(app.app) : std::string_view(app.app_id);
            if (auto parsed = core::AppId::create(id_text); parsed) {
                entry.app_id = *parsed;
            }
            published_.push_back(std::move(entry));
        }
    }

    /// @brief Derive one run-scoped channel name, or empty when impossible.
    [[nodiscard]] std::string channel(std::string_view stream_path) const {
        if (!scope_.has_value()) {
            return {};
        }
        auto derived = scope_->channel(stream_path);
        return derived.has_value() ? *derived : std::string{};
    }

    /// @brief Create the lifecycle publisher and wake event, if available.
    void init_lifecycle_channels() {
        if (!node_.has_value()) {
            return;
        }
        auto& node = *node_;
        const std::string lifecycle_service = channel("PHM/ExecutionState");
        const std::string lifecycle_event_service = channel("PHM/ExecutionStateEvent");
        if (lifecycle_service.empty() || lifecycle_event_service.empty()) {
            return;
        }
        const auto lifecycle_name = com::ServiceName::create(lifecycle_service.c_str());
        const auto lifecycle_event = com::ServiceName::create(lifecycle_event_service.c_str());
        if (!lifecycle_name || !lifecycle_event) {
            return;
        }
        auto publisher = LifecyclePublisher::create(node, *lifecycle_name, 64);
        auto event = com::EventNotifier::create(node, *lifecycle_event);
        if (!publisher || !event) {
            return;
        }
        lifecycle_publisher_.emplace(std::move(*publisher));
        lifecycle_event_.emplace(std::move(*event));
    }

    /// @brief Create the initial root-state query server, if available.
    void init_root_query() {
        if (!node_.has_value()) {
            return;
        }
        auto& node = *node_;
        const std::string query_service = channel("EM/InitialRootStateTransitionResult");
        if (query_service.empty()) {
            return;
        }
        const auto query_name = com::ServiceName::create(query_service.c_str());
        if (!query_name) {
            return;
        }
        auto server = RootQueryServer::create(node, *query_name);
        if (server) {
            query_server_.emplace(std::move(*server));
        }
    }

    /// @brief Create the recovery handler, if available.
    void init_recovery(const SuiteManifest& manifest) {
        if (!node_.has_value()) {
            return;
        }
        auto& node = *node_;
        const std::string recovery_service = channel("PHM/Recovery");
        if (recovery_service.empty()) {
            return;
        }
        const auto recovery_name = com::ServiceName::create(recovery_service.c_str());
        if (!recovery_name) {
            return;
        }
        auto handler = RecoveryHandler::create(node, *recovery_name, manifest);
        if (handler) {
            recovery_.emplace(std::move(*handler));
        }
    }

    /// @brief Create the state-command client; absence leaves the host invalid.
    void init_state_client() {
        if (!node_.has_value()) {
            return;
        }
        auto& node = *node_;
        const std::string control_service = channel("EM/StateCommand");
        if (control_service.empty()) {
            return;
        }
        const auto name = com::ServiceName::create(control_service.c_str());
        if (!name) {
            return;
        }
        auto client = StateClient::create(node, *name, registry_, manager_, identity_, &tracker_);
        if (client) {
            client_.emplace(std::move(*client));
        }
    }

    /// @brief Open the EM→PHM heartbeat channel; absence disables the signal.
    void open_health_channel() noexcept {
        if (!node_.has_value()) {
            return;
        }
        auto& node = *node_;
        const std::string health_service = channel("EM/Health");
        if (health_service.empty()) {
            return;
        }
        const auto health_name = com::ServiceName::create(health_service.c_str());
        if (!health_name) {
            return;
        }
        auto health = com::EventNotifier::create(node, *health_name);
        if (health) {
            health_event_.emplace(std::move(*health));
        }
    }

    /// @brief Find the published-state entry for one application.
    [[nodiscard]] PublishedLifecycle* published_for(std::string_view app) noexcept {
        for (PublishedLifecycle& entry : published_) {
            if (entry.app == app) {
                return &entry;
            }
        }
        return nullptr;
    }

    /// @brief Publish one lifecycle sample and wake PHM.
    void publish_lifecycle(ProcessLifecycleState state, std::string_view app) noexcept {
        if (!lifecycle_publisher_ || !lifecycle_event_) {
            return;
        }
        ProcessLifecycleEvent event{};
        std::snprintf(event.app, sizeof(event.app), "%.*s", static_cast<int>(app.size()),
                      app.data());
        if (const PublishedLifecycle* entry = published_for(app); entry != nullptr) {
            std::snprintf(event.function_group, sizeof(event.function_group), "%s",
                          entry->function_group.c_str());
        }
        event.state = state;
        auto loaned = lifecycle_publisher_->loan_uninit();
        if (!loaned) {
            return;
        }
        auto sample = loaned->write_payload(event);
        if (!lifecycle_publisher_->send(std::move(sample))) {
            return;
        }
        static_cast<void>(lifecycle_event_->notify());
    }

    /// @brief Publish the Terminating transition before the stop handler runs.
    void mark_terminating(std::string_view app) noexcept {
        if (PublishedLifecycle* entry = published_for(app); entry != nullptr) {
            entry->last = ProcessState::Terminating;
            entry->lifecycle = ProcessLifecycleState::Terminating;
        }
        publish_lifecycle(ProcessLifecycleState::Terminating, app);
        sync_status_rows();
        publish_status_snapshot();
    }

    /// @brief Publish every process-table transition since the last poll.
    void publish_lifecycle_changes() noexcept {
        for (PublishedLifecycle& entry : published_) {
            const ProcessState now = tracker_.process_state(entry.app);
            if (now == entry.last) {
                continue;
            }
            entry.last = now;
            switch (now) {
                case ProcessState::Running:
                    entry.lifecycle = ProcessLifecycleState::Running;
                    publish_lifecycle(ProcessLifecycleState::Running, entry.app);
                    break;
                case ProcessState::Terminating:
                    entry.lifecycle = ProcessLifecycleState::Terminating;
                    publish_lifecycle(ProcessLifecycleState::Terminating, entry.app);
                    break;
                case ProcessState::Terminated:
                    entry.lifecycle = ProcessLifecycleState::Terminated;
                    publish_lifecycle(ProcessLifecycleState::Terminated, entry.app);
                    break;
                case ProcessState::Idle:
                case ProcessState::Starting: break;
            }
        }
    }

    /// @brief Serve one `GetInitialRootStateTransitionResult` request.
    void serve_root_query() noexcept {
        if (!query_server_) {
            return;
        }
        auto received = query_server_->receive();
        if (!received) {
            return;
        }
        auto& pending = *received;
        if (!pending.has_value()) {
            return;
        }
        nexigen::contracts::InitialRootStateTransitionResultResponse response{};
        if (!has_machine_group_) {
            response.result = nexigen::contracts::StateResult::InvalidArgument;
        } else if (!initial_machine_settled_) {
            response.result = nexigen::contracts::StateResult::InProgress;
        } else {
            response.result = initial_machine_result_;
        }
        static_cast<void>(pending->send_copy(response));
    }
    std::optional<com::Node> node_;
    std::optional<com::RunScope> scope_;
    FunctionGroupRegistry registry_;
    ExecutionStateTracker tracker_;
    ExecutionManager manager_;
    app::RunIdentity identity_;
    std::optional<StateClient> client_;
    std::optional<RootQueryServer> query_server_;
    std::optional<RecoveryHandler> recovery_;
    std::optional<com::EventNotifier> health_event_;
    std::optional<LifecyclePublisher> lifecycle_publisher_;
    std::optional<com::EventNotifier> lifecycle_event_;
    std::vector<PublishedLifecycle> published_{};
    std::vector<PhaseChannel> phase_channels_{};
    std::optional<com::Field<SuiteStatusSnapshot>> status_field_{};
    SuiteStatusSnapshot snapshot_{};
    bool status_dirty_{false};
    bool status_field_failed_{false};
    bool status_degraded_reported_{false};
    std::chrono::steady_clock::time_point last_status_publish_{};
    bool has_machine_group_{false};
    bool initial_machine_settled_{false};
    nexigen::contracts::StateResult initial_machine_result_{
        nexigen::contracts::StateResult::InvalidArgument};
    RecoveryAdmissionFn recovery_admission_{};
    ProcessHandler start_handler_{};
    ProcessHandler stop_handler_{};
    RestartHandler restart_handler_{};
};

std::unique_ptr<ControlHost> make_control_host(const SuiteManifest& manifest,
                                               const app::RunIdentity& identity) {
    auto node = com::Node::create();
    if (!node) {
        return nullptr;
    }
    auto host = std::make_unique<ComControlHost>(std::move(*node), manifest, identity);
    if (!host->valid()) {
        return nullptr;
    }
    return host;
}

} // namespace

void install_control_host_factory() noexcept {
    set_control_host_factory(&make_control_host);
}

} // namespace nexigen::exec
