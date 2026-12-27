// Direct unit tests for nexigen-chronod daemon helpers and telemetry edges.
// The daemon translation unit is included under a renamed entry point so its
// internal bootstrap, domain binding and publication helpers are tested
// without spawning a daemon process.
#define main nexigen_chronod_tool_main_entry
#include "../../tools/nexigen-chronod/main.cpp"
#include "../support/metrics_config_drafts.hpp"
#include "../support/chrono_config_drafts.hpp"
#undef main

#include <bit>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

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

std::optional<int> parse_with(std::vector<std::string> args, Options& options) {
    std::vector<char*> pointers;
    pointers.reserve(args.size());
    for (std::string& arg : args) {
        pointers.push_back(arg.data());
    }
    options = parse_args(static_cast<int>(pointers.size()), pointers.data());
    if (options.help) {
        return 0;
    }
    if (!options.valid) {
        return 2;
    }
    return std::nullopt;
}

void write_profile_file(const std::string& path, std::string_view content) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << content;
}

nexigen::chrono::HardwareDomainConfig make_domain(std::string name,
                                                  nexigen::chrono::DeviceAccessMode mode,
                                                  bool simulate, std::string access = {}) {
    auto built = nexigen::chrono::HardwareDomainConfig::Builder{}
                     .set_name(std::move(name))
                     .set_access(std::move(access))
                     .set_mode(mode)
                     .set_simulate(simulate)
                     .build();
    return built ? *built : nexigen::chrono::HardwareDomainConfig{};
}

void test_domain_binding_and_telemetry_helpers() {
    using namespace nexigen;
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string root = "/tmp/opencode/chronod-internal-" + suffix;
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root + "/profile", error);
    const std::string run_id = "chronodinternal" + suffix;
    const std::string log_service = "Nexigen/" + run_id + "/ChronodInternalLog" + suffix;
    const std::string metric_service = "Nexigen/" + run_id + "/ChronodInternalMetric" + suffix;
    write_profile_file(root + "/profile/logging.json",
                       R"({"sinks":{"iceoryx2":{"service_name":")" + log_service + R"("}}})");
    write_profile_file(root + "/profile/metrics.json",
                       R"({"sinks":{"iceoryx2":{"service_name":")" + metric_service + R"("}}})");
    ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);

    chrono::ChronoDaemonDraft config{};
    config.history_path = root + "/history.jsonl";
    config.telemetry_spool_path = root + "/spool.db";
    config.telemetry_spool_max_bytes = 64U * 1024U;
    config.domains.push_back(make_domain("phc_missing", chrono::DeviceAccessMode::PhcCrossTimestamp,
                                         false, "/dev/nexigen-no-such-phc"));
    config.domains.push_back(
        make_domain("register_missing", chrono::DeviceAccessMode::RegisterPair, false));
    for (int i = 0; i < 34; ++i) {
        config.domains.push_back(
            make_domain("sim_" + std::to_string(i), chrono::DeviceAccessMode::RegisterPair, true));
    }

    const auto validated_config = chrono::make_validated_time_base_daemon_config(config);
    CHECK(validated_config.has_value());
    if (!validated_config) {
        ::unsetenv("NEXIGEN_RUN_ID");
        std::filesystem::remove_all(root, error);
        return;
    }

    chronod::TelemetryRuntime telemetry;
    std::string telemetry_error;
    const core::AppId app_id = core::AppId::from_literal("CHRN");
    CHECK(telemetry.start(config, app_id, root + "/profile", telemetry_error));
    CHECK(telemetry.active());

    const std::string segment_name = "/nexigen-chr-internal-" + suffix;
    auto created = chrono::time_base_access::TimeBaseSegment::create(segment_name, 0x4347U);
    CHECK(created.has_value());
    if (!created.has_value()) {
        telemetry.stop();
        ::unsetenv("NEXIGEN_RUN_ID");
        std::filesystem::remove_all(root, error);
        return;
    }
    chrono::time_base_access::TimeBaseSegment segment = std::move(*created);
    chrono::HostClockState clock_state{};
    const chrono::HostClockSource source = chrono::production_host_clock(clock_state);
    chrono::TimeBaseHistoryWriter history{chrono::JsonFileSinkConfig{config.history_path, true}};
    chrono::TimeBasePublisher publisher{segment, config, source, history.sink(), "boot-uuid", 1U};

    DeviceStorage storage{};
    const DeviceBindingCounts bindings =
        bind_declared_devices(publisher, *validated_config, storage, &telemetry);
    CHECK(bindings.failed >= 2U);
    CHECK(bindings.bound > 0U);

    log_initial_telemetry(&telemetry, *validated_config, history, true, bindings, publisher);
    PublishContext context{publisher, segment, history, &telemetry};
    context.log_status_edge(chrono::TimeBaseStatus::Degraded);
    context.log_status_edge(chrono::TimeBaseStatus::Ready);

    auto* const block = segment.block();
    const auto saved_magic = block->magic;
    block->magic = 0U;
    record_published_uncertainty(segment, telemetry);
    block->magic = saved_magic;

    chrono::TimeBaseHistoryWriter bad_history{
        chrono::JsonFileSinkConfig{root + "/missing/history.jsonl", true}};
    finish_daemon(publisher, bad_history, &telemetry);
    finish_daemon(publisher, history, nullptr);

    chrono::ChronoDaemonDraft invalid_config = config;
    invalid_config.main_thread.set_apply_mode(std::bit_cast<runtime::ThreadApplyMode>(
        static_cast<std::underlying_type_t<runtime::ThreadApplyMode>>(99)));
    const auto invalid_validated = chrono::make_validated_time_base_daemon_config(invalid_config);
    CHECK(!invalid_validated.has_value());
    if (!invalid_validated.has_value()) {
        CHECK(invalid_validated.error() == core::ErrorCode::InvalidArgument);
    }

    Options failing_options{};
    std::filesystem::create_directories(root + "/bad-profile", error);
    write_profile_file(root + "/bad-profile/logging.json", R"({"spsc_ring_buffer_capacity":256})");
    failing_options.telemetry_settings = root + "/bad-profile";
    chronod::TelemetryRuntime failed_telemetry;
    CHECK(!open_telemetry(failing_options, *validated_config, app_id, failed_telemetry));

    report_domain_failure(nullptr, config.domains.front(), "missing");
    chrono::ChronoDaemonDraft run_fail_config = config;
    run_fail_config.segment_name = "/nexigen-chr-runfail-" + suffix;
    run_fail_config.history_path = root + "/run-history.jsonl";
    run_fail_config.telemetry_spool_path = root + "/run-spool.db";
    const auto run_fail_validated = chrono::make_validated_time_base_daemon_config(run_fail_config);
    CHECK(run_fail_validated.has_value());
    if (run_fail_validated) {
        CHECK(run_daemon(failing_options, app_id, *run_fail_validated) == 1);
    }

    telemetry.stop();
    ::unsetenv("NEXIGEN_RUN_ID");
    std::filesystem::remove_all(root, error);
}

void test_replay_publisher_notifier_failures_and_args() {
    using namespace nexigen;
    Options parsed;
    CHECK(parse_with({"nexigen-chronod", "--settings", "/tmp/settings.json", "--segment",
                      "/nexigen-x", "--history", "/tmp/h.jsonl", "--app-id", "CHRN",
                      "--telemetry-settings", "/tmp/profile", "--once"},
                     parsed) == std::nullopt);
    CHECK(parsed.once && parsed.segment == "/nexigen-x");
    Options bad;
    CHECK(parse_with({"nexigen-chronod", "--bogus"}, bad) == std::optional<int>{2});

    core::AppId app_id = core::AppId::from_literal("CHRN");
    Options invalid_id;
    invalid_id.app_id = "bad id";
    CHECK(!resolve_app_id(invalid_id, app_id));

    auto node = com::Node::create();
    CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string log_service = "Nexigen/Test/ChronodReplayLog" + suffix;
    const std::string metric_service = "Nexigen/Test/ChronodReplayMetric" + suffix;
    {
        const auto event_name = com::ServiceName::create((log_service + "Event").c_str());
        CHECK(event_name.has_value());
        std::vector<com::EventNotifier> blockers;
        for (int attempt = 0; attempt < 256 && event_name.has_value(); ++attempt) {
            auto created = com::EventNotifier::create(*node, *event_name);
            if (!created.has_value()) {
                break;
            }
            blockers.emplace_back(std::move(*created));
        }
        chronod::SpoolReplayPublisher replay;
        std::string replay_error;
        CHECK(!replay.create(*node, log_service, metric_service, 2U, replay_error));
        CHECK(replay_error == "replay_log_notifier");
    }
    {
        const auto event_name = com::ServiceName::create((metric_service + "Event").c_str());
        CHECK(event_name.has_value());
        std::vector<com::EventNotifier> blockers;
        for (int attempt = 0; attempt < 256 && event_name.has_value(); ++attempt) {
            auto created = com::EventNotifier::create(*node, *event_name);
            if (!created.has_value()) {
                break;
            }
            blockers.emplace_back(std::move(*created));
        }
        chronod::SpoolReplayPublisher replay;
        std::string replay_error;
        const std::string log_service_ok = log_service + "Ok";
        CHECK(!replay.create(*node, log_service_ok, metric_service, 2U, replay_error));
        CHECK(replay_error == "replay_metric_notifier");
    }
    {
        const std::string bad_metric = metric_service + "BadPayload";
        const auto metric_name = com::ServiceName::create(bad_metric.c_str());
        CHECK(metric_name.has_value());
        if (metric_name.has_value()) {
            auto blocker = com::Publisher<int>::create(*node, *metric_name);
            CHECK(blocker.has_value());
            chronod::SpoolReplayPublisher replay;
            std::string replay_error;
            const std::string log_service_ok = log_service + "MetricFail";
            CHECK(!replay.create(*node, log_service_ok, bad_metric, 2U, replay_error));
            CHECK(replay_error == "replay_metric_publisher");
        }
    }
}

struct NullMetricSink {
    nexigen::core::Status on_event(const nexigen::metrics::MetricBatchSnapshot&) noexcept {
        return {};
    }
    nexigen::core::Status flush() noexcept { return {}; }
};

void test_metric_catalogue_registration_failures() {
    using namespace nexigen;
    CHECK(chronod::status_state_name(std::bit_cast<chrono::TimeBaseStatus>(
              static_cast<std::underlying_type_t<chrono::TimeBaseStatus>>(99))) == "Unknown");
    CHECK(chronod::sync_mode_state_name(chrono::SyncMode::PtpSynced) == "PtpSynced");
    CHECK(chronod::sync_mode_state_name(std::bit_cast<chrono::SyncMode>(
              static_cast<std::underlying_type_t<chrono::SyncMode>>(99))) == "Unknown");

    const auto failure_name = [](metrics::MetricProviderDraft config) {
        NullMetricSink sink{};
        metrics::MetricProvider provider{config, sink};
        auto meter = provider.get_meter(chronod::kMeterName, chronod::kMeterVersion);
        if (!meter.has_value()) {
            return std::string("no_meter");
        }
        chronod::MetricCatalogue catalogue{};
        std::string_view failed{};
        CHECK(!catalogue.register_on(**meter, failed));
        return std::string(failed);
    };
    metrics::MetricProviderDraft no_gauges{};
    no_gauges.capacity.max_gauges = 0U;
    CHECK(failure_name(no_gauges) == "chronod.domains_bound");
    metrics::MetricProviderDraft no_histograms{};
    no_histograms.capacity.max_explicit_histograms = 0U;
    CHECK(failure_name(no_histograms) == "chronod.publish_latency_ns");
    metrics::MetricProviderDraft no_states{};
    no_states.capacity.max_states = 0U;
    CHECK(failure_name(no_states) == "chronod.time_base_status");
    metrics::MetricProviderDraft one_state{};
    one_state.capacity.max_states = 1U;
    CHECK(failure_name(one_state) == "chronod.sync_mode");
}

bool make_runtime_profile(const std::string& dir, const std::string& log_service,
                          const std::string& metric_service) {
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    write_profile_file(dir + "/logging.json",
                       R"({"sinks":{"iceoryx2":{"service_name":")" + log_service + R"("}}})");
    write_profile_file(dir + "/metrics.json",
                       R"({"sinks":{"iceoryx2":{"service_name":")" + metric_service + R"("}}})");
    return true;
}

void test_runtime_stage_failures() {
    using namespace nexigen;
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string root = "/tmp/opencode/chronod-stage-" + suffix;
    std::error_code error;
    std::filesystem::remove_all(root, error);
    const core::AppId app_id = core::AppId::from_literal("CHRN");
    const std::string env_run = "chronodstage" + suffix;
    ::setenv("NEXIGEN_RUN_ID", env_run.c_str(), 1);

    // A conflicting metric service layout fails the metric sink start.
    {
        const std::string log_service = "Nexigen/" + env_run + "/ChronodStageLogM" + suffix;
        const std::string metric_service = "Nexigen/" + env_run + "/ChronodStageMetricM" + suffix;
        make_runtime_profile(root + "/profile-m", log_service, metric_service);
        auto node = com::Node::create();
        CHECK(node.has_value());
        std::optional<com::Publisher<int>> blocker;
        if (node.has_value()) {
            const auto name = com::ServiceName::create(metric_service.c_str());
            if (name.has_value()) {
                auto created = com::Publisher<int>::create(*node, *name);
                if (created.has_value()) {
                    blocker.emplace(std::move(*created));
                }
            }
        }
        chrono::ChronoDaemonDraft config{};
        config.telemetry_spool_path = root + "/spool-m.db";
        chronod::TelemetryRuntime runtime;
        std::string failure;
        CHECK(!runtime.start(config, app_id, root + "/profile-m", failure));
        CHECK(failure == "metric_sink_start");
    }

    // A conflicting recorder-status service layout fails the subscriber.
    {
        const std::string tag = "Sub" + suffix;
        const std::string run_id = "chronodstagesub" + suffix;
        const std::string log_service = "Nexigen/" + run_id + "/ChronodStageLogS" + suffix;
        const std::string metric_service = "Nexigen/" + run_id + "/ChronodStageMetricS" + suffix;
        ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
        make_runtime_profile(root + "/profile-s", log_service, metric_service);
        auto node = com::Node::create();
        CHECK(node.has_value());
        std::optional<com::Publisher<int>> blocker;
        if (node.has_value()) {
            const auto status_name =
                com::ServiceName::create(("Nexigen/" + run_id + "/RecorderStatus").c_str());
            if (status_name.has_value()) {
                auto created = com::Publisher<int>::create(*node, *status_name);
                if (created.has_value()) {
                    blocker.emplace(std::move(*created));
                }
            }
        }
        chrono::ChronoDaemonDraft config{};
        config.telemetry_spool_path = root + "/spool-s.db";
        chronod::TelemetryRuntime runtime;
        std::string failure;
        CHECK(!runtime.start(config, app_id, root + "/profile-s", failure));
        CHECK(failure == "recorder_status_subscriber");
        static_cast<void>(tag);
    }

    // Exhausted recorder-status event listeners fail the listener creation.
    {
        const std::string run_id = "chronodstagelist" + suffix;
        const std::string log_service = "Nexigen/" + run_id + "/ChronodStageLogL" + suffix;
        const std::string metric_service = "Nexigen/" + run_id + "/ChronodStageMetricL" + suffix;
        ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
        make_runtime_profile(root + "/profile-l", log_service, metric_service);
        auto node = com::Node::create();
        CHECK(node.has_value());
        std::optional<com::Publisher<recorder::RecorderStatus>> status_publisher;
        std::vector<com::EventListener> listeners;
        if (node.has_value()) {
            const auto status_name =
                com::ServiceName::create(("Nexigen/" + run_id + "/RecorderStatus").c_str());
            const auto event_name =
                com::ServiceName::create(("Nexigen/" + run_id + "/RecorderStatusEvent").c_str());
            if (status_name.has_value() && event_name.has_value()) {
                com::PublishSubscribeOptions options{};
                options.max_subscribers = 16U;
                options.history_size = 1U;
                auto created =
                    com::Publisher<recorder::RecorderStatus>::create(*node, *status_name, options);
                if (created.has_value()) {
                    status_publisher.emplace(std::move(*created));
                }
                for (int attempt = 0; attempt < 256; ++attempt) {
                    auto listener = com::EventListener::create(*node, *event_name);
                    if (!listener.has_value()) {
                        break;
                    }
                    listeners.emplace_back(std::move(*listener));
                }
            }
        }
        chrono::ChronoDaemonDraft config{};
        config.telemetry_spool_path = root + "/spool-l.db";
        chronod::TelemetryRuntime runtime;
        std::string failure;
        CHECK(!runtime.start(config, app_id, root + "/profile-l", failure));
        CHECK(failure == "recorder_status_listener");
    }
    ::unsetenv("NEXIGEN_RUN_ID");
    std::filesystem::remove_all(root, error);
}

void test_telemetry_config_stage_failures() {
    using namespace nexigen;
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string root = "/tmp/opencode/chronod-config-stage-" + suffix;
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    const core::AppId app_id = core::AppId::from_literal("CHRN");

    const char* const saved_run = std::getenv("NEXIGEN_RUN_ID");
    const std::string previous_run = saved_run != nullptr ? saved_run : std::string{};
    const bool had_run = saved_run != nullptr;
    const char* const saved_instance = std::getenv("NEXIGEN_INSTANCE_DIR");
    const std::string previous_instance =
        saved_instance != nullptr ? saved_instance : std::string{};
    const bool had_instance = saved_instance != nullptr;

    // Invalid run scope is rejected before any setting or transport is opened.
    {
        ::setenv("NEXIGEN_RUN_ID", "bad run id", 1);
        chrono::ChronoDaemonDraft config{};
        chronod::TelemetryRuntime runtime;
        std::string failure;
        CHECK(!runtime.start(config, app_id, "", failure));
        CHECK(failure == "invalid NEXIGEN_RUN_ID");
    }

    // Trailing instance-directory slashes collapse before the spool suffix.
    {
        ::setenv("NEXIGEN_INSTANCE_DIR", (root + "///").c_str(), 1);
        CHECK(chronod::resolve_spool_path_value("") == root + "/telemetry-spool");
    }

    // A metrics sink service outside the active run scope fails configuration.
    {
        const std::string run_id = "chronodbadms" + suffix;
        ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
        const std::string profile = root + "/profile-bad-metric-sink";
        make_runtime_profile(profile, "Nexigen/" + run_id + "/Log", "Nexigen/other/Metrics");
        chrono::ChronoDaemonDraft config{};
        config.telemetry_spool_path = root + "/spool-bad-sink.db";
        chronod::TelemetryRuntime runtime;
        std::string failure;
        CHECK(!runtime.start(config, app_id, profile, failure));
        CHECK(failure == "metric_sink_config");
    }

    // An out-of-range provider capacity fails before the transport opens.
    {
        const std::string run_id = "chronodbadmp" + suffix;
        ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
        const std::string profile = root + "/profile-bad-provider";
        const std::string metric_service = "Nexigen/" + run_id + "/Metrics";
        make_runtime_profile(profile, "Nexigen/" + run_id + "/Log", metric_service);
        write_profile_file(profile + "/metrics.json",
                           R"({"max_statistics":70000,"sinks":{"iceoryx2":{"service_name":")" +
                               metric_service + R"("}}})");
        chrono::ChronoDaemonDraft config{};
        config.telemetry_spool_path = root + "/spool-bad-provider.db";
        chronod::TelemetryRuntime runtime;
        std::string failure;
        CHECK(!runtime.start(config, app_id, profile, failure));
        CHECK(failure == "metric_provider_config");
    }

    // An invalid logger service fails validated settings application.
    {
        const std::string run_id = "chronodbadlog" + suffix;
        ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
        const std::string profile = root + "/profile-bad-log";
        make_runtime_profile(profile, "Nexigen/other/Log", "Nexigen/" + run_id + "/Metrics");
        chrono::ChronoDaemonDraft config{};
        config.telemetry_spool_path = root + "/spool-bad-log.db";
        chronod::TelemetryRuntime runtime;
        std::string failure;
        CHECK(!runtime.start(config, app_id, profile, failure));
        CHECK(failure == "logging_apply_settings");
    }

    // Malformed profile files fall back to best-effort defaults with warnings.
    {
        const std::string run_id = "chronodbadjson" + suffix;
        ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
        const std::string profile = root + "/profile-bad-json";
        std::filesystem::create_directories(profile, error);
        write_profile_file(profile + "/logging.json", "{not json");
        write_profile_file(profile + "/metrics.json", "{not json");
        chrono::ChronoDaemonDraft config{};
        config.telemetry_spool_path = root + "/spool-bad-json.db";
        chronod::TelemetryRuntime runtime;
        std::string failure;
        CHECK(runtime.start(config, app_id, profile, failure));
        runtime.stop();
    }

    // Zero meter capacity fails meter acquisition before sink start.
    {
        const std::string run_id = "chronodnomtr" + suffix;
        ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
        const std::string profile = root + "/profile-no-meters";
        std::filesystem::create_directories(profile, error);
        write_profile_file(profile + "/metrics.json", R"({"max_meters":0})");
        chrono::ChronoDaemonDraft config{};
        config.telemetry_spool_path = root + "/spool-no-meters.db";
        chronod::TelemetryRuntime runtime;
        std::string failure;
        CHECK(!runtime.start(config, app_id, profile, failure));
        CHECK(failure == "metric_meter chronod/1.0.0");
    }

    // Missing gauge capacity fails catalogue registration naming the instrument.
    {
        const std::string run_id = "chronodnogauge" + suffix;
        ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
        const std::string profile = root + "/profile-no-gauges";
        std::filesystem::create_directories(profile, error);
        write_profile_file(profile + "/metrics.json", R"({"max_gauges":0})");
        chrono::ChronoDaemonDraft config{};
        config.telemetry_spool_path = root + "/spool-no-gauges.db";
        chronod::TelemetryRuntime runtime;
        std::string failure;
        CHECK(!runtime.start(config, app_id, profile, failure));
        CHECK(failure == "metric chronod.domains_bound");
    }

    // A failed spool open degrades telemetry without failing daemon startup.
    {
        const std::string run_id = "chronodnospool" + suffix;
        ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
        const std::string profile = root + "/profile-no-spool";
        make_runtime_profile(profile, "Nexigen/" + run_id + "/Log",
                             "Nexigen/" + run_id + "/Metrics");
        chrono::ChronoDaemonDraft config{};
        config.telemetry_spool_path = root + "/missing-subdir/spool.db";
        chrono::ChronoDaemonDraft validation_source = config;
        const auto validated = chrono::make_validated_time_base_daemon_config(validation_source);
        CHECK(validated.has_value());
        if (validated) {
            chronod::TelemetryRuntime runtime;
            std::string failure;
            CHECK(runtime.start(*validated, app_id, profile, failure));
            CHECK(runtime.active());
            runtime.publish_tick();
            runtime.stop();
        }
    }

    if (had_run) {
        ::setenv("NEXIGEN_RUN_ID", previous_run.c_str(), 1);
    } else {
        ::unsetenv("NEXIGEN_RUN_ID");
    }
    if (had_instance) {
        ::setenv("NEXIGEN_INSTANCE_DIR", previous_instance.c_str(), 1);
    } else {
        ::unsetenv("NEXIGEN_INSTANCE_DIR");
    }
    std::filesystem::remove_all(root, error);
}

void test_daemon_placement_and_reporting() {
    using namespace nexigen;
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const char* saved_env = std::getenv("NEXIGEN_BACKGROUND_CPUS");
    const std::string previous_env = saved_env != nullptr ? saved_env : std::string{};
    const bool had_env = saved_env != nullptr;

    runtime::CpuSet main_cpus{};
    CHECK(main_cpus.add(1).has_value());
    runtime::ThreadSpec main_spec{};
    main_spec.set_cpus(main_cpus);
    runtime::ThreadSpec bg_spec{};
    CHECK(bg_spec.set_name("chronod-bg").has_value());

    // @scenario tools/rootfg-daemon-runtime#Exported environment pool applies to workers
    ::setenv("NEXIGEN_BACKGROUND_CPUS", "[2,3]", 1);
    runtime::CpuSet resolved{};
    bool env_invalid = false;
    runtime::ThreadSpec resolved_bg =
        tools::daemon_placement::resolve_background_spec(bg_spec, main_spec, resolved, env_invalid);
    CHECK(!env_invalid);
    CHECK(resolved == runtime::CpuSet::from_core_mask(0b1100ULL));
    CHECK(resolved_bg.cpus() == resolved);
    CHECK(resolved_bg.name() == "chronod-bg");

    // @scenario tools/rootfg-daemon-runtime#Background thread spec wins over environment pool
    runtime::CpuSet bg_cpus{};
    CHECK(bg_cpus.add(8).has_value());
    bg_spec.set_cpus(bg_cpus);
    resolved_bg =
        tools::daemon_placement::resolve_background_spec(bg_spec, main_spec, resolved, env_invalid);
    CHECK(resolved == bg_cpus);

    // @scenario tools/rootfg-daemon-runtime#Malformed environment pool is ignored visibly
    bg_spec.set_cpus(runtime::CpuSet{});
    ::setenv("NEXIGEN_BACKGROUND_CPUS", "[1,1]", 1);
    static_cast<void>(tools::daemon_placement::resolve_background_spec(bg_spec, main_spec, resolved,
                                                                       env_invalid));
    CHECK(env_invalid);
    ::setenv("NEXIGEN_BACKGROUND_CPUS", "[2000]", 1);
    static_cast<void>(tools::daemon_placement::resolve_background_spec(bg_spec, main_spec, resolved,
                                                                       env_invalid));
    CHECK(env_invalid);
    ::setenv("NEXIGEN_BACKGROUND_CPUS", "not-json", 1);
    static_cast<void>(tools::daemon_placement::resolve_background_spec(bg_spec, main_spec, resolved,
                                                                       env_invalid));
    CHECK(env_invalid);

    // @scenario tools/rootfg-daemon-runtime#RT core is excluded from implicit worker placement
    ::unsetenv("NEXIGEN_BACKGROUND_CPUS");
    std::uint64_t available = 0U;
    CHECK(runtime::affinity::self_affinity(available).has_value());
    main_spec.set_cpus(runtime::CpuSet::from_core_mask(available));
    resolved_bg =
        tools::daemon_placement::resolve_background_spec(bg_spec, main_spec, resolved, env_invalid);
    CHECK(!env_invalid);
    CHECK(resolved.empty());
    CHECK(!resolved_bg.cpus().contains(0U) || (available & 1ULL) == 0ULL);

    // @scenario tools/rootfg-daemon-runtime#Inherited baseline is the final fallback
    main_spec = runtime::ThreadSpec{};
    resolved_bg =
        tools::daemon_placement::resolve_background_spec(bg_spec, main_spec, resolved, env_invalid);
    CHECK(!env_invalid);
    CHECK(resolved == runtime::CpuSet::from_core_mask(available));
    CHECK(resolved_bg.cpus() == resolved);

    if (had_env) {
        ::setenv("NEXIGEN_BACKGROUND_CPUS", previous_env.c_str(), 1);
    } else {
        ::unsetenv("NEXIGEN_BACKGROUND_CPUS");
    }

    // @scenario tools/rootfg-daemon-runtime#Best-effort failure is inspected and visible
    chrono::ChronoDaemonDraft best_effort{};
    best_effort.lock_memory = false;
    runtime::CpuSet impossible{};
    CHECK(impossible.add(999).has_value());
    best_effort.main_thread.set_cpus(impossible);
    best_effort.main_thread.set_apply_mode(runtime::ThreadApplyMode::BestEffort);
    chrono::DaemonRuntimeReport report{};
    CHECK(apply_runtime_or_report(best_effort, nullptr, report));
    CHECK((report.thread.requested() & runtime::ThreadApplyReport::affinity_mask) != 0U);
    CHECK((report.thread.failed() & runtime::ThreadApplyReport::affinity_mask) != 0U);
    CHECK(report.thread.first_error() != core::ErrorCode::Ok);
    CHECK(!report.memory_locked);
    const std::string warning = tools::daemon_placement::thread_spec_warning_line(report.thread);
    CHECK(warning.find("event=thread_spec_warning thread=main") != std::string::npos);
    for (const char* field : {"requested=", "applied=", "failed=", "rollback_failed=",
                              "first_error=", "rt_sched_applied=", "rt_sched_failed="}) {
        CHECK(warning.find(field) != std::string::npos);
    }

    // @scenario tools/rootfg-daemon-runtime#Disabled memory lock skips mlockall
    // @scenario tools/rootfg-daemon-runtime#Required failure is logged as an error
    chrono::ChronoDaemonDraft required = best_effort;
    required.main_thread.set_apply_mode(runtime::ThreadApplyMode::Required);
    required.segment_name = "/nexigen-chronod-noblock-" + suffix;
    required.history_path = "/tmp/opencode/chronod-noblock-" + suffix + ".jsonl";
    const auto required_validated = chrono::make_validated_time_base_daemon_config(required);
    CHECK(required_validated.has_value());
    Options once{};
    once.once = true;
    const core::AppId app_id = core::AppId::from_literal("CHRN");
    if (required_validated) {
        CHECK(run_daemon(once, app_id, *required_validated) == 1);
    }
    CHECK(!chrono::time_base_access::TimeBaseSegment::attach(required.segment_name).has_value());
    static_cast<void>(::unlink(required.history_path.c_str()));
}

void test_config_load_error_and_runtime_profile_failure() {
    using namespace nexigen;
    // @scenario chrono/config-api#Chronod loads validated daemon config
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string valid_path = "/tmp/opencode/chronod-valid-" + suffix + ".json";
    write_profile_file(valid_path, R"({"segment_name":"/nexigen-chronod-validated","domains":[]})");
    Options valid_options{};
    valid_options.settings = valid_path;
    const auto loaded = load_validated_config(valid_options);
    CHECK(loaded.has_value());
    if (loaded) {
        CHECK(loaded->segment_name() == "/nexigen-chronod-validated");
        CHECK(loaded->domains().empty());
    }
    const std::string invalid_path = "/tmp/opencode/chronod-invalid-" + suffix + ".json";
    write_profile_file(invalid_path, R"({"publish_interval_ns":0})");
    Options invalid_options{};
    invalid_options.settings = invalid_path;
    const auto rejected = load_validated_config(invalid_options);
    CHECK(!rejected.has_value());
    CHECK(rejected.error() == core::ErrorCode::InvalidArgument);
    ::unlink(valid_path.c_str());
    ::unlink(invalid_path.c_str());

    Options options;
    options.settings = "/tmp/opencode/chronod-no-such-settings.json";
    const auto missing = load_validated_config(options);
    CHECK(!missing.has_value());
    CHECK(missing.error() == core::ErrorCode::NotFound);

    // Telemetry start consumes only validated configs; invalid specs fail in
    // the builder/factory before a runtime can be started.
    chrono::ChronoDaemonDraft invalid_raw{};
    invalid_raw.publish_interval = std::chrono::nanoseconds{0};
    const auto invalid_validated = chrono::make_validated_time_base_daemon_config(invalid_raw);
    CHECK(!invalid_validated.has_value());
    if (!invalid_validated.has_value()) {
        CHECK(invalid_validated.error() == core::ErrorCode::InvalidArgument);
    }
}

} // namespace

int main() {
    test_domain_binding_and_telemetry_helpers();
    test_replay_publisher_notifier_failures_and_args();
    test_config_load_error_and_runtime_profile_failure();
    test_daemon_placement_and_reporting();
    test_metric_catalogue_registration_failures();
    test_runtime_stage_failures();
    test_telemetry_config_stage_failures();
    std::printf("chronod internal tests: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
