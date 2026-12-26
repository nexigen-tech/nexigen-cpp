// nexigen::exec — edge-path tests for tracker, monitor, cgroup helpers and
// telemetry profile generation.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/core/integrity/sha256.hpp>
#include <nexigen/exec/control/function_group_registry.hpp>
#include <nexigen/exec/control/platform_controls.hpp>
#include <nexigen/exec/control/root_function_group.hpp>
#include <nexigen/exec/instance/deterministic_client.hpp>
#include <nexigen/exec/instance/machine_manifest.hpp>
#include <nexigen/exec/instance/manifest_accessor.hpp>
#include <nexigen/exec/process/process_lifecycle.hpp>
#include <nexigen/exec/resource/admission_control.hpp>
#include <nexigen/exec/resource/detail/cpu_stat.hpp>
#include <nexigen/exec/state/detail/time_base_gate.hpp>
#include <nexigen/exec/suite/detail/run_scope_check.hpp>
#include <nexigen/exec/suite/detail/suite_json.hpp>
#include <nexigen/exec/suite/detail/suite_launch_plan.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/exec/control/detail/execution_time_monitor.hpp>
#include <nexigen/exec/control/execution_manager_metrics.hpp>
#include <nexigen/exec/detail/cgroup_accounting.hpp>
#include <nexigen/exec/process/detail/path_utils.hpp>
#include <nexigen/exec/suite/detail/suite_helpers.hpp>
#include <nexigen/exec/suite/suite_status_snapshot.hpp>
#include <nexigen/exec/detail/suite_telemetry_profile.hpp>
#include <nexigen/exec/resource/cgroup_budget.hpp>
#include <nexigen/exec/state/execution_state_tracker.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace exec = nexigen::exec;
namespace detail = nexigen::exec::detail;
namespace core = nexigen::core;
namespace runtime = nexigen::runtime;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

std::string unique_dir(std::string_view tag) {
    static int counter = 0;
    ++counter;
    return "/tmp/opencode/nexigen_exec_edge_" + std::string(tag) + "_" +
           std::to_string(static_cast<long long>(::getpid())) + "_" + std::to_string(counter);
}

void write_text(const std::string& path, std::string_view text) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << text;
}

exec::AppSpec make_app(std::string name, std::string group, std::string state) {
    exec::AppSpec app{};
    app.app = std::move(name);
    app.instance = "1";
    app.app_id = app.app;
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

    manifest.apps.push_back(make_app("recd", "RootFG", "Startup"));
    manifest.apps.push_back(make_app("chronod", "RootFG", "Startup"));
    exec::AppSpec bridge = make_app("metrics_bridge", "RootFG", "Run");
    bridge.app_id = "BRIDGE";
    bridge.resource_group = "bridge_group";
    manifest.apps.push_back(std::move(bridge));
    manifest.apps.push_back(make_app("worker", "default", "Running"));

    manifest.recorder.process = "recd";
    manifest.time_base_process = "chronod";
    manifest.time_base_segment = "/nexigen-timebase-suite";

    exec::ResourceGroupConfig group{};
    group.name = "bridge_group";
    group.cpu_period_us = 100000U;
    manifest.resource_groups.push_back(std::move(group));

    exec::MetricsBridgeConfig bridge_config{};
    bridge_config.process = "metrics_bridge";
    bridge_config.max_series = 128U;
    bridge_config.sample_interval_ms = 1000U;
    bridge_config.publish_interval_ms = 4000U;
    NX_CHECK(bridge_config.threads.main.set_name("bridge-main").has_value());
    NX_CHECK(bridge_config.threads.collector.set_name("bridge-col").has_value());
    NX_CHECK(bridge_config.threads.logger.set_name("bridge-log").has_value());
    NX_CHECK(bridge_config.threads.spool.set_name("bridge-spool").has_value());
    manifest.metrics_bridge = std::move(bridge_config);
    return manifest;
}

void test_state_tracker_edges() {
    exec::ExecutionStateTracker tracker{};
    tracker.register_process("daemon", exec::ProcessType::Daemon, true);
    tracker.register_process("daemon", exec::ProcessType::Daemon, true, nullptr, 1, true);
    NX_CHECK(tracker.optional("daemon"));
    NX_CHECK(tracker.reporting("daemon"));
    NX_CHECK(!tracker.optional("missing"));
    NX_CHECK(!tracker.reporting("missing"));
    tracker.set_optional("missing", true);
    tracker.set_optional("daemon", false);
    NX_CHECK(!tracker.optional("daemon"));
    tracker.set_optional("daemon", true);

    NX_CHECK(!tracker.report_execution_state("missing", nexigen::contracts::AppState::Running));
    tracker.register_process("oneshot", exec::ProcessType::Oneshot, false);
    NX_CHECK(!tracker.report_execution_state("oneshot", nexigen::contracts::AppState::Running));
    NX_CHECK(tracker.process_state("missing") == exec::ProcessState::Idle);
    NX_CHECK(tracker.state("missing") == nexigen::contracts::AppState::Unknown);
    NX_CHECK(tracker.config("missing") == nullptr);
    NX_CHECK(tracker.attempt("missing") == 0U);
    NX_CHECK(!tracker.on_exit("missing", 0));
    NX_CHECK(tracker.state("daemon") == nexigen::contracts::AppState::Unknown);
    tracker.on_launch("daemon");
    NX_CHECK(tracker.report_execution_state("daemon", nexigen::contracts::AppState::Running));
    NX_CHECK(tracker.state("daemon") == nexigen::contracts::AppState::Running);
    NX_CHECK(tracker.ready("daemon"));
    NX_CHECK(tracker.report_execution_state("daemon", nexigen::contracts::AppState::Failed) ==
             false);
    tracker.on_stop("daemon");
    NX_CHECK(!tracker.report_execution_state("daemon", nexigen::contracts::AppState::Running));
    NX_CHECK(tracker.state("daemon") == nexigen::contracts::AppState::Unknown);
    tracker.on_stop("missing");
    tracker.on_launch("missing");
    tracker.on_reaped("missing");
    tracker.on_start("missing");
    tracker.on_reaped("daemon");
    NX_CHECK(tracker.state("daemon") == nexigen::contracts::AppState::Exited);
    NX_CHECK(!tracker.on_exit("daemon", 3));
    NX_CHECK(tracker.state("daemon") == nexigen::contracts::AppState::Failed);
    tracker.register_process("missing", exec::ProcessType::Oneshot, false);
    NX_CHECK(tracker.on_exit("missing", 0));
    NX_CHECK(tracker.state("missing") == nexigen::contracts::AppState::Exited);
    tracker.register_process("oneshot", exec::ProcessType::Oneshot, false);
    NX_CHECK(tracker.on_exit("oneshot", 0));
    NX_CHECK(tracker.run_confirmed());
    const std::string names[] = {"missing"};
    NX_CHECK(tracker.run_confirmed(names));
    const std::string unknown_name[] = {"nope"};
    NX_CHECK(!tracker.run_confirmed(unknown_name));
    NX_CHECK(exec::to_string(tracker) == tracker.to_string());
    NX_CHECK(tracker.to_string().find("daemon/") != std::string::npos);
}

void test_execution_time_monitor_edges() {
    detail::ExecutionTimeMonitor idle{};
    idle.sample();
    NX_CHECK(!idle.tracks("g"));
    NX_CHECK(!idle.throttled("g"));
    NX_CHECK(idle.throttled_usec("g") == 0U);
    NX_CHECK(idle.group_count() == 0U);
    NX_CHECK(!idle.has_tick_jitter());
    idle.record_tick_duration_us(1.0);
    NX_CHECK(idle.tick_jitter_snapshot().count == 0U);
    NX_CHECK(!idle.tick_jitter_record().has_value());
    const auto missing = idle.register_aggregate_counters();
    NX_CHECK(!missing.has_value());
    NX_CHECK(missing.error().code == core::ErrorCode::NotInitialized);
    idle.add_aggregate("x", 1U);
    NX_CHECK(idle.aggregate_value("x") == 0U);
    NX_CHECK(idle.to_string().find("groups=0") != std::string::npos);

    exec::SuiteManifest manifest{};
    manifest.version = 1;
    manifest.run_id = "run-monitor";
    manifest.suite_id = "suite";
    manifest.cgroup_root = unique_dir("missing_cgroup");
    exec::ResourceGroupConfig group{};
    group.name = "g";
    group.cpu_quota_us = 10000U;
    group.cpu_period_us = 100000U;
    manifest.resource_groups.push_back(group);
    detail::ExecutionTimeMonitor monitor{};
    NX_CHECK(monitor.initialize(manifest).has_value());
    NX_CHECK(monitor.group_count() == 1U);
    monitor.sample();
    NX_CHECK(monitor.throttled_usec("g") == 0U);
    NX_CHECK(monitor.aggregate_value("unknown") == 0U);

    exec::SuiteManifest no_groups{};
    no_groups.version = 1;
    no_groups.run_id = "run-monitor";
    no_groups.suite_id = "suite";
    no_groups.cgroup_root = manifest.cgroup_root;
    detail::ExecutionTimeMonitor no_group_monitor{};
    NX_CHECK(no_group_monitor.initialize(no_groups).has_value());
    NX_CHECK(no_group_monitor.group_count() == 0U);
    NX_CHECK(no_group_monitor.has_tick_jitter());
    NX_CHECK(no_group_monitor.register_aggregate_counters().has_value());

    exec::SuiteManifest bad_group{};
    bad_group.version = 1;
    bad_group.run_id = "run-monitor";
    bad_group.suite_id = "suite";
    bad_group.cgroup_root = manifest.cgroup_root;
    exec::ResourceGroupConfig unnamed{};
    unnamed.cpu_quota_us = 10000U;
    unnamed.cpu_period_us = 100000U;
    bad_group.resource_groups.push_back(unnamed);
    detail::ExecutionTimeMonitor bad_monitor{};
    NX_CHECK(!bad_monitor.initialize(bad_group).has_value());
}

void test_cgroup_budget_edges() {
    NX_CHECK(!exec::valid_cgroup_segment(""));
    NX_CHECK(!exec::valid_cgroup_segment("."));
    NX_CHECK(!exec::valid_cgroup_segment(".."));
    NX_CHECK(!exec::valid_cgroup_segment("bad/segment"));
    NX_CHECK(!exec::valid_cgroup_segment("bad name"));
    NX_CHECK(!exec::valid_cgroup_segment("a..b"));
    NX_CHECK(!exec::valid_cgroup_segment(std::string(129, 'a')));
    NX_CHECK(exec::valid_cgroup_segment("run_1-a.b"));

    exec::SuiteManifest manifest{};
    manifest.version = 1;
    manifest.run_id = "run-1";
    manifest.suite_id = "suite";
    manifest.apps.push_back(make_app("app", "default", "Running"));
    NX_CHECK(exec::cgroup_slice_path(manifest).find("/nexigen/run-1/suite") != std::string::npos);
    exec::ResourceGroupConfig group{};
    group.name = "bad/group";
    NX_CHECK(exec::resource_group_cgroup_path(manifest, group).empty());
    group.name = "group";
    NX_CHECK(!exec::resource_group_cgroup_path(manifest, group).empty());
    manifest.suite_id.clear();
    NX_CHECK(exec::cgroup_slice_path(manifest).empty());
    NX_CHECK(exec::resource_group_cgroup_path(manifest, group).empty());
    NX_CHECK(exec::application_cgroup_path(manifest, manifest.apps[0]).empty());
    NX_CHECK(exec::application_cgroup_path(manifest, "bad/name", "1", "").empty());
    manifest.suite_id = "suite";
    NX_CHECK(!exec::application_cgroup_path(manifest, manifest.apps[0]).empty());
    manifest.apps[0].resource_group = "bad/group";
    NX_CHECK(!exec::validate_cgroup_paths(manifest).has_value());
    NX_CHECK(!exec::cleanup_suite_cgroups(manifest).has_value());
    manifest.apps[0].resource_group.clear();
    manifest.suite_id = "suite";
    manifest.apps.clear();
    group.name = "bad/group";
    manifest.resource_groups.push_back(group);
    NX_CHECK(!exec::validate_cgroup_paths(manifest).has_value());
    manifest.resource_groups.clear();
    group.name = "group";
    manifest.resource_groups.push_back(group);
    manifest.apps.push_back(make_app("app", "default", "Running"));
    NX_CHECK(exec::cleanup_suite_cgroups(manifest).has_value()); // absent slice is a no-op

    // Budgeted group with unwritable cpu.max/memory.max (directory at path).
    {
        const std::string root = unique_dir("cgroup_fail");
        std::error_code error;
        std::filesystem::create_directories(root + "/cg", error);
        exec::SuiteManifest bad = manifest;
        bad.run_id = "run-1";
        bad.suite_id = "suite";
        bad.cgroup_root = root + "/cg";
        exec::ResourceGroupConfig budgeted{};
        budgeted.name = "g";
        budgeted.cpu_quota_us = 10000U;
        budgeted.cpu_period_us = 100000U;
        budgeted.memory_max_mb = 16U;
        bad.resource_groups = {budgeted};
        bad.apps = {make_app("app", "default", "Running")};
        const std::string group_path = exec::resource_group_cgroup_path(bad, budgeted);
        std::filesystem::create_directories(group_path + "/cpu.max", error);
        NX_CHECK(!exec::prepare_resource_groups(bad).has_value());
        std::filesystem::remove(group_path + "/cpu.max", error);
        std::filesystem::create_directories(group_path + "/memory.max", error);
        NX_CHECK(!exec::prepare_resource_groups(bad).has_value());
        std::filesystem::remove_all(root, error);
    }
    // Unwritable subtree_control: required path fails, accounting path degrades.
    {
        const std::string root = unique_dir("subtree_fail");
        std::error_code error;
        std::filesystem::create_directories(root + "/cg/cgroup.subtree_control", error);
        exec::SuiteManifest bad = manifest;
        bad.cgroup_root = root + "/cg";
        exec::ResourceGroupConfig budgeted{};
        budgeted.name = "g";
        budgeted.cpu_quota_us = 10000U;
        budgeted.cpu_period_us = 100000U;
        bad.resource_groups = {budgeted};
        bad.apps = {make_app("app", "default", "Running")};
        NX_CHECK(!exec::prepare_resource_groups(bad).has_value());

        exec::SuiteManifest accounting = bad;
        accounting.resource_groups = {};
        accounting.apps = {make_app("app", "plain", "Running")};
        const auto failures_before = exec::cgroup_accounting_failures_total();
        NX_CHECK(exec::prepare_resource_groups(accounting).has_value());
        NX_CHECK(exec::cgroup_accounting_failures_total() > failures_before);
        std::filesystem::remove_all(root, error);
    }
}

void test_cgroup_budget_more_edges() {
    // Budgeted leaf that already exists as a regular file fails setup fatally.
    {
        const std::string root = unique_dir("cgroup_leaf_file");
        exec::SuiteManifest manifest = make_manifest(root);
        manifest.cgroup_root = root + "/cg";
        manifest.resource_groups[0].cpu_quota_us = 10000U;
        manifest.resource_groups[0].cpu_period_us = 100000U;
        manifest.apps[2].resource_group = "bridge_group";
        const std::string leaf = exec::application_cgroup_path(manifest, manifest.apps[2]);
        std::error_code error;
        std::filesystem::create_directories(std::filesystem::path(leaf).parent_path(), error);
        write_text(leaf, "not-a-directory");
        const auto status = exec::prepare_resource_groups(manifest);
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == core::ErrorCode::SystemError);
        }
        std::filesystem::remove_all(root, error);
    }
    // Unknown resource-group name on an app takes the unbudgeted find_group miss.
    {
        const std::string root = unique_dir("cgroup_unknown_group");
        exec::SuiteManifest manifest = make_manifest(root);
        manifest.cgroup_root = root + "/cg";
        manifest.apps[2].resource_group = "unknown";
        NX_CHECK(exec::prepare_resource_groups(manifest).has_value());
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }
    // Unsafe app segment is rejected before filesystem access.
    {
        exec::SuiteManifest manifest = make_manifest(unique_dir("cgroup_bad_app"));
        manifest.apps[0].app = "bad/app";
        NX_CHECK(!exec::validate_cgroup_paths(manifest).has_value());
    }
    // Control file symlinked to /dev/full exercises the write-error branch.
    {
        const std::string root = unique_dir("cgroup_write_full");
        std::error_code error;
        std::filesystem::create_directories(root + "/cg", error);
        std::filesystem::create_symlink("/dev/full", root + "/cg/cgroup.subtree_control", error);
        exec::SuiteManifest manifest = make_manifest(root);
        manifest.cgroup_root = root + "/cg";
        manifest.resource_groups[0].cpu_quota_us = 10000U;
        manifest.resource_groups[0].cpu_period_us = 100000U;
        manifest.apps[2].resource_group = "bridge_group";
        static_cast<void>(exec::prepare_resource_groups(manifest));
        std::filesystem::remove_all(root, error);
    }
}

void test_telemetry_profile_more_edges() {
    const std::string root = unique_dir("profile_more");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    exec::SuiteManifest manifest = make_manifest(root);
    const std::string instance_dir = root + "/instance";
    exec::SuiteManifest bad_bridge = manifest;
    bad_bridge.metrics_bridge->max_series = 0U;
    NX_CHECK(!detail::write_metrics_bridge_config(bad_bridge, "metrics_bridge", instance_dir)
                  .has_value());

    // A long process name keeps the bridge app valid but overflows nested service paths.
    exec::SuiteManifest long_bridge = manifest;
    const std::string long_name(200U, 'b');
    long_bridge.metrics_bridge->process = long_name;
    long_bridge.apps[2].app = long_name;
    long_bridge.apps[2].app_id = "BRIDGE";
    NX_CHECK(
        !detail::write_metrics_bridge_config(long_bridge, long_name, instance_dir).has_value());

    // Profile write failure when a target profile file path is a directory.
    exec::SuiteManifest profile_fail = make_manifest(root);
    const std::string profile_dir = detail::suite_telemetry_profile_dir(profile_fail);
    std::filesystem::create_directories(profile_dir + "/logging.json", error);
    NX_CHECK(!detail::generate_suite_telemetry_profile(profile_fail).has_value());
    std::filesystem::remove_all(root, error);
}

void test_telemetry_profile_edges() {
    const std::string root = unique_dir("profile");
    std::error_code error;
    std::filesystem::create_directories(root + "/settings", error);
    exec::SuiteManifest manifest = make_manifest(root);
    const std::string instance_dir = root + "/instance";
    NX_CHECK(
        detail::write_metrics_bridge_config(manifest, "metrics_bridge", instance_dir).has_value());

    // Missing bridge app and missing/empty resource group.
    exec::SuiteManifest no_app = manifest;
    no_app.apps.erase(no_app.apps.begin() + 2);
    NX_CHECK(
        !detail::write_metrics_bridge_config(no_app, "metrics_bridge", instance_dir).has_value());
    exec::SuiteManifest empty_group = manifest;
    empty_group.apps[2].resource_group.clear();
    NX_CHECK(detail::write_metrics_bridge_config(empty_group, "metrics_bridge", instance_dir)
                 .has_value());
    exec::SuiteManifest missing_group = manifest;
    missing_group.apps[2].resource_group = "missing";
    NX_CHECK(detail::write_metrics_bridge_config(missing_group, "metrics_bridge", instance_dir)
                 .has_value());

    // Instance directory creation failure (parent is a file).
    const std::string blocker = root + "/blocker";
    write_text(blocker, "file");
    NX_CHECK(!detail::write_metrics_bridge_config(manifest, "metrics_bridge", blocker + "/sub")
                  .has_value());
    NX_CHECK(!detail::write_suite_recorder_config(manifest, "recd", blocker + "/sub").has_value());

    // Raw video service outside the run scope is rejected.
    exec::SuiteManifest raw_out = manifest;
    raw_out.recorder.video_raw_services = {"Nexigen/other-run/Video/raw"};
    NX_CHECK(!detail::write_suite_recorder_config(raw_out, "recd", instance_dir).has_value());

    // Out-of-scope metrics/tracing profiles are rejected.
    manifest.settings_path = root + "/settings";
    write_text(root + "/settings/metrics.json",
               R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/other-run/Metrics"}}})");
    NX_CHECK(!detail::generate_suite_telemetry_profile(manifest).has_value());
    std::filesystem::remove(root + "/settings/metrics.json", error);
    write_text(root + "/settings/tracing.json",
               R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/other-run/Tracing"}}})");
    NX_CHECK(!detail::generate_suite_telemetry_profile(manifest).has_value());
    std::filesystem::remove(root + "/settings/tracing.json", error);
    NX_CHECK(detail::generate_suite_telemetry_profile(manifest).has_value());
    std::filesystem::remove_all(root, error);
}

void test_cgroup_accounting_edges() {
    const auto empty = detail::read_cgroup_accounting("");
    NX_CHECK(!empty.has_value());
    const std::string root = unique_dir("accounting");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    write_text(root + "/cpu.stat",
               "garbage\nunknown_key 5\nusage_usec nope\nusage_usec 42\nnr_throttled 3\n");
    write_text(root + "/memory.current", "not-a-number\n");
    write_text(root + "/memory.stat", "cache 1\n");
    const auto sample = detail::read_cgroup_accounting(root);
    NX_CHECK(sample.has_value());
    if (sample.has_value()) {
        NX_CHECK(sample->cpu_usage_usec == 42U);
        NX_CHECK(sample->cpu_stat_available);
        NX_CHECK(sample->memory_stat_available);
        NX_CHECK(sample->to_string().find("CgroupAccounting") != std::string::npos);
        nlohmann::json encoded;
        detail::to_json(encoded, *sample);
        detail::CgroupAccounting restored{};
        detail::from_json(encoded, restored);
        NX_CHECK(restored.cpu_usage_usec == 42U);
        detail::from_json(nlohmann::json::array(), restored);
        detail::from_json(nlohmann::json{{"cpu_usage_usec", "bad"}}, restored);
        NX_CHECK(restored.cpu_usage_usec == 42U);
    }
    std::filesystem::remove_all(root, error);
}

void test_metrics_bridge_config_json_edges() {
    exec::MetricsBridgeConfig config{};
    // Direct from_json returns void; verify the target is unchanged on hostile input.
    config.process = "keep";
    exec::from_json(nlohmann::json{{"process", std::string("a\0b", 3)},
                                   {"max_series", 128U},
                                   {"sample_interval_ms", 1000U},
                                   {"publish_interval_ms", 4000U}},
                    config);
    NX_CHECK(config.process == "keep");
    exec::from_json(nlohmann::json{{"process", "bridge"},
                                   {"max_series", 5000000000ULL},
                                   {"sample_interval_ms", 1000U},
                                   {"publish_interval_ms", 4000U}},
                    config);
    NX_CHECK(config.process == "keep");
    exec::from_json(nlohmann::json{{"process", "bridge"},
                                   {"max_series", 128U},
                                   {"sample_interval_ms", 1000U},
                                   {"publish_interval_ms", 4000U}},
                    config);
    NX_CHECK(config.process == "bridge");
    exec::from_json(nlohmann::json{{"process", "bridge"},
                                   {"max_series", 128U},
                                   {"sample_interval_ms", 1000U},
                                   {"publish_interval_ms", 4000U},
                                   {"threads", 7}},
                    config);
    NX_CHECK(config.process == "bridge");
    exec::from_json(nlohmann::json{{"process", "bridge"},
                                   {"max_series", 128U},
                                   {"sample_interval_ms", 1000U},
                                   {"publish_interval_ms", 4000U},
                                   {"threads", nlohmann::json::object({{"bogus", 1}})}},
                    config);
    exec::from_json(
        nlohmann::json{{"process", "bridge"},
                       {"max_series", 128U},
                       {"sample_interval_ms", 1000U},
                       {"publish_interval_ms", 4000U},
                       {"threads", nlohmann::json::object({{"main", nlohmann::json::object()}})}},
        config);
    exec::MetricsBridgeThreadsConfig threads{};
    nlohmann::json threads_json;
    exec::to_json(threads_json, config.threads);
    exec::from_json(threads_json, threads);
    NX_CHECK(threads.to_string().find("MetricsBridgeThreadsConfig") != std::string::npos);
}

void test_manifest_validation_edges() {
    const std::string root = unique_dir("manifest_validation");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    exec::SuiteManifest manifest = make_manifest(root);
    NX_CHECK(exec::validate_suite_manifest(manifest).has_value());

    exec::SuiteManifest bad = manifest;
    bad.exec_manager.clear();
    NX_CHECK(!exec::validate_suite_manifest(bad).has_value());
    bad = manifest;
    bad.recorder.session_root = "relative/sessions";
    NX_CHECK(!exec::validate_suite_manifest(bad).has_value());
    bad = manifest;
    bad.apps[3].startup_configs.front().dependencies.push_back(
        exec::ExecutionDependency{"metrics_bridge", exec::ProcessState::Running});
    NX_CHECK(!exec::validate_suite_manifest(bad).has_value());
    bad = manifest;
    bad.apps[2].resource_group.clear();
    static_cast<void>(exec::validate_suite_manifest(bad));
    bad = manifest;
    bad.apps[2].resource_group = "missing";
    static_cast<void>(exec::validate_suite_manifest(bad));
    bad = manifest;
    bad.metrics_bridge->threads.main.set_apply_mode(static_cast<runtime::ThreadApplyMode>(99));
    NX_CHECK(!exec::validate_suite_manifest(bad).has_value());
    bad = manifest;
    runtime::CpuSet offline{};
    NX_CHECK(offline.add(1023).has_value());
    bad.metrics_bridge->threads.main.set_cpus(offline);
    NX_CHECK(!exec::validate_suite_manifest(bad).has_value());
    bad = manifest;
    NX_CHECK(bad.metrics_bridge->threads.collector.set_scheduler(runtime::SchedulingPolicy::RR, 5)
                 .has_value());
    NX_CHECK(!exec::validate_suite_manifest(bad).has_value());
    bad = manifest;
    bad.apps[3].background_cpu_affinity = offline;
    NX_CHECK(!exec::validate_suite_manifest(bad).has_value());

    // Path and dependency helper edges.
    NX_CHECK(detail::safe_id("..") == false);
    NX_CHECK(detail::has_parent_segment("a/../b"));
    NX_CHECK(detail::directory_of("plain") == ".");
    NX_CHECK(detail::directory_of("/root") == "/");
    NX_CHECK(detail::absolute_from_cwd("/abs") == "/abs");
    NX_CHECK(!detail::current_directory().empty());
    exec::AppSpec worker = bad.apps[3];
    worker.startup_configs.front().dependencies = {
        exec::ExecutionDependency{"missing", exec::ProcessState::Running}};
    const auto no_app = [](std::string_view) { return exec::ProcessState::Idle; };
    const auto no_state = [](std::string_view) { return nexigen::contracts::AppState::Unknown; };
    const auto no_active = [](std::string_view) { return std::string_view{}; };
    NX_CHECK(!detail::dependencies_ready(manifest, worker, "Running", no_app, no_state, false));
    NX_CHECK(!detail::dependency_failed(manifest, worker, "Running", no_state));
    NX_CHECK(detail::max_dependency_startup_ns(manifest, worker, "Running", no_active) == 0U);
    worker.startup_configs.front().dependencies.clear();
    NX_CHECK(detail::max_dependency_startup_ns(manifest, worker, "MissingState", no_active) == 0U);
    NX_CHECK(detail::dependencies_ready(manifest, worker, "MissingState", no_app, no_state, false));
    NX_CHECK(!detail::dependency_failed(manifest, worker, "MissingState", no_state));
    // Telemetry path helpers with default and configured selections.
    NX_CHECK(detail::suite_recorder_session_root(manifest).find("/artifacts/suite/sessions") !=
             std::string::npos);
    NX_CHECK(detail::suite_recorder_time_base_segment(manifest) == "/nexigen-timebase-suite");
    exec::SuiteManifest recorder_time_base = manifest;
    recorder_time_base.recorder.time_base_segment = "/custom-timebase";
    NX_CHECK(detail::suite_recorder_time_base_segment(recorder_time_base) == "/custom-timebase");
    exec::SuiteManifest bridge_dep = manifest;
    exec::AppSpec helper = bridge_dep.apps[1];
    helper.app = "helper";
    helper.app_id = "HELPER";
    helper.startup_configs.clear();
    exec::StateDependentStartupConfig helper_run{};
    helper_run.state = "Run";
    helper.startup_configs.push_back(std::move(helper_run));
    bridge_dep.apps.push_back(std::move(helper));
    bridge_dep.apps[2].startup_configs.front().dependencies.push_back(
        exec::ExecutionDependency{"helper", exec::ProcessState::Running});
    NX_CHECK(!exec::validate_suite_manifest(bridge_dep).has_value());
    std::filesystem::remove_all(root, error);
}

void test_snapshot_and_metrics_edges() {
    exec::SuiteStatusSnapshot snapshot{};
    exec::from_json(nlohmann::json::object(), snapshot);
    exec::SuiteStatusApp app{};
    app.set_app("keep");
    exec::from_json(nlohmann::json::object(), app);
    NX_CHECK(app.app_text() == "keep");
    const auto before = app.to_string();
    exec::from_json(nlohmann::json{{"phase_reported", "bad"}}, app);
    NX_CHECK(app.to_string() == before);
    exec::from_json(nlohmann::json{{"apps", nlohmann::json::array({1})}}, snapshot);
    NX_CHECK(snapshot.app_count == 0U);
    exec::from_json(nlohmann::json{{"app_id", 5}}, app);
    NX_CHECK(app.app_text() == "keep");
    exec::from_json(nlohmann::json{{"app_id", "bad id"}}, app);
    NX_CHECK(app.app_text() == "keep");

    exec::ExecutionManagerMetrics metrics{0U};
    NX_CHECK(metrics.start().has_value());
    NX_CHECK(metrics.register_aggregate_counters().has_value());
    NX_CHECK(metrics.register_aggregate_counters().has_value());
    NX_CHECK(metrics.to_string().find("ExecutionManagerMetrics") != std::string::npos);
    metrics.add_aggregate("exec.app_launch_total", 2U);
    NX_CHECK(metrics.aggregate_value("exec.app_launch_total") == 2U);
    NX_CHECK(metrics.aggregate_value("missing") == 0U);

    // Exhaust the provider counter pool: group creation fails first, then aggregate registration.
    exec::ExecutionManagerMetrics saturated{0U};
    for (int i = 0; i < 14; ++i) {
        NX_CHECK(saturated.register_group("g" + std::to_string(i)).has_value());
    }
    NX_CHECK(!saturated.register_group("overflow").has_value());
    NX_CHECK(!saturated.register_aggregate_counters().has_value());
}

void test_text_grammar_and_helper_edges() {
    std::vector<std::string> strings;
    NX_CHECK(!detail::read_string_array(nlohmann::json::array(), "x", strings));
    NX_CHECK(!detail::read_string_array(nlohmann::json{{"x", nlohmann::json::array({1})}}, "x",
                                        strings));
    NX_CHECK(detail::read_string_array(nlohmann::json{{"x", nlohmann::json::array({"a"})}}, "x",
                                       strings));
    std::vector<std::uint32_t> cpus;
    NX_CHECK(
        !detail::read_cpu_array(nlohmann::json{{"x", nlohmann::json::array({-1})}}, "x", cpus));
    NX_CHECK(!detail::read_cpu_array(
        nlohmann::json{
            {"x", nlohmann::json::array({nlohmann::json::number_unsigned_t{5000000000ULL}})}},
        "x", cpus));
    NX_CHECK(detail::read_cpu_array(nlohmann::json{{"x", nlohmann::json::array({1U})}}, "x", cpus));

    NX_CHECK(detail::run_scoped_channel("run-a", "..").empty());
    NX_CHECK(detail::run_scoped_channel("run-a", "/bad").empty());
    NX_CHECK(
        detail::run_scoped_channel("run-a", std::string(120U, 'a') + "/" + std::string(120U, 'b'))
            .empty());
    NX_CHECK(!detail::run_scoped_service_in_scope("run-a", std::string(300U, 'a')));

    // deleted cwd makes getcwd fail for both helpers.
    const std::string saved = detail::current_directory();
    const std::string gone = unique_dir("cwd_gone");
    std::error_code error;
    std::filesystem::create_directories(gone, error);
    NX_CHECK(::chdir(gone.c_str()) == 0);
    std::filesystem::remove(gone, error);
    NX_CHECK(detail::current_directory().empty());
    NX_CHECK(detail::absolute_from_cwd("relative") == "relative");
    NX_CHECK(::chdir(saved.c_str()) == 0);

    exec::ProcessLifecycleEvent event{};
    exec::from_json(nlohmann::json{{"app", "a"}, {"state", "Running"}}, event);
    exec::from_json(nlohmann::json{{"app", "a"}, {"function_group", "g"}}, event);
    exec::from_json(nlohmann::json{{"app", "a"}, {"function_group", "g"}, {"state", "Bogus"}},
                    event);
    NX_CHECK(std::string(event.app).empty());

    detail::CpuStat cpu{};
    NX_CHECK(!detail::parse_cpu_stat("nr_throttled \nthrottled_usec 1\n", cpu).has_value());

    exec::MachineManifest machine_manifest{};
    exec::Machine machine{};
    machine.name = "M";
    exec::MachineFunctionGroup function_group{};
    function_group.name = "fg";
    function_group.id = "id";
    machine.function_groups.push_back(function_group);
    exec::MachineProcess process{};
    process.name = "p";
    process.executable = "/bin/true";
    process.function_group_ref = "/M/FunctionGroups";
    machine.processes.push_back(process);
    machine_manifest.machines.push_back(machine);
    NX_CHECK(!machine_manifest.resolve_references().has_value());
    exec::Machine second{};
    second.name = "M2";
    machine_manifest.machines.push_back(second);
    NX_CHECK(machine_manifest.to_string().find("M2") != std::string::npos);

    exec::FunctionGroupConfig bad_root{};
    bad_root.name = "RootFG";
    bad_root.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Wrong"};
    bad_root.initial_state = "Startup";
    NX_CHECK(!exec::validate_root_function_group(bad_root).has_value());
    NX_CHECK(!exec::valid_control_id(""));

    exec::DeterministicConfig deterministic{};
    deterministic.cycle_period_ns = 0U;
    exec::DeterministicClient client(deterministic);
    NX_CHECK(client.to_string().find("period_ns=1000000") != std::string::npos);
    NX_CHECK(!detail::time_base_ready(""));

    exec::SuiteManifest admission{};
    exec::ResourceGroupConfig budget{};
    budget.name = "g";
    budget.cpu_quota_us = 10000U;
    budget.cpu_period_us = 100000U;
    admission.resource_groups.push_back(budget);
    exec::HostCapacity capacity{};
    capacity.cpu_count = 0U;
    capacity.memory_bytes = UINT64_MAX;
    NX_CHECK(!exec::validate_admission(admission, capacity).has_value());

    exec::SuiteManifest launch_manifest = make_manifest(unique_dir("launch_plan"));
    exec::StateDependentStartupConfig chronod_config{};
    chronod_config.state = "Startup";
    const auto plan = detail::resolve_suite_launch(launch_manifest, launch_manifest.apps[1],
                                                   chronod_config, 1U, "/tmp/opencode/instance");
    NX_CHECK(plan.command.size() > 2U);

    exec::SuiteManifest empty_group_manifest{};
    exec::FunctionGroupConfig empty_group{};
    empty_group.name = "empty";
    empty_group_manifest.function_groups.push_back(empty_group);
    exec::FunctionGroupRegistry registry(empty_group_manifest);
    NX_CHECK(registry.group_state(0U).empty());

    const std::string root = unique_dir("manifest_hash");
    std::filesystem::create_directories(root, error);
    const std::string bad_json = root + "/bad.json";
    write_text(bad_json, "not json");
    exec::SuiteManifest loaded{};
    const auto sha = core::integrity::sha256_hex("not json");
    NX_CHECK(!exec::load_suite_manifest(bad_json, sha, loaded).has_value());
    const std::string trim_xml = root + "/trim.arxml";
    write_text(trim_xml, "<SUITE-MANIFEST><VERSION>1   </VERSION></SUITE-MANIFEST>");
    exec::SuiteManifest trimmed{};
    NX_CHECK(!exec::load_suite_manifest_auto(trim_xml, trimmed).has_value());
    std::filesystem::remove_all(root, error);
}

} // namespace

int main() {
    test_state_tracker_edges();
    test_execution_time_monitor_edges();
    test_cgroup_budget_edges();
    test_cgroup_budget_more_edges();
    test_telemetry_profile_edges();
    test_telemetry_profile_more_edges();
    test_cgroup_accounting_edges();
    test_metrics_bridge_config_json_edges();
    test_manifest_validation_edges();
    test_snapshot_and_metrics_edges();
    test_text_grammar_and_helper_edges();
    std::printf("exec_edge_paths: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
