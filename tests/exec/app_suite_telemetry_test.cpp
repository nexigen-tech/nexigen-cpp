// nexigen::exec — suite identity, recorder section and telemetry profile tests.
#include <cstdio>
#include "../support/exec_logging_draft.hpp"
#include "../support/logging_config_drafts.hpp"
#include "../support/com_config_drafts.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <chrono>
#include <string>
#include <string_view>
#include <thread>

#include <nlohmann/json.hpp>
#include "../support/schema_example.hpp"

#include <nexigen/core/result.hpp>
#include <nexigen/exec/control/execution_manager_metrics.hpp>
#include <nexigen/exec/suite/recorder_config.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/instance/app_spec.hpp>
#include <nexigen/exec/process/child_process.hpp>
#include <nexigen/exec/suite/suite_app_metadata.hpp>
#include <nexigen/exec/suite/suite_app_status.hpp>
#include <nexigen/exec/suite/suite_exit.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/suite/suite_metadata.hpp>
#include <nexigen/exec/suite/suite_status.hpp>
#include <nexigen/exec/suite/suite_status_app.hpp>
#include <nexigen/exec/suite/suite_status_snapshot.hpp>
#include <nexigen/exec/detail/suite_telemetry_profile.hpp>
#include <nexigen/logging/file_logger.hpp>
#if defined(NEXIGEN_TEST_HAS_COM)
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/telemetry_spool.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/logging/log_frame.hpp>
#include <nexigen/logging/log_service_options.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/exec/control/execution_manager_logging.hpp>
#include <nexigen/exec/control/execution_manager_metric_sink.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/metric_snapshot.hpp>
#include <nexigen/recorder/recorder_status.hpp>

#endif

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

std::string read_file(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

using nexigen::test_support::load_schema_example;
using nexigen::test_support::schema_shape_matches;

nexigen::exec::AppSpec make_app(std::string name, std::string group, std::string state) {
    nexigen::exec::AppSpec app;
    app.app = std::move(name);
    app.instance = "1";
    app.app_id = app.app;
    app.command = "/bin/true";
    app.function_group = std::move(group);
    app.reporting = true;
    app.startup_configs.clear();
    nexigen::exec::StateDependentStartupConfig config;
    config.state = std::move(state);
    app.startup_configs.push_back(std::move(config));
    return app;
}

nexigen::exec::SuiteManifest make_manifest(const std::string& root) {
    nexigen::exec::SuiteManifest manifest;
    manifest.version = 1;
    manifest.suite_id = "suite";
    manifest.run_id = "run-1";
    manifest.run_dir = root + "/run";
    manifest.artifacts_path = root + "/artifacts";
    manifest.manifest_path = root + "/manifest.json";
    nexigen::exec::FunctionGroupConfig app_group;
    app_group.name = "default";
    app_group.states = {"Off", "Running"};
    app_group.initial_state = "Running";
    manifest.function_groups.push_back(std::move(app_group));
    nexigen::exec::FunctionGroupConfig root_group;
    root_group.name = "RootFG";
    root_group.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
    root_group.initial_state = "Startup";
    manifest.function_groups.push_back(std::move(root_group));
    manifest.apps.push_back(make_app("recd", "RootFG", "Startup"));
    manifest.apps.push_back(make_app("chronod", "RootFG", "Startup"));
    manifest.apps.push_back(make_app("worker", "default", "Running"));
    manifest.time_base_process = "chronod";
    manifest.time_base_segment = "/nexigen-timebase-suite";
    manifest.recorder.process = "recd";
    return manifest;
}

void test_recorder_config_json_edges() {
    nexigen::exec::RecorderConfig base{};
    base.process = "recd";
    base.session_root = "/tmp/sessions";
    base.max_segment_bytes = 4096U;
    base.retention_bytes = 8192U;
    base.video_frame_buffer_bytes = 65536U;
    base.time_base_segment = "/tb";
    CHECK(base.validate().has_value());

    nexigen::exec::RecorderConfig defaults = base;
    nexigen::exec::from_json(nlohmann::json::object(), defaults);
    CHECK(defaults.process == "recd" && defaults.max_segment_bytes == 4096U);
    CHECK(defaults.logs && !defaults.video && defaults.video_services.empty());

    nexigen::exec::RecorderConfig hostile = base;
    nexigen::exec::from_json(nlohmann::json{{"process", 4}}, hostile);
    CHECK(hostile.process == "recd");
    nexigen::exec::from_json(nlohmann::json{{"max_segment_bytes", "x"}}, hostile);
    CHECK(hostile.max_segment_bytes == 4096U);
    nexigen::exec::from_json(nlohmann::json{{"logs", "x"}}, hostile);
    CHECK(hostile.logs);
    nexigen::exec::from_json(nlohmann::json{{"video_services", "x"}}, hostile);
    CHECK(hostile.video_services.empty());
    nexigen::exec::from_json(nlohmann::json{{"video_services", nlohmann::json::array({1})}},
                             hostile);
    CHECK(hostile.video_services.empty());

    nexigen::exec::RecorderConfig nul_process = base;
    nul_process.process = std::string("rec\0d", 5U);
    CHECK(!nul_process.validate().has_value());
    nexigen::exec::RecorderConfig nul_segment = base;
    nul_segment.time_base_segment = std::string("/t\0b", 4U);
    CHECK(!nul_segment.validate().has_value());
    nexigen::exec::RecorderConfig bad_size = base;
    bad_size.max_segment_bytes = 0U;
    CHECK(!bad_size.validate().has_value());
}

void test_manifest_identity_and_recorder() {
    const std::string root = "/tmp/opencode/nexigen-exec-telemetry-test";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    auto manifest = make_manifest(root);
    CHECK(manifest.exec_manager == "exec_manager");
    CHECK(nexigen::exec::validate_suite_manifest(manifest).has_value());

    // JSON round-trip of exec_manager and recorder config.
    nlohmann::json document;
    nexigen::exec::to_json(document, manifest);
    CHECK(document["exec_manager"] == "exec_manager");
    CHECK(document["recorder"]["process"] == "recd");
    CHECK(document["recorder"]["events"] == true);
    // @scenario quality/json-schema-contracts#Suite manifest schema matches emitted documents
    {
        const nlohmann::json golden = load_schema_example("suite-manifest/valid/minimal.json");
        CHECK(!golden.is_discarded());
        CHECK(schema_shape_matches(document, golden));
        CHECK(document.contains("recorder"));
    }
    nexigen::exec::SuiteManifest decoded;
    nexigen::exec::from_json(document, decoded);
    CHECK(decoded.exec_manager == "exec_manager");
    CHECK(decoded.recorder.process == "recd");
    CHECK(decoded.recorder.session_root == manifest.artifacts_path + "/suite/sessions");
    CHECK(decoded.recorder.time_base_segment == "/nexigen-timebase-suite");
    CHECK(nexigen::exec::validate_suite_manifest(decoded).has_value());

    // Custom exec_manager round-trips and participates in uniqueness.
    manifest.exec_manager = "EM_SUITE_A";
    CHECK(nexigen::exec::validate_suite_manifest(manifest).has_value());
    nlohmann::json custom_json;
    nexigen::exec::to_json(custom_json, manifest);
    nexigen::exec::SuiteManifest custom_back;
    nexigen::exec::from_json(custom_json, custom_back);
    CHECK(custom_back.exec_manager == "EM_SUITE_A");
    CHECK(custom_back.to_string().find("EM_SUITE_A") != std::string::npos);

    auto collision = manifest;
    collision.apps.back().app_id = "exec_manager";
    collision.exec_manager = "exec_manager";
    CHECK(!nexigen::exec::validate_suite_manifest(collision).has_value());

    // Missing recorder section or non-RootFG recorder process is rejected.
    auto missing = make_manifest(root);
    missing.recorder.process.clear();
    CHECK(!nexigen::exec::validate_suite_manifest(missing).has_value());
    auto non_root = make_manifest(root);
    non_root.recorder.process = "worker";
    CHECK(!nexigen::exec::validate_suite_manifest(non_root).has_value());

    // Dependency edges to or from the recorder are rejected.
    auto into_recorder = make_manifest(root);
    into_recorder.apps[1].startup_configs.front().dependencies.push_back(
        nexigen::exec::ExecutionDependency{"recd", nexigen::exec::ProcessState::Running});
    CHECK(!nexigen::exec::validate_suite_manifest(into_recorder).has_value());
    auto from_recorder = make_manifest(root);
    from_recorder.apps[0].startup_configs.front().dependencies.push_back(
        nexigen::exec::ExecutionDependency{"chronod", nexigen::exec::ProcessState::Running});
    CHECK(!nexigen::exec::validate_suite_manifest(from_recorder).has_value());

    // RecorderConfig round-trip, diagnostics and hostile JSON.
    nexigen::exec::RecorderConfig recorder;
    recorder.process = "recd";
    recorder.session_root = "/tmp/sessions";
    recorder.max_segment_bytes = 4096;
    recorder.retention_bytes = 8192;
    recorder.events = false;
    recorder.video = true;
    recorder.video_services = {"Nexigen/Test/Video"};
    recorder.video_frame_buffer_bytes = 65536;
    recorder.time_base_segment = "/tb";
    nlohmann::json recorder_json;
    nexigen::exec::to_json(recorder_json, recorder);
    nexigen::exec::RecorderConfig recorder_back{};
    nexigen::exec::from_json(recorder_json, recorder_back);
    CHECK(recorder_back.process == "recd");
    CHECK(recorder_back.session_root == "/tmp/sessions");
    CHECK(recorder_back.max_segment_bytes == 4096);
    CHECK(recorder_back.retention_bytes == 8192);
    CHECK(!recorder_back.events && recorder_back.video);
    CHECK(recorder_back.video_services == recorder.video_services);
    CHECK(recorder_back.video_frame_buffer_bytes == 65536);
    CHECK(recorder_back.time_base_segment == "/tb");
    CHECK(recorder_back.to_string().find("4096") != std::string::npos);
    CHECK(std::format("{}", recorder_back) == recorder_back.to_string());
    nexigen::exec::RecorderConfig hostile = recorder_back;
    nexigen::exec::from_json(nlohmann::json::array(), hostile);
    CHECK(hostile.process == "recd");
    nexigen::exec::from_json(nlohmann::json{{"process", 4}, {"max_segment_bytes", "x"}}, hostile);
    CHECK(hostile.process == "recd" && hostile.max_segment_bytes == 4096);
    std::filesystem::remove_all(root, error);
}

void test_telemetry_profile_and_recd_json() {
    const std::string root = "/tmp/opencode/nexigen-exec-profile-test";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root + "/settings", error);
    {
        std::ofstream logging(root + "/settings/logging.json");
        logging << R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/run-1/Custom/Log"}}})";
    }
    auto manifest = make_manifest(root);
    manifest.settings_path = root + "/settings";
    ::setenv("NEXIGEN_LOG_LEVEL", "verbose", 1);
    CHECK(nexigen::exec::detail::generate_suite_telemetry_profile(manifest).has_value());
    ::unsetenv("NEXIGEN_LOG_LEVEL");
    const std::string telemetry = nexigen::exec::detail::suite_telemetry_profile_dir(manifest);
    CHECK(telemetry == manifest.artifacts_path + "/suite/telemetry");
    for (const char* name : {"logging.json", "metrics.json", "tracing.json"}) {
        CHECK(std::filesystem::exists(telemetry + "/" + name));
    }
    const std::string logging_text = read_file(telemetry + "/logging.json");
    CHECK(logging_text.find("Nexigen/run-1/Custom/Log") != std::string::npos);
    CHECK(logging_text.find("\"initial_log_level\":\"verbose\"") == std::string::npos);
    CHECK(!std::filesystem::exists(manifest.run_dir + "/worker/1/settings"));

    // recd.json carries run-scoped names and resolved defaults.
    const std::string instance_dir = manifest.run_dir + "/recd/1";
    CHECK(nexigen::exec::detail::write_suite_recorder_config(manifest, "recd", instance_dir)
              .has_value());
    const std::string recd_text = read_file(instance_dir + "/settings/recd.json");
    const auto recd_doc = nlohmann::json::parse(recd_text, nullptr, false);
    CHECK(recd_doc.is_object());
    CHECK(recd_doc["session_root"] == manifest.artifacts_path + "/suite/sessions");
    CHECK(recd_doc["app_name"] == "recd");
    CHECK(recd_doc["run_id"] == "run-1");
    CHECK(recd_doc["time_base_segment"] == "/nexigen-timebase-suite");
    CHECK(recd_doc["events"] == true);
    CHECK(recd_doc["service_log"] == "Nexigen/run-1/Log");
    CHECK(recd_doc["service_metrics"] == "Nexigen/run-1/Metrics");
    CHECK(recd_doc["service_traces"] == "Nexigen/run-1/Tracing");
    CHECK(recd_doc["event_services"] == nlohmann::json::array({"Nexigen/run-1/Events"}));

    // @scenario exec/app-suite#Telemetry profile and recd.json are run-scoped
    const std::string metrics_profile = read_file(telemetry + "/metrics.json");
    const std::string tracing_profile = read_file(telemetry + "/tracing.json");
    CHECK(metrics_profile.find("Nexigen/run-1/Metrics") != std::string::npos);
    CHECK(tracing_profile.find("Nexigen/run-1/Tracing") != std::string::npos);
    // @scenario quality/json-schema-contracts#Instance settings schemas match generated files
    // @scenario quality/json-schema-contracts#Recorder and existing bridge config stay compatible
    {
        const auto logging_doc = nlohmann::json::parse(logging_text, nullptr, false);
        const auto metrics_doc = nlohmann::json::parse(metrics_profile, nullptr, false);
        const auto tracing_doc = nlohmann::json::parse(tracing_profile, nullptr, false);
        const auto logging_golden = load_schema_example("logging-config/valid/iceoryx2-only.json");
        const auto metrics_golden = load_schema_example("metrics-config/valid/iceoryx2-only.json");
        const auto tracing_golden = load_schema_example("tracing-config/valid/iceoryx2-only.json");
        const auto recd_golden = load_schema_example("recorder-config/valid/generated.json");
        CHECK(!logging_golden.is_discarded() && !metrics_golden.is_discarded());
        CHECK(!tracing_golden.is_discarded() && !recd_golden.is_discarded());
        CHECK(schema_shape_matches(logging_doc, logging_golden));
        CHECK(schema_shape_matches(metrics_doc, metrics_golden));
        CHECK(schema_shape_matches(tracing_doc, tracing_golden));
        CHECK(schema_shape_matches(recd_doc, recd_golden));
        const auto bridge_golden = load_schema_example("metrics-bridge-config/valid/section.json");
        CHECK(!bridge_golden.is_discarded());
        nexigen::exec::MetricsBridgeConfig bridge{};
        nexigen::exec::from_json(bridge_golden, bridge);
        nlohmann::json bridge_json;
        nexigen::exec::to_json(bridge_json, bridge);
        CHECK(schema_shape_matches(bridge_json, bridge_golden));
    }

    // @scenario exec/app-suite#Out-of-scope configuration is rejected
    {
        std::ofstream logging(root + "/settings/logging.json");
        logging << R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/Log/nexigen"}}})";
    }
    CHECK(!nexigen::exec::detail::generate_suite_telemetry_profile(manifest).has_value());
    auto out_of_scope_recorder = manifest;
    out_of_scope_recorder.recorder.video_services = {"Nexigen/run-7/Video/rear"};
    const std::string rejected_instance = manifest.run_dir + "/recd-rejected/1";
    CHECK(!nexigen::exec::detail::write_suite_recorder_config(out_of_scope_recorder, "recd",
                                                              rejected_instance)
               .has_value());
    CHECK(!std::filesystem::exists(rejected_instance + "/settings/recd.json"));

    auto no_run = manifest;
    no_run.run_id.clear();
    const std::string invalid_instance = manifest.run_dir + "/recd2/1";
    CHECK(!nexigen::exec::detail::write_suite_recorder_config(no_run, "recd", invalid_instance)
               .has_value());
    CHECK(!nexigen::exec::detail::generate_suite_telemetry_profile(no_run).has_value());
    CHECK(!std::filesystem::exists(invalid_instance + "/settings/recd.json"));

    // clang-format off
    // @scenario app/validated-settings#Suite profile generation keeps documented best-effort exception
    // clang-format on
    {
        std::ofstream logging(root + "/settings/logging.json");
        logging << R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/run-1/Custom/Log"}}})";
        std::ofstream metrics(root + "/settings/metrics.json");
        metrics << "{";
        CHECK(nexigen::exec::detail::generate_suite_telemetry_profile(manifest).has_value());
        const std::string partial_metrics = read_file(telemetry + "/metrics.json");
        const auto partial_doc = nlohmann::json::parse(partial_metrics, nullptr, false);
        CHECK(partial_doc.is_object());
        CHECK(partial_doc["sinks"]["iceoryx2"]["service_name"] == "Nexigen/run-1/Metrics");
        std::filesystem::remove(root + "/settings/metrics.json", error);
    }
    std::filesystem::remove_all(root, error);
}

void test_execution_manager_metric_catalogue() {
    nexigen::exec::ExecutionManagerMetrics metrics{2U};
    CHECK(metrics.register_group("budgeted").has_value());
    CHECK(metrics.register_tick_jitter().has_value());
    CHECK(metrics.register_aggregate_counters().has_value());
    for (const auto name : nexigen::exec::execution_manager_aggregate_counters) {
        const bool known =
            name == "exec.app_launch_total" || name == "exec.app_exit_total" ||
            name == "exec.app_failure_total" || name == "exec.app_restart_scheduled_total" ||
            name == "exec.state_transition_total" ||
            name == "exec.state_transition_failure_total" || name == "exec.suite_restart_total" ||
            name == "exec.suite_fail_total" || name == "exec.telemetry_mirror_failures_total" ||
            name == "exec.telemetry_spool_dropped_total" ||
            name == "exec.cgroup_accounting_failures_total" ||
            name == "exec.cgroup_cleanup_failures_total" ||
            name == "exec.suite_status_failures_total";
        CHECK(known);
        metrics.add_aggregate(name);
        CHECK(metrics.aggregate_value(name) == 1U);
    }
    CHECK(metrics.to_string().find("ExecutionManagerMetrics") != std::string::npos);
    CHECK(std::format("{}", metrics) == metrics.to_string());
    nexigen::exec::ExecutionManagerMetrics exhausted{1U, {}, 0U};
    const auto failed = exhausted.register_tick_jitter();
    CHECK(!failed.has_value());
    CHECK(failed.error().group == nexigen::exec::tick_jitter_metric_name);
}

#if defined(NEXIGEN_TEST_HAS_COM)
namespace com = nexigen::com;
namespace logging = nexigen::logging;
namespace recorder = nexigen::recorder;

void append_file(const std::string& path, std::string_view text) {
    std::ofstream output(path, std::ios::binary | std::ios::app);
    output << text;
}

void test_execution_manager_mirror_and_sink() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string root = "/tmp/opencode/exec-mirror-test-" + suffix;
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root + "/logs", error);
    std::filesystem::create_directories(root + "/fallback", error);

    logging::Settings settings{};
    logging::FileLogDraft config{};
    CHECK(nexigen::exec::make_execution_manager_logger_config(
              settings, root + "/logs", "EM_SUITE", nexigen::core::LogLevel::Debug, {}, config)
              .has_value());
    CHECK(config.app_name == "EM_SUITE");
    CHECK(config.base_dir == root + "/logs");
    CHECK(config.file_name == "execution_manager.jsonl");
    CHECK(config.policy.initial_level == nexigen::core::LogLevel::Debug);
    CHECK(config.file.max_file_size_bytes == 0U);
    CHECK(config.file.rotation.kind == logging::RotationSchedule::None);

    CHECK(nexigen::exec::init_execution_manager_logging(
              root + "/logs", settings, nexigen::core::LogLevel::Debug, {}, "EM_SUITE")
              .has_value());
    CHECK(nexigen::exec::execution_manager_logging_active());
    const std::string log_path = nexigen::exec::execution_manager_logging_path();
    CHECK(log_path == root + "/logs/execution_manager.jsonl");
    nexigen::exec::log_execution_manager(nexigen::core::LogLevel::Info, "event=mirror one");
    nexigen::exec::log_execution_manager(nexigen::core::LogLevel::Warning, "event=mirror two");
    CHECK(nexigen::exec::flush_execution_manager_logging().has_value());
    append_file(log_path, "not-json\n"
                          "{\"mono_ns\":5}\n"
                          "{\"mono_ns\":6,\"level\":\"unknown\",\"thread_id\":7,"
                          "\"message\":\"fallback level\"}\n"
                          "{\"mono_ns\":7,\"level\":\"info\",\"thread_id\":8,"
                          "\"message\":\"replayed line\"}\n"
                          "{\"partial\":true");

    nexigen::exec::SuiteManifest manifest{};
    manifest.run_id = "run-" + suffix;
    manifest.exec_manager = "EM_SUITE";
    nexigen::exec::configure_execution_manager_mirror(manifest);
    nexigen::exec::pump_execution_manager_logging_mirror();
    const auto status_name =
        com::ServiceName::create(("Nexigen/" + manifest.run_id + "/RecorderStatus").c_str());
    CHECK(status_name.has_value());
    auto status_node = com::Node::create();
    CHECK(status_node.has_value());
    std::optional<com::Publisher<recorder::RecorderStatus>> publisher;
    if (status_node.has_value() && status_name.has_value()) {
        com::PublishSubscribeOptions options{};
        options.max_subscribers = 16U;
        options.history_size = 1U;
        auto created =
            com::Publisher<recorder::RecorderStatus>::create(*status_node, *status_name, options);
        if (created.has_value()) {
            publisher.emplace(std::move(*created));
        }
    }
    recorder::RecorderStatus status{};
    status.version = recorder::kRecorderStatusVersion;
    status.state = recorder::RecorderState::Recording;
    status.set_session_id("01234567-89ab-cdef-0123-456789abcdef");
    for (int i = 0; i < 30; ++i) {
        if (publisher.has_value()) {
            static_cast<void>(publisher->send_copy(status));
        }
        nexigen::exec::pump_execution_manager_logging_mirror();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    nexigen::exec::log_execution_manager(nexigen::core::LogLevel::Info, "event=mirror live");
    nexigen::exec::pump_execution_manager_logging_mirror();
    CHECK(nexigen::exec::take_execution_manager_mirror_failures() == 0U);
    nexigen::exec::suspend_execution_manager_logging();
    nexigen::exec::log_execution_manager(nexigen::core::LogLevel::Info, "event=mirror paused");
    CHECK(nexigen::exec::resume_execution_manager_logging().has_value());
    CHECK(nexigen::exec::flush_execution_manager_logging().has_value());
    nexigen::exec::shutdown_execution_manager_logging();
    CHECK(!nexigen::exec::execution_manager_logging_active());
    CHECK(!nexigen::exec::resume_execution_manager_logging().has_value());

    // Invalid settings record diagnostics and the warning path stays non-fatal.
    append_file(root + "/logging.json",
                R"({"initial_log_level":"bogus","spsc_ring_buffer_capacity":999999})");
    logging::Settings invalid{};
    const nexigen::core::Status invalid_status =
        nexigen::exec::load_execution_manager_logging_settings(root, invalid);
    CHECK(!invalid_status.has_value());
    nexigen::exec::warn_logging_settings_diagnostics(invalid, invalid_status);

    // Unwritable primary directory falls back to cwd/.nexigen-exec.
    const std::filesystem::path previous = std::filesystem::current_path();
    std::filesystem::current_path(root + "/fallback");
    append_file(root + "/blocker", "x");
    CHECK(nexigen::exec::init_execution_manager_logging(
              root + "/blocker", settings, nexigen::core::LogLevel::Info, {}, "EM_FALLBACK")
              .has_value());
    CHECK(nexigen::exec::execution_manager_logging_path() ==
          root + "/fallback/.nexigen-exec/execution_manager.jsonl");
    nexigen::exec::shutdown_execution_manager_logging();
    std::filesystem::current_path(previous);

    // Early metrics spool sink and factory lifecycle.
    nexigen::exec::ExecutionManagerMetricSpoolOptions options{};
    options.configured = true;
    options.path = root + "/metrics-spool.db";
    options.app_id = "EM01";
    options.max_bytes = 4096;
    nexigen::exec::set_execution_manager_metric_spool_options(options);
    nexigen::exec::install_execution_manager_metric_sink_factory();
    CHECK(nexigen::exec::execution_manager_metric_sink_factory() != nullptr);
    auto sink = nexigen::exec::execution_manager_metric_sink_factory()("run-" + suffix);
    CHECK(sink != nullptr);
    if (sink != nullptr) {
        CHECK(!sink->active());
        CHECK(sink->to_string().find("not started") != std::string::npos);
        CHECK(sink->flush().has_value());
        CHECK(sink->start().has_value());
        CHECK(sink->active());
        CHECK(sink->to_string().find("Iceoryx") != std::string::npos);
        nexigen::metrics::MetricBatchSnapshot batch{};
        CHECK(sink->on_event(batch).has_value());
        if (publisher.has_value()) {
            static_cast<void>(publisher->send_copy(status));
        }
        CHECK(sink->on_event(batch).has_value());
        CHECK(sink->flush().has_value());
    }
    options.path = root + "/missing-dir/metrics-spool.db";
    nexigen::exec::set_execution_manager_metric_spool_options(options);
    auto degraded = nexigen::exec::execution_manager_metric_sink_factory()("bad-" + suffix);
    CHECK(degraded != nullptr);
    if (degraded != nullptr) {
        CHECK(degraded->start().has_value());
        nexigen::metrics::MetricBatchSnapshot batch{};
        CHECK(degraded->on_event(batch).has_value());
        CHECK(nexigen::exec::take_execution_manager_metric_spool_dropped() >= 1U);
        CHECK(sink != nullptr && sink->flush().has_value());
    }
    nexigen::exec::record_execution_manager_metric_spool_dropped(3U);
    CHECK(nexigen::exec::take_execution_manager_metric_spool_dropped() == 3U);
    nexigen::exec::set_execution_manager_metric_spool_options({});
    nexigen::exec::set_execution_manager_metric_sink_factory(nullptr);
    std::filesystem::remove_all(root, error);
}

void test_metric_sink_edges(const std::string& root, const std::string& suffix) {
    std::error_code setup_error;
    std::filesystem::remove_all(root, setup_error);
    std::filesystem::create_directories(root, setup_error);
    // Early metrics sink: unstarted on_event, repeat start, small spool overflow.
    nexigen::exec::set_execution_manager_metric_spool_options({});
    nexigen::exec::install_execution_manager_metric_sink_factory();
    auto unstarted = nexigen::exec::execution_manager_metric_sink_factory()("unstarted");
    CHECK(unstarted != nullptr);
    if (unstarted != nullptr) {
        nexigen::metrics::MetricBatchSnapshot batch{};
        CHECK(!unstarted->on_event(batch).has_value());
        CHECK(unstarted->to_string().find("not started") != std::string::npos);
    }

    // A prepopulated tiny overflowed spool reports one degradation episode.
    const std::string spool_path = root + "/small-spool.db";
    {
        nexigen::exec::ExecutionManagerMetricSpoolOptions options{};
        options.configured = true;
        options.path = spool_path;
        options.max_bytes = 128;
        nexigen::exec::set_execution_manager_metric_spool_options(options);
        nexigen::exec::install_execution_manager_metric_sink_factory();
        auto maker = nexigen::exec::execution_manager_metric_sink_factory();
        CHECK(maker != nullptr);
        auto sink = maker("sinkoverflow" + suffix);
        CHECK(sink != nullptr);
        if (sink != nullptr) {
            CHECK(sink->start().has_value());
            CHECK(sink->start().has_value());
            nexigen::metrics::MetricBatchSnapshot batch{};
            CHECK(sink->on_event(batch).has_value());
            CHECK(sink->on_event(batch).has_value());
            CHECK(sink->to_string().find("Iceoryx2") != std::string::npos);
        }
        // Make the existing file report overflowed bytes before reopening it.
    }
    {
        com::TelemetrySpool prep;
        com::SpoolDraft cfg{};
        cfg.path = spool_path;
        cfg.max_bytes = 128;
        const auto validated = com::make_validated_telemetry_spool_config(cfg);
        CHECK(validated.has_value());
        if (validated.has_value()) {
            CHECK(prep.open(*validated).has_value());
        }
        com::TransportHeader header{};
        CHECK(prep.append_record(com::TelemetryStreamKind::Metric, header, {}).has_value());
        CHECK(prep.append_record(com::TelemetryStreamKind::Metric, header, {}).has_value());
        prep.close();
    }
    {
        nexigen::exec::ExecutionManagerMetricSpoolOptions options{};
        options.configured = true;
        options.path = spool_path;
        options.max_bytes = 128;
        nexigen::exec::set_execution_manager_metric_spool_options(options);
        nexigen::exec::install_execution_manager_metric_sink_factory();
        auto sink = nexigen::exec::execution_manager_metric_sink_factory()("sinkdrop" + suffix);
        CHECK(sink != nullptr);
        if (sink != nullptr) {
            CHECK(sink->start().has_value());
            nexigen::metrics::MetricBatchSnapshot batch{};
            CHECK(sink->on_event(batch).has_value());
            CHECK(sink->on_event(batch).has_value());
        }
    }
    nexigen::exec::set_execution_manager_metric_spool_options({});
}

void test_mirror_missing_and_partial_logs(const std::string& root) {
    logging::Settings settings{};
    std::error_code error;
    std::filesystem::create_directories(root, error);
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    recorder::RecorderStatus status{};
    status.version = recorder::kRecorderStatusVersion;
    status.state = recorder::RecorderState::Recording;
    status.set_session_id("01234567-89ab-cdef-0123-456789abcdef");
    for (int variant = 0; variant < 2; ++variant) {
        const std::string run_id = "mirroredge" + suffix + std::to_string(variant);
        const std::string log_dir = root + "/edge-logs-" + std::to_string(variant);
        std::filesystem::create_directories(log_dir, error);
        if (variant == 1) {
            append_file(log_dir + "/execution_manager.jsonl", R"({"mono_ns":1})");
        }
        CHECK(nexigen::exec::init_execution_manager_logging(
                  log_dir, settings, nexigen::core::LogLevel::Info, {}, "EM_EDGE")
                  .has_value());
        nexigen::exec::SuiteManifest manifest{};
        manifest.run_id = run_id;
        manifest.exec_manager = "EM_EDGE";
        nexigen::exec::configure_execution_manager_mirror(manifest);
        nexigen::exec::pump_execution_manager_logging_mirror();
        const auto status_name =
            com::ServiceName::create(("Nexigen/" + run_id + "/RecorderStatus").c_str());
        CHECK(status_name.has_value());
        auto status_node = com::Node::create();
        CHECK(status_node.has_value());
        if (status_node.has_value() && status_name.has_value()) {
            com::PublishSubscribeOptions options{};
            options.max_subscribers = 16U;
            options.history_size = 1U;
            auto created = com::Publisher<recorder::RecorderStatus>::create(*status_node,
                                                                            *status_name, options);
            if (created.has_value()) {
                for (int i = 0; i < 10; ++i) {
                    static_cast<void>(created->send_copy(status));
                    nexigen::exec::pump_execution_manager_logging_mirror();
                }
            }
        }
        nexigen::exec::shutdown_execution_manager_logging();
    }

    // Policy values are immutable: an incoherent throttle is rejected by the
    // builder and can no longer be smuggled through loader settings.
    const auto incoherent_throttle = logging::ThrottleConfig::Builder{}
                                         .set_enabled(true)
                                         .set_max_records_per_window(0ULL)
                                         .set_window_ns(0ULL)
                                         .build();
    CHECK(!incoherent_throttle.has_value());
    logging::Settings bad_settings{};
    const std::string bad_run = "mirrorbad" + suffix;
    const std::string bad_dir = root + "/bad-svc";
    std::filesystem::create_directories(bad_dir, error);
    CHECK(nexigen::exec::init_execution_manager_logging(bad_dir, bad_settings,
                                                        nexigen::core::LogLevel::Info, {}, "EM_BAD")
              .has_value());
    nexigen::exec::SuiteManifest bad_manifest{};
    bad_manifest.run_id = bad_run;
    bad_manifest.exec_manager = "EM_BAD";
    nexigen::exec::configure_execution_manager_mirror(bad_manifest);
    nexigen::exec::pump_execution_manager_logging_mirror();
    const auto bad_status_name =
        com::ServiceName::create(("Nexigen/" + bad_run + "/RecorderStatus").c_str());
    CHECK(bad_status_name.has_value());
    auto bad_status_node = com::Node::create();
    CHECK(bad_status_node.has_value());
    if (bad_status_node.has_value() && bad_status_name.has_value()) {
        com::PublishSubscribeOptions options{};
        options.max_subscribers = 16U;
        options.history_size = 1U;
        auto created = com::Publisher<recorder::RecorderStatus>::create(*bad_status_node,
                                                                        *bad_status_name, options);
        if (created.has_value()) {
            for (int i = 0; i < 10; ++i) {
                static_cast<void>(created->send_copy(status));
                nexigen::exec::pump_execution_manager_logging_mirror();
            }
        }
    }
    CHECK(nexigen::exec::take_execution_manager_mirror_failures() == 0U);
    nexigen::exec::shutdown_execution_manager_logging();
}

void test_empty_run_id_rejected() {
    // @scenario exec/app-suite#Empty run_id is rejected
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string root = "/tmp/opencode/exec-empty-run-" + suffix;
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    auto manifest = make_manifest(root);
    manifest.run_id.clear();
    CHECK(!nexigen::exec::validate_suite_manifest(manifest).has_value());
    auto invalid = make_manifest(root);
    invalid.run_id = "bad run";
    CHECK(!nexigen::exec::validate_suite_manifest(invalid).has_value());
    std::string suite_dir;
    CHECK(!nexigen::exec::start_suite(manifest, suite_dir).has_value());
    CHECK(suite_dir.empty());
    CHECK(!std::filesystem::exists(root + "/run/.suite/suite"));
    logging::Settings settings{};
    CHECK(nexigen::exec::init_execution_manager_logging(
              root + "/logs", settings, nexigen::core::LogLevel::Info, {}, "EM_EMPTY")
              .has_value());
    manifest.exec_manager = "EM_EMPTY";
    nexigen::exec::configure_execution_manager_mirror(manifest);
    nexigen::exec::pump_execution_manager_logging_mirror();
    nexigen::exec::shutdown_execution_manager_logging();
    std::filesystem::remove_all(root, error);
}

#endif

} // namespace

int main() {
    test_recorder_config_json_edges();
    test_manifest_identity_and_recorder();
    test_telemetry_profile_and_recd_json();
    test_execution_manager_metric_catalogue();
#if defined(NEXIGEN_TEST_HAS_COM)
    test_execution_manager_mirror_and_sink();
    const std::string edge_suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string edge_root = "/tmp/opencode/exec-edge-" + edge_suffix;
    test_metric_sink_edges(edge_root, edge_suffix);
    test_mirror_missing_and_partial_logs(edge_root);
    test_empty_run_id_rejected();
#endif
    std::printf("exec telemetry tests: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

// @scenario exec/app-suite#Collision with an application identifier is rejected
// @scenario exec/app-suite#Custom execution manager identifier round-trips
// @scenario exec/app-suite#Default execution manager identifier is used
// @scenario exec/app-suite#Dependency on recorder process is rejected
// @scenario exec/app-suite#Environment does not leak into the profile
// @scenario exec/app-suite#Generated recd.json carries the time-base segment
// @scenario exec/app-suite#Missing recorder section or non-RootFG process is rejected
// @scenario exec/app-suite#Profile directory is generated before the supervisor
// @scenario exec/app-suite#Recorder configuration round-trips and renders
// @scenario exec/app-suite#Recorder process dependency on another app is rejected
// @scenario exec/app-suite#Recorder receives identity but not the telemetry profile flag
// @scenario exec/app-suite#Recorder section defaults and validation
// @scenario exec/logging#Accepted records survive suspension
// @scenario exec/logging#CLI records after the cut stay durable-only
// @scenario exec/logging#Child inherits no logger thread
// @scenario exec/logging#Degradation and completion are logged
// @scenario exec/logging#Durable file remains primary
// @scenario exec/logging#Early log lines replay before live mirror
// @scenario exec/logging#Profile does not carry a different identity
// @scenario exec/logging#Replay and live records do not duplicate across the cut
// @scenario exec/logging#Restart suspends both mirror workers
// @scenario exec/logging#Stop and status reuse the existing profile
// @scenario exec/logging#Suite supervisor uses the generated profile
// @scenario exec/telemetry#Application lifecycle counters advance
// @scenario exec/telemetry#Custom execution manager identifier is stamped
// @scenario exec/telemetry#Early metrics survive an unavailable recorder
// @scenario exec/telemetry#Exhausted capacity fails startup with the instrument name
// @scenario exec/telemetry#Existing instruments keep their names
// @scenario exec/telemetry#Fork keeps single-threaded harvesting
// @scenario exec/telemetry#Instrument registration precedes transport
// @scenario exec/telemetry#Lifecycle events stay on the control plane
// @scenario exec/telemetry#No spans are produced
// @scenario exec/telemetry#Single-instance command keeps fallback profile
// @scenario exec/telemetry#Spool is replayed after recorder readiness
// @scenario exec/telemetry#Spool overflow is visible
// @scenario exec/telemetry#State transition and telemetry degradation counters advance
// @scenario exec/telemetry#Suite profile selects metrics transport
