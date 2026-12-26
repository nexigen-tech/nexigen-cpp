// nexigen::exec — metrics-bridge manifest section, validation, generated config
// and launch-argument tests (change nexigen-metrics-bridge).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>
#include "../support/schema_example.hpp"

#include <nexigen/core/result.hpp>
#include <nexigen/exec/detail/suite_telemetry_profile.hpp>
#include <nexigen/exec/suite/detail/suite_launch_plan.hpp>
#include <nexigen/exec/suite/metrics_bridge_config.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>

namespace exec = nexigen::exec;
namespace core = nexigen::core;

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

exec::AppSpec make_app(std::string name, std::string group, std::string state,
                       std::string app_id = {}) {
    exec::AppSpec app{};
    app.app = std::move(name);
    app.instance = "1";
    app.app_id = std::move(app_id);
    app.command = "/bin/true";
    app.function_group = std::move(group);
    app.reporting = true;
    exec::StateDependentStartupConfig config{};
    config.state = std::move(state);
    app.startup_configs.push_back(std::move(config));
    return app;
}

exec::SuiteManifest make_manifest(const std::string& root) {
    exec::SuiteManifest manifest{};
    manifest.version = 1;
    manifest.suite_id = "suite";
    manifest.run_id = "run-1";
    manifest.run_dir = root + "/run";
    manifest.artifacts_path = root + "/artifacts";
    manifest.manifest_path = root + "/manifest.json";
    manifest.exec_manager = "exec_manager";

    exec::FunctionGroupConfig default_group{};
    default_group.name = "default";
    default_group.states = {"Off", "Running"};
    default_group.initial_state = "Running";
    manifest.function_groups.push_back(std::move(default_group));
    exec::FunctionGroupConfig root_group{};
    root_group.name = "RootFG";
    root_group.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
    root_group.initial_state = "Startup";
    manifest.function_groups.push_back(std::move(root_group));

    manifest.apps.push_back(make_app("recd", "RootFG", "Startup", "RECD"));
    manifest.apps.push_back(make_app("chronod", "RootFG", "Startup", "CHRONOD"));
    exec::AppSpec bridge = make_app("metrics_bridge", "RootFG", "Run", "BRIDGE");
    bridge.cpus = *nexigen::runtime::CpuSet::from_cpus(std::array<std::uint32_t, 2>{0U, 1U});
    bridge.background_cpu_affinity =
        *nexigen::runtime::CpuSet::from_cpus(std::array<std::uint32_t, 1>{1U});
    bridge.resource_group = "bridge_group";
    bridge.startup_configs.front().args = {"--manifest-arg"};
    manifest.apps.push_back(std::move(bridge));
    manifest.apps.push_back(make_app("worker", "default", "Running", "WORKER"));

    manifest.recorder.process = "recd";
    manifest.time_base_process = "chronod";
    manifest.time_base_segment = "/nexigen-timebase-suite";

    exec::ResourceGroupConfig group{};
    group.name = "bridge_group";
    group.memory_limit_mb = 512U;
    group.cpus = *nexigen::runtime::CpuSet::from_cpus(std::array<std::uint32_t, 2>{0U, 1U});
    group.working_dir = "/tmp";
    group.cpu_quota_us = 0U;
    group.cpu_period_us = 100000U;
    group.memory_max_mb = 256U;
    manifest.resource_groups.push_back(std::move(group));

    exec::MetricsBridgeConfig bridge_config{};
    bridge_config.process = "metrics_bridge";
    bridge_config.probe_socket = "/run/nexigen-probe/probe.sock";
    bridge_config.probe_token_file = "/etc/nexigen/probe.token";
    bridge_config.max_series = 256U;
    bridge_config.sample_interval_ms = 500U;
    bridge_config.publish_interval_ms = 4000U;
    bridge_config.detail = true;
    bridge_config.lifetime_stats = true;
    CHECK(bridge_config.threads.main.set_name("bridge-main").has_value());
    bridge_config.threads.main.set_cpus(
        *nexigen::runtime::CpuSet::from_cpus(std::array<std::uint32_t, 1>{0U}));
    CHECK(bridge_config.threads.collector.set_name("bridge-col").has_value());
    bridge_config.threads.collector.set_cpus(
        *nexigen::runtime::CpuSet::from_cpus(std::array<std::uint32_t, 1>{0U}));
    CHECK(bridge_config.threads.logger.set_name("bridge-log").has_value());
    CHECK(bridge_config.threads.spool.set_name("bridge-spool").has_value());
    manifest.metrics_bridge = std::move(bridge_config);
    return manifest;
}

void test_metrics_bridge_config_serialization() {
    exec::MetricsBridgeConfig config{};
    config.process = "metrics_bridge";
    config.probe_socket = "/run/nexigen-probe/probe.sock";
    config.probe_token_file = "/etc/nexigen/probe.token";
    config.max_series = 256U;
    config.sample_interval_ms = 250U;
    config.publish_interval_ms = 3000U;
    config.detail = true;
    config.lifetime_stats = true;
    CHECK(config.threads.main.set_name("bridge-main").has_value());
    CHECK(config.threads.collector.set_name("bridge-col").has_value());
    CHECK(config.threads.collector.set_scheduler(nexigen::runtime::SchedulingPolicy::RR, 12)
              .has_value());
    config.threads.collector.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    CHECK(config.threads.logger.set_name("bridge-log").has_value());
    CHECK(config.threads.spool.set_name("bridge-spool").has_value());
    CHECK(config.validate().has_value());
    CHECK(config.to_string().find("probe.token") == std::string::npos);
    CHECK(config.to_string().find("<redacted>") != std::string::npos);
    CHECK(std::format("{}", config) == config.to_string());

    nlohmann::json document;
    exec::to_json(document, config);
    CHECK(document.contains("metrics_bridge") == false);
    exec::MetricsBridgeConfig decoded{};
    exec::from_json(document, decoded);
    CHECK(decoded == config);
    CHECK(decoded.threads.collector.policy() == nexigen::runtime::SchedulingPolicy::RR);
    CHECK(decoded.threads.collector.priority() == 12);
    CHECK(decoded.threads.collector.apply_mode() == nexigen::runtime::ThreadApplyMode::Required);

    exec::MetricsBridgeConfig hostile = config;
    exec::from_json(nlohmann::json::array(), hostile);
    CHECK(hostile == config);
    exec::from_json(nlohmann::json{{"process", 7}}, hostile);
    CHECK(hostile == config);
    exec::from_json(nlohmann::json{{"max_series", 0}}, hostile);
    CHECK(hostile == config);
    exec::from_json(nlohmann::json{{"sample_interval_ms", 2001}}, hostile);
    CHECK(hostile == config);
    exec::from_json(nlohmann::json{{"publish_interval_ms", 999}}, hostile);
    CHECK(hostile == config);
    exec::from_json(nlohmann::json{{"threads", nlohmann::json{{"main", 1}}}}, hostile);
    CHECK(hostile == config);
    exec::from_json(nlohmann::json{{"unknown_field", 1}}, hostile);
    CHECK(hostile == config);

    exec::MetricsBridgeConfig defaults{};
    CHECK(defaults.max_series == 128U);
    CHECK(defaults.sample_interval_ms == 1000U);
    CHECK(defaults.publish_interval_ms == 5000U);
    CHECK(!defaults.detail && !defaults.lifetime_stats);
    CHECK(!defaults.validate().has_value());

    exec::MetricsBridgeConfig limits = config;
    limits.max_series = 1025U;
    CHECK(!limits.validate().has_value());
    limits = config;
    limits.sample_interval_ms = 99U;
    CHECK(!limits.validate().has_value());
    limits = config;
    limits.publish_interval_ms = 60001U;
    CHECK(!limits.validate().has_value());
    limits = config;
    limits.probe_socket = "relative.sock";
    CHECK(!limits.validate().has_value());
    limits = config;
    limits.probe_token_file.clear();
    CHECK(!limits.validate().has_value());
    limits = config;
    limits.threads.collector.set_apply_mode(static_cast<nexigen::runtime::ThreadApplyMode>(9));
    CHECK(!limits.validate().has_value());
}

void test_manifest_section_and_generation() {
    const std::string root = "/tmp/opencode/nexigen-metrics-bridge-suite-" +
                             std::to_string(static_cast<long long>(::getpid()));
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    exec::SuiteManifest manifest = make_manifest(root);
    CHECK(exec::validate_suite_manifest(manifest).has_value());

    // @scenario exec/app-suite#Valid section generates config and launch args
    nlohmann::json document;
    exec::to_json(document, manifest);
    CHECK(document.contains("metrics_bridge"));
    CHECK(document["metrics_bridge"]["process"] == "metrics_bridge");
    {
        const nlohmann::json golden =
            load_schema_example("metrics-bridge-config/valid/section.json");
        CHECK(!golden.is_discarded());
        CHECK(schema_shape_matches(document["metrics_bridge"], golden));
        for (const char* name :
             {"unknown_key", "bad_process", "max_series_out_of_range",
              "sample_interval_out_of_range", "relative_probe_socket", "wrong_type"}) {
            const nlohmann::json bad =
                load_schema_example(std::string("metrics-bridge-config/invalid/") + name + ".json");
            CHECK(!bad.is_discarded());
            exec::MetricsBridgeConfig target = *manifest.metrics_bridge;
            const std::string before = target.to_string();
            exec::from_json(bad, target);
            CHECK(target.to_string() == before);
        }
    }
    exec::SuiteManifest decoded{};
    exec::from_json(document, decoded);
    CHECK(decoded.metrics_bridge.has_value());
    CHECK(decoded.metrics_bridge == manifest.metrics_bridge);
    CHECK(exec::validate_suite_manifest(decoded).has_value());

    // @scenario exec/app-suite#Absent section leaves suite unchanged
    // @scenario tools/nexigen-metrics-bridge#Missing section disables bridge
    exec::SuiteManifest absent = manifest;
    absent.metrics_bridge.reset();
    CHECK(exec::validate_suite_manifest(absent).has_value());
    CHECK(!exec::detail::write_metrics_bridge_config(absent, "metrics_bridge", root + "/absent")
               .has_value());
    nlohmann::json absent_doc;
    exec::to_json(absent_doc, absent);
    CHECK(!absent_doc.contains("metrics_bridge"));
    exec::SuiteManifest absent_decoded{};
    absent_decoded.metrics_bridge = manifest.metrics_bridge;
    exec::from_json(absent_doc, absent_decoded);
    CHECK(!absent_decoded.metrics_bridge.has_value());
    CHECK(exec::validate_suite_manifest(absent_decoded).has_value());

    // @scenario exec/app-suite#Invalid section is rejected before launch
    exec::SuiteManifest invalid = manifest;
    invalid.metrics_bridge->process = "missing";
    CHECK(!exec::validate_suite_manifest(invalid).has_value());
    invalid = manifest;
    invalid.metrics_bridge->process = "worker";
    CHECK(!exec::validate_suite_manifest(invalid).has_value());
    invalid = manifest;
    invalid.metrics_bridge->max_series = 0U;
    CHECK(!exec::validate_suite_manifest(invalid).has_value());
    invalid = manifest;
    invalid.metrics_bridge->sample_interval_ms = 2001U;
    CHECK(!exec::validate_suite_manifest(invalid).has_value());
    invalid = manifest;
    invalid.metrics_bridge->publish_interval_ms = 999U;
    CHECK(!exec::validate_suite_manifest(invalid).has_value());
    invalid = manifest;
    invalid.metrics_bridge->probe_token_file.clear();
    CHECK(!exec::validate_suite_manifest(invalid).has_value());

    // @scenario exec/app-suite#Bridge process inherits affinity and resource group
    // @scenario exec/app-suite#Bridge background pool and per-role CPU subsets are validated
    invalid = manifest;
    invalid.metrics_bridge->threads.collector.set_cpus(
        *nexigen::runtime::CpuSet::from_cpus(std::array<std::uint32_t, 1>{2U}));
    CHECK(!exec::validate_suite_manifest(invalid).has_value());
    invalid = manifest;
    invalid.apps[2].background_cpu_affinity =
        *nexigen::runtime::CpuSet::from_cpus(std::array<std::uint32_t, 1>{2U});
    CHECK(!exec::validate_suite_manifest(invalid).has_value());
    invalid = manifest;
    invalid.metrics_bridge->threads.main.set_cpus(
        *nexigen::runtime::CpuSet::from_cpus(std::array<std::uint32_t, 1>{1U}));
    CHECK(exec::validate_suite_manifest(invalid).has_value());
    invalid = manifest;
    invalid.apps[2].cpus = *nexigen::runtime::CpuSet::from_cpus(std::array<std::uint32_t, 1>{0U});
    invalid.apps[2].background_cpu_affinity =
        *nexigen::runtime::CpuSet::from_cpus(std::array<std::uint32_t, 1>{0U});
    invalid.metrics_bridge->threads.collector.set_cpus(
        *nexigen::runtime::CpuSet::from_cpus(std::array<std::uint32_t, 1>{0U}));
    CHECK(exec::validate_suite_manifest(invalid).has_value());

    // Dependency edges to/from bridge rejected.
    invalid = manifest;
    invalid.apps[3].startup_configs.front().dependencies.push_back(
        exec::ExecutionDependency{"metrics_bridge", exec::ProcessState::Running});
    CHECK(!exec::validate_suite_manifest(invalid).has_value());
    invalid = manifest;
    invalid.apps[2].startup_configs.front().dependencies.push_back(
        exec::ExecutionDependency{"worker", exec::ProcessState::Running});
    CHECK(!exec::validate_suite_manifest(invalid).has_value());

    // @scenario exec/app-suite#Per-role thread specs round-trip and reject invalid values
    invalid = manifest;
    static_cast<void>(invalid.metrics_bridge->threads.collector.set_scheduler(
        nexigen::runtime::SchedulingPolicy::FIFO, 10));
    CHECK(!exec::validate_suite_manifest(invalid).has_value());
    invalid.apps[2].allow_rt_priority = true;
    CHECK(exec::validate_suite_manifest(invalid).has_value());
    invalid.resource_groups.front().cpu_quota_us = 10000U;
    CHECK(!exec::validate_suite_manifest(invalid).has_value());
    invalid.resource_groups.front().cpu_quota_us = 0U;
    CHECK(exec::validate_suite_manifest(invalid).has_value());

    // Time-base binding remains strict.
    // @scenario exec/app-suite#Inconsistent time-base binding rejects before launch
    invalid = manifest;
    invalid.time_base_process.clear();
    CHECK(!exec::validate_suite_manifest(invalid).has_value());
    invalid = manifest;
    invalid.time_base_process = "missing";
    CHECK(!exec::validate_suite_manifest(invalid).has_value());

    // @scenario exec/app-suite#Generated EM and PHM channels are run-scoped
    // @scenario exec/app-suite#Time-base segment and telemetry profile are generated
    const std::string instance_dir = manifest.run_dir + "/metrics_bridge/1";
    std::filesystem::create_directories(instance_dir + "/settings", error);
    CHECK(exec::detail::generate_suite_telemetry_profile(manifest).has_value());
    CHECK(exec::detail::write_metrics_bridge_config(manifest, "metrics_bridge", instance_dir)
              .has_value());
    const std::string config_path = instance_dir + "/settings/metrics_bridge.json";
    CHECK(std::filesystem::exists(config_path));
    const auto generated = nlohmann::json::parse(read_file(config_path), nullptr, false);
    CHECK(generated.is_object());
    if (generated.is_object()) {
        CHECK(generated["version"] == 1);
        CHECK(generated["process"] == "metrics_bridge");
        CHECK(generated["run_id"] == "run-1");
        CHECK(generated["app_name"] == "metrics_bridge");
        CHECK(generated["app_id"] == "BRIDGE");
        CHECK(generated["metrics_service"] == "Nexigen/run-1/Metrics");
        CHECK(generated["log_service"] == "Nexigen/run-1/Log");
        CHECK(generated["em_state_service"] == "Nexigen/run-1/EM/State/metrics_bridge");
        CHECK(generated["phm_checkpoint_service"] == "Nexigen/run-1/PHM/BRIDGE");
        CHECK(generated["phm_health_service"] == "Nexigen/run-1/PHM/BRIDGE/health");
        CHECK(generated["probe_socket"] == "/run/nexigen-probe/probe.sock");
        CHECK(generated["probe_token_file"] == "/etc/nexigen/probe.token");
        CHECK(generated["max_series"] == 256);
        CHECK(generated["sample_interval_ms"] == 500);
        CHECK(generated["publish_interval_ms"] == 4000);
        CHECK(generated["detail"] == true);
        CHECK(generated["lifetime_stats"] == true);
        CHECK(generated["base_families"].size() == 6U);
        CHECK(generated["spool_path"] == instance_dir + "/telemetry-spool");
        CHECK(generated["spool_max_bytes"] == 16ULL * 1024ULL * 1024ULL);
        CHECK(generated["bridge_meter"] == "bridge");
        CHECK(generated["bridge_meter_version"] == "1");
        CHECK(generated["bridge_self_series_prefix"] == "bridge.");
        CHECK(generated["logger_counters"] == true);
        CHECK(generated["threads"]["main"]["cpus"] == nlohmann::json::array({0U}));
        CHECK(generated["threads"]["collector"]["cpus"] == nlohmann::json::array({0U}));
        CHECK(generated["threads"]["logger"]["name"] == "bridge-log");
        CHECK(generated["threads"]["logger"]["cpus"] == nlohmann::json::array({1U}));
        CHECK(generated["threads"]["spool"]["name"] == "bridge-spool");
        CHECK(generated["threads"]["spool"]["cpus"] == nlohmann::json::array({1U}));
        // @scenario tools/nexigen-metrics-bridge#Background pool feeds logger and spool workers
        // @scenario exec/root-function-group#RootFG bridge receives background pool and limits
        CHECK(generated["background_cpus"] == nlohmann::json::array({1U}));
        CHECK(generated["cpus"] == nlohmann::json::array({0U, 1U}));
        CHECK(generated["resource_group"] == "bridge_group");
        CHECK(generated["allow_rt_priority"] == false);
        CHECK(generated["cpu_quota_us"] == 0);
        CHECK(generated["cpu_period_us"] == 100000);
        // @scenario tools/nexigen-metrics-bridge#Resource group limits apply to the bridge process
        CHECK(generated["memory_limit_mb"] == 512);
        CHECK(generated["memory_max_mb"] == 256);
        CHECK(generated["working_dir"] == "/tmp");
        CHECK(generated["time_base_segment"] == "/nexigen-timebase-suite");
        CHECK(generated["telemetry_settings_path"] == manifest.artifacts_path + "/suite/telemetry");
    }
    const std::string telemetry_dir = exec::detail::suite_telemetry_profile_dir(manifest);
    CHECK(std::filesystem::exists(telemetry_dir + "/logging.json"));
    CHECK(std::filesystem::exists(telemetry_dir + "/metrics.json"));

    // Launch args append --app-id, --telemetry-settings and --config while
    // preserving manifest arguments.
    const exec::detail::SuiteLaunchPlan plan = exec::detail::resolve_suite_launch(
        manifest, manifest.apps[2], manifest.apps[2].startup_configs.front(), 1U, instance_dir);
    CHECK(plan.command.size() >= 8U);
    if (plan.command.size() >= 8U) {
        CHECK(plan.command[0] == "/bin/true");
        CHECK(plan.command[1] == "--manifest-arg");
        bool has_app_id = false, has_telemetry = false, has_config = false;
        for (std::size_t i = 1U; i + 1U < plan.command.size(); ++i) {
            if (plan.command[i] == "--app-id" && plan.command[i + 1U] == "BRIDGE") {
                has_app_id = true;
            }
            if (plan.command[i] == "--telemetry-settings" &&
                plan.command[i + 1U] == telemetry_dir) {
                has_telemetry = true;
            }
            if (plan.command[i] == "--config" && plan.command[i + 1U] == config_path) {
                has_config = true;
            }
        }
        CHECK(has_app_id);
        CHECK(has_telemetry);
        CHECK(has_config);
    }

    // @scenario exec/app-suite#Absent time base produces empty segment
    exec::SuiteManifest no_time_base = manifest;
    no_time_base.time_base_process.clear();
    no_time_base.time_base_segment.clear();
    CHECK(exec::validate_suite_manifest(no_time_base).has_value());
    const std::string no_tb_dir = no_time_base.run_dir + "/metrics_bridge/1";
    CHECK(exec::detail::write_metrics_bridge_config(no_time_base, "metrics_bridge", no_tb_dir)
              .has_value());
    const auto no_tb_doc = nlohmann::json::parse(
        read_file(no_tb_dir + "/settings/metrics_bridge.json"), nullptr, false);
    CHECK(no_tb_doc.is_object() && no_tb_doc["time_base_segment"] == "");

    // @scenario exec/app-suite#Inconsistent bridge lifecycle channels reject before launch
    CHECK(!exec::detail::write_metrics_bridge_config(manifest, "worker", instance_dir).has_value());
    exec::SuiteManifest bad_identity = manifest;
    bad_identity.metrics_bridge.reset();
    CHECK(!exec::detail::write_metrics_bridge_config(bad_identity, "metrics_bridge", instance_dir)
               .has_value());
    bad_identity = manifest;
    bad_identity.run_id = "bad run";
    CHECK(!exec::detail::write_metrics_bridge_config(bad_identity, "metrics_bridge", instance_dir)
               .has_value());
    bad_identity = manifest;
    bad_identity.apps[2].app_id = "bad id!";
    CHECK(!exec::detail::write_metrics_bridge_config(bad_identity, "metrics_bridge", instance_dir)
               .has_value());

    std::filesystem::remove_all(root, error);
}

} // namespace

int main() {
    test_metrics_bridge_config_serialization();
    test_manifest_section_and_generation();
    std::printf("metrics_bridge_suite_test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
