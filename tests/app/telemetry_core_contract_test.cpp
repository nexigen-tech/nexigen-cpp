#include "telemetry_core_test_support.hpp"

#include <nexigen/logging/null_logger.hpp>

void test_infrastructure_background_pool() {
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
    int first_cpu = -1;
    for (int cpu = 0; cpu < CPU_SETSIZE && first_cpu < 0; ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            first_cpu = cpu;
        }
    }
    NX_CHECK(first_cpu >= 0);
    if (first_cpu < 0) {
        return;
    }

    const std::string directory = unique_path("app-background-pool");
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    NX_CHECK(!error);

    auto settings = test_settings();
    settings = settings.with_app_name("background-pool");
    configure_file_telemetry_settings(settings, directory);
    settings = settings.with_background_cpus(nexigen::runtime::CpuSet::from_core_mask(
        std::uint64_t{1} << static_cast<std::uint32_t>(first_cpu)));

    auto infra = make_test_infra<BackgroundPoolPolicy>();
    NX_CHECK(infra != nullptr);
    if (!infra) {
        std::filesystem::remove_all(directory, error);
        return;
    }

    // Every background thread — logger writer, metrics harvester, tracing
    // worker, and signal watcher — inherits the pool; the run thread does not.
    const std::vector<pid_t> before = task_ids();
    NX_CHECK(infra->initialize(settings).has_value());
    cpu_set_t expected;
    CPU_ZERO(&expected);
    CPU_SET(static_cast<std::size_t>(first_cpu), &expected);
    // @scenario app/runtime#Every background thread inherits the pool
    // @scenario app/settings#Explicit pool is applied to the watcher
    NX_CHECK(count_fresh_tasks_with_affinity(before, expected) >= 4U);
    // @scenario app/runtime#Background threads stay on the time-sharing scheduler
    NX_CHECK(count_fresh_tasks_with_scheduler(before, SCHED_OTHER) >= 4U);
    cpu_set_t run_thread_after;
    CPU_ZERO(&run_thread_after);
    NX_CHECK(::sched_getaffinity(0, sizeof(run_thread_after), &run_thread_after) == 0);
    // @scenario app/runtime#The run thread is unaffected
    NX_CHECK(CPU_EQUAL(&allowed, &run_thread_after) != 0);
    NX_CHECK(infra->shutdown().has_value());

    // An empty pool requests no placement: every background thread keeps the
    // process's inherited affinity. TelemetryCore is one-shot after shutdown,
    // so a fresh instance hosts the second scenario.
    settings = settings.with_background_cpus(nexigen::runtime::CpuSet{});
    auto empty_infra = make_test_infra<BackgroundPoolPolicy>();
    NX_CHECK(empty_infra != nullptr);
    if (!empty_infra) {
        std::filesystem::remove_all(directory, error);
        return;
    }
    const std::vector<pid_t> before_empty = task_ids();
    NX_CHECK(empty_infra->initialize(settings).has_value());
    // @scenario app/runtime#Empty pool requests no placement
    // @scenario app/settings#Empty pool preserves inheritance
    NX_CHECK(count_fresh_tasks_with_affinity(before_empty, allowed) >= 4U);
    NX_CHECK(empty_infra->shutdown().has_value());

    std::filesystem::remove_all(directory, error);
}

void test_infrastructure_initialization_order() {
    OrderingPolicy::calls.clear();
    auto app = make_test_infra<OrderingPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());
    // @scenario app/application#Logger is ready before providers start
    NX_CHECK((OrderingPolicy::calls ==
              std::vector<std::string>{"logger", "metrics_sink", "trace_sink"}));
    NX_CHECK(app->shutdown().has_value());

    OrderingPolicy::calls.clear();
    auto missing = make_test_infra<OrderingPolicy>();
    NX_CHECK(missing != nullptr);
    if (!missing) {
        return;
    }
    app::Settings settings = settings_with_chrono_segment("/nexigen-timebase-missing-order");
    const core::Status failed = missing->initialize(settings);
    // @scenario app/application#Missing time base fails initialization
    NX_CHECK(!failed.has_value());
    NX_CHECK(OrderingPolicy::calls.empty());
    NX_CHECK(missing->shutdown().has_value());
}

void test_infrastructure_diagnostics_binding() {
    g_log_lines.clear();
    auto app = make_test_infra<TestPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());
    std::size_t chrono_index = std::string::npos;
    std::size_t metrics_index = std::string::npos;
    std::size_t tracing_index = std::string::npos;
    for (std::size_t i = 0; i < g_log_lines.size(); ++i) {
        if (g_log_lines[i].find("chrono started") != std::string::npos) {
            chrono_index = i;
        }
        if (g_log_lines[i].find("metrics started") != std::string::npos) {
            metrics_index = i;
        }
        if (g_log_lines[i].find("tracing started") != std::string::npos) {
            tracing_index = i;
        }
    }
    // @scenario app/application#Diagnostics are bound before providers start
    NX_CHECK(chrono_index != std::string::npos);
    NX_CHECK(metrics_index != std::string::npos);
    NX_CHECK(tracing_index != std::string::npos);
    NX_CHECK(chrono_index < metrics_index);
    NX_CHECK(metrics_index < tracing_index);
    NX_CHECK(app->shutdown().has_value());
}

void test_infrastructure_trace_failure_rollback() {
    TrackingLogger::destroyed = 0;
    TrackingMetricSink::destroyed = 0;
    sigset_t before{};
    NX_CHECK(::pthread_sigmask(SIG_BLOCK, nullptr, &before) == 0);
    auto failing = make_test_infra<RollbackTrackingPolicy>();
    NX_CHECK(failing != nullptr);
    if (!failing) {
        return;
    }
    // @scenario app/application#Failure rolls back partial initialization
    const core::Status status = failing->initialize(test_settings());
    NX_CHECK(!status.has_value());
    if (!status.has_value()) {
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(TrackingLogger::destroyed == 1);
    NX_CHECK(TrackingMetricSink::destroyed == 1);
    sigset_t after{};
    NX_CHECK(::pthread_sigmask(SIG_BLOCK, nullptr, &after) == 0);
    NX_CHECK(::sigismember(&before, SIGINT) == ::sigismember(&after, SIGINT));
    NX_CHECK(::sigismember(&before, SIGTERM) == ::sigismember(&after, SIGTERM));
    NX_CHECK(::sigismember(&before, SIGHUP) == ::sigismember(&after, SIGHUP));
    auto next = make_test_infra<TestPolicy>();
    NX_CHECK(next != nullptr);
    if (next) {
        NX_CHECK(next->initialize(test_settings()).has_value());
        NX_CHECK(next->shutdown().has_value());
    }
}

void test_infrastructure_signal_mask_workers() {
    const std::string directory = unique_path("app-signal-mask-workers");
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    NX_CHECK(!error);
    auto settings = test_settings();
    settings = settings.with_app_name("signal-mask-workers");
    configure_file_telemetry_settings(settings, directory);
    auto infra = make_test_infra<BackgroundPoolPolicy>();
    NX_CHECK(infra != nullptr);
    if (!infra) {
        std::filesystem::remove_all(directory, error);
        return;
    }
    const std::vector<pid_t> before = task_ids();
    NX_CHECK(infra->initialize(settings).has_value());
    const std::uint64_t int_term_mask = (1ULL << (SIGINT - 1)) | (1ULL << (SIGTERM - 1));
    const std::uint64_t hup_mask = 1ULL << (SIGHUP - 1);
    // @scenario app/application#Workers inherit the blocked mask
    NX_CHECK(count_fresh_tasks_blocking(before, int_term_mask) >= 4U);
    // @scenario app/application#Workers inherit the SIGHUP mask
    NX_CHECK(count_fresh_tasks_blocking(before, hup_mask) >= 4U);
    NX_CHECK(infra->shutdown().has_value());
    std::filesystem::remove_all(directory, error);
}

void test_infrastructure_chrono_handle_lifetime() {
    // @scenario app/application#Chrono access requires successful initialization
    NX_CHECK(!chrono::TimeBaseClock::attached());
    auto app = make_test_infra<TestPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    app::Settings settings = test_settings();
    settings = settings.with_chrono(
        settings.chrono().with_required_domains({chrono::k_host_counter_domain_id}));
    NX_CHECK(app->initialize(settings).has_value());
    NX_CHECK(chrono::TimeBaseClock::attached());
    auto& handle = app->chrono();
    const auto now = chrono::Timestamp::now();
    NX_CHECK(now.has_value());
    if (now) {
        NX_CHECK(handle.on_tick(now->nanoseconds()) != chrono::ClientState::Lost);
    }
    // @scenario app/application#Chrono access exposes the clock service
    NX_CHECK(handle.status() == chrono::TimeBaseStatus::Ready);
    NX_CHECK(handle.coefficient(chrono::k_monotonic_raw_domain_id) != nullptr);
    NX_CHECK(handle.coefficient(chrono::k_host_counter_domain_id) != nullptr);
    NX_CHECK(app->shutdown().has_value());
    NX_CHECK(!chrono::TimeBaseClock::attached());
}

void test_infrastructure_factory_contract() {
    auto created = app::make_telemetry_core<TestPolicy, 64, 4>();
    // @scenario app/application#Factory returns heap ownership
    NX_CHECK(created.has_value());
    NX_CHECK(created.has_value() && *created != nullptr);
    if (!created.has_value() || *created == nullptr) {
        return;
    }
    NX_CHECK((*created)->initialize(test_settings()).has_value());
    NX_CHECK((*created)->shutdown().has_value());
}

void test_infrastructure_allocation_failure_contract() {
    const std::string source =
        read_source_file("include/nexigen/app/detail/telemetry_core_impl.hpp");
    // @scenario app/application#Allocation failure is a status
    NX_CHECK(source.contains("Type* const raw = new (std::nothrow) Type{};"));
    NX_CHECK(source.contains("new (std::nothrow) detail::TelemetryCoreImpl<Policy, "
                             "TracerCapacity, TracerThreads>{}"));
    NX_CHECK(source.contains("delete raw;"));
    NX_CHECK(source.contains("return std::unexpected(core::ErrorCode::SystemError);"));
    NX_CHECK(source.contains("make_telemetry_core() noexcept {"));
}

void test_infrastructure_component_lifetime() {
    TrackingLogger::destroyed = 0;
    TrackingMetricSink::destroyed = 0;
    TrackingTraceSink::destroyed = 0;
    auto app = make_test_infra<ComponentTrackingPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());
    NX_CHECK(app->shutdown().has_value());
    // @scenario app/application#Components outlive the providers
    NX_CHECK(TrackingLogger::destroyed == 0);
    NX_CHECK(TrackingMetricSink::destroyed == 0);
    NX_CHECK(TrackingTraceSink::destroyed == 0);
    app.reset();
    NX_CHECK(TrackingLogger::destroyed == 1);
    NX_CHECK(TrackingMetricSink::destroyed == 1);
    NX_CHECK(TrackingTraceSink::destroyed == 1);
}

void test_infrastructure_policy_identity() {
    IdentityCapturePolicy::logger_name.clear();
    IdentityCapturePolicy::metrics_name.clear();
    IdentityCapturePolicy::trace_name.clear();
    auto app = make_test_infra<IdentityCapturePolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    app::Settings settings = test_settings();
    settings = settings.with_app_name("named-app");
    NX_CHECK(app->initialize(settings).has_value());
    // @scenario app/application#Logger and sinks receive the application name
    NX_CHECK(IdentityCapturePolicy::logger_name == "named-app");
    NX_CHECK(IdentityCapturePolicy::metrics_name == "named-app");
    NX_CHECK(IdentityCapturePolicy::trace_name == "named-app");
    NX_CHECK(app->shutdown().has_value());
}

void test_infrastructure_metric_creation() {
    CapturingMetricSink::count = 0U;
    auto app = make_test_infra<CapturingMetricPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());
    const auto meter = app->meter("sim", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter.has_value()) {
        return;
    }
    const auto counter = (*meter)
                             ->create_counter<metrics::ConcurrencyPolicy::SingleThreaded,
                                              metrics::AccessPolicy::Readable>("ticks");
    NX_CHECK(counter.has_value());
    if (!counter.has_value()) {
        return;
    }
    (*counter)->inc();
    (*counter)->inc();
    const auto provider = app->metrics();
    NX_CHECK(provider.has_value());
    if (!provider.has_value()) {
        return;
    }
    // @scenario app/application#Metrics access exposes the provider
    NX_CHECK((*provider)->collect_now().has_value());
    const MetricRecord* found = nullptr;
    for (std::uint32_t i = 0U; i < CapturingMetricSink::count; ++i) {
        const MetricRecord& record = CapturingMetricSink::records[i];
        if (nexigen::metrics::detail::view_name(record.identity.meter_name) == "sim" &&
            nexigen::metrics::detail::view_name(record.identity.metric_name) == "ticks") {
            found = &record;
        }
    }
    // @scenario app/application#Metric creation goes through the infrastructure
    NX_CHECK(found != nullptr);
    if (found != nullptr) {
        NX_CHECK(found->kind == MetricKind::Counter);
        NX_CHECK(found->scalar.counter == 2U);
    }
    NX_CHECK(app->shutdown().has_value());
}

void test_infrastructure_lifetime_documentation() {
    const std::string meter_header = read_source_file("include/nexigen/metrics/meter.hpp");
    const std::string core_header = read_source_file("include/nexigen/app/telemetry_core.hpp");
    // @scenario app/application#Handles do not survive the infrastructure
    NX_CHECK(meter_header.find("destroyed is a lifetime violation.") != std::string::npos);
    NX_CHECK(core_header.find("handles stay valid until the `TelemetryCore`") != std::string::npos);
    NX_CHECK(core_header.find("object is destroyed.") != std::string::npos);
}

void test_application_lifecycle_example_source() {
    const std::string source = read_source_file("examples/app/ex_app_lifecycle.cpp");
    const std::string cmake = read_source_file("examples/app/CMakeLists.txt");
    // @scenario app/application#Example exercises logging, metrics and tracing
    NX_CHECK(source_contains_all(source, {"(*infra->logger())->info(\"infrastructure ready\")",
                                          "infra->meter(\"demo\", \"1.0\")", "create_counter",
                                          "(*ticks)->inc()", "infra->tracer_for(\"demo.loop\")",
                                          "start_span(\"loop\"", "span.set_attribute", "span.end()",
                                          "infra->chrono().on_tick", "return 0;"}));
    NX_CHECK(cmake.find("nexigen_add_example(ex_app_lifecycle ex_app_lifecycle.cpp "
                        "nexigen::app)") != std::string::npos);

    // @scenario app/application#Example uses a direct main flow
    NX_CHECK(source_contains_all(source, {"int main()", "struct SimplePolicy", "using Logger",
                                          "using MetricsSink", "using TraceSink"}));
    NX_CHECK(source.find("Application<") == std::string::npos);
    NX_CHECK(source.find("load_app_settings") == std::string::npos);
    NX_CHECK(source.find("parse_command_line") == std::string::npos);

    // @scenario app/application#Example stops and flushes
    NX_CHECK(source_contains_all(source, {"if (count == 3) {",
                                          "infra->request_stop(app::StopReason::Requested);",
                                          "if (reason != app::StopReason::Requested)",
                                          "if (!infra->shutdown().has_value())", "return 0;"}));

    // @scenario app/application#Example reports failures
    NX_CHECK(source_contains_all(source, {"int fail(std::string_view message)",
                                          "std::fprintf(stderr,", "if (!created.has_value())",
                                          "if (!infra->initialize(settings).has_value())",
                                          "if (!infra->shutdown().has_value())", "return 1;"}));
}

void test_cli_settings_example_source() {
    const std::string source = read_source_file("examples/app/ex_app_cli_settings.cpp");
    const std::string cmake = read_source_file("examples/app/CMakeLists.txt");

    // @scenario app/application#Inputs are prepared before parsing
    NX_CHECK(source_contains_all(
        source,
        {"prepare_directories() || !prepare_settings(fail_demo)", "prepare_directories",
         "prepare_settings", "create_directories(std::filesystem::path(kLocalSettingsDir)",
         "kLocalSettingsDir = \"./nexigen-example-settings\"",
         "kOutputDir = \"./nexigen-example-output\"", "\"logging.json\"", "\"metrics.json\"",
         "\"tracing.json\"", "\"chrono.json\"", "\"collect_interval_ns\": 1000000000",
         "if (!has_directory_option(args))", "args.emplace_back(\"--settings\");",
         "args.emplace_back(kLocalSettingsDir);", "app::parse_command_line"}));
    NX_CHECK(source.find("--global-settings") == std::string::npos);

    // @scenario app/application#Existing output directory is cleared
    NX_CHECK(source_contains_all(
        source, {"std::filesystem::remove_all(std::filesystem::path(kOutputDir), ec)",
                 "create_directories(std::filesystem::path(kOutputDir), ec)"}));

    // @scenario app/application#Command-line options drive initialization
    NX_CHECK(source_contains_all(
        source, {"const bool fail_demo = strip_token(args, \"--fail-demo\");",
                 "has_directory_option(args)", "app::parse_command_line", "options = *parsed;",
                 "app::load_app_settings(options, loaded)", "infra->initialize(loaded)"}));

    // @scenario app/application#Help prints usage without initializing
    NX_CHECK(source_contains_all(
        source, {"if (options.help) {", "const std::string_view usage = app::command_line_usage();",
                 "static_cast<void>(std::fwrite(usage.data(), 1, usage.size(), stdout));",
                 "return 0;", "if (early_exit.has_value()) {"}));
    NX_CHECK(cmake.find("add_test(NAME ex_app_cli_settings_help COMMAND "
                        "ex_app_cli_settings --help)") != std::string::npos);

    // @scenario app/application#All four artifact kinds are written
    NX_CHECK(source_contains_all(source,
                                 {"kLogPath = \"./nexigen-example-output/app.jsonl\"",
                                  "kMetricsPath = \"./nexigen-example-output/metrics.jsonl\"",
                                  "kTracesPath = \"./nexigen-example-output/traces.jsonl\"",
                                  "\"path\": \"./nexigen-example-output/chrono.jsonl\"",
                                  "using Sink = chrono::JsonFileSink;",
                                  "{std::string_view(\"chrono.json\"), kChronoSettings}",
                                  "artifact_present(kLogPath)", "count_lines(kMetricsPath",
                                  "count_trace_ids(kTracesPath", "scan_trace_shape(kTracesPath"}));

    // @scenario app/application#Periodic collection runs every second
    const std::string interval = "\"collect_interval_ns\": 1000000000";
    NX_CHECK(source.find(interval) != std::string::npos);
    NX_CHECK(source.find(interval) != source.rfind(interval));
    NX_CHECK(
        source_contains_all(source, {"kMinMetricBatches = 10", "metric_batches < kMinMetricBatches",
                                     "kRunDuration{15}", "verify_artifacts"}));

    // @scenario app/application#Several traces with nested spans
    NX_CHECK(source_contains_all(source,
                                 {"start_span(\"startup\"", "start_span(\"create-instruments\"",
                                  "start_span(\"tick-loop\"", "start_span(\"tick-batch\"",
                                  "tracing::SpanKind::Producer", "tracing::SpanKind::Consumer",
                                  "set_attribute(\"batch\"", "start_span(\"shutdown\"",
                                  "kMinTraceIds = 3", "kMinParentEdges = 1", "kMinSpanKinds = 2",
                                  "count_trace_ids(kTracesPath", "scan_trace_shape(kTracesPath"}));

    // @scenario app/application#Trace shape is self-verified
    NX_CHECK(source_contains_all(
        source,
        {"if (trace_ids < kMinTraceIds) {", "print_error(\"too few distinct trace ids: \"",
         "if (parent_edges < kMinParentEdges) {", "print_error(\"no parent-child span edges in \"",
         "if (span_kinds < kMinSpanKinds) {", "print_error(\"too few span kinds: \"",
         "if (!verify_artifacts(counts)) {", "return 1;"}));

    // @scenario app/application#Run is bounded
    NX_CHECK(source_contains_all(source, {"constexpr std::chrono::seconds kRunDuration{15};",
                                          "const auto deadline = start + kRunDuration;",
                                          "while (std::chrono::steady_clock::now() < deadline)",
                                          "std::chrono::steady_clock::now() < batch_deadline",
                                          "return 0;"}));

    // @scenario app/application#Failures are reported
    NX_CHECK(source_contains_all(
        source, {"int fail(std::string_view message)", "int fail_status(std::string_view action,",
                 "print_error(", "if (!prepare_directories() || !prepare_settings(fail_demo))",
                 "if (!parsed.has_value()) {", "if (!loaded_status) {", "if (!initialized) {",
                 "if (!shutdown_status) {", "return 1;", "return 2;"}));

    // @scenario app/application#Failure demo exercises a real failure path
    NX_CHECK(source_contains_all(
        source, {"const bool fail_demo = strip_token(args, \"--fail-demo\");",
                 "kMalformedMetricsSettings = R\"({\"collect_interval_ns\": )\"",
                 "fail_demo ? kMalformedMetricsSettings : kMetricsSettings",
                 "app::load_app_settings(options, loaded)", "if (!loaded_status) {",
                 "print_loaded_diagnostics(loaded)",
                 "return fail_status(\"app::load_app_settings\", loaded_status);"}));
}

struct SettingsIdentityProbe {
    using Logger = logging::NullLogger;
    using MetricsSink = metrics::NullMetricSink;
    using TraceSink = tracing::NullTraceSink;
    using Sink = chrono::NullSink;
    static inline core::AppId logger_id{};
    static inline core::AppId metrics_id{};
    static inline core::AppId trace_id{};

    static core::Status emplace_logger(std::optional<Logger>& out, const logging::Settings&,
                                       const app::TelemetryIdentity& identity) noexcept {
        logger_id = identity.app_id;
        out.emplace();
        return {};
    }
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const metrics::Settings&,
                                             const app::TelemetryIdentity& identity) noexcept {
        metrics_id = identity.app_id;
        out.emplace();
        return {};
    }
    static core::Status emplace_trace_sink(std::optional<TraceSink>& out, const tracing::Settings&,
                                           const app::TelemetryIdentity& identity) noexcept {
        trace_id = identity.app_id;
        out.emplace();
        return {};
    }
};

void test_app_settings_contract_closure() {
    EnvGuard log_level_env{"NEXIGEN_LOG_LEVEL"};
    EnvGuard interval_env{"NEXIGEN_METRICS_COLLECT_INTERVAL_NS"};
    EnvGuard tracers_env{"NEXIGEN_TRACING_MAX_TRACERS"};
    EnvGuard spans_env{"NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW"};
    EnvGuard window_env{"NEXIGEN_TRACING_WINDOW_NS"};
    log_level_env.clear();
    interval_env.clear();
    tracers_env.clear();
    spans_env.clear();
    window_env.clear();

    const std::string dir = unique_path("app-settings-contract");
    std::filesystem::create_directories(dir);
    const std::string logging_path = dir + "/logging.json";
    const std::string metrics_path = dir + "/metrics.json";
    const std::string tracing_path = dir + "/tracing.json";
    const std::string chrono_path = dir + "/chrono.json";
    const std::string supervision_path = dir + "/supervision.json";
    const std::string application_path = dir + "/application.json";
    write_text(logging_path, R"({"initial_log_level":"debug"})");
    write_text(metrics_path, R"({"collect_interval_ns":123})");
    write_text(tracing_path, R"({"max_tracers":9})");
    write_text(chrono_path, std::string(R"({"segment_name":")") +
                                std::string(DefaultTimeBaseFixture::name()) +
                                R"(","collect_interval_ns":42})");
    write_text(supervision_path, R"({"function_group":"Simulation"})");
    write_text(application_path, R"({"background_cpus":[1]})");
    app::AppSettingsPaths paths{};
    paths.logging.file = logging_path;
    paths.metrics.file = metrics_path;
    paths.tracing.file = tracing_path;
    paths.chrono.file = chrono_path;
    paths.supervision.file = supervision_path;
    paths.application.file = application_path;
    app::Settings loaded{};
    const core::Status loaded_status = app::load_app_settings(paths, loaded);
    // @scenario app/settings#One call loads all three subsystems
    NX_CHECK(loaded_status.has_value());
    NX_CHECK(loaded.logging().loaded());
    NX_CHECK(loaded.logging().options().initial_log_level() == core::LogLevel::Debug);
    NX_CHECK(loaded.metrics().loaded());
    NX_CHECK(loaded.metrics().options().collect_interval() == std::chrono::nanoseconds{123});
    NX_CHECK(loaded.tracing().loaded());
    NX_CHECK(loaded.tracing().options().max_tracers() == 9U);
    NX_CHECK(loaded.chrono().loaded());
    NX_CHECK(loaded.chrono().segment_name() == DefaultTimeBaseFixture::name());
    NX_CHECK(loaded.chrono().options().collect_interval() == std::chrono::nanoseconds{42});
    NX_CHECK(loaded.supervision().loaded());
    NX_CHECK(loaded.supervision().function_group() == "Simulation");
    NX_CHECK(loaded.background_cpus().contains(1U));

    // Worst status: an unreadable metrics file is SystemError while every
    // readable subsystem still populates the aggregate.
    app::AppSettingsPaths worst_paths = paths;
    worst_paths.metrics.file = "/tmp/opencode";
    app::Settings worst_loaded{};
    const core::Status worst_status = app::load_app_settings(worst_paths, worst_loaded);
    // @scenario app/settings#Worst status is reported
    NX_CHECK(!worst_status.has_value());
    NX_CHECK(worst_status.error() == core::ErrorCode::SystemError);
    NX_CHECK(worst_loaded.logging().loaded());
    NX_CHECK(worst_loaded.tracing().loaded());
    NX_CHECK(worst_loaded.chrono().loaded());
    NX_CHECK(worst_loaded.supervision().loaded());

    // Tracing is reached through the accessor and the aggregate header keeps
    // the tracing settings tree out of its includes.
    const app::Settings tracing_aggregate = loaded;
    // @scenario app/settings#Tracing settings are reached through the accessor
    NX_CHECK(tracing_aggregate.tracing().options().max_tracers() == 9U);
    const std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    std::ifstream header_input{root / "include/nexigen/app/app_settings.hpp"};
    const std::string header_text{std::istreambuf_iterator<char>{header_input},
                                  std::istreambuf_iterator<char>{}};
    NX_CHECK(header_text.find("#include <nexigen/tracing/") == std::string::npos);

    // Metrics settings render and serialize through the aggregate.
    metrics::Settings metrics_settings{};
    metrics_settings = metrics_settings.with_loaded(true);
    metrics_settings = metrics_settings.with_options(
        metrics_settings.options().with_collect_interval(std::chrono::nanoseconds{77}));
    metrics_settings = metrics_settings.with_diagnostics(
        {{core::SettingsSource::Local, "collect_interval_ns", "bad"}});
    app::Settings metrics_aggregate{};
    metrics_aggregate = metrics_aggregate.with_metrics(metrics_settings);
    const std::string metrics_text = metrics_aggregate.to_string();
    // @scenario app/settings#Metrics settings render and serialize
    NX_CHECK(metrics_text.find("collect_interval_ns") != std::string::npos);
    NX_CHECK(metrics_text.find("max_counters") != std::string::npos);
    NX_CHECK(metrics_text.find("loaded=true") != std::string::npos);
    NX_CHECK(metrics_text.find("bad") != std::string::npos);
    nlohmann::json metrics_json;
    app::to_json(metrics_json, metrics_aggregate);
    const auto& metrics_member = metrics_json.at("metrics");
    NX_CHECK(metrics_member.at("loaded") == true);
    NX_CHECK(metrics_member.at("collect_interval_ns") == 77);
    NX_CHECK(metrics_member.contains("max_counters"));
    NX_CHECK(metrics_member.contains("max_meters"));
    NX_CHECK(metrics_member.at("diagnostics").size() == 1U);

    // Chrono settings render through Settings.
    chrono::Settings chrono_settings{};
    chrono_settings = chrono_settings.with_loaded(true);
    chrono_settings = chrono_settings.with_segment_name("/tmp/opencode/chrono-segment");
    chrono_settings = chrono_settings.with_options(
        chrono_settings.options().with_collect_interval(std::chrono::nanoseconds{55}));
    app::Settings chrono_aggregate{};
    chrono_aggregate = chrono_aggregate.with_chrono(chrono_settings);
    const std::string chrono_text = chrono_aggregate.to_string();
    // @scenario app/settings#Chrono settings render through Settings
    NX_CHECK(chrono_text.find("ProviderConfig(collect_interval_ns=55") != std::string::npos);
    NX_CHECK(chrono_text.find("loaded=true") != std::string::npos);
    nlohmann::json chrono_json;
    app::to_json(chrono_json, chrono_aggregate);
    const auto& chrono_member = chrono_json.at("chrono");
    NX_CHECK(chrono_member.at("segment_name") == "/tmp/opencode/chrono-segment");
    NX_CHECK(chrono_member.at("collect_interval_ns") == 55);
    NX_CHECK(chrono_member.at("loaded") == true);

    // Identifier reaches every sink through TelemetryCore.
    auto infra = make_test_infra<SettingsIdentityProbe>();
    NX_CHECK(infra != nullptr);
    if (infra) {
        auto identity_settings = test_settings();
        identity_settings = identity_settings.with_app_id(core::AppId::from_literal("RECV"));
        NX_CHECK(infra->initialize(identity_settings).has_value());
        // @scenario app/settings#Identifier reaches every sink
        NX_CHECK(SettingsIdentityProbe::logger_id.text() == "RECV");
        NX_CHECK(SettingsIdentityProbe::metrics_id.text() == "RECV");
        NX_CHECK(SettingsIdentityProbe::trace_id.text() == "RECV");
        NX_CHECK(infra->shutdown().has_value());
    }

    // Background pool round-trips through settings JSON.
    nexigen::runtime::CpuSet pool{};
    NX_CHECK(pool.add(1U).has_value());
    NX_CHECK(pool.add(3U).has_value());
    app::Settings pool_settings{};
    pool_settings = pool_settings.with_background_cpus(pool);
    nlohmann::json pool_json;
    app::to_json(pool_json, pool_settings);
    const nlohmann::json application_document = {
        {"background_cpus", pool_json.at("background_cpus")}};
    write_text(application_path, application_document.dump());
    app::Settings parsed_pool{};
    // @scenario app/settings#The pool round-trips through settings JSON
    NX_CHECK(app::load_application_settings(core::SettingsPath{application_path}, parsed_pool)
                 .has_value());
    NX_CHECK(parsed_pool.background_cpus() == pool_settings.background_cpus());

    // Unrelated environment names leave the aggregate unchanged.
    app::AppSettingsPaths empty_paths{};
    app::Settings baseline{};
    NX_CHECK(app::load_app_settings(empty_paths, baseline).has_value());
    EnvGuard unrelated_env{"NEXIGEN_UNRELATED_SETTINGS_ENV"};
    unrelated_env.set("ignored-value");
    app::Settings with_unrelated{};
    NX_CHECK(app::load_app_settings(empty_paths, with_unrelated).has_value());
    // @scenario app/settings#Unrelated environment names are ignored
    NX_CHECK(with_unrelated.to_string() == baseline.to_string());
    unrelated_env.clear();

    std::error_code error;
    std::filesystem::remove_all(dir, error);
}
