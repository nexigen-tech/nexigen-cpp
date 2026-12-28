// Direct unit tests for nexigen-phmd observability helper paths.
// The daemon translation unit is included under a renamed entry point so the
// internal bootstrap, metric catalogue and log helpers are tested without
// spawning a daemon process.
#define main nexigen_phmd_tool_main_entry
#include "../../tools/nexigen-phmd/main.cpp"
#include "../support/metrics_config_drafts.hpp"
#undef main

#include <atomic>
#include <bit>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <nexigen/com/pubsub/client.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/server.hpp>
#include <nexigen/phm/claim_publisher.hpp>
#include <nexigen/phm/health_channel.hpp>
#include <nexigen/phm/checkpoint.hpp>
#include <nexigen/logging/log_frame.hpp>
#include <nexigen/logging/log_service_options.hpp>

namespace {

namespace recorder = nexigen::recorder;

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

struct NullSink {
    core::Status on_event(const metrics::MetricBatchSnapshot&) noexcept { return {}; }
    core::Status flush() noexcept { return {}; }
};

std::optional<int> parse_with(std::vector<std::string> args, Options& options) {
    std::vector<char*> pointers;
    pointers.reserve(args.size());
    for (std::string& arg : args) {
        pointers.push_back(arg.data());
    }
    return parse_args(static_cast<int>(pointers.size()), pointers.data(), options);
}

void write_json_file(const std::string& path, std::string_view text) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << text;
}

void test_parse_options_edges() {
    Options help;
    CHECK(parse_with({"nexigen-phmd", "--help"}, help) == std::optional<int>{0});
    Options numeric;
    CHECK(parse_with({"nexigen-phmd", "--core", "1", "--priority", "5", "--manifest",
                      "/tmp/opencode/phmd.json"},
                     numeric) == std::nullopt);
    CHECK(numeric.core_mask == 1U);
    CHECK(numeric.priority == 5);
    Options missing_core;
    CHECK(parse_with({"nexigen-phmd", "--core"}, missing_core) == std::optional<int>{2});
    Options missing_priority;
    CHECK(parse_with({"nexigen-phmd", "--priority"}, missing_priority) == std::optional<int>{2});
    Options unknown;
    CHECK(parse_with({"nexigen-phmd", "--bogus"}, unknown) == std::optional<int>{2});
    Options missing_manifest;
    CHECK(parse_with({"nexigen-phmd"}, missing_manifest) == std::optional<int>{2});
    Options missing_string;
    CHECK(parse_with({"nexigen-phmd", "--manifest"}, missing_string) == std::optional<int>{2});
    Options invalid_id;
    CHECK(parse_with({"nexigen-phmd", "--manifest", "m", "--app-id", "bad id"}, invalid_id) ==
          std::optional<int>{2});

    ::setenv("NEXIGEN_APP_NAME", "phmd-env", 1);
    ::setenv("NEXIGEN_INSTANCE_DIR", "/tmp/opencode/phmd-instance", 1);
    Options from_env;
    CHECK(parse_with({"nexigen-phmd", "--verify-fault-log", "/tmp/opencode/faults.log",
                      "--telemetry-settings", "/tmp/opencode/profile", "--manifest-sha256",
                      std::string(64, 'a')},
                     from_env) == std::nullopt);
    CHECK(from_env.app_name == "phmd-env");
    CHECK(from_env.fault_log == "/tmp/opencode/phmd-instance/phmd-faults.log");
    CHECK(from_env.telemetry_settings == "/tmp/opencode/profile");
    ::unsetenv("NEXIGEN_APP_NAME");
    ::unsetenv("NEXIGEN_INSTANCE_DIR");
    Options default_fault;
    CHECK(parse_with({"nexigen-phmd", "--manifest", "m"}, default_fault) == std::nullopt);
    CHECK(default_fault.fault_log == "/tmp/nexigen-phmd-faults.log");
}

void test_metric_catalogue_and_failures() {
    NullSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider(config, sink);
    PhmMetrics metrics{};
    std::string error;
    CHECK(register_phm_metrics(provider, metrics, error));
    CHECK(error.empty());
    register_fault_kind_metrics(metrics, phm::FaultKind::DeadlineFailure);
    CHECK(metrics.supervision_ticks_total != nullptr);
    CHECK(metrics.processes_expired != nullptr);
    CHECK(!register_phm_metrics(provider, metrics, error));
    CHECK(error.find("phmd.supervision_ticks_total") != std::string::npos);

    metrics::MetricProviderDraft gauge_config{};
    gauge_config.collect_interval = std::chrono::nanoseconds{0};
    gauge_config.capacity.max_gauges = 1U;
    metrics::MetricProvider gauge_provider(gauge_config, sink);
    PhmMetrics gauge_metrics{};
    error.clear();
    CHECK(!register_phm_metrics(gauge_provider, gauge_metrics, error));
    CHECK(error.find("phmd.processes_expired") != std::string::npos);

    metrics::MetricProviderDraft meter_config{};
    meter_config.collect_interval = std::chrono::nanoseconds{0};
    meter_config.capacity.max_meters = 1U;
    metrics::MetricProvider meter_provider(meter_config, sink);
    auto used = meter_provider.get_meter("other", "1.0.0");
    CHECK(used.has_value());
    PhmMetrics meter_metrics{};
    error.clear();
    CHECK(!register_phm_metrics(meter_provider, meter_metrics, error));
    CHECK(error.find("meter phmd/1.0.0") != std::string::npos);
}

void test_telemetry_init_and_helpers() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string root = "/tmp/opencode/phmd-internal-test-" + suffix;
    std::error_code error_code;
    std::filesystem::remove_all(root, error_code);
    std::filesystem::create_directories(root + "/profile", error_code);
    const std::string run_id = "phmdtest" + suffix;
    ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
    write_json_file(root + "/profile/logging.json",
                    R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/)" + run_id + R"(/Log"}}})");
    write_json_file(root + "/profile/metrics.json",
                    R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/)" + run_id +
                        R"(/Metrics"}}})");

    auto node = com::Node::create();
    CHECK(node.has_value());
    Options options{};
    options.app_id = "PHMD";
    options.app_id_value = core::AppId::from_literal("PHMD");
    options.telemetry_settings = root + "/profile";
    Options parsed{};
    CHECK(parse_with({"nexigen-phmd", "--manifest", "m", "--app-id", "PHMD", "--telemetry-settings",
                      root + "/profile"},
                     parsed) == std::nullopt);
    options = parsed;

    phm::PhmManifest manifest{};
    manifest.telemetry_spool_path = root + "/spool.db";
    manifest.telemetry_spool_max_bytes = 64U * 1024U;
    TelemetryRuntime telemetry;
    CHECK(node.has_value() &&
          init_telemetry(options, manifest, *node, runtime::CpuSet{}, telemetry));
    CHECK(telemetry.spool_opened);
    CHECK(telemetry.logger.has_value());
    CHECK(telemetry.metrics.has_value());
    CHECK(telemetry.metric_provider.has_value());
    CHECK(telemetry.schema_announcer.has_value());
    CHECK(telemetry.security_producer.has_value());

    phm::FaultStorage faults(root + "/faults.log");
    const phm::FaultRecord fault{phm::FaultKind::AliveFailure, 0U, 100U, 1234U};
    record_fault(telemetry, faults, fault);
    FaultWatch fault_watch{};
    check_fault_open(faults, telemetry, fault_watch, root + "/faults.log");
    poll_fault_storage(faults, telemetry, fault_watch);
    TelemetryWatch telemetry_watch{};
    poll_telemetry(telemetry, telemetry_watch);
    bool watchdog_reaction = false;
    mark_watchdog(watchdog_reaction, telemetry, "unit", 2U);
    publish_security_event(telemetry, phm::SecurityEventKind::ClaimRejected, "proc", 1U, 2U);

    phm::Supervisor supervisor(manifest);
    update_gauges(telemetry, supervisor, manifest);
    harvest_metrics(telemetry);
    Session session;
    feed_watchdog(session, telemetry, supervisor, manifest);
    RecorderWatch recorder_watch{};
    drain_recorder_status(session, telemetry, recorder_watch, std::chrono::steady_clock::now());
    CHECK(telemetry.logger.has_value());
    telemetry.security_producer.reset();
    publish_security_event(telemetry, phm::SecurityEventKind::ClaimRejected, "proc", 1U, 2U);
    const char replay_payload[] = "replay";
    const auto replay_bytes =
        std::as_bytes(std::span<const char>(replay_payload, sizeof(replay_payload) - 1));
    com::TransportHeader replay_header{};
    replay_header.sequence = 1U;
    CHECK(telemetry.spool.append_record(com::TelemetryStreamKind::Log, replay_header, replay_bytes)
              .has_value());
    telemetry.spool.set_recorder_ready(true);
    for (int i = 0; i < 200 && telemetry.spool.mode() != com::TelemetrySpoolMode::Live; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    TelemetryWatch replay_watch{};
    poll_telemetry(telemetry, replay_watch);
    CHECK(replay_watch.spool_replayed >= 1U);
    phm::FaultStorage missing_faults(root + "/missing/faults.log");
    for (int i = 0; i < 3000; ++i) {
        missing_faults.record(fault);
    }
    for (int i = 0; i < 200 && missing_faults.write_failures() == 0U; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    FaultWatch missing_watch{};
    poll_fault_storage(missing_faults, telemetry, missing_watch);
    CHECK(missing_watch.write_failures >= 1U);
    if (telemetry.logger.has_value()) {
        static_cast<void>(telemetry.logger->flush());
        static_cast<void>(telemetry.logger->quiesce());
        telemetry.logger.reset();
    }
    if (telemetry.metric_provider.has_value()) {
        static_cast<void>(telemetry.metric_provider->quiesce());
        telemetry.metric_provider.reset();
    }
    if (telemetry.spool_opened) {
        telemetry.spool.close();
        telemetry.spool_opened = false;
    }

    // Invalid profile settings and an unavailable spool stay fail-open.
    const std::string degraded_run = "phmddeg" + suffix;
    ::setenv("NEXIGEN_RUN_ID", degraded_run.c_str(), 1);
    std::filesystem::create_directories(root + "/bad-profile", error_code);
    write_json_file(root + "/bad-profile/logging.json", "{bad json");
    write_json_file(root + "/bad-profile/metrics.json", "{bad json");
    options.telemetry_settings = root + "/bad-profile";
    manifest.telemetry_spool_path = root + "/missing/spool.db";
    TelemetryRuntime degraded;
    CHECK(init_telemetry(options, manifest, *node, runtime::CpuSet{}, degraded));
    CHECK(!degraded.spool_opened);
    CHECK(degraded.metrics.has_value());
    if (degraded.logger.has_value()) {
        static_cast<void>(degraded.logger->flush());
        static_cast<void>(degraded.logger->quiesce());
        degraded.logger.reset();
    }
    if (degraded.metric_provider.has_value()) {
        static_cast<void>(degraded.metric_provider->quiesce());
        degraded.metric_provider.reset();
    }

    // Empty runtime helper branches.
    TelemetryRuntime empty;
    publish_security_event(empty, phm::SecurityEventKind::ClaimRejected, "proc", 0U, 0U);
    log_event(empty, core::LogLevel::Error, "unit");
    harvest_metrics(empty);

    ::unsetenv("NEXIGEN_RUN_ID");
    Options verify{};
    verify.verify_fault_log = root + "/absent-faults.log";
    CHECK(run_phmd(verify) == 1);
    CHECK(verify_log_mode(root + "/absent-faults.log") == 1);
    std::filesystem::remove_all(root, error_code);
}

void test_session_helpers() {
    Session session;
    CHECK(open_transport(session));
    phm::PhmManifest manifest{};
    TelemetryRuntime telemetry;
    Options options{};
    options.app_name = "phmd-session";
    CHECK(attach_monitors(session, manifest, telemetry));
    open_recovery(session);
    open_lifecycle(session);
    open_claims(session);
    open_ack(session);
    const std::string session_run =
        "phmdsession" + std::to_string(static_cast<long long>(::getpid()));
    ::setenv("NEXIGEN_RUN_ID", session_run.c_str(), 1);
    open_recorder_status(session);
    {
        auto status_node = com::Node::create();
        CHECK(status_node.has_value());
        const auto status_name = com::ServiceName::create(
            (std::string("Nexigen/") + session_run + "/RecorderStatus").c_str());
        CHECK(status_name.has_value());
        if (status_node.has_value() && status_name.has_value()) {
            com::PublishSubscribeOptions status_options{};
            status_options.max_subscribers = 16U;
            status_options.history_size = 1U;
            auto status_pub = com::Publisher<recorder::RecorderStatus>::create(
                *status_node, *status_name, status_options);
            if (status_pub.has_value()) {
                recorder::RecorderStatus status{};
                status.version = recorder::kRecorderStatusVersion;
                status.state = recorder::RecorderState::Recording;
                status.set_session_id("01234567-89ab-cdef-0123-456789abcdef");
                static_cast<void>(status_pub->send_copy(status));
                RecorderWatch watch{};
                drain_recorder_status(session, telemetry, watch, std::chrono::steady_clock::now());
            }
        }
    }
    ::unsetenv("NEXIGEN_RUN_ID");
    open_application_reporter(options, session);
    CHECK(open_watchdog(session, manifest, telemetry));
    phm::Supervisor supervisor(manifest);
    TelemetryWatch watch = announce_running(session, supervisor, manifest, telemetry);
    CHECK(watch.spool_dropped == telemetry.spool.dropped());
    feed_watchdog(session, telemetry, supervisor, manifest);
    bool watchdog_reaction = false;
    phm::RecoveryAckTracker pending{};
    drain_acks(session, pending, watchdog_reaction, telemetry);
    phm::ClaimRegistry registry(manifest);
    drain_claims(session, registry, telemetry);
    phm::FaultStorage faults("/tmp/opencode/phmd-session-faults.log");
    drain_lifecycle(session, supervisor, manifest, registry, faults, pending, watchdog_reaction,
                    telemetry);
    phm::PhmManifest exhausted_manifest{};
    phm::SupervisedProcess exhausted_process{};
    exhausted_process.name = "exhausted";
    exhausted_manifest.processes.push_back(exhausted_process);
    phm::Supervisor exhausted_supervisor(exhausted_manifest);
    handle_exhausted_process(session, exhausted_supervisor, exhausted_manifest, 0U, faults, pending,
                             watchdog_reaction, telemetry);
    shutdown_phmd(session, telemetry);

    phm::PhmManifest bad_manifest{};
    phm::SupervisedProcess process{};
    process.name = "bad";
    process.service_name = std::string(600U, 'B');
    bad_manifest.processes.push_back(process);
    Session bad_session;
    CHECK(open_transport(bad_session));
    CHECK(!attach_monitors(bad_session, bad_manifest, telemetry));

    Session status_session;
    CHECK(open_transport(status_session));
    const std::string saved_run = ::getenv("NEXIGEN_RUN_ID") != nullptr
                                      ? std::string(::getenv("NEXIGEN_RUN_ID"))
                                      : std::string{};
    const std::string huge_run(600U, 'R');
    ::setenv("NEXIGEN_RUN_ID", huge_run.c_str(), 1);
    open_recorder_status(status_session);
    if (saved_run.empty()) {
        ::unsetenv("NEXIGEN_RUN_ID");
    } else {
        ::setenv("NEXIGEN_RUN_ID", saved_run.c_str(), 1);
    }
}

void test_telemetry_failure_profiles() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string root = "/tmp/opencode/phmd-fail-profiles-" + suffix;
    std::error_code error_code;
    std::filesystem::remove_all(root, error_code);
    std::filesystem::create_directories(root, error_code);
    const char* saved_instance = ::getenv("NEXIGEN_INSTANCE_DIR");
    const std::string previous_instance = saved_instance != nullptr ? saved_instance : "";
    ::unsetenv("NEXIGEN_INSTANCE_DIR");
    phm::PhmManifest empty_manifest{};
    CHECK(resolve_spool_path(empty_manifest) == "/tmp/nexigen-phmd-telemetry-spool");
    if (!previous_instance.empty()) {
        ::setenv("NEXIGEN_INSTANCE_DIR", previous_instance.c_str(), 1);
    }
    auto node = com::Node::create();
    CHECK(node.has_value());
    Options options{};
    options.app_id = "PHMD";
    options.app_id_value = core::AppId::from_literal("PHMD");
    const std::string run_id = "phmdfail" + suffix;
    ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
    ::setenv("NEXIGEN_INSTANCE_DIR", (root + "/instance").c_str(), 1);
    phm::PhmManifest instance_manifest{};
    CHECK(resolve_spool_path(instance_manifest) == root + "/instance/telemetry-spool");
    ::unsetenv("NEXIGEN_INSTANCE_DIR");

    auto write_profile = [&](const std::string& name, const std::string& metrics_text) {
        const std::string dir = root + "/" + name;
        std::filesystem::create_directories(dir, error_code);
        write_json_file(dir + "/logging.json",
                        R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/Test/PhmdProfileLog)" +
                            suffix + name + R"("}}})");
        write_json_file(dir + "/metrics.json", metrics_text);
        return dir;
    };

    options.telemetry_settings = write_profile("invalid-provider", R"({"max_counters":200000})");
    {
        phm::PhmManifest manifest{};
        manifest.telemetry_spool_path = root + "/invalid-provider-spool.db";
        TelemetryRuntime runtime;
        CHECK(node.has_value() &&
              !init_telemetry(options, manifest, *node, runtime::CpuSet{}, runtime));
    }
    options.telemetry_settings = write_profile("bad-provider", R"({"max_meters":0})");
    {
        phm::PhmManifest manifest{};
        manifest.telemetry_spool_path = root + "/provider-spool.db";
        TelemetryRuntime runtime;
        CHECK(node.has_value() &&
              !init_telemetry(options, manifest, *node, runtime::CpuSet{}, runtime));
    }
    options.telemetry_settings = write_profile(
        "counter-limit",
        R"({"max_counters":1,"sinks":{"iceoryx2":{"service_name":"Nexigen/Test/PhmdCounter)" +
            suffix + R"("}}})");
    {
        phm::PhmManifest manifest{};
        manifest.telemetry_spool_path = root + "/counter-spool.db";
        TelemetryRuntime runtime;
        CHECK(node.has_value() &&
              !init_telemetry(options, manifest, *node, runtime::CpuSet{}, runtime));
    }

    const std::string log_service = "Nexigen/Test/PhmdBadLog" + suffix;
    const std::string metric_service = "Nexigen/Test/PhmdBadMetric" + suffix;
    options.telemetry_settings = root + "/bad-logger";
    std::filesystem::create_directories(options.telemetry_settings, error_code);
    write_json_file(options.telemetry_settings + "/logging.json",
                    R"({"sinks":{"iceoryx2":{"service_name":")" + log_service + R"("}}})");
    write_json_file(options.telemetry_settings + "/metrics.json",
                    R"({"sinks":{"iceoryx2":{"service_name":")" + metric_service + R"("}}})");
    std::optional<com::Publisher<logging::LogFrame, com::TransportHeader>> blocking_log;
    if (node.has_value()) {
        const auto log_name = com::ServiceName::create(log_service.c_str());
        CHECK(log_name.has_value());
        auto bad = logging::log_service_options();
        bad.max_subscribers = 1U;
        if (log_name.has_value()) {
            auto created = com::Publisher<logging::LogFrame, com::TransportHeader>::create(
                *node, *log_name, bad);
            CHECK(created.has_value());
            if (created.has_value()) {
                blocking_log.emplace(std::move(*created));
            }
        }
    }
    {
        phm::PhmManifest manifest{};
        manifest.telemetry_spool_path = root + "/badlog-spool.db";
        TelemetryRuntime runtime;
        CHECK(node.has_value() &&
              init_telemetry(options, manifest, *node, runtime::CpuSet{}, runtime));
        CHECK(!runtime.logger.has_value());
        CHECK(runtime.metrics.has_value());
    }
    blocking_log.reset();

    const std::string bad_metric_service = "Nexigen/Test/PhmdBadSinkMetric" + suffix;
    options.telemetry_settings = root + "/bad-sink";
    std::filesystem::create_directories(options.telemetry_settings, error_code);
    write_json_file(options.telemetry_settings + "/logging.json",
                    R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/Test/PhmdSinkLog)" + suffix +
                        R"("}}})");
    write_json_file(options.telemetry_settings + "/metrics.json",
                    R"({"sinks":{"iceoryx2":{"service_name":")" + bad_metric_service + R"("}}})");
    std::optional<com::Publisher<metrics::MetricFrame, com::TransportHeader>> blocking_metric;
    if (node.has_value()) {
        const auto metric_name = com::ServiceName::create(bad_metric_service.c_str());
        CHECK(metric_name.has_value());
        if (metric_name.has_value()) {
            auto created = com::Publisher<metrics::MetricFrame, com::TransportHeader>::create(
                *node, *metric_name, 1U);
            CHECK(created.has_value());
            if (created.has_value()) {
                blocking_metric.emplace(std::move(*created));
            }
        }
    }
    {
        phm::PhmManifest manifest{};
        manifest.telemetry_spool_path = root + "/badsink-spool.db";
        TelemetryRuntime runtime;
        CHECK(node.has_value() &&
              init_telemetry(options, manifest, *node, runtime::CpuSet{}, runtime));
        CHECK(runtime.metrics.has_value());
    }
    blocking_metric.reset();

    const std::string huge_run(600U, 'R');
    ::setenv("NEXIGEN_RUN_ID", huge_run.c_str(), 1);
    options.telemetry_settings = write_profile(
        "events-invalid", R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/Test/PhmdEventsMetric)" +
                              suffix + R"("}}})");
    {
        phm::PhmManifest manifest{};
        manifest.telemetry_spool_path = root + "/events-spool.db";
        TelemetryRuntime runtime;
        CHECK(node.has_value() &&
              init_telemetry(options, manifest, *node, runtime::CpuSet{}, runtime));
        CHECK(!runtime.security_producer.has_value());
    }
    ::unsetenv("NEXIGEN_RUN_ID");
    std::filesystem::remove_all(root, error_code);
}

void test_channel_and_sink_failures() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string root = "/tmp/opencode/phmd-channel-fail-" + suffix;
    std::error_code error_code;
    std::filesystem::remove_all(root, error_code);
    std::filesystem::create_directories(root + "/both", error_code);
    const std::string log_service = "Nexigen/Test/PhmdBothLog" + suffix;
    const std::string metric_service = "Nexigen/Test/PhmdBothMetric" + suffix;
    write_json_file(root + "/both/logging.json",
                    R"({"sinks":{"iceoryx2":{"service_name":")" + log_service + R"("}}})");
    write_json_file(root + "/both/metrics.json",
                    R"({"sinks":{"iceoryx2":{"service_name":")" + metric_service + R"("}}})");

    auto node = com::Node::create();
    CHECK(node.has_value());
    std::optional<com::Publisher<logging::LogFrame, com::TransportHeader>> blocking_log;
    std::optional<com::Publisher<metrics::MetricFrame, com::TransportHeader>> blocking_metric;
    if (node.has_value()) {
        const auto log_name = com::ServiceName::create(log_service.c_str());
        const auto metric_name = com::ServiceName::create(metric_service.c_str());
        if (log_name.has_value()) {
            auto options = logging::log_service_options();
            options.max_subscribers = 1U;
            auto created = com::Publisher<logging::LogFrame, com::TransportHeader>::create(
                *node, *log_name, options);
            if (created.has_value()) {
                blocking_log.emplace(std::move(*created));
            }
        }
        if (metric_name.has_value()) {
            auto created = com::Publisher<metrics::MetricFrame, com::TransportHeader>::create(
                *node, *metric_name, 1U);
            if (created.has_value()) {
                blocking_metric.emplace(std::move(*created));
            }
        }
    }
    Options options{};
    options.app_id = "PHMD";
    options.app_id_value = core::AppId::from_literal("PHMD");
    options.telemetry_settings = root + "/both";
    phm::PhmManifest manifest{};
    manifest.telemetry_spool_path = root + "/both-spool.db";
    TelemetryRuntime runtime;
    const std::string run_id = "phmdboth" + suffix;
    ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
    CHECK(node.has_value() && init_telemetry(options, manifest, *node, runtime::CpuSet{}, runtime));
    CHECK(!runtime.logger.has_value());
    CHECK(!runtime.metrics_sink_started);
    blocking_log.reset();
    blocking_metric.reset();

    ::unsetenv("NEXIGEN_RUN_ID");

    // Empty helpers.
    bool watchdog_reaction = false;
    phm::RecoveryAckTracker pending{};
    Session empty_session;
    drain_acks(empty_session, pending, watchdog_reaction, runtime);
    phm::ClaimRegistry empty_registry{phm::PhmManifest{}};
    drain_claims(empty_session, empty_registry, runtime);
    phm::Supervisor empty_supervisor{phm::PhmManifest{}};
    phm::FaultStorage empty_faults(root + "/faults.log");
    drain_lifecycle(empty_session, empty_supervisor, phm::PhmManifest{}, empty_registry,
                    empty_faults, pending, watchdog_reaction, runtime);
    CHECK(to_phm_lifecycle(std::bit_cast<nexigen::exec::ProcessLifecycleState>(
              static_cast<std::underlying_type_t<nexigen::exec::ProcessLifecycleState>>(99))) ==
          phm::EmLifecycleState::Unknown);

    // Exhausted process without a recovery channel falls back to the watchdog.
    phm::PhmManifest exhausted_manifest{};
    phm::SupervisedProcess process{};
    process.name = "exhausted";
    exhausted_manifest.processes.push_back(process);
    phm::Supervisor exhausted_supervisor(exhausted_manifest);
    phm::FaultStorage exhausted_faults(root + "/exhausted-faults.log");
    // @scenario phm/recovery#Unknown group is reported, not dropped
    handle_exhausted_process(empty_session, exhausted_supervisor, exhausted_manifest, 0U,
                             exhausted_faults, pending, watchdog_reaction, runtime);
    CHECK(watchdog_reaction);
    for (int i = 0; i < 200 && exhausted_faults.recorded() < 2U; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(exhausted_faults.recorded() >= 2U);
    {
        std::ifstream fault_log(root + "/exhausted-faults.log");
        std::stringstream fault_text;
        fault_text << fault_log.rdbuf();
        CHECK(fault_text.str().find("UnknownGroup") != std::string::npos);
    }

    // Channel creation failures with conflicting service payloads.
    auto blocker_node = com::Node::create();
    CHECK(blocker_node.has_value());
    auto make_blocker = [&](const char* name) {
        std::optional<com::Publisher<int>> blocker;
        const auto service = com::ServiceName::create(name);
        if (blocker_node.has_value() && service.has_value()) {
            auto created = com::Publisher<int>::create(*blocker_node, *service);
            if (created.has_value()) {
                blocker.emplace(std::move(*created));
            }
        }
        return blocker;
    };
    {
        Session session;
        CHECK(open_transport(session));
        auto blocker = make_blocker("Nexigen/PHM/ExecutionState");
        open_lifecycle(session);
        CHECK(!session.lifecycle_subscriber.has_value());
        static_cast<void>(blocker);
    }
    {
        Session session;
        CHECK(open_transport(session));
        auto blocker = make_blocker("Nexigen/PHM/Claim");
        open_claims(session);
        CHECK(!session.claim_subscriber.has_value());
        static_cast<void>(blocker);
    }
    {
        Session session;
        CHECK(open_transport(session));
        auto blocker = make_blocker("Nexigen/SM/RecoveryAck");
        open_ack(session);
        CHECK(!session.ack_subscriber.has_value());
        static_cast<void>(blocker);
    }
    {
        Session session;
        CHECK(open_transport(session));
        const std::string status_run = "phmdstat" + suffix;
        ::setenv("NEXIGEN_RUN_ID", status_run.c_str(), 1);
        auto status_scope = com::RunScope::create(status_run);
        CHECK(status_scope.has_value());
        if (status_scope.has_value()) {
            session.run_scope.emplace(std::move(*status_scope));
        }
        auto blocker = make_blocker(("Nexigen/" + status_run + "/RecorderStatus").c_str());
        open_recorder_status(session);
        CHECK(!session.recorder_status_subscriber.has_value());
        static_cast<void>(blocker);
        ::unsetenv("NEXIGEN_RUN_ID");
    }

    // A conflicting Events service makes the security producer unavailable.
    const std::string producer_run = "phmdprod" + suffix;
    const std::string prod_log = "Nexigen/" + producer_run + "/Log";
    const std::string prod_metric = "Nexigen/" + producer_run + "/Metrics";
    std::filesystem::create_directories(root + "/producer", error_code);
    write_json_file(root + "/producer/logging.json",
                    R"({"sinks":{"iceoryx2":{"service_name":")" + prod_log + R"("}}})");
    write_json_file(root + "/producer/metrics.json",
                    R"({"sinks":{"iceoryx2":{"service_name":")" + prod_metric + R"("}}})");
    ::setenv("NEXIGEN_RUN_ID", producer_run.c_str(), 1);
    auto producer_blocker = make_blocker(("Nexigen/" + producer_run + "/Events").c_str());
    options.telemetry_settings = root + "/producer";
    manifest.telemetry_spool_path = root + "/producer-spool.db";
    TelemetryRuntime producer_runtime;
    if (node.has_value()) {
        CHECK(init_telemetry(options, manifest, *node, runtime::CpuSet{}, producer_runtime));
        start_event_producer(options, *node, producer_runtime);
        CHECK(producer_runtime.logger.has_value());
        CHECK(!producer_runtime.security_producer.has_value());
    }
    static_cast<void>(producer_blocker);
    ::unsetenv("NEXIGEN_RUN_ID");
    std::filesystem::remove_all(root, error_code);
}

void test_status_snapshot_and_health_listeners() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string saved_run =
        ::getenv("NEXIGEN_RUN_ID") != nullptr ? std::string(::getenv("NEXIGEN_RUN_ID")) : "";
    const auto restore_run = [&] {
        if (saved_run.empty()) {
            ::unsetenv("NEXIGEN_RUN_ID");
        } else {
            ::setenv("NEXIGEN_RUN_ID", saved_run.c_str(), 1);
        }
    };

    NullSink sink;
    metrics::MetricProviderDraft metric_config{};
    metric_config.collect_interval = std::chrono::nanoseconds{0};
    metric_config.capacity.max_meters = 1U;
    metric_config.capacity.max_counters = 32U;
    metric_config.capacity.max_gauges = 2U;
    TelemetryRuntime tel;
    tel.metric_provider.emplace(metric_config, sink);
    tel.metrics.emplace();
    std::string metric_error;
    CHECK(register_phm_metrics(*tel.metric_provider, *tel.metrics, metric_error));
    CHECK(metric_error.empty());

    phm::PhmManifest manifest{};
    manifest.recovery_timeout_ms = 1000U;
    manifest.telemetry_spool_max_bytes = 1024U;
    phm::SupervisedProcess process{};
    process.name = "proc";
    process.service_name = "Nexigen/phmdstat" + suffix + "/PHM/PROC";
    process.checkpoints = {1U, 2U};
    process.alive_reference_cycle_ms = 1000U;
    process.alive_min_margin_ms = 10U;
    process.alive_max_margin_ms = 10000U;
    process.failed_supervision_cycles_tolerance = 1U;
    process.expected_uid = ::getuid();
    manifest.processes.push_back(process);

    const std::string run_id = "phmdstat" + suffix;
    ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
    Session session;
    CHECK(open_transport(session));
    auto scope = com::RunScope::create(run_id);
    CHECK(scope.has_value());
    if (scope.has_value()) {
        session.run_scope.emplace(std::move(*scope));
    }
    phm::Supervisor supervisor(manifest);
    phm::ClaimRegistry registry(manifest);
    Options options{};
    options.app_id = "PHMD";
    options.app_id_value = core::AppId::from_literal("PHMD");
    std::uint64_t min_cycle = 0U;
    CHECK(attach_processes(session, manifest, min_cycle, &tel));
    initialize_status_publication(session, manifest, supervisor, registry, options, tel);
    CHECK(session.status_field.has_value());

    auto observer = com::Node::create();
    CHECK(observer.has_value());
    const auto status_name =
        com::ServiceName::create(("Nexigen/" + run_id + "/PHM/Status").c_str());
    CHECK(status_name.has_value());
    auto listener = com::FieldListener<phm::PhmStatusSnapshot>::open(*observer, *status_name);
    CHECK(listener.has_value());
    if (!observer.has_value() || !status_name.has_value() || !listener.has_value()) {
        restore_run();
        return;
    }
    const auto initial = listener->get();
    CHECK(initial.version == phm::kPhmStatusVersion);
    CHECK(initial.process_count == 1U);
    CHECK(initial.processes[0].name_text() == "proc");
    CHECK(initial.processes[0].supervision == phm::SupervisionStatus::Ok);
    CHECK(initial.processes[0].health == phm::HealthState::Ok);
    CHECK(initial.processes[0].health_reported == 0U);
    CHECK(initial.processes[0].claim_required == 1U);
    CHECK(initial.processes[0].claim_verified == 0U);
    CHECK(initial.processes[0].suspended == 0U);
    CHECK(initial.processes[0].has_checkpoint == 0U);
    // @scenario phm/status-snapshot#Reported flag distinguishes default from reported
    // @scenario phm/status-snapshot#Absent or unsupervised process is not dead
    bool absent_process = true;
    for (std::size_t i = 0; i < initial.process_count; ++i) {
        if (initial.processes[i].name_text() == "ghost") {
            absent_process = false;
        }
    }
    CHECK(absent_process);

    // @scenario phm/identity#Unverified checkpoints are ignored
    // Unverified claim checkpoints are drained, rejected, and excluded from freshness.
    auto checkpoint_name = com::ServiceName::create(process.service_name.c_str());
    CHECK(checkpoint_name.has_value());
    auto emitter = phm::CheckpointEmitter::create(*observer, *checkpoint_name);
    CHECK(emitter.has_value());
    if (checkpoint_name.has_value() && emitter.has_value()) {
        const std::uint64_t rejected_before = tel.metrics->checkpoint_rejections_total->read();
        CHECK(emitter->emit(7U).has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
        handle_checkpoint_attachments(session, supervisor, registry, tel,
                                      session.monitored[0].attachment,
                                      phm::Supervisor::Clock::now());
        CHECK(tel.metrics->checkpoint_rejections_total->read() == rejected_before + 1U);
        CHECK(tel.metrics->checkpoints_accepted_total->read() == 0U);
        CHECK(session.status_snapshot.processes[0].has_checkpoint == 0U);
        // @scenario phm/status-snapshot#Unverified claim checkpoints are excluded

        // @scenario phm/identity#Verified checkpoints are processed
        phm::CheckpointClaim claim{};
        std::snprintf(claim.name, sizeof(claim.name), "%s", "proc");
        claim.pid = static_cast<std::uint32_t>(::getpid());
        claim.uid = ::getuid();
        CHECK(!registry.apply(claim).has_value());
        CHECK(registry.accepts(0));
        CHECK(emitter->emit(7U).has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
        handle_checkpoint_attachments(session, supervisor, registry, tel,
                                      session.monitored[0].attachment,
                                      phm::Supervisor::Clock::now());
        CHECK(tel.metrics->checkpoints_accepted_total->read() == 1U);
        CHECK(session.status_snapshot.processes[0].has_checkpoint == 1U);
        CHECK(session.status_snapshot.processes[0].last_checkpoint_id == 7U);
        CHECK(session.status_snapshot.processes[0].checkpoints_accepted_total == 1U);
    }

    // Accepted checkpoint updates only internal freshness until the next publish.
    const auto before_internal = listener->get();
    const std::uint64_t now_raw = monotonic_raw_now_ns();
    for (std::uint32_t id = 8U; id < 13U; ++id) {
        update_row_checkpoint(session, 0, id, now_raw);
    }
    CHECK(session.status_snapshot.processes[0].checkpoints_accepted_total == 6U);
    CHECK(session.status_snapshot.processes[0].last_checkpoint_id == 12U);
    CHECK(session.status_snapshot.processes[0].last_checkpoint_mono_ns == now_raw);
    CHECK(listener->get().heartbeat_seq == before_internal.heartbeat_seq);
    CHECK(listener->get().processes[0].checkpoints_accepted_total ==
          before_internal.processes[0].checkpoints_accepted_total);
    // @scenario phm/status-snapshot#Accepted checkpoints update only internal freshness

    refresh_status_transitions(session, manifest, supervisor, registry, tel);
    publish_status_snapshot(session, true, tel);
    const auto after_publish = listener->get();
    CHECK(after_publish.heartbeat_seq > before_internal.heartbeat_seq);
    CHECK(after_publish.processes[0].has_checkpoint == 1U);
    CHECK(after_publish.processes[0].checkpoints_accepted_total == 6U);
    CHECK(after_publish.processes[0].last_checkpoint_id == 12U);
    CHECK(after_publish.processes[0].last_checkpoint_mono_ns == now_raw);
    CHECK(after_publish.processes[0].claim_verified == 1U);
    // @scenario phm/status-snapshot#Heartbeat advances freshness without transitions

    // A lifecycle transition marks suspension, then a new Running incarnation
    // clears checkpoint freshness while keeping the cumulative accepted total.
    supervisor.on_execution_state(0, phm::EmLifecycleState::Terminating, "group");
    refresh_status_transitions(session, manifest, supervisor, registry, tel);
    publish_status_snapshot(session, false, tel);
    const auto suspended = listener->get();
    CHECK(suspended.processes[0].suspended == 1U);
    CHECK(suspended.heartbeat_seq > after_publish.heartbeat_seq);
    // @scenario phm/status-snapshot#Suspension marks freshness suspended
    // @scenario phm/status-snapshot#Transition publishes the snapshot

    supervisor.on_execution_state(0, phm::EmLifecycleState::Running, "group");
    refresh_status_transitions(session, manifest, supervisor, registry, tel);
    publish_status_snapshot(session, false, tel);
    const auto fresh = listener->get();
    CHECK(fresh.processes[0].suspended == 0U);
    CHECK(fresh.processes[0].has_checkpoint == 0U);
    CHECK(fresh.processes[0].last_checkpoint_id == 0U);
    CHECK(fresh.processes[0].last_checkpoint_mono_ns == 0U);
    CHECK(fresh.processes[0].checkpoints_accepted_total == 6U);
    // @scenario phm/status-snapshot#New incarnation starts fresh freshness

    // Health notifications update health and reported flag; errors never
    // alter supervision status, fault state, recovery, or watchdog policy.
    const std::string health_service = phm::resolve_health_service(manifest.processes[0]);
    auto health_name = com::ServiceName::create(health_service.c_str());
    CHECK(health_name.has_value());
    auto health_channel = phm::HealthChannel::create(*observer, *health_name);
    CHECK(health_channel.has_value());
    if (health_channel.has_value()) {
        CHECK(health_channel->set_state(phm::HealthState::Warning).has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
        drain_health_one(session, 0, tel);
        publish_status_snapshot(session, false, tel);
        const auto warned = listener->get();
        CHECK(warned.processes[0].health == phm::HealthState::Warning);
        CHECK(warned.processes[0].health_reported == 1U);
        // @scenario phm/status-snapshot#Health notification updates state and logs

        CHECK(health_channel->set_state(phm::HealthState::Error).has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
        drain_health_one(session, 0, tel);
        publish_status_snapshot(session, false, tel);
        const auto errored = listener->get();
        CHECK(errored.processes[0].health == phm::HealthState::Error);
        CHECK(errored.processes[0].supervision == phm::SupervisionStatus::Ok);
        CHECK((errored.processes[0].flags & phm::kPhmProcessFlagHasFault) == 0U);
        CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);
        bool watchdog_reaction = false;
        phm::RecoveryAckTracker pending{};
        phm::FaultStorage faults("/tmp/opencode/phmd-status-test-faults-" + suffix + ".log");
        std::vector<phm::SupervisionStatus> seen(1, phm::SupervisionStatus::Ok);
        apply_recovery(session, supervisor, faults, manifest, seen, pending, watchdog_reaction,
                       tel);
        CHECK(!watchdog_reaction);
        // @scenario phm/status-snapshot#Health errors do not trigger supervision expiry or recovery
    }

    restore_run();
}

void test_status_snapshot_process_count_bound() {
    phm::PhmManifest manifest{};
    manifest.recovery_timeout_ms = 1000U;
    for (int i = 0; i < 257; ++i) {
        phm::SupervisedProcess process{};
        process.name = "proc_" + std::to_string(i);
        process.service_name = "Nexigen/boundtest/PHM/P" + std::to_string(i);
        process.checkpoints = {1U};
        process.alive_reference_cycle_ms = 1000U;
        process.alive_min_margin_ms = 10U;
        process.alive_max_margin_ms = 10000U;
        process.failed_supervision_cycles_tolerance = 1U;
        manifest.processes.push_back(std::move(process));
    }
    phm::Supervisor supervisor(manifest);
    phm::ClaimRegistry registry(manifest);
    Session session;
    Options options{};
    options.app_id = "PHMD";
    options.app_id_value = core::AppId::from_literal("PHMD");
    configure_status_snapshot(session, manifest, supervisor, registry, options);
    CHECK(session.status_snapshot.process_count == phm::kPhmStatusMaxProcesses);
    CHECK(session.status_snapshot.truncated());
    CHECK(session.status_snapshot.processes[0].name_text() == "proc_0");
    CHECK(session.status_snapshot.processes[255].name_text() == "proc_255");
    // @scenario phm/status-snapshot#Process count is bounded
}

void test_status_publication_failure_and_degraded_health() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string saved_run =
        ::getenv("NEXIGEN_RUN_ID") != nullptr ? std::string(::getenv("NEXIGEN_RUN_ID")) : "";
    const auto restore_run = [&] {
        if (saved_run.empty()) {
            ::unsetenv("NEXIGEN_RUN_ID");
        } else {
            ::setenv("NEXIGEN_RUN_ID", saved_run.c_str(), 1);
        }
    };
    NullSink sink;
    metrics::MetricProviderDraft metric_config{};
    metric_config.collect_interval = std::chrono::nanoseconds{0};
    metric_config.capacity.max_meters = 1U;
    metric_config.capacity.max_counters = 32U;
    metric_config.capacity.max_gauges = 2U;
    TelemetryRuntime tel;
    tel.metric_provider.emplace(metric_config, sink);
    tel.metrics.emplace();
    std::string metric_error;
    CHECK(register_phm_metrics(*tel.metric_provider, *tel.metrics, metric_error));
    CHECK(metric_error.empty());
    auto observer = com::Node::create();
    CHECK(observer.has_value());
    if (!observer.has_value()) {
        return;
    }
    Options options{};
    options.app_id = "PHMD";
    options.app_id_value = core::AppId::from_literal("PHMD");
    // Publication failure is counted/logged but does not stop supervision.
    {
        const std::string fail_run = "phmdfailstatus" + suffix;
        ::setenv("NEXIGEN_RUN_ID", fail_run.c_str(), 1);
        Session fail_session;
        CHECK(open_transport(fail_session));
        auto fail_scope = com::RunScope::create(fail_run);
        CHECK(fail_scope.has_value());
        if (fail_scope.has_value()) {
            fail_session.run_scope.emplace(std::move(*fail_scope));
        }
        phm::PhmManifest fail_manifest{};
        fail_manifest.recovery_timeout_ms = 1000U;
        fail_manifest.telemetry_spool_max_bytes = 1024U;
        phm::SupervisedProcess fail_process{};
        fail_process.name = "failproc";
        fail_process.service_name = "Nexigen/" + fail_run + "/PHM/FAIL";
        fail_process.checkpoints = {1U};
        fail_process.alive_reference_cycle_ms = 1000U;
        fail_process.alive_min_margin_ms = 10U;
        fail_process.alive_max_margin_ms = 10000U;
        fail_process.failed_supervision_cycles_tolerance = 1U;
        fail_manifest.processes.push_back(fail_process);
        phm::Supervisor fail_supervisor(fail_manifest);
        phm::ClaimRegistry fail_registry(fail_manifest);
        std::uint64_t fail_min_cycle = 0U;
        CHECK(attach_processes(fail_session, fail_manifest, fail_min_cycle, &tel));
        auto blocker_node = com::Node::create();
        CHECK(blocker_node.has_value());
        const auto blocked_status =
            com::ServiceName::create(("Nexigen/" + fail_run + "/PHM/Status").c_str());
        CHECK(blocked_status.has_value());
        std::optional<com::Field<int>> blocker;
        if (blocker_node.has_value() && blocked_status.has_value()) {
            auto created = com::Field<int>::create(*blocker_node, *blocked_status, 1);
            if (created.has_value()) {
                blocker.emplace(std::move(*created));
            }
        }
        const std::uint64_t failures_before = tel.metrics->status_publish_failures_total->read();
        initialize_status_publication(fail_session, fail_manifest, fail_supervisor, fail_registry,
                                      options, tel);
        CHECK(fail_session.status_field_failed);
        CHECK(!fail_session.status_field.has_value());
        CHECK(tel.metrics->status_publish_failures_total->read() > failures_before);
        publish_status_snapshot(fail_session, true, tel);
        CHECK(fail_session.status_publish_failures >= 2U);
        // Supervision/checkpoint handling continues despite failed publication.
        auto fail_checkpoint = com::ServiceName::create(fail_process.service_name.c_str());
        CHECK(fail_checkpoint.has_value());
        auto fail_emitter = phm::CheckpointEmitter::create(*observer, *fail_checkpoint);
        CHECK(fail_emitter.has_value());
        const std::uint64_t accepted_before = tel.metrics->checkpoints_accepted_total->read();
        if (fail_emitter.has_value()) {
            CHECK(fail_emitter->emit(9U).has_value());
            std::this_thread::sleep_for(std::chrono::milliseconds{5});
            handle_checkpoint_attachments(fail_session, fail_supervisor, fail_registry, tel,
                                          fail_session.monitored[0].attachment,
                                          phm::Supervisor::Clock::now());
            CHECK(tel.metrics->checkpoints_accepted_total->read() == accepted_before + 1U);
            CHECK(fail_session.status_snapshot.processes[0].has_checkpoint == 1U);
        }
        // @scenario phm/status-snapshot#Publication failure does not stop supervision
        static_cast<void>(blocker);
    }

    // An unavailable health channel degrades observability without failing startup.
    {
        const std::string bad_run = "phmdbadhealth" + suffix;
        ::setenv("NEXIGEN_RUN_ID", bad_run.c_str(), 1);
        Session bad_session;
        CHECK(open_transport(bad_session));
        auto bad_scope = com::RunScope::create(bad_run);
        CHECK(bad_scope.has_value());
        if (bad_scope.has_value()) {
            bad_session.run_scope.emplace(std::move(*bad_scope));
        }
        phm::PhmManifest bad_manifest{};
        bad_manifest.recovery_timeout_ms = 1000U;
        bad_manifest.telemetry_spool_max_bytes = 1024U;
        phm::SupervisedProcess bad_process{};
        bad_process.name = "badhealth";
        bad_process.service_name = "Nexigen/" + bad_run + "/PHM/BADHEALTH";
        bad_process.health_service = std::string(300U, 'H');
        bad_process.checkpoints = {1U};
        bad_process.alive_reference_cycle_ms = 1000U;
        bad_process.alive_min_margin_ms = 10U;
        bad_process.alive_max_margin_ms = 10000U;
        bad_process.failed_supervision_cycles_tolerance = 1U;
        bad_manifest.processes.push_back(bad_process);
        const std::uint64_t degraded_before = tel.metrics->health_listener_degraded_total->read();
        std::uint64_t bad_min_cycle = 0U;
        CHECK(attach_processes(bad_session, bad_manifest, bad_min_cycle, &tel));
        CHECK(tel.metrics->health_listener_degraded_total->read() == degraded_before + 1U);
        CHECK(bad_session.monitored.size() == 1U);
        if (!bad_session.monitored.empty()) {
            CHECK(!bad_session.monitored[0].health_listener.has_value());
        }
        // @scenario phm/status-snapshot#Unavailable health channel is degraded observability
    }

    restore_run();
}

void test_placement_configuration_and_overrides() {
    using namespace nexigen;
    const std::string root = "/tmp/opencode/phmd-placement-internal-" +
                             std::to_string(static_cast<long long>(::getpid()));
    std::error_code error_code;
    std::filesystem::remove_all(root, error_code);
    std::filesystem::create_directories(root, error_code);
    const std::string saved_run = ::getenv("NEXIGEN_RUN_ID") != nullptr
                                      ? std::string(::getenv("NEXIGEN_RUN_ID"))
                                      : std::string{};
    ::unsetenv("NEXIGEN_RUN_ID");

    Options no_numeric;
    CHECK(parse_with({"nexigen-phmd", "--manifest", "m"}, no_numeric) == std::nullopt);
    CHECK(!no_numeric.core_mask.has_value());
    CHECK(!no_numeric.priority.has_value());

    const std::string base_processes =
        R"({"processes":[{"name":"dummy","service_name":"Nexigen/Test/PhmdInternal","checkpoints":[1],"alive_reference_cycle_ms":100,"alive_min_margin_ms":1,"alive_max_margin_ms":50,"failed_supervision_cycles_tolerance":1}]})";
    // @scenario phm/manifest#Invalid manifest thread spec is rejected
    for (const char* field : {"main_thread", "bg_thread", "fault_storage_thread"}) {
        for (const char* spec :
             {R"({"policy":"fifo","priority":200})", R"({"policy":"fifo","priority":0})",
              R"({"policy":"bogus","priority":10})", R"(5)"}) {
            const std::string path = root + "/bad-" + field + ".json";
            write_json_file(path, base_processes + ",\"" + field + "\":" + spec + "}");
            Options bad_options;
            bad_options.manifest_path = path;
            phm::PhmManifest rejected{};
            CHECK(!load_manifest(bad_options, rejected, ""));
        }
    }
    const std::string bad_lock = root + "/bad-lock.json";
    write_json_file(bad_lock, base_processes + R"(,"lock_memory":"yes"})");
    Options bad_lock_options;
    bad_lock_options.manifest_path = bad_lock;
    phm::PhmManifest bad_lock_manifest{};
    CHECK(!load_manifest(bad_lock_options, bad_lock_manifest, ""));

    // @scenario tools/rootfg-daemon-runtime#PHM legacy flags override config fields
    runtime::ThreadSpec configured{};
    CHECK(configured.set_name("configured").has_value());
    CHECK(configured.set_scheduler(runtime::SchedulingPolicy::RR, 30).has_value());
    configured.set_apply_mode(runtime::ThreadApplyMode::Required);
    runtime::CpuSet configured_cpus{};
    CHECK(configured_cpus.add(1).has_value());
    configured.set_cpus(configured_cpus);
    Options cli_options;
    cli_options.core_mask = 0x2U;
    cli_options.priority = 50;
    runtime::ThreadSpec overridden = configured;
    CHECK(apply_main_thread_overrides(cli_options, overridden));
    CHECK(overridden.name() == "configured");
    CHECK(overridden.policy() == runtime::SchedulingPolicy::RR);
    CHECK(overridden.apply_mode() == runtime::ThreadApplyMode::Required);
    CHECK(overridden.priority() == 50);
    CHECK(overridden.cpus() == runtime::CpuSet::from_core_mask(0x2ULL));

    Options invalid_priority;
    invalid_priority.priority = 200;
    runtime::ThreadSpec invalid_spec = configured;
    CHECK(!apply_main_thread_overrides(invalid_priority, invalid_spec));
    runtime::ThreadSpec other_policy{};
    CHECK(other_policy.set_scheduler(runtime::SchedulingPolicy::Other, 0).has_value());
    Options other_priority;
    other_priority.priority = 10;
    CHECK(!apply_main_thread_overrides(other_priority, other_policy));
    Options malformed;
    malformed.numeric_invalid = true;
    runtime::ThreadSpec malformed_spec = configured;
    CHECK(!apply_main_thread_overrides(malformed, malformed_spec));

    const char* saved_bg = std::getenv("NEXIGEN_BACKGROUND_CPUS");
    const std::string previous_bg = saved_bg != nullptr ? saved_bg : std::string{};
    const bool had_bg = saved_bg != nullptr;
    ::setenv("NEXIGEN_BACKGROUND_CPUS", "[5]", 1);
    phm::PhmManifest manifest{};
    CHECK(manifest.bg_thread.set_name("phm-bg-only").has_value());
    runtime::CpuSet resolved{};
    bool env_invalid = false;
    runtime::ThreadSpec resolved_bg = tools::daemon_placement::resolve_background_spec(
        manifest.bg_thread, manifest.main_thread, resolved, env_invalid);
    CHECK(!env_invalid);
    CHECK(resolved.contains(5U));
    CHECK(resolved_bg.cpus().contains(5U));
    const runtime::ThreadSpec effective =
        runtime::effective_thread_spec(manifest.fault_storage_thread, resolved_bg);
    CHECK(effective.cpus().contains(5U));

    runtime::CpuSet bg_cpus{};
    CHECK(bg_cpus.add(7).has_value());
    manifest.bg_thread.set_cpus(bg_cpus);
    resolved_bg = tools::daemon_placement::resolve_background_spec(
        manifest.bg_thread, manifest.main_thread, resolved, env_invalid);
    CHECK(resolved == bg_cpus);

    manifest.bg_thread = runtime::ThreadSpec{};
    ::setenv("NEXIGEN_BACKGROUND_CPUS", "not-json", 1);
    static_cast<void>(tools::daemon_placement::resolve_background_spec(
        manifest.bg_thread, manifest.main_thread, resolved, env_invalid));
    CHECK(env_invalid);

    ::unsetenv("NEXIGEN_BACKGROUND_CPUS");
    std::uint64_t available = 0U;
    CHECK(runtime::affinity::self_affinity(available).has_value());
    runtime::ThreadSpec main_with_cpu{};
    main_with_cpu.set_cpus(runtime::CpuSet::from_core_mask(available));
    manifest.main_thread = main_with_cpu;
    resolved_bg = tools::daemon_placement::resolve_background_spec(
        manifest.bg_thread, manifest.main_thread, resolved, env_invalid);
    CHECK(resolved.empty());
    if (had_bg) {
        ::setenv("NEXIGEN_BACKGROUND_CPUS", previous_bg.c_str(), 1);
    } else {
        ::unsetenv("NEXIGEN_BACKGROUND_CPUS");
    }

    // @scenario tools/rootfg-daemon-runtime#PHM best-effort partial failure is reported
    // @scenario phm/supervision#Daemon pins to the service core
    // @scenario phm/supervision#Daemon follows a configurable policy
    // @scenario phm/supervision#Required main-thread failure aborts startup
    phm::PhmManifest runtime_manifest{};
    runtime::CpuSet impossible{};
    CHECK(impossible.add(999).has_value());
    runtime_manifest.main_thread.set_cpus(impossible);
    runtime_manifest.main_thread.set_apply_mode(runtime::ThreadApplyMode::BestEffort);
    runtime_manifest.lock_memory = false;
    TelemetryRuntime telemetry;
    runtime::ThreadApplyReport report{};
    bool mlock_applied = true;
    CHECK(apply_phm_runtime(runtime_manifest, telemetry, report, mlock_applied));
    CHECK(!mlock_applied);
    CHECK((report.failed() & runtime::ThreadApplyReport::affinity_mask) != 0U);

    runtime_manifest.main_thread.set_apply_mode(runtime::ThreadApplyMode::Required);
    CHECK(!apply_phm_runtime(runtime_manifest, telemetry, report, mlock_applied));

    Options fixture_options;
    fixture_options.manifest_path =
        std::string(NEXIGEN_SOURCE_DIR) + "/examples/rootfg-runtime/phm.json";
    phm::PhmManifest fixture_manifest{};
    CHECK(load_manifest(fixture_options, fixture_manifest, ""));

    if (!saved_run.empty()) {
        ::setenv("NEXIGEN_RUN_ID", saved_run.c_str(), 1);
    }
    std::filesystem::remove_all(root, error_code);
}

struct ScopedRunId {
    std::string saved;
    explicit ScopedRunId(const std::string& run_id)
        : saved(::getenv("NEXIGEN_RUN_ID") != nullptr ? std::string(::getenv("NEXIGEN_RUN_ID"))
                                                      : "") {
        ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
    }
    ~ScopedRunId() {
        if (saved.empty()) {
            ::unsetenv("NEXIGEN_RUN_ID");
        } else {
            ::setenv("NEXIGEN_RUN_ID", saved.c_str(), 1);
        }
    }
};

void test_run_scoped_claim_channels() {
    const std::string run_id = "phmdc" + std::to_string(static_cast<long long>(::getpid()));
    ScopedRunId scoped_run(run_id);
    Session session;
    CHECK(open_transport(session));
    auto scope = com::RunScope::create(run_id);
    CHECK(scope.has_value());
    if (scope.has_value()) {
        session.run_scope.emplace(std::move(*scope));
    }
    // @scenario phm/identity#Claim channels are run-scoped
    CHECK(channel_name(session, "PHM/Claim") == "Nexigen/" + run_id + "/PHM/Claim");
    CHECK(channel_name(session, "PHM/ClaimEvent") == "Nexigen/" + run_id + "/PHM/ClaimEvent");
    CHECK(channel_name(session, "PHM/Claim") != "Nexigen/PHM/Claim");
    CHECK(channel_name(session, "PHM/ClaimEvent") != "Nexigen/PHM/ClaimEvent");
    open_claims(session);
    CHECK(session.claim_subscriber.has_value());
    CHECK(session.claim_listener.has_value());
    phm::PhmManifest manifest{};
    phm::SupervisedProcess process{};
    process.name = "camera";
    process.service_name = "Nexigen/" + run_id + "/PHM/camera";
    process.expected_uid = ::getuid();
    manifest.processes.push_back(process);
    phm::ClaimRegistry registry(manifest);
    TelemetryRuntime tel;
    auto observer = com::Node::create();
    CHECK(observer.has_value());
    const auto claim_name = com::ServiceName::create(("Nexigen/" + run_id + "/PHM/Claim").c_str());
    const auto claim_event =
        com::ServiceName::create(("Nexigen/" + run_id + "/PHM/ClaimEvent").c_str());
    CHECK(claim_name.has_value() && claim_event.has_value());
    if (observer.has_value() && claim_name.has_value() && claim_event.has_value()) {
        auto publisher = phm::ClaimPublisher::create(*observer, *claim_name, *claim_event);
        CHECK(publisher.has_value());
        if (publisher.has_value()) {
            CHECK(publisher->claim("camera", static_cast<std::uint32_t>(::getpid()), ::getuid())
                      .has_value());
            bool accepted = false;
            for (int i = 0; i < 200 && !accepted; ++i) {
                drain_claims(session, registry, tel);
                accepted = registry.accepts(0);
                if (!accepted) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                }
            }
            // @scenario phm/identity#A claim reaches the daemon
            CHECK(accepted);
            CHECK(registry.verified_count() == 1U);
        }
    }
}

void test_run_loop_idles_without_polling() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string run_id = "phmdidle" + suffix;
    const std::string fault_path = "/tmp/opencode/phmd-idle-faults-" + suffix + ".log";
    ScopedRunId scoped_run(run_id);
    Session session;
    CHECK(open_transport(session));
    auto scope = com::RunScope::create(run_id);
    CHECK(scope.has_value());
    if (scope.has_value()) {
        session.run_scope.emplace(std::move(*scope));
    }
    phm::PhmManifest manifest{};
    manifest.telemetry_spool_max_bytes = 1024U;
    phm::Supervisor supervisor(manifest);
    phm::ClaimRegistry registry(manifest);
    Options options{};
    options.app_id = "PHMD";
    options.app_id_value = core::AppId::from_literal("PHMD");
    TelemetryRuntime tel;
    CHECK(attach_alive_tick(session, 60000U));
    initialize_status_publication(session, manifest, supervisor, registry, options, tel);
    phm::FaultStorage faults(fault_path);
    std::vector<phm::SupervisionStatus> seen{};
    FaultWatch fault_watch{};
    TelemetryWatch telemetry_watch{};
    g_stop.store(false, std::memory_order_relaxed);
    std::atomic<bool> started{false};
    std::atomic<std::uint64_t> cpu_ns{0};
    std::thread loop([&] {
        ::timespec start{};
        ::timespec end{};
        started.store(true, std::memory_order_release);
        static_cast<void>(::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &start));
        run_loop(session, supervisor, faults, manifest, seen, registry, tel, fault_watch,
                 telemetry_watch);
        static_cast<void>(::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &end));
        const auto start_ns = static_cast<std::uint64_t>(start.tv_sec) * 1'000'000'000ULL +
                              static_cast<std::uint64_t>(start.tv_nsec);
        const auto end_ns = static_cast<std::uint64_t>(end.tv_sec) * 1'000'000'000ULL +
                            static_cast<std::uint64_t>(end.tv_nsec);
        cpu_ns.store(end_ns - start_ns, std::memory_order_release);
    });
    for (int i = 0; i < 200 && !started.load(std::memory_order_acquire); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    g_stop.store(true, std::memory_order_relaxed);
    loop.join();
    g_stop.store(false, std::memory_order_relaxed);
    // @scenario phm/supervision#Daemon idles without polling
    CHECK(started.load(std::memory_order_acquire));
    CHECK(cpu_ns.load(std::memory_order_acquire) < 50'000'000ULL);
    CHECK(!session.status_field_failed);
    std::filesystem::remove(fault_path);
}

void test_lifecycle_failed_escalation_once() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string run_id = "phmdlife" + suffix;
    const std::string fault_path = "/tmp/opencode/phmd-life-faults-" + suffix + ".log";
    ScopedRunId scoped_run(run_id);
    Session session;
    CHECK(open_transport(session));
    auto scope = com::RunScope::create(run_id);
    CHECK(scope.has_value());
    if (scope.has_value()) {
        session.run_scope.emplace(std::move(*scope));
    }
    phm::PhmManifest manifest{};
    manifest.recovery_timeout_ms = 1000U;
    manifest.telemetry_spool_max_bytes = 1024U;
    phm::SupervisedProcess process{};
    process.name = "proc";
    process.service_name = "Nexigen/" + run_id + "/PHM/PROC";
    process.checkpoints = {1U};
    process.alive_reference_cycle_ms = 50U;
    process.alive_min_margin_ms = 1U;
    process.alive_max_margin_ms = 50U;
    process.failed_supervision_cycles_tolerance = 0U;
    manifest.processes.push_back(process);
    phm::Supervisor supervisor(manifest);
    phm::ClaimRegistry registry(manifest);
    open_recovery(session);
    open_lifecycle(session);
    CHECK(session.recovery.has_value());
    CHECK(session.lifecycle_subscriber.has_value());
    auto observer = com::Node::create();
    CHECK(observer.has_value());
    const auto sm_name = com::ServiceName::create(("Nexigen/" + run_id + "/SM/Recovery").c_str());
    const auto em_name = com::ServiceName::create(("Nexigen/" + run_id + "/PHM/Recovery").c_str());
    const auto lifecycle_name =
        com::ServiceName::create(("Nexigen/" + run_id + "/PHM/ExecutionState").c_str());
    CHECK(sm_name.has_value() && em_name.has_value() && lifecycle_name.has_value());
    if (observer.has_value() && sm_name.has_value() && em_name.has_value() &&
        lifecycle_name.has_value()) {
        auto sm_subscriber =
            com::Subscriber<nexigen::contracts::RecoveryNotification>::create(*observer, *sm_name);
        CHECK(sm_subscriber.has_value());
        auto em_server =
            com::Server<nexigen::contracts::RecoveryRequest,
                        nexigen::contracts::RecoveryResponse>::create(*observer, *em_name);
        CHECK(em_server.has_value());
        auto lifecycle_pub = com::Publisher<nexigen::exec::ProcessLifecycleEvent>::create(
            *observer, *lifecycle_name, 64U);
        CHECK(lifecycle_pub.has_value());
        TelemetryRuntime tel;
        phm::FaultStorage faults(fault_path);
        phm::RecoveryAckTracker pending{};
        bool watchdog_reaction = false;
        if (sm_subscriber.has_value() && em_server.has_value() && lifecycle_pub.has_value()) {
            nexigen::exec::ProcessLifecycleEvent event{};
            std::snprintf(event.app, sizeof(event.app), "%s", "proc");
            std::snprintf(event.function_group, sizeof(event.function_group), "%s",
                          "motion_control");
            event.state = nexigen::exec::ProcessLifecycleState::Failed;
            CHECK(lifecycle_pub->send_copy(event).has_value());
            bool escalated = false;
            std::string escalated_group;
            for (int i = 0; i < 200 && !escalated; ++i) {
                drain_lifecycle(session, supervisor, manifest, registry, faults, pending,
                                watchdog_reaction, tel);
                auto received = sm_subscriber->receive();
                CHECK(received.has_value());
                if (received.has_value() && received->has_value()) {
                    escalated_group = std::string(
                        phm::bounded_name((*received)->payload().function_group,
                                          sizeof((*received)->payload().function_group)));
                    escalated = true;
                } else {
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                }
            }
            // @scenario phm/supervision#Failed exhaustion is terminal
            CHECK(escalated);
            CHECK(escalated_group == "motion_control");
            CHECK(supervisor.status(0) == phm::SupervisionStatus::Exhausted);
            CHECK(supervisor.exhausted(0));
            CHECK(pending.pending() == 1U);
            CHECK(!watchdog_reaction);
            auto em_request = em_server->receive();
            CHECK(em_request.has_value());
            CHECK(!em_request->has_value());
            // @scenario phm/supervision#Exhausted process is not restarted again
            supervisor.on_alive_tick(0, phm::Supervisor::Clock::now() +
                                            std::chrono::milliseconds(500));
            std::vector<phm::SupervisionStatus> seen(1, phm::SupervisionStatus::Ok);
            apply_recovery(session, supervisor, faults, manifest, seen, pending, watchdog_reaction,
                           tel);
            auto extra = sm_subscriber->receive();
            CHECK(extra.has_value());
            CHECK(!extra->has_value());
            CHECK(pending.pending() == 1U);
            CHECK(!watchdog_reaction);
            CHECK(supervisor.status(0) == phm::SupervisionStatus::Exhausted);
            auto extra_request = em_server->receive();
            CHECK(extra_request.has_value());
            CHECK(!extra_request->has_value());
        }
        std::filesystem::remove(fault_path);
    }
}

void test_lifecycle_diagnostics() {
    Session session{};
    const auto scope = com::RunScope::create("run-42");
    CHECK(scope.has_value());
    if (scope.has_value()) {
        session.run_scope.emplace(std::move(*scope));
    }
    phm::PhmManifest manifest{};
    phm::SupervisedProcess process{};
    process.name = "app";
    manifest.processes.push_back(process);
    phm::Supervisor supervisor(manifest);
    supervisor.on_execution_state(0, phm::EmLifecycleState::Running, "group");
    const std::string text = lifecycle_diagnostics(session, supervisor);
    // @scenario phm/supervision#Lifecycle diagnostics are readable
    CHECK(text.find("Nexigen/run-42/PHM/ExecutionState") != std::string::npos);
    CHECK(text.find("lifecycle_notifications=1") != std::string::npos);
    // @scenario phm/supervision#Legacy lifecycle service is not reported
    CHECK(text.find("Nexigen/PHM/ExecutionState") == std::string::npos);
}

} // namespace

int main() {
    test_parse_options_edges();
    test_metric_catalogue_and_failures();
    test_telemetry_init_and_helpers();
    test_session_helpers();
    test_telemetry_failure_profiles();
    test_channel_and_sink_failures();
    test_status_snapshot_and_health_listeners();
    test_status_snapshot_process_count_bound();
    test_status_publication_failure_and_degraded_health();
    test_placement_configuration_and_overrides();
    test_run_scoped_claim_channels();
    test_run_loop_idles_without_polling();
    test_lifecycle_failed_escalation_once();
    test_lifecycle_diagnostics();
    std::printf("phmd internal test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

// @scenario phm/observability#Boot errors occur before the logger
// @scenario phm/observability#Control-plane traffic is not duplicated
// @scenario phm/observability#Daemon receives identity and profile
// @scenario phm/observability#Default path follows instance directory
// @scenario phm/observability#Dropped fault records are visible
// @scenario phm/observability#Fallback and explicit override paths
// @scenario phm/observability#Fault counters are split by kind
// @scenario phm/observability#Fault is written durably and mirrored
// @scenario phm/observability#Lifecycle and recovery events are logged
// @scenario phm/observability#No spans are produced
// @scenario phm/observability#Open failure is visible
// @scenario phm/observability#RT setup failure remains fatal
// @scenario phm/observability#Recorder outage keeps supervision running
// @scenario phm/observability#Recovery and watchdog counters advance
// @scenario phm/observability#Replay drains after readiness
// @scenario phm/observability#Security and telemetry counters advance
// @scenario phm/observability#Security event is the only typed event
// @scenario phm/observability#Spool fields round-trip and reject invalid values
// @scenario phm/observability#Supervision and checkpoint counters advance
// @scenario phm/observability#Telemetry workers stay off the RT core
// @scenario phm/observability#Verify mode uses no telemetry

// @scenario phm/identity#A rejected claim is published
// @scenario phm/identity#Schema is announced before the first event
// @scenario phm/identity#Security finding is mirrored to the logging contour
// @scenario phm/identity#Legacy security services are no longer created
// @scenario phm/identity#Publish failure is visible without stopping supervision
