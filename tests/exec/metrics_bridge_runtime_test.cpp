// nexigen::exec — real nexigen-metrics-bridge process integration test
// (change nexigen-metrics-bridge; specs tools/nexigen-metrics-bridge,
// exec/app-suite, exec/root-function-group).
#include <algorithm>
#include <array>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/chrono/boot_identity.hpp>
#include <nexigen/chrono/domain_coefficient.hpp>
#include <nexigen/chrono/lock_state.hpp>
#include <nexigen/chrono/time_base_access.hpp>
#include <nexigen/chrono/time_base_block.hpp>
#include <nexigen/chrono/time_base_status.hpp>
#include <nexigen/chrono/time_domain.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/contracts/application_lifecycle_event.hpp>
#include <nexigen/exec/detail/suite_telemetry_profile.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/logging/log_frame.hpp>
#include <nexigen/logging/log_service_options.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/recorder/recorder_state.hpp>
#include <nexigen/recorder/recorder_status.hpp>

namespace com = nexigen::com;
namespace contracts = nexigen::contracts;
namespace core = nexigen::core;
namespace exec = nexigen::exec;
namespace logging = nexigen::logging;
namespace metrics = nexigen::metrics;
namespace recorder = nexigen::recorder;

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(...)                                                                                 \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

constexpr auto kPoll = std::chrono::milliseconds{20};
constexpr auto kTimeout = std::chrono::milliseconds{15000};

struct BridgeRun {
    std::string tag{};
    std::string root{};
    std::string run_id{};
    std::string app_name{"metrics_bridge"};
    std::string app_id{"BRIDGE"};
    std::string instance_dir{};
    std::string config_path{};
    std::string profile_dir{};
    std::string stderr_path{};
    pid_t pid{0};
    std::optional<com::Publisher<recorder::RecorderStatus>> recorder_status{};
    std::optional<com::Publisher<int, com::TransportHeader>> conflict_phase_publisher{};
    std::optional<com::Subscriber<logging::LogFrame, com::TransportHeader>>
        conflict_log_subscriber{};
    std::optional<com::Subscriber<metrics::MetricFrame, com::TransportHeader>>
        conflict_metric_subscriber{};
    std::optional<com::Subscriber<contracts::ApplicationLifecycleEvent>> phase_sub{};
    std::optional<com::Subscriber<logging::LogFrame, com::TransportHeader>> log_sub{};
    std::optional<com::Subscriber<metrics::MetricFrame, com::TransportHeader>> metric_sub{};
    std::optional<com::EventListener> checkpoint_listener{};
    std::optional<com::EventListener> health_listener{};
    std::vector<contracts::ApplicationLifecycleEvent> phases{};
    std::vector<std::string> logs{};
    std::vector<metrics::MetricFrame> frames{};
    std::vector<std::uint64_t> checkpoints{};
    std::vector<std::uint64_t> healths{};
};

std::string read_file(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

void write_file(const std::string& path, std::string_view text) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(text.data(), static_cast<std::streamsize>(text.size()));
}

exec::SuiteManifest make_manifest(const std::string& root, const std::string& run_id,
                                  const std::string& time_base_segment = {}) {
    exec::SuiteManifest manifest{};
    manifest.version = 1;
    manifest.suite_id = "bridge_runtime";
    manifest.run_id = run_id;
    manifest.run_dir = root + "/run";
    manifest.artifacts_path = root + "/artifacts";
    manifest.manifest_path = root + "/manifest.json";
    manifest.exec_manager = "exec_manager";
    exec::FunctionGroupConfig root_group{};
    root_group.name = "RootFG";
    root_group.states = {"Off", "Startup", "Run"};
    root_group.initial_state = "Startup";
    manifest.function_groups.push_back(std::move(root_group));
    exec::AppSpec app{};
    app.app = "metrics_bridge";
    app.instance = "1";
    app.app_id = "BRIDGE";
    app.command = "/bin/true";
    app.function_group = "RootFG";
    app.reporting = true;
    exec::StateDependentStartupConfig startup{};
    startup.state = "Run";
    app.startup_configs.push_back(std::move(startup));
    manifest.apps.push_back(std::move(app));
    exec::MetricsBridgeConfig bridge{};
    bridge.process = "metrics_bridge";
    bridge.max_series = 16U;
    bridge.sample_interval_ms = 100U;
    bridge.publish_interval_ms = 2000U;
    bridge.detail = false;
    bridge.lifetime_stats = false;
    if (!time_base_segment.empty()) {
        manifest.time_base_process = "chronod";
        manifest.time_base_segment = time_base_segment;
    }
    manifest.metrics_bridge = std::move(bridge);
    return manifest;
}

bool prepare_run_files(BridgeRun& run, const std::string& tag, bool fatal_collector_placement,
                       const std::string& time_base_segment = {},
                       bool best_effort_collector = false,
                       std::uint32_t memory_limit_mb_override = 0U) {
    run.tag = tag;
    run.root = "/tmp/opencode/metrics_bridge_runtime_" + tag + "_" +
               std::to_string(static_cast<long>(::getpid()));
    std::error_code error;
    std::filesystem::remove_all(run.root, error);
    std::filesystem::create_directories(run.root, error);
    run.run_id = "bridge-" + tag + "-" + std::to_string(static_cast<long>(::getpid()));
    run.instance_dir = run.root + "/run/metrics_bridge/1";
    run.stderr_path = run.root + "/bridge.stderr";
    const exec::SuiteManifest manifest = make_manifest(run.root, run.run_id, time_base_segment);
    run.profile_dir = exec::detail::suite_telemetry_profile_dir(manifest);
    if (!exec::detail::generate_suite_telemetry_profile(manifest).has_value()) {
        return false;
    }
    // Exercise a non-default profile (worker poll, throttle, spam, metrics buffer).
    logging::Settings log_profile{};
    log_profile = log_profile.with_options(
        log_profile.options()
            .with_initial_log_level(core::LogLevel::Debug)
            .with_worker_poll_interval_us(250U)
            .with_spam_protection(log_profile.options()
                                      .spam_protection()
                                      .with_enable_repeat_suppression(true)
                                      .with_max_messages_per_sec_per_shard(50'000U)));
    {
        const auto throttle = logging::ThrottleConfig::Builder{}
                                  .set_enabled(true)
                                  .set_max_records_per_window(1000U)
                                  .set_window_ns(1'000'000'000ULL)
                                  .build();
        if (!throttle) {
            return false;
        }
        auto iceoryx2 = log_profile.sinks().iceoryx2();
        iceoryx2.throttle = *throttle;
        log_profile =
            log_profile.with_sinks(log_profile.sinks().with_iceoryx2(std::move(iceoryx2)));
    }
    nlohmann::json log_doc;
    logging::to_json(log_doc, log_profile);
    write_file(run.profile_dir + "/logging.json", log_doc.dump());
    metrics::Settings metric_profile{};
    {
        auto iceoryx2 = metric_profile.sinks().iceoryx2();
        iceoryx2.subscriber_max_buffer_size = 64U;
        metric_profile =
            metric_profile.with_sinks(metric_profile.sinks().with_iceoryx2(std::move(iceoryx2)));
    }
    nlohmann::json metric_doc;
    metrics::to_json(metric_doc, metric_profile);
    write_file(run.profile_dir + "/metrics.json", metric_doc.dump());
    if (!exec::detail::write_metrics_bridge_config(manifest, run.app_name, run.instance_dir)
             .has_value()) {
        return false;
    }
    run.config_path = run.instance_dir + "/settings/metrics_bridge.json";
    if (!fatal_collector_placement && !best_effort_collector && memory_limit_mb_override == 0U) {
        return true;
    }
    auto document = nlohmann::json::parse(read_file(run.config_path), nullptr, false);
    if (!document.is_object()) {
        return false;
    }
    if (fatal_collector_placement) {
        document["threads"]["collector"] = nlohmann::json{
            {"name", "bridge-col"}, {"cpus", nlohmann::json::array({1023U})}, {"mode", "required"}};
    } else if (best_effort_collector) {
        document["threads"]["collector"] = nlohmann::json{{"name", "bridge-col"},
                                                          {"cpus", nlohmann::json::array({1023U})},
                                                          {"mode", "best_effort"}};
    }
    if (memory_limit_mb_override != 0U) {
        document["memory_limit_mb"] = memory_limit_mb_override;
    }
    write_file(run.config_path, document.dump());
    return true;
}

bool open_run_observers(BridgeRun& run, com::Node& node, bool incompatible_log_service,
                        bool incompatible_metric_service) {
    const auto phase_name =
        com::ServiceName::create(("Nexigen/" + run.run_id + "/EM/State/" + run.app_name).c_str());
    const auto log_name = com::ServiceName::create(("Nexigen/" + run.run_id + "/Log").c_str());
    const auto metric_name =
        com::ServiceName::create(("Nexigen/" + run.run_id + "/Metrics").c_str());
    if (!phase_name || !log_name || !metric_name) {
        return false;
    }
    if (incompatible_log_service) {
        auto wrong_log_options = logging::log_service_options();
        wrong_log_options.max_publishers = 1U;
        auto conflict = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
            node, *log_name, wrong_log_options);
        if (!conflict) {
            return false;
        }
        run.conflict_log_subscriber.emplace(std::move(*conflict));
    } else {
        auto log_sub = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
            node, *log_name, logging::log_service_options());
        if (!log_sub) {
            return false;
        }
        run.log_sub.emplace(std::move(*log_sub));
    }
    if (incompatible_metric_service) {
        com::PublishSubscribeOptions wrong_metric_options{};
        wrong_metric_options.subscriber_max_buffer_size = 17U;
        auto conflict = com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(
            node, *metric_name, wrong_metric_options);
        if (!conflict) {
            return false;
        }
        run.conflict_metric_subscriber.emplace(std::move(*conflict));
    } else {
        com::PublishSubscribeOptions metric_options{};
        metric_options.subscriber_max_buffer_size = 64U;
        auto metric_sub = com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(
            node, *metric_name, metric_options);
        if (!metric_sub) {
            return false;
        }
        run.metric_sub.emplace(std::move(*metric_sub));
    }
    return true;
}

bool open_run_phase_and_events(BridgeRun& run, com::Node& node, bool force_reporter_failure) {
    const auto phase_name =
        com::ServiceName::create(("Nexigen/" + run.run_id + "/EM/State/" + run.app_name).c_str());
    const auto checkpoint_name =
        com::ServiceName::create(("Nexigen/" + run.run_id + "/PHM/" + run.app_id).c_str());
    const auto health_name = com::ServiceName::create(
        ("Nexigen/" + run.run_id + "/PHM/" + run.app_id + "/health").c_str());
    if (!phase_name || !checkpoint_name || !health_name) {
        return false;
    }
    if (force_reporter_failure) {
        auto conflicting = com::Publisher<int, com::TransportHeader>::create(node, *phase_name);
        if (!conflicting) {
            return false;
        }
        run.conflict_phase_publisher.emplace(std::move(*conflicting));
    } else {
        com::PublishSubscribeOptions phase_options{};
        phase_options.history_size = 1U;
        phase_options.subscriber_history_request = 1U;
        auto phase_sub = com::Subscriber<contracts::ApplicationLifecycleEvent>::create(
            node, *phase_name, phase_options);
        if (!phase_sub) {
            return false;
        }
        run.phase_sub.emplace(std::move(*phase_sub));
    }
    auto checkpoint_listener = com::EventListener::create(node, *checkpoint_name);
    auto health_listener = com::EventListener::create(node, *health_name);
    if (!checkpoint_listener || !health_listener) {
        return false;
    }
    run.checkpoint_listener.emplace(std::move(*checkpoint_listener));
    run.health_listener.emplace(std::move(*health_listener));
    return true;
}

bool open_run_recorder_status(BridgeRun& run, com::Node& node) {
    const auto status_name =
        com::ServiceName::create(("Nexigen/" + run.run_id + "/RecorderStatus").c_str());
    if (!status_name) {
        return false;
    }
    com::PublishSubscribeOptions status_options{};
    status_options.max_subscribers = 16U;
    status_options.history_size = 1U;
    auto status =
        com::Publisher<recorder::RecorderStatus>::create(node, *status_name, status_options);
    if (!status) {
        return false;
    }
    run.recorder_status.emplace(std::move(*status));
    return true;
}

bool spawn_run_child(BridgeRun& run, const std::string& binary) {
    const int stderr_fd =
        ::open(run.stderr_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (stderr_fd < 0) {
        return false;
    }
    const pid_t pid = ::fork();
    if (pid < 0) {
        ::close(stderr_fd);
        return false;
    }
    if (pid == 0) {
        ::dup2(stderr_fd, STDOUT_FILENO);
        ::dup2(stderr_fd, STDERR_FILENO);
        ::close(stderr_fd);
        ::setenv("NEXIGEN_RUN_ID", run.run_id.c_str(), 1);
        ::setenv("NEXIGEN_APP_NAME", run.app_name.c_str(), 1);
        ::unsetenv("NEXIGEN_BACKGROUND_CPUS");
        const std::string profile_arg = run.profile_dir;
        const std::string config_arg = run.config_path;
        ::execl(binary.c_str(), binary.c_str(), "--app-id", run.app_id.c_str(),
                "--telemetry-settings", profile_arg.c_str(), "--config", config_arg.c_str(),
                static_cast<char*>(nullptr));
        ::_exit(127);
    }
    ::close(stderr_fd);
    run.pid = pid;
    return true;
}

bool prepare_run(BridgeRun& run, com::Node& node, const std::string& binary, const std::string& tag,
                 bool fatal_collector_placement, bool force_reporter_failure = false,
                 bool incompatible_log_service = false, bool incompatible_metric_service = false,
                 const std::string& time_base_segment = {}, bool best_effort_collector = false,
                 std::uint32_t memory_limit_mb_override = 0U) {
    return prepare_run_files(run, tag, fatal_collector_placement, time_base_segment,
                             best_effort_collector, memory_limit_mb_override) &&
           open_run_observers(run, node, incompatible_log_service, incompatible_metric_service) &&
           open_run_phase_and_events(run, node, force_reporter_failure) &&
           open_run_recorder_status(run, node) && spawn_run_child(run, binary);
}

void drain(BridgeRun& run) {
    if (run.phase_sub) {
        for (;;) {
            auto received = run.phase_sub->receive();
            if (!received || !received->has_value()) {
                break;
            }
            run.phases.push_back((*received)->payload());
        }
    }
    if (run.log_sub) {
        for (;;) {
            auto received = run.log_sub->receive();
            if (!received || !received->has_value()) {
                break;
            }
            run.logs.emplace_back((*received)->payload().payload_text());
        }
    }
    if (run.metric_sub) {
        for (;;) {
            auto received = run.metric_sub->receive();
            if (!received || !received->has_value()) {
                break;
            }
            run.frames.push_back((*received)->payload());
        }
    }
    if (run.checkpoint_listener) {
        static_cast<void>(run.checkpoint_listener->try_wait(
            [&run](com::EventId id) { run.checkpoints.push_back(id.as_value()); }));
    }
    if (run.health_listener) {
        static_cast<void>(run.health_listener->try_wait(
            [&run](com::EventId id) { run.healths.push_back(id.as_value()); }));
    }
}

template <class Predicate>
bool wait_until(BridgeRun& run, std::chrono::milliseconds timeout, Predicate&& predicate) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        drain(run);
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(kPoll);
    }
    drain(run);
    return predicate();
}

bool has_phase(const BridgeRun& run, contracts::ApplicationPhase phase) {
    for (const auto& event : run.phases) {
        if (event.phase == phase) {
            return true;
        }
    }
    return false;
}

int phase_index(const BridgeRun& run, contracts::ApplicationPhase phase) {
    for (std::size_t i = 0; i < run.phases.size(); ++i) {
        if (run.phases[i].phase == phase) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool has_log(BridgeRun& run, std::string_view needle) {
    drain(run);
    for (const std::string& line : run.logs) {
        if (line.find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
}

const metrics::MetricFrame* find_metric_last(BridgeRun& run, std::string_view name) {
    drain(run);
    const metrics::MetricFrame* found = nullptr;
    for (const auto& frame : run.frames) {
        if (std::string_view(frame.record.identity.metric_name) == name) {
            found = &frame;
        }
    }
    return found;
}

std::uint64_t scalar_u64(const metrics::MetricRecord& record) {
    if (record.kind == metrics::MetricKind::State) {
        return 0U;
    }
    const metrics::ScalarValue& scalar = record.scalar_value();
    if (record.kind == metrics::MetricKind::ObservableCounter ||
        record.kind == metrics::MetricKind::Counter) {
        if (!scalar.is_double) {
            return scalar.counter;
        }
        return scalar.gauge_double >= 0.0 ? static_cast<std::uint64_t>(scalar.gauge_double) : 0U;
    }
    if (scalar.is_double) {
        return scalar.gauge_double >= 0.0 ? static_cast<std::uint64_t>(scalar.gauge_double) : 0U;
    }
    return scalar.gauge_int >= 0 ? static_cast<std::uint64_t>(scalar.gauge_int) : 0U;
}

bool wait_for_exit(pid_t pid, int& status, std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        const pid_t reaped = ::waitpid(pid, &status, WNOHANG);
        if (reaped == pid) {
            return true;
        }
        if (reaped < 0) {
            return false;
        }
        std::this_thread::sleep_for(kPoll);
    }
    const pid_t reaped = ::waitpid(pid, &status, WNOHANG);
    return reaped == pid;
}

recorder::RecorderStatus recording_status() {
    recorder::RecorderStatus status{};
    status.version = recorder::kRecorderStatusVersion;
    status.state = recorder::RecorderState::Recording;
    status.set_session_id("01234567-89ab-cdef-0123-456789abcdef");
    return status;
}

void send_recorder_heartbeat(BridgeRun& run) {
    if (run.recorder_status) {
        static_cast<void>(run.recorder_status->send_copy(recording_status()));
    }
}

void publish_ready_time_base(nexigen::chrono::time_base_access::TimeBaseSegment& segment) {
    const auto now = nexigen::chrono::Timestamp::now();
    CHECK(now.has_value());
    if (!now.has_value()) {
        return;
    }
    const std::uint64_t mono = now->nanoseconds();
    nexigen::chrono::TimeBaseBlock block{};
    block.status = nexigen::chrono::TimeBaseStatus::Ready;
    block.boot_token = nexigen::chrono::current_boot_token();
    block.domain_count = 3U;
    block.utc_offset_ns = 0;
    block.rows[0].domain_id = nexigen::chrono::k_monotonic_raw_domain_id;
    block.rows[0].domain_class = nexigen::chrono::TimeDomainClass::SystemClock;
    block.rows[0].lock = nexigen::chrono::LockState::Locked;
    block.rows[0].scale_fwd_q32 = 1ULL << 32U;
    block.rows[0].native_anchor = mono;
    block.rows[0].canonical_anchor_ns = static_cast<std::int64_t>(mono);
    block.rows[0].valid_from_native = mono;
    block.rows[0].valid_to_native = mono + 60'000'000'000ULL;
    block.rows[0].valid_from_canonical = mono;
    block.rows[0].valid_to_canonical = mono + 60'000'000'000ULL;
    block.rows[1].domain_id = nexigen::chrono::k_host_counter_domain_id;
    block.rows[1].domain_class = nexigen::chrono::TimeDomainClass::CycleCounter;
    block.rows[1].lock = nexigen::chrono::LockState::Locked;
    block.rows[1].epoch = 1U;
    block.rows[1].scale_fwd_q32 = 1ULL << 32U;
    block.rows[1].scale_rev_q32 = 1ULL << 32U;
    block.rows[1].flags = nexigen::chrono::DomainCoefficient::has_reverse_bit;
    block.rows[1].native_anchor = mono;
    block.rows[1].canonical_anchor_ns = static_cast<std::int64_t>(mono);
    block.rows[1].valid_from_native = mono;
    block.rows[1].valid_to_native = mono + 60'000'000'000ULL;
    block.rows[1].valid_from_canonical = mono;
    block.rows[1].valid_to_canonical = mono + 60'000'000'000ULL;
    block.rows[2].domain_id = nexigen::chrono::k_realtime_domain_id;
    block.rows[2].domain_class = nexigen::chrono::TimeDomainClass::SystemClock;
    block.rows[2].lock = nexigen::chrono::LockState::Locked;
    block.rows[2].epoch = 1U;
    block.rows[2].native_anchor = mono;
    block.rows[2].canonical_anchor_ns = static_cast<std::int64_t>(mono);
    block.rows[2].scale_fwd_q32 = 1ULL << 32U;
    block.rows[2].scale_rev_q32 = 1ULL << 32U;
    block.rows[2].flags = nexigen::chrono::DomainCoefficient::has_reverse_bit;
    block.rows[2].valid_from_native = mono;
    block.rows[2].valid_to_native = mono + 60'000'000'000ULL;
    block.rows[2].valid_from_canonical = mono;
    block.rows[2].valid_to_canonical = mono + 60'000'000'000ULL;
    nexigen::chrono::time_base_access::TimeBaseWriter{*segment.block()}.publish(block, mono);
}

bool wait_with_heartbeats(BridgeRun& run, std::chrono::milliseconds timeout,
                          const std::function<bool()>& predicate) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        send_recorder_heartbeat(run);
        drain(run);
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(kPoll);
    }
    drain(run);
    return predicate();
}

bool has_health_state(const BridgeRun& run, std::uint64_t state) {
    return std::find(run.healths.begin(), run.healths.end(), state) != run.healths.end();
}

bool verify_startup_phases(BridgeRun& run) {
    // @scenario tools/nexigen-metrics-bridge#Bridge phases reach EM snapshot and log
    if (!wait_until(run, kTimeout,
                    [&] { return has_phase(run, contracts::ApplicationPhase::Running); })) {
        return false;
    }
    const int created = phase_index(run, contracts::ApplicationPhase::Created);
    const int initializing = phase_index(run, contracts::ApplicationPhase::Initializing);
    const int initialized = phase_index(run, contracts::ApplicationPhase::Initialized);
    const int running = phase_index(run, contracts::ApplicationPhase::Running);
    return created >= 0 && created < initializing && initializing < initialized &&
           initialized < running;
}

bool replay_event_observed(BridgeRun& run) {
    const metrics::MetricFrame* up = find_metric_last(run, "bridge.up");
    const metrics::MetricFrame* replay = find_metric_last(run, "bridge.spool.replayed_total");
    return up != nullptr && has_log(run, "event=bridge_health_changed") && replay != nullptr &&
           scalar_u64(replay->record) >= 1U;
}

bool replay_state_ok(BridgeRun& run) {
    const metrics::MetricFrame* up = find_metric_last(run, "bridge.up");
    const metrics::MetricFrame* replay = find_metric_last(run, "bridge.spool.replayed_total");
    if (up == nullptr || up->pid != static_cast<std::uint32_t>(run.pid)) {
        return false;
    }
    if (replay == nullptr || scalar_u64(replay->record) < 1U) {
        return false;
    }
    if (run.frames.empty() || run.logs.empty() || !has_health_state(run, 0U)) {
        return false;
    }
    return !run.checkpoints.empty() && run.checkpoints.back() == 1U && run.checkpoints.size() >= 2U;
}

bool verify_spool_buffering_and_replay(BridgeRun& run, const std::string& spool_path) {
    // No recorder heartbeat yet: spooled frames stay off the live channels
    // through at least one publish tick (publish period 2 s; checkpoint 1 Hz).
    std::this_thread::sleep_for(std::chrono::milliseconds(2300));
    drain(run);
    if (!std::filesystem::exists(spool_path) || std::filesystem::file_size(spool_path) <= 64U ||
        !run.frames.empty()) {
        return false;
    }
    const auto resume_deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1200);
    while (std::chrono::steady_clock::now() < resume_deadline) {
        send_recorder_heartbeat(run);
        drain(run);
        std::this_thread::sleep_for(kPoll);
    }
    if (!wait_with_heartbeats(run, kTimeout, [&] { return replay_event_observed(run); })) {
        return false;
    }
    drain(run);
    // @scenario tools/nexigen-metrics-bridge#Health service and checkpoints reach PHM
    return replay_state_ok(run);
}

bool verify_outage_and_recovery(BridgeRun& run, const std::string& spool_path,
                                std::string& outage_spool) {
    // Heartbeat stops: after the freshness window the bridge buffers while
    // staying up, so no live frames or logs reach subscribers during outage.
    std::this_thread::sleep_for(std::chrono::milliseconds(3000));
    drain(run);
    const std::size_t logs_before_outage = run.logs.size();
    const std::size_t frames_before_outage = run.frames.size();
    std::this_thread::sleep_for(std::chrono::milliseconds(2200));
    drain(run);
    if (run.logs.size() != logs_before_outage || run.frames.size() != frames_before_outage) {
        return false;
    }
    outage_spool = read_file(spool_path);
    const auto replay_deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1400);
    while (std::chrono::steady_clock::now() < replay_deadline) {
        send_recorder_heartbeat(run);
        drain(run);
        std::this_thread::sleep_for(kPoll);
    }
    return wait_until(run, kTimeout, [&] {
        return has_log(run, "event=recorder_heartbeat_restored") &&
               has_log(run, "event=recorder_heartbeat_lost");
    });
}

bool has_private_bridge_log(const BridgeRun& run) {
    std::error_code error;
    for (auto it = std::filesystem::recursive_directory_iterator(run.root, error);
         !error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)) {
        if (it->path().filename() == "metrics_bridge.jsonl") {
            return true;
        }
    }
    return false;
}

bool verify_clean_shutdown(BridgeRun& run, const std::string& outage_spool) {
    // Normal shutdown reports Terminating then Terminated and exits zero.
    // @scenario tools/nexigen-metrics-bridge#Shutdown and fatal failures report terminal phases
    // @scenario tools/nexigen-metrics-bridge#Spool counters and shutdown are observable
    ::kill(run.pid, SIGTERM);
    int status = 0;
    if (!wait_for_exit(run.pid, status, kTimeout)) {
        return false;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        return false;
    }
    if (!wait_until(run, std::chrono::milliseconds(2000),
                    [&] { return has_phase(run, contracts::ApplicationPhase::Terminated); })) {
        return false;
    }
    const int terminating = phase_index(run, contracts::ApplicationPhase::Terminating);
    const int terminated = phase_index(run, contracts::ApplicationPhase::Terminated);
    const std::string stderr_text = read_file(run.stderr_path);
    // clang-format off
    // @scenario tools/nexigen-metrics-bridge#Runtime logs use only the Nexigen logging infrastructure
    // clang-format on
    // @scenario tools/nexigen-metrics-bridge#Recorder persists bridge logs and self-metrics
    return terminating >= 0 && terminated > terminating && has_log(run, "event=bridge_stopping") &&
           !has_private_bridge_log(run) && !has_health_state(run, 2U) &&
           !has_health_state(run, 3U) && stderr_text.find("startup_failed") == std::string::npos &&
           !outage_spool.empty();
}

void test_healthy_bridge_with_spool_and_recorder_outage(com::Node& node,
                                                        const std::string& binary) {
    BridgeRun run{};
    CHECK(prepare_run(run, node, binary, "healthy", false));
    if (run.pid <= 0) {
        return;
    }
    CHECK(verify_startup_phases(run));
    const std::string spool_path = run.instance_dir + "/telemetry-spool";
    CHECK(verify_spool_buffering_and_replay(run, spool_path));
    std::string outage_spool;
    CHECK(verify_outage_and_recovery(run, spool_path, outage_spool));
    // clang-format off
    // @scenario tools/nexigen-metrics-bridge#Bridge receives run-scoped config and survives recorder loss
    // clang-format on
    // @scenario tools/nexigen-metrics-bridge#Shared spool opens before sinks and feeds both
    // @scenario tools/nexigen-metrics-bridge#Recorder outage buffers then replays
    CHECK(verify_clean_shutdown(run, outage_spool));
    std::error_code error;
    std::filesystem::remove_all(run.root, error);
}

void test_fatal_collector_placement_reports_failed(com::Node& node, const std::string& binary) {
    BridgeRun run{};
    CHECK(prepare_run(run, node, binary, "fatal", true));
    if (run.pid <= 0) {
        return;
    }
    int status = 0;
    const auto exit_deadline = std::chrono::steady_clock::now() + kTimeout;
    bool exited = false;
    while (std::chrono::steady_clock::now() < exit_deadline) {
        drain(run);
        const pid_t reaped = ::waitpid(run.pid, &status, WNOHANG);
        if (reaped == run.pid) {
            exited = true;
            break;
        }
        std::this_thread::sleep_for(kPoll);
    }
    drain(run);
    CHECK(exited);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) != 0);
    CHECK(has_phase(run, contracts::ApplicationPhase::Failed));
    for (const auto& event : run.phases) {
        if (event.phase == contracts::ApplicationPhase::Failed) {
            CHECK(event.detail_text() == "collector_thread_start_failed");
        }
    }
    // @scenario tools/nexigen-metrics-bridge#Fatal failure after open reports Error
    // clang-format off
    // @scenario tools/nexigen-metrics-bridge#Invalid profile or logger config fails before publishing
    // clang-format on
    CHECK(run.frames.empty());
    const std::string stderr_text = read_file(run.stderr_path);
    CHECK(stderr_text.find("event=startup_failed detail=collector_thread_start_failed") !=
          std::string::npos);
    CHECK(has_health_state(run, 2U));
    CHECK(!has_health_state(run, 3U));
    std::error_code error;
    std::filesystem::remove_all(run.root, error);
}

void test_best_effort_collector_placement_degrades(com::Node& node, const std::string& binary) {
    BridgeRun run{};
    CHECK(prepare_run(run, node, binary, "best_effort", false, false, false, false, {}, true));
    if (run.pid <= 0) {
        return;
    }
    CHECK(wait_until(run, kTimeout,
                     [&] { return has_phase(run, contracts::ApplicationPhase::Running); }));
    CHECK(wait_with_heartbeats(run, kTimeout, [&] {
        const metrics::MetricFrame* failures =
            find_metric_last(run, "bridge.thread_spec_failed_total");
        return has_log(run, "event=thread_spec_warning role=collector") && failures != nullptr &&
               scalar_u64(failures->record) >= 1U;
    }));
    ::kill(run.pid, SIGTERM);
    int status = 0;
    CHECK(wait_for_exit(run.pid, status, kTimeout));
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::error_code error;
    std::filesystem::remove_all(run.root, error);
}

void test_low_memory_limit_fails_before_publish(com::Node& node, const std::string& binary) {
    BridgeRun run{};
    CHECK(prepare_run(run, node, binary, "lowmem", false, false, false, false, {}, false, 1U));
    if (run.pid <= 0) {
        return;
    }
    int status = 0;
    bool exited = false;
    const auto deadline = std::chrono::steady_clock::now() + kTimeout;
    while (std::chrono::steady_clock::now() < deadline) {
        drain(run);
        const pid_t reaped = ::waitpid(run.pid, &status, WNOHANG);
        if (reaped == run.pid) {
            exited = true;
            break;
        }
        std::this_thread::yield();
    }
    drain(run);
    CHECK(exited);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) != 0);
    CHECK(run.phases.empty());
    CHECK(run.frames.empty());
    const std::string stderr_text = read_file(run.stderr_path);
    CHECK(stderr_text.find("event=startup_failed") != std::string::npos);
    CHECK(stderr_text.find("config_load") != std::string::npos);
    std::error_code error;
    std::filesystem::remove_all(run.root, error);
}

void test_incompatible_service_failures(com::Node& node, const std::string& binary) {
    {
        BridgeRun run{};
        CHECK(prepare_run(run, node, binary, "badlog", false, false, true, false));
        if (run.pid > 0) {
            int status = 0;
            bool exited = false;
            const auto deadline = std::chrono::steady_clock::now() + kTimeout;
            while (std::chrono::steady_clock::now() < deadline) {
                drain(run);
                const pid_t reaped = ::waitpid(run.pid, &status, WNOHANG);
                if (reaped == run.pid) {
                    exited = true;
                    break;
                }
                std::this_thread::yield();
            }
            drain(run);
            CHECK(exited);
            CHECK(WIFEXITED(status) && WEXITSTATUS(status) != 0);
            CHECK(has_phase(run, contracts::ApplicationPhase::Failed));
            CHECK(run.frames.empty());
            const std::string stderr_text = read_file(run.stderr_path);
            CHECK(stderr_text.find("event=startup_failed detail=logger_init_failed") !=
                  std::string::npos);
            std::error_code error;
            std::filesystem::remove_all(run.root, error);
        }
    }
    {
        BridgeRun run{};
        CHECK(prepare_run(run, node, binary, "badmetrics", false, false, false, true));
        if (run.pid > 0) {
            int status = 0;
            bool exited = false;
            const auto deadline = std::chrono::steady_clock::now() + kTimeout;
            while (std::chrono::steady_clock::now() < deadline) {
                drain(run);
                const pid_t reaped = ::waitpid(run.pid, &status, WNOHANG);
                if (reaped == run.pid) {
                    exited = true;
                    break;
                }
                std::this_thread::yield();
            }
            drain(run);
            CHECK(exited);
            CHECK(WIFEXITED(status) && WEXITSTATUS(status) != 0);
            CHECK(has_phase(run, contracts::ApplicationPhase::Failed));
            CHECK(run.frames.empty());
            const std::string stderr_text = read_file(run.stderr_path);
            CHECK(stderr_text.find("event=startup_failed detail=sink_start_failed") !=
                  std::string::npos);
            std::error_code error;
            std::filesystem::remove_all(run.root, error);
        }
    }
}

void test_time_base_late_attach(com::Node& node, const std::string& binary) {
    const std::string segment_name =
        "/nexigen-bridge-runtime-tb-" + std::to_string(static_cast<long>(::getpid()));
    BridgeRun run{};
    CHECK(prepare_run(run, node, binary, "timebase", false, false, false, false, segment_name));
    if (run.pid <= 0) {
        return;
    }
    CHECK(wait_until(run, kTimeout,
                     [&] { return has_phase(run, contracts::ApplicationPhase::Running); }));
    CHECK(wait_with_heartbeats(run, kTimeout,
                               [&] { return has_log(run, "event=time_base_unavailable"); }));
    auto segment = nexigen::chrono::time_base_access::TimeBaseSegment::create(segment_name, 1U);
    CHECK(segment.has_value());
    if (segment.has_value()) {
        publish_ready_time_base(*segment);
    }
    CHECK(wait_with_heartbeats(run, kTimeout,
                               [&] { return has_log(run, "event=time_base_attached"); }));
    CHECK(wait_with_heartbeats(run, kTimeout, [&] {
        const metrics::MetricFrame* attached = find_metric_last(run, "bridge.time_base_attached");
        const metrics::MetricFrame* errors = find_metric_last(run, "bridge.time_base_errors_total");
        return attached != nullptr && scalar_u64(attached->record) == 1U && errors != nullptr &&
               scalar_u64(errors->record) >= 1U;
    }));
    const metrics::MetricFrame* errors = find_metric_last(run, "bridge.time_base_errors_total");
    const std::uint64_t errors_after_attach = errors == nullptr ? 0U : scalar_u64(errors->record);
    CHECK(errors_after_attach >= 1U);
    // No further retry occurs after a successful attach.
    const auto quiet_deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2300);
    while (std::chrono::steady_clock::now() < quiet_deadline) {
        send_recorder_heartbeat(run);
        drain(run);
        std::this_thread::sleep_for(kPoll);
    }
    const metrics::MetricFrame* errors_later =
        find_metric_last(run, "bridge.time_base_errors_total");
    CHECK(errors_later != nullptr && scalar_u64(errors_later->record) == errors_after_attach);
    ::kill(run.pid, SIGTERM);
    int status = 0;
    CHECK(wait_for_exit(run.pid, status, kTimeout));
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::error_code error;
    std::filesystem::remove_all(run.root, error);
}

void test_spool_open_failure_degrades(com::Node& node, const std::string& binary) {
    BridgeRun run{};
    CHECK(prepare_run(run, node, binary, "degraded", false));
    if (run.pid <= 0) {
        return;
    }
    auto document = nlohmann::json::parse(read_file(run.config_path), nullptr, false);
    if (!document.is_object()) {
        CHECK(false);
        return;
    }
    document["spool_path"] = run.root + "/missing-directory/spool/telemetry-spool";
    write_file(run.config_path, document.dump());
    // Config was validated before the child start in prepare_run; restart the
    // child with the altered spool path.
    ::kill(run.pid, SIGTERM);
    int old_status = 0;
    CHECK(wait_for_exit(run.pid, old_status, kTimeout));
    const int stderr_fd =
        ::open(run.stderr_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    CHECK(stderr_fd >= 0);
    if (stderr_fd < 0) {
        return;
    }
    const pid_t pid = ::fork();
    if (pid == 0) {
        ::dup2(stderr_fd, STDOUT_FILENO);
        ::dup2(stderr_fd, STDERR_FILENO);
        ::close(stderr_fd);
        ::setenv("NEXIGEN_RUN_ID", run.run_id.c_str(), 1);
        ::setenv("NEXIGEN_APP_NAME", run.app_name.c_str(), 1);
        ::unsetenv("NEXIGEN_BACKGROUND_CPUS");
        ::execl(binary.c_str(), binary.c_str(), "--app-id", run.app_id.c_str(),
                "--telemetry-settings", run.profile_dir.c_str(), "--config",
                run.config_path.c_str(), static_cast<char*>(nullptr));
        ::_exit(127);
    }
    ::close(stderr_fd);
    CHECK(pid > 0);
    if (pid <= 0) {
        return;
    }
    run.pid = pid;
    CHECK(wait_until(run, kTimeout,
                     [&] { return has_phase(run, contracts::ApplicationPhase::Running); }));
    CHECK(wait_until(run, kTimeout, [&] {
        return find_metric_last(run, "bridge.up") != nullptr &&
               has_log(run, "event=spool_unavailable");
    }));
    ::kill(run.pid, SIGTERM);
    int status = 0;
    CHECK(wait_for_exit(run.pid, status, kTimeout));
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    // clang-format off
    // @scenario tools/nexigen-metrics-bridge#Spool open failure degrades without stopping live publication
    // clang-format on
    std::error_code error;
    std::filesystem::remove_all(run.root, error);
}

void test_phase_reporter_failure_is_bounded(com::Node& node, const std::string& binary) {
    BridgeRun run{};
    CHECK(prepare_run(run, node, binary, "noreporter", false, true));
    if (run.pid <= 0) {
        return;
    }
    const auto heartbeat_deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(2800);
    while (std::chrono::steady_clock::now() < heartbeat_deadline) {
        send_recorder_heartbeat(run);
        drain(run);
        if (find_metric_last(run, "bridge.up") != nullptr) {
            break;
        }
        std::this_thread::sleep_for(kPoll);
    }
    // @scenario tools/nexigen-metrics-bridge#Phase reporter failures stay bounded
    CHECK(wait_until(run, kTimeout, [&] { return find_metric_last(run, "bridge.up") != nullptr; }));
    const metrics::MetricFrame* failures = find_metric_last(run, "bridge.em_report_failures_total");
    CHECK(failures != nullptr && scalar_u64(failures->record) >= 1U);
    const std::string stderr_text = read_file(run.stderr_path);
    CHECK(stderr_text.find("event=em_reporter_failed") != std::string::npos);
    ::kill(run.pid, SIGTERM);
    int status = 0;
    CHECK(wait_for_exit(run.pid, status, kTimeout));
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    std::error_code error;
    std::filesystem::remove_all(run.root, error);
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <nexigen-metrics-bridge-binary>\n", argv[0]);
        return 2;
    }
    auto node = com::Node::create();
    CHECK(node.has_value());
    if (!node.has_value()) {
        return 1;
    }
    test_healthy_bridge_with_spool_and_recorder_outage(*node, argv[1]);
    test_fatal_collector_placement_reports_failed(*node, argv[1]);
    test_spool_open_failure_degrades(*node, argv[1]);
    test_phase_reporter_failure_is_bounded(*node, argv[1]);
    test_best_effort_collector_placement_degrades(*node, argv[1]);
    test_low_memory_limit_fails_before_publish(*node, argv[1]);
    test_incompatible_service_failures(*node, argv[1]);
    test_time_base_late_attach(*node, argv[1]);
    std::printf("metrics_bridge_runtime_test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
