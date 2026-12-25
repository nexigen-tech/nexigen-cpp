// nexigen::exec — StateClient receiver implementation (change add-sm;
// add-em-orchestration adds Function Groups + SafeState priority).
// Built only when NEXIGEN_ENABLE_COM=ON (nexigen_state_client target).
#include <nexigen/exec/state/state_client.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdio>

#include <nexigen/contracts/app_state.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/exec/state/detail/state_client_helpers.hpp>
#include <nexigen/exec/state/detail/time_base_gate.hpp>
#include <nexigen/exec/suite/detail/run_scope_check.hpp>
#include <nexigen/exec/detail/sys_helpers.hpp>
#include <nexigen/exec/control/execution_manager_logging.hpp>
#include <nexigen/exec/process/exit_metadata.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/control/root_function_group.hpp>

namespace nexigen::exec {

namespace {

/// @brief Whether a state is one of the off-like states for start gating.
///
/// Off, SafeState, Stopped, Shutdown, and Update keep an application group
/// inactive; only leaving one of them for a non-off-like state counts as a
/// start request for the RootFG Run gate.
[[nodiscard]] bool is_off_like_state(std::string_view state) noexcept {
    return state == "Off" || state == "SafeState" || FunctionGroupRegistry::is_off_target(state);
}

/// @brief Whether the RootFG Run gate blocks a non-RootFG start transition.
[[nodiscard]] bool root_run_gate_blocks(const FunctionGroupRegistry& registry, std::size_t index,
                                        std::string_view current,
                                        std::string_view target) noexcept {
    if (registry.is_machine_group(index) || !is_off_like_state(current) ||
        is_off_like_state(target)) {
        return false;
    }
    const std::size_t root_index = registry.find_group(k_root_function_group_name);
    return root_index != static_cast<std::size_t>(-1) &&
           registry.group_state(root_index) != k_root_state_run;
}

/// Unique application names bound to any Function Group, in manifest order.
[[nodiscard]] std::vector<std::string> bound_app_names(const FunctionGroupRegistry& registry) {
    std::vector<std::string> names;
    for (std::size_t group = 0; group < registry.group_count(); ++group) {
        for (const std::string& app : registry.bound_apps(group)) {
            if (std::find(names.begin(), names.end(), app) == names.end()) {
                names.push_back(app);
            }
        }
    }
    return names;
}

void collect_termination_order(const FunctionGroupRegistry& registry,
                               const std::vector<std::string>& bound, std::string_view state,
                               std::string_view app, std::vector<std::string>& visited,
                               std::vector<std::string>& order) {
    if (std::find(visited.begin(), visited.end(), app) != visited.end()) {
        return;
    }
    visited.emplace_back(app);
    if (const StateDependentStartupConfig* config = registry.config_of(app, state);
        config != nullptr) {
        for (const ExecutionDependency& dependency : config->dependencies) {
            if (std::find(bound.begin(), bound.end(), dependency.process) != bound.end()) {
                collect_termination_order(registry, bound, state, dependency.process, visited,
                                          order);
            }
        }
    }
    order.emplace_back(app);
}

[[nodiscard]] std::uint64_t max_startup_timeout_ms(const FunctionGroupRegistry& registry,
                                                   const std::vector<std::string>& apps,
                                                   std::string_view state) noexcept {
    std::uint64_t max_ms = 0;
    for (const std::string& app : apps) {
        if (const StateDependentStartupConfig* config = registry.config_of(app, state);
            config != nullptr && config->startup_timeout_ms > max_ms) {
            max_ms = config->startup_timeout_ms;
        }
    }
    return max_ms == 0U ? 5000U : max_ms;
}

com::Result<std::optional<com::Subscriber<recorder::RecorderStatus>>>
create_recorder_status_subscriber(com::Node& node, const FunctionGroupRegistry& registry,
                                  const app::RunIdentity& identity) noexcept {
    if (registry.metrics_bridge_process().empty()) {
        return std::optional<com::Subscriber<recorder::RecorderStatus>>{};
    }
    std::string service;
    if (identity.run_id.empty()) {
        service = "Nexigen/RecorderStatus";
    } else {
        service = detail::run_scoped_channel(identity.run_id, "RecorderStatus");
        if (service.empty()) {
            return std::unexpected(com::Error::InvalidArgument);
        }
    }
    const auto status_name = com::ServiceName::create(service.c_str());
    if (!status_name) {
        return std::optional<com::Subscriber<recorder::RecorderStatus>>{};
    }
    com::PublishSubscribeOptions options{};
    options.max_subscribers = 16U;
    options.history_size = 1U;
    auto subscriber =
        com::Subscriber<recorder::RecorderStatus>::create(node, *status_name, options);
    if (!subscriber) {
        return std::optional<com::Subscriber<recorder::RecorderStatus>>{};
    }
    return std::optional<com::Subscriber<recorder::RecorderStatus>>{std::move(*subscriber)};
}

} // namespace

com::Result<std::vector<StateClient::StateChannel>>
StateClient::create_phase_channels(com::Node& node, const FunctionGroupRegistry& registry,
                                   const app::RunIdentity& identity,
                                   ExecutionStateTracker* tracker) noexcept {
    if (!identity.run_id.empty() && !com::RunScope::create(identity.run_id).has_value()) {
        return std::unexpected(com::Error::InvalidArgument);
    }
    std::vector<StateChannel> channels;
    for (const std::string& app : bound_app_names(registry)) {
        std::string service;
        if (identity.run_id.empty()) {
            service = "Nexigen/EM/State/" + app;
        } else {
            service = nexigen::contracts::application_state_service(identity.run_id, app);
            if (service.empty()) {
                return std::unexpected(com::Error::InvalidArgument);
            }
        }
        const auto state_name = com::ServiceName::create(service.c_str());
        if (!state_name) {
            return std::unexpected(state_name.error());
        }
        auto subscriber = com::Subscriber<nexigen::contracts::ApplicationLifecycleEvent>::create(
            node, *state_name);
        if (!subscriber) {
            return std::unexpected(subscriber.error());
        }
        tracker->register_process(
            app, registry.type_of(app), registry.reporting_of(app), nullptr, 0U,
            app == registry.recorder_process() || app == registry.metrics_bridge_process());
        channels.push_back(StateChannel{app, std::move(*subscriber)});
    }
    return channels;
}

com::Result<StateClient> StateClient::create(com::Node& node, const com::ServiceName& name,
                                             FunctionGroupRegistry& registry,
                                             ExecutionManager& manager,
                                             const app::RunIdentity& identity,
                                             ExecutionStateTracker* tracker) noexcept {
    auto server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(node,
                                                                                            name);
    if (!server) {
        return std::unexpected(server.error());
    }
    const std::string emergency_name = name.to_string() + "Emergency";
    const auto emergency_service = com::ServiceName::create(emergency_name.c_str());
    if (!emergency_service) {
        return std::unexpected(emergency_service.error());
    }
    auto emergency_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            node, *emergency_service);
    if (!emergency_server) {
        return std::unexpected(emergency_server.error());
    }
    std::vector<StateChannel> channels;
    auto recorder = create_recorder_status_subscriber(node, registry, identity);
    if (!recorder) {
        return std::unexpected(recorder.error());
    }
    std::optional<com::Subscriber<recorder::RecorderStatus>> recorder_status = std::move(*recorder);
    if (tracker != nullptr) {
        auto phase_channels = create_phase_channels(node, registry, identity, tracker);
        if (!phase_channels) {
            return std::unexpected(phase_channels.error());
        }
        channels = std::move(*phase_channels);
    }
    return StateClient{
        name,    std::move(*server),  std::move(*emergency_server), &registry, &manager, identity,
        tracker, std::move(channels), std::move(recorder_status)};
}

StateClient::StateClient(
    com::ServiceName name,
    com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck> server,
    com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck> emergency_server,
    FunctionGroupRegistry* registry, ExecutionManager* manager, app::RunIdentity identity,
    ExecutionStateTracker* tracker, std::vector<StateChannel> state_channels,
    std::optional<com::Subscriber<recorder::RecorderStatus>> recorder_status) noexcept
    : service_name_(std::move(name)), server_(std::move(server)),
      emergency_server_(std::move(emergency_server)), registry_(registry), manager_(manager),
      identity_(std::move(identity)), tracker_(tracker), state_channels_(std::move(state_channels)),
      recorder_status_(std::move(recorder_status)) {
    if (registry_ != nullptr) {
        transitions_.resize(registry_->group_count());
        last_request_ids_.assign(registry_->group_count(), 0U);
    }
}

com::Result<bool> StateClient::serve_once() noexcept {
    poll_recorder_status();
    // Readiness/completion first: the tracker must see the state channel
    // before a Run command is evaluated.
    const com::Status polled = poll_state_channels();
    if (!polled) {
        return std::unexpected(polled.error());
    }
    retry_optional_recorder();
    retry_optional_bridge();
    // SafeState priority (REQ_EM_007): the emergency channel is drained first.
    auto emergency = serve_from(emergency_server_);
    if (!emergency) {
        return emergency;
    }
    if (*emergency) {
        return true;
    }
    return serve_from(server_);
}

com::Result<bool> StateClient::serve_from(
    com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>& server) noexcept {
    auto received = server.receive();
    if (!received) {
        return std::unexpected(received.error());
    }
    auto& pending = *received;
    if (!pending.has_value()) {
        return false;
    }
    const nexigen::contracts::StateCommand& command = pending->payload();
    const nexigen::contracts::StateResult result = execute(command);
    const bool accepted = result == nexigen::contracts::StateResult::Success ||
                          result == nexigen::contracts::StateResult::InProgress;
    last_command_ = command.to_string();
    auto sent = pending->send_copy(nexigen::contracts::StateAck{accepted ? 1U : 0U, result});
    if (!sent) {
        return std::unexpected(sent.error());
    }
    return true;
}

nexigen::contracts::StateResult StateClient::stop_app(std::size_t index,
                                                      std::string_view app_name) noexcept {
    const std::string current(registry_->group_state(index));
    std::uint64_t grace_s = 5;
    if (const StateDependentStartupConfig* config = registry_->config_of(app_name, current);
        config != nullptr) {
        grace_s = (config->termination_timeout_ms + 999U) / 1000U;
    }
    pending_exits_.erase(std::remove(pending_exits_.begin(), pending_exits_.end(), app_name),
                         pending_exits_.end());
    if (tracker_ != nullptr) {
        tracker_->on_stop(app_name);
    }
    const core::Status step = stop_handler_ ? stop_handler_(app_name, current)
                                            : manager_->stop(instance_dir_for(app_name), grace_s);
    if (!step) {
        return nexigen::contracts::StateResult::OperationFailed;
    }
    if (tracker_ != nullptr) {
        tracker_->on_reaped(app_name);
    }
    return nexigen::contracts::StateResult::Success;
}

nexigen::contracts::StateResult StateClient::stop_group(std::size_t index) noexcept {
    if (registry_->is_machine_group(index)) {
        bridge_awaiting_recorder_ = false;
        bridge_retry_state_.clear();
        bridge_retry_due_ns_ = 0U;
        bridge_retries_used_ = 0U;
    }
    const std::vector<std::string>& bound = registry_->bound_apps(index);
    const std::string current(registry_->group_state(index));
    std::vector<std::string> visited;
    std::vector<std::string> order;
    for (const std::string& app_name : bound) {
        collect_termination_order(*registry_, bound, current, app_name, visited, order);
    }
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        if (const nexigen::contracts::StateResult step = stop_app(index, *it);
            step != nexigen::contracts::StateResult::Success) {
            return step;
        }
    }
    return nexigen::contracts::StateResult::Success;
}

bool StateClient::should_skip_start(std::string_view app_name) const noexcept {
    if (tracker_ == nullptr) {
        return false;
    }
    if (tracker_->ready(app_name) ||
        (tracker_->state(app_name) == nexigen::contracts::AppState::Failed &&
         !tracker_->optional(app_name))) {
        return true;
    }
    // A daemon that was deliberately stopped is "Exited" in the tracker; it
    // must be launched again for a later state. Only a completed oneshot is a
    // terminal state that must not be relaunched.
    if (tracker_->state(app_name) == nexigen::contracts::AppState::Exited &&
        registry_->type_of(app_name) == ProcessType::Oneshot) {
        return true;
    }
    return std::find(pending_exits_.begin(), pending_exits_.end(), app_name) !=
           pending_exits_.end();
}

nexigen::contracts::StateResult StateClient::start_app(std::size_t index, std::string_view app_name,
                                                       std::string_view state) noexcept {
    const StateDependentStartupConfig* config = registry_->config_of(app_name, state);
    const bool optional_process = app_name == registry_->recorder_process() ||
                                  app_name == registry_->metrics_bridge_process();
    if (tracker_ != nullptr) {
        tracker_->register_process(app_name, registry_->type_of(app_name),
                                   registry_->reporting_of(app_name), config, 1, optional_process);
    }
    if (should_skip_start(app_name)) {
        return nexigen::contracts::StateResult::Success;
    }
    if (tracker_ != nullptr) {
        tracker_->on_launch(app_name, config, 1);
    }
    core::Status step{};
    if (start_handler_) {
        step = start_handler_(app_name, state);
    } else {
        std::vector<std::string> command = detail::start_command(*registry_, app_name, state);
        app::RunIdentity start_identity = identity_;
        start_identity.instance_dir = instance_dir_for(app_name);
        step = manager_->start(start_identity, app_name, command);
    }
    if (!step) {
        pending_exits_.erase(std::remove(pending_exits_.begin(), pending_exits_.end(), app_name),
                             pending_exits_.end());
        return nexigen::contracts::StateResult::OperationFailed;
    }
    if (tracker_ != nullptr &&
        std::find(pending_exits_.begin(), pending_exits_.end(), app_name) == pending_exits_.end()) {
        pending_exits_.push_back(std::string(app_name));
    }
    (void)index;
    return nexigen::contracts::StateResult::Success;
}

bool StateClient::dependencies_ready_for(const StateDependentStartupConfig* config) const noexcept {
    if (config == nullptr) {
        return true;
    }
    for (const ExecutionDependency& dependency : config->dependencies) {
        if (tracker_ != nullptr &&
            tracker_->process_state(dependency.process) != dependency.state) {
            return false;
        }
        if (dependency.process == registry_->time_base_process() &&
            !detail::time_base_ready(registry_->time_base_segment())) {
            return false;
        }
    }
    return true;
}

void StateClient::schedule_bridge_awaiting(const GroupTransition& transition) noexcept {
    log_execution_manager(core::LogLevel::Info,
                          std::format("event=metrics_bridge_awaiting_recorder app={} state={}",
                                      registry_->metrics_bridge_process(), transition.requested));
    bridge_awaiting_recorder_ = true;
    bridge_retry_state_.assign(transition.requested);
    bridge_retry_due_ns_ = detail::monotonic_now_ns();
}

bool StateClient::handle_optional_launch_failure(std::string_view app,
                                                 const GroupTransition& transition) noexcept {
    if (app == registry_->recorder_process()) {
        log_execution_manager(
            core::LogLevel::Warning,
            std::format("event=recorder_degraded app={} state={} reason=launch_failed", app,
                        transition.requested));
        schedule_optional_recorder_retry(transition.requested);
        return true;
    }
    if (app != registry_->metrics_bridge_process()) {
        return false;
    }
    log_execution_manager(
        core::LogLevel::Warning,
        std::format("event=metrics_bridge_degraded app={} state={} reason=launch_failed", app,
                    transition.requested));
    bridge_awaiting_recorder_ = false;
    schedule_optional_bridge_retry(transition.requested);
    return true;
}

void StateClient::note_launch_success(std::string_view app) noexcept {
    if (app == registry_->recorder_process()) {
        optional_retries_used_ = 0;
        optional_retry_pending_ = false;
    }
    if (app == registry_->metrics_bridge_process()) {
        bridge_awaiting_recorder_ = false;
        bridge_retry_state_.clear();
        bridge_retries_used_ = 0;
    }
}

void StateClient::launch_ready_apps(std::size_t index) noexcept {
    GroupTransition& transition = transitions_[index];
    for (auto it = transition.pending_start.begin(); it != transition.pending_start.end();) {
        const StateDependentStartupConfig* config = registry_->config_of(*it, transition.requested);
        if (!dependencies_ready_for(config)) {
            ++it;
            continue;
        }
        if (*it == registry_->metrics_bridge_process() && !recorder_fresh() &&
            !(tracker_ != nullptr && tracker_->ready(*it))) {
            schedule_bridge_awaiting(transition);
            it = transition.pending_start.erase(it);
            continue;
        }
        if (const auto started = start_app(index, *it, transition.requested);
            started != nexigen::contracts::StateResult::Success) {
            if (!handle_optional_launch_failure(*it, transition)) {
                return;
            }
            it = transition.pending_start.erase(it);
            continue;
        }
        note_launch_success(*it);
        it = transition.pending_start.erase(it);
    }
}

nexigen::contracts::StateResult StateClient::stop_unneeded(std::size_t index,
                                                           std::string_view current,
                                                           std::string_view target) noexcept {
    std::vector<std::string> current_apps = registry_->apps_in_state(index, current);
    if (current == "Undefined" || current.empty()) {
        current_apps = registry_->bound_apps(index);
    }
    const std::vector<std::string>& target_apps = registry_->apps_in_state(index, target);
    for (const std::string& app_name : current_apps) {
        const bool needed =
            std::find(target_apps.begin(), target_apps.end(), app_name) != target_apps.end();
        const bool changed = !detail::startup_configs_equal(registry_->config_of(app_name, current),
                                                            registry_->config_of(app_name, target));
        if ((!needed || changed) &&
            stop_app(index, app_name) != nexigen::contracts::StateResult::Success) {
            return nexigen::contracts::StateResult::OperationFailed;
        }
    }
    return nexigen::contracts::StateResult::Success;
}

nexigen::contracts::StateResult StateClient::begin_transition(std::size_t index,
                                                              std::string_view target,
                                                              std::uint64_t request_id) noexcept {
    GroupTransition& transition = transitions_[index];
    if (transition.active) {
        // A newer request supersedes the in-flight one; an older retry is stale.
        if (request_id != 0U && transition.request_id != 0U && request_id < transition.request_id) {
            return nexigen::contracts::StateResult::OperationCanceled;
        }
        if (transition.requested == target) {
            if (request_id != 0U) {
                transition.request_id = request_id;
            }
            return advance_transition(index);
        }
        if (request_id != 0U && transition.request_id != 0U &&
            request_id == transition.request_id) {
            return nexigen::contracts::StateResult::OperationCanceled;
        }
        log_execution_manager(core::LogLevel::Info,
                              std::format("event=transition_canceled group={} from={} to={}",
                                          registry_->group_name(index), transition.requested,
                                          target));
        const std::string current = transition.requested;
        transition = GroupTransition{}; // A newer request replaces the old one.
        return start_transition(index, target, request_id, current);
    }
    if (request_id != 0U && request_id < last_request_ids_[index]) {
        return nexigen::contracts::StateResult::OperationCanceled;
    }
    return start_transition(index, target, request_id, registry_->group_state(index));
}

nexigen::contracts::StateResult
StateClient::apply_stop_target(std::size_t index, std::string_view target, bool& handled) noexcept {
    const bool machine_off = registry_->is_machine_group(index) && target == k_root_state_off;
    const bool app_off =
        FunctionGroupRegistry::is_off_target(target) && !registry_->is_machine_group(index);
    handled = machine_off || app_off;
    if (!handled) {
        return nexigen::contracts::StateResult::Success;
    }
    if (const nexigen::contracts::StateResult stopped = stop_group(index);
        stopped != nexigen::contracts::StateResult::Success) {
        return stopped;
    }
    registry_->set_state(index, target);
    return nexigen::contracts::StateResult::Success;
}

void StateClient::prepare_group_transition(std::size_t index, GroupTransition& transition,
                                           std::string_view target,
                                           std::uint64_t request_id) noexcept {
    const std::vector<std::string>& target_apps = registry_->apps_in_state(index, target);
    transition.active = true;
    transition.requested = std::string(target);
    transition.target_apps = target_apps;
    transition.pending_start = target_apps;
    if (registry_->is_machine_group(index) && !registry_->recorder_process().empty()) {
        const std::string recorder(registry_->recorder_process());
        const auto it =
            std::find(transition.pending_start.begin(), transition.pending_start.end(), recorder);
        if (it != transition.pending_start.end()) {
            transition.pending_start.erase(it);
            transition.pending_start.insert(transition.pending_start.begin(), recorder);
        }
    }
    transition.attempts = 1;
    transition.request_id = request_id;
    transition.deadline_ns = detail::monotonic_now_ns() +
                             max_startup_timeout_ms(*registry_, target_apps, target) * 1'000'000ULL;
}

nexigen::contracts::StateResult StateClient::start_transition(std::size_t index,
                                                              std::string_view target,
                                                              std::uint64_t request_id,
                                                              std::string_view current) noexcept {
    GroupTransition& transition = transitions_[index];
    if (current == target) {
        if (request_id != 0U) {
            last_request_ids_[index] = request_id;
        }
        return nexigen::contracts::StateResult::Success;
    }
    if (!registry_->has_state(index, target)) {
        return nexigen::contracts::StateResult::InvalidTransition;
    }
    // Non-RootFG groups cannot leave an off-like state before RootFG reaches
    // Run (spec exec/state-client "StateClient enforces the RootFG Run gate").
    if (root_run_gate_blocks(*registry_, index, current, target)) {
        return nexigen::contracts::StateResult::InvalidTransition;
    }
    if (request_id != 0U) {
        last_request_ids_[index] = request_id;
    }
    // `Shutdown` is an off-like target for application groups, but RootFG's
    // canonical Shutdown state keeps the foundation apps that declare an
    // identical configuration there. It goes through the same config-aware
    // transition path as Startup/Verify/Run and stops apps only when they have
    // no configuration for the target state (or when RootFG later reaches Off).
    bool stop_handled = false;
    if (const nexigen::contracts::StateResult stop_result =
            apply_stop_target(index, target, stop_handled);
        stop_handled) {
        return stop_result;
    }
    const std::vector<std::string>& target_apps = registry_->apps_in_state(index, target);
    if (const nexigen::contracts::StateResult stopped = stop_unneeded(index, current, target);
        stopped != nexigen::contracts::StateResult::Success) {
        return stopped;
    }
    prepare_group_transition(index, transition, target, request_id);
    launch_ready_apps(index);
    if (tracker_ != nullptr &&
        (!transition.pending_start.empty() || !tracker_->run_confirmed(target_apps))) {
        return nexigen::contracts::StateResult::InProgress;
    }
    registry_->set_state(index, target);
    transition = GroupTransition{};
    return nexigen::contracts::StateResult::Success;
}

nexigen::contracts::StateResult
StateClient::complete_transition(std::size_t index, GroupTransition& transition) noexcept {
    registry_->set_state(index, transition.requested);
    transition = GroupTransition{};
    return nexigen::contracts::StateResult::Success;
}

bool StateClient::transition_failed(std::size_t index, GroupTransition& transition) noexcept {
    for (const std::string& app_name : transition.target_apps) {
        if (tracker_->optional(app_name)) {
            continue; // optional recorder failures never fail RootFG
        }
        if (tracker_->state(app_name) != nexigen::contracts::AppState::Failed) {
            continue;
        }
        log_execution_manager(core::LogLevel::Error,
                              std::format("event=transition_failed group={} state={} app={}",
                                          registry_->group_name(index), transition.requested,
                                          app_name));
        registry_->set_undefined(index);
        transition = GroupTransition{};
        return true;
    }
    return false;
}

std::uint32_t StateClient::restart_budget(const GroupTransition& transition) const noexcept {
    std::uint32_t budget = 0;
    for (const std::string& app_name : transition.target_apps) {
        const StateDependentStartupConfig* config =
            registry_->config_of(app_name, transition.requested);
        if (config != nullptr && config->restart_attempts > budget) {
            budget = config->restart_attempts;
        }
    }
    return budget;
}

void StateClient::restart_attempting_apps(std::size_t index, GroupTransition& transition) noexcept {
    for (const std::string& app_name : transition.target_apps) {
        if (!tracker_->ready(app_name) &&
            tracker_->state(app_name) != nexigen::contracts::AppState::Exited) {
            static_cast<void>(stop_app(index, app_name));
            static_cast<void>(start_app(index, app_name, transition.requested));
        }
    }
}

nexigen::contracts::StateResult StateClient::advance_transition(std::size_t index) noexcept {
    GroupTransition& transition = transitions_[index];
    if (!transition.active) {
        return nexigen::contracts::StateResult::Success;
    }
    launch_ready_apps(index);
    if (tracker_ == nullptr || tracker_->run_confirmed(transition.target_apps)) {
        return complete_transition(index, transition);
    }
    if (transition_failed(index, transition)) {
        return nexigen::contracts::StateResult::UnexpectedTermination;
    }
    const std::uint64_t now = detail::monotonic_now_ns();
    if (now < transition.deadline_ns) {
        return nexigen::contracts::StateResult::InProgress;
    }
    if (transition.attempts <= restart_budget(transition)) {
        log_execution_manager(core::LogLevel::Warning,
                              std::format("event=transition_timeout group={} state={} attempt={}",
                                          registry_->group_name(index), transition.requested,
                                          transition.attempts));
        restart_attempting_apps(index, transition);
        ++transition.attempts;
        transition.deadline_ns =
            now + max_startup_timeout_ms(*registry_, transition.target_apps, transition.requested) *
                      1'000'000ULL;
        return nexigen::contracts::StateResult::InProgress;
    }
    log_execution_manager(
        core::LogLevel::Error,
        std::format("event=transition_failed group={} state={} reason=startup_exhausted",
                    registry_->group_name(index), transition.requested));
    registry_->set_undefined(index);
    transition = GroupTransition{};
    return nexigen::contracts::StateResult::OperationFailed;
}

nexigen::contracts::StateResult
StateClient::execute(const nexigen::contracts::StateCommand& command) noexcept {
    return execute_impl(command, true);
}

nexigen::contracts::StateResult
StateClient::execute_impl(const nexigen::contracts::StateCommand& command,
                          bool enforce_access) noexcept {
    const std::size_t index = registry_->find_group(command.function_group);
    if (index == static_cast<std::size_t>(-1)) {
        return nexigen::contracts::StateResult::InvalidArgument;
    }
    if (enforce_access && !registry_->is_authorized(command.requester_id, command.function_group)) {
        return nexigen::contracts::StateResult::AccessDenied;
    }
    // `RootFG:Off` is EM-owned (spec exec/root-function-group): an
    // external SetState never reaches the internal shutdown path.
    if (registry_->is_machine_group(index) &&
        std::string_view(command.target_state) == k_root_state_off) {
        return nexigen::contracts::StateResult::InvalidTransition;
    }
    if (!registry_->has_state(index, command.target_state)) {
        return nexigen::contracts::StateResult::InvalidTransition;
    }
    return begin_transition(index, command.target_state, command.request_id);
}

com::Status StateClient::poll_state_channels() noexcept {
    if (tracker_ == nullptr) {
        return {};
    }
    for (StateChannel& channel : state_channels_) {
        if (!channel.subscriber.has_value()) {
            continue;
        }
        for (;;) {
            auto received = channel.subscriber->receive();
            if (!received) {
                return std::unexpected(received.error());
            }
            if (!received->has_value()) {
                break;
            }
            const auto& event = (*received)->payload();
            if (event.phase == nexigen::contracts::ApplicationPhase::Running) {
                static_cast<void>(tracker_->report_execution_state(
                    channel.app, nexigen::contracts::AppState::Running));
            }
        }
    }
    poll_process_exits();
    return {};
}

void StateClient::poll_process_exits() noexcept {
    if (tracker_ == nullptr || pending_exits_.empty()) {
        return;
    }
    for (auto it = pending_exits_.begin(); it != pending_exits_.end();) {
        const core::Result<nlohmann::json> document =
            read_json_file(instance_dir_for(*it) + "/exit.json");
        if (!document) {
            ++it;
            continue;
        }
        ExitMetadata exit{};
        from_json(*document, exit);
        const int exit_code = exit.exit_code.has_value() ? *exit.exit_code : 1;
        static_cast<void>(tracker_->on_exit(*it, exit_code));
        if (*it == registry_->metrics_bridge_process()) {
            handle_optional_bridge_exit();
        } else if (*it == registry_->recorder_process()) {
            const std::size_t root = registry_->find_group(k_root_function_group_name);
            if (root != static_cast<std::size_t>(-1)) {
                schedule_optional_recorder_retry(registry_->group_state(root));
            }
        }
        it = pending_exits_.erase(it);
    }
}

void StateClient::schedule_optional_recorder_retry(std::string_view state) noexcept {
    const std::string recorder(registry_->recorder_process());
    if (recorder.empty() || tracker_ == nullptr) {
        return;
    }
    const StateDependentStartupConfig* config = registry_->config_of(recorder, state);
    const std::uint32_t budget = config == nullptr ? 0U : config->restart_attempts;
    if (optional_retries_used_ >= budget) {
        optional_retry_pending_ = false;
        return;
    }
    const std::uint64_t delay_s = config == nullptr ? 1U : config->restart_delay_s;
    optional_retry_state_.assign(state);
    optional_retry_due_ns_ = detail::monotonic_now_ns() + delay_s * 1'000'000'000ULL;
    optional_retry_pending_ = true;
    ++optional_retries_used_;
}

void StateClient::retry_optional_recorder() noexcept {
    if (!optional_retry_pending_ || tracker_ == nullptr) {
        return;
    }
    const std::uint64_t now = detail::monotonic_now_ns();
    if (now < optional_retry_due_ns_) {
        return;
    }
    const std::size_t root = registry_->find_group(k_root_function_group_name);
    if (root == static_cast<std::size_t>(-1)) {
        optional_retry_pending_ = false;
        return;
    }
    const std::string_view state = registry_->group_state(root);
    if (state.empty() || state == k_root_state_off || state == "Undefined") {
        optional_retry_pending_ = false;
        return;
    }
    const std::string recorder(registry_->recorder_process());
    if (start_app(root, recorder, state) == nexigen::contracts::StateResult::Success) {
        optional_retry_pending_ = false;
        optional_retries_used_ = 0;
        return;
    }
    schedule_optional_recorder_retry(state);
}

void StateClient::poll_recorder_status() noexcept {
    if (!recorder_status_.has_value()) {
        return;
    }
    for (;;) {
        auto received = recorder_status_->receive();
        if (!received.has_value() || !received->has_value()) {
            break;
        }
        const recorder::RecorderStatus& status = (*received)->payload();
        if (status.version == recorder::kRecorderStatusVersion &&
            status.state == recorder::RecorderState::Recording) {
            recorder_heartbeat_ns_ = detail::monotonic_now_ns();
            recorder_have_heartbeat_ = true;
        }
    }
}

bool StateClient::recorder_fresh() noexcept {
    if (!recorder_have_heartbeat_) {
        return false;
    }
    const std::uint64_t now = detail::monotonic_now_ns();
    constexpr std::uint64_t kRecorderHeartbeatTtlNs = 2'000'000'000ULL;
    return now >= recorder_heartbeat_ns_ && now - recorder_heartbeat_ns_ <= kRecorderHeartbeatTtlNs;
}

void StateClient::handle_optional_bridge_exit() noexcept {
    if (tracker_ == nullptr || registry_ == nullptr) {
        return;
    }
    const std::string bridge(registry_->metrics_bridge_process());
    const std::size_t root = registry_->find_group(k_root_function_group_name);
    if (bridge.empty() || root == static_cast<std::size_t>(-1)) {
        return;
    }
    const std::string_view state = registry_->group_state(root);
    if (state.empty() || state == k_root_state_off || state == "Undefined") {
        return;
    }
    if (!recorder_fresh()) {
        bridge_awaiting_recorder_ = true;
        bridge_retry_state_.assign(state);
        bridge_retry_due_ns_ = detail::monotonic_now_ns();
        log_execution_manager(
            core::LogLevel::Info,
            std::format("event=metrics_bridge_awaiting_recorder app={} state={}", bridge, state));
        return;
    }
    const StateDependentStartupConfig* config = registry_->config_of(bridge, state);
    const std::uint32_t budget = config == nullptr ? 0U : config->restart_attempts;
    if (bridge_retries_used_ >= budget) {
        bridge_retry_state_.clear();
        log_execution_manager(
            core::LogLevel::Warning,
            std::format("event=metrics_bridge_degraded app={} state={} reason=retry_exhausted",
                        bridge, state));
        return;
    }
    schedule_optional_bridge_retry(state);
    if (!bridge_retry_state_.empty()) {
        ++bridge_retries_used_;
        log_execution_manager(
            core::LogLevel::Info,
            std::format("event=metrics_bridge_retry_scheduled app={} state={}", bridge, state));
    }
}

void StateClient::schedule_optional_bridge_retry(std::string_view state) noexcept {
    const std::string bridge(registry_->metrics_bridge_process());
    if (bridge.empty() || tracker_ == nullptr) {
        return;
    }
    const StateDependentStartupConfig* config = registry_->config_of(bridge, state);
    const std::uint32_t budget = config == nullptr ? 0U : config->restart_attempts;
    if (!bridge_awaiting_recorder_ && bridge_retries_used_ >= budget) {
        bridge_retry_state_.clear();
        return;
    }
    const std::uint64_t delay_s = config == nullptr ? 1U : config->restart_delay_s;
    bridge_retry_state_.assign(state);
    bridge_retry_due_ns_ = detail::monotonic_now_ns() + delay_s * 1'000'000'000ULL;
}

bool StateClient::prepare_bridge_retry_state(const std::string& bridge,
                                             std::string& state) noexcept {
    const std::size_t root = registry_->find_group(k_root_function_group_name);
    if (root == static_cast<std::size_t>(-1)) {
        bridge_retry_state_.clear();
        bridge_awaiting_recorder_ = false;
        return false;
    }
    state = bridge_retry_state_;
    const std::string_view current = registry_->group_state(root);
    if (state.empty() ||
        (current != k_root_state_off && current != "Undefined" && state != current)) {
        state.assign(current);
    }
    if (state.empty() || state == k_root_state_off || state == "Undefined") {
        bridge_awaiting_recorder_ = false;
        bridge_retry_state_.clear();
        return false;
    }
    if (registry_->config_of(bridge, state) == nullptr) {
        bridge_retry_state_.clear();
        bridge_awaiting_recorder_ = false;
        return false;
    }
    return true;
}

void StateClient::retry_optional_bridge() noexcept {
    const std::string bridge(registry_->metrics_bridge_process());
    if (bridge.empty() || bridge_retry_state_.empty() || tracker_ == nullptr) {
        return;
    }
    if (!recorder_fresh()) {
        return;
    }
    const std::uint64_t now = detail::monotonic_now_ns();
    if (now < bridge_retry_due_ns_) {
        return;
    }
    const std::size_t root = registry_->find_group(k_root_function_group_name);
    std::string state;
    if (!prepare_bridge_retry_state(bridge, state)) {
        return;
    }
    if (start_app(root, bridge, state) == nexigen::contracts::StateResult::Success) {
        bridge_awaiting_recorder_ = false;
        bridge_retry_state_.clear();
        bridge_retries_used_ = 0;
        log_execution_manager(
            core::LogLevel::Info,
            std::format("event=metrics_bridge_started app={} state={}", bridge, state));
        return;
    }
    ++bridge_retries_used_;
    log_execution_manager(core::LogLevel::Warning,
                          std::format("event=metrics_bridge_degraded app={} state={} "
                                      "reason=launch_failed",
                                      bridge, state));
    bridge_awaiting_recorder_ = false;
    schedule_optional_bridge_retry(state);
}

void StateClient::stop_all() noexcept {
    if (manager_ == nullptr || registry_ == nullptr) {
        return;
    }
    for (const std::string& app_name : bound_app_names(*registry_)) {
        static_cast<void>(manager_->stop(instance_dir_for(app_name)));
        if (tracker_ != nullptr) {
            tracker_->on_stop(app_name);
        }
    }
    pending_exits_.clear();
    bridge_awaiting_recorder_ = false;
    bridge_retry_state_.clear();
    bridge_retry_due_ns_ = 0U;
    bridge_retries_used_ = 0U;
}

std::string StateClient::instance_dir_for(std::string_view app_name) const {
    std::string_view instance =
        registry_ == nullptr ? std::string_view{} : registry_->instance_of(app_name);
    if (instance.empty()) {
        instance = identity_.instance_id;
    }
    return identity_.run_dir + "/" + std::string(app_name) + "/" + std::string(instance);
}

nexigen::contracts::StateResult StateClient::request_state(std::string_view group,
                                                           std::string_view target) noexcept {
    nexigen::contracts::StateCommand command{};
    std::snprintf(command.function_group, sizeof(command.function_group), "%.*s",
                  static_cast<int>(group.size()), group.data());
    std::snprintf(command.target_state, sizeof(command.target_state), "%.*s",
                  static_cast<int>(target.size()), target.data());
    return execute_impl(command, false);
}

std::string_view StateClient::group_state(std::string_view group) const noexcept {
    if (registry_ == nullptr) {
        return {};
    }
    const std::size_t index = registry_->find_group(group);
    if (index == static_cast<std::size_t>(-1) || index >= transitions_.size()) {
        return {};
    }
    return registry_->group_state(index);
}

bool StateClient::transition_active(std::string_view group) const noexcept {
    if (registry_ == nullptr) {
        return false;
    }
    const std::size_t index = registry_->find_group(group);
    return index != static_cast<std::size_t>(-1) && index < transitions_.size() &&
           transitions_[index].active;
}

void StateClient::reset_groups() noexcept {
    if (registry_ != nullptr) {
        for (const std::string& app_name : bound_app_names(*registry_)) {
            if (tracker_ != nullptr) {
                tracker_->on_stop(app_name);
            }
        }
        for (std::size_t index = 0; index < transitions_.size(); ++index) {
            transitions_[index] = GroupTransition{};
            registry_->reset_state(index);
        }
        std::fill(last_request_ids_.begin(), last_request_ids_.end(), 0U);
    }
    optional_retry_pending_ = false;
    optional_retry_due_ns_ = 0U;
    optional_retries_used_ = 0U;
    optional_retry_state_.clear();
    pending_exits_.clear();
    bridge_awaiting_recorder_ = false;
    bridge_retry_state_.clear();
    bridge_retry_due_ns_ = 0U;
    bridge_retries_used_ = 0U;
    recorder_have_heartbeat_ = false;
    recorder_heartbeat_ns_ = 0U;
}

void StateClient::shutdown_machine() noexcept {
    if (registry_ == nullptr) {
        return;
    }
    const std::size_t index = registry_->find_group(k_root_function_group_name);
    if (index == static_cast<std::size_t>(-1)) {
        return;
    }
    if (index < transitions_.size()) {
        transitions_[index] = GroupTransition{};
    }
    registry_->set_state(index, k_root_state_off);
}

std::string StateClient::to_string() const {
    return std::format("StateClient(service={}, last_command={}, awaiting_recorder={})",
                       service_name_.to_string(), last_command_, bridge_awaiting_recorder_);
}

} // namespace nexigen::exec
