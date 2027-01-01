// nexigen::exec tests — Function Group registry, dependency/root-state JSON and
// Machine Manifest validation (change quality-9-5, coverage depth).
//
// These paths used to be exercised only by COM-gated tests, so a non-COM
// coverage build scored their translation units at 0 %. They need no transport:
// the registry borrows a parsed suite manifest and the payload structs are pure
// cold-path serialization.
#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <format>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/exec/resource/detail/cpu_stat.hpp>
#include <nexigen/exec/suite/detail/suite_launch_plan.hpp>
#include <nexigen/exec/control/execution_dependency.hpp>
#include <nexigen/exec/control/execution_manager_metrics.hpp>
#include <nexigen/exec/control/function_group_registry.hpp>
#include <nexigen/exec/instance/deterministic_client.hpp>
#include <nexigen/exec/instance/machine_manifest.hpp>
#include <nexigen/exec/instance/manifest_accessor.hpp>
#include <nexigen/exec/process/process_lifecycle.hpp>
#include <nexigen/contracts/root_state_query.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>

namespace core = nexigen::core;
namespace exec = nexigen::exec;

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

void run_suite(const char* name, void (*body)()) {
    const int before_checks = g_checks;
    const int before_failures = g_failures;
    body();
    std::printf("[%-24s] %d checks, %d failed\n", name, g_checks - before_checks,
                g_failures - before_failures);
}

exec::StateDependentStartupConfig startup(std::string state, std::vector<std::string> args) {
    exec::StateDependentStartupConfig config;
    config.state = std::move(state);
    config.args = std::move(args);
    return config;
}

exec::AppSpec app_spec(std::string name, std::string group, std::string command,
                       exec::ProcessType type = exec::ProcessType::Daemon, bool reporting = true) {
    exec::AppSpec spec;
    spec.app = std::move(name);
    spec.instance = "1";
    spec.command = std::move(command);
    spec.function_group = std::move(group);
    spec.type = type;
    spec.reporting = reporting;
    return spec;
}

exec::SuiteManifest registry_manifest() {
    exec::SuiteManifest manifest;
    manifest.function_groups = {
        exec::FunctionGroupConfig{"RootFG", {"Off", "Running"}, ""},
        exec::FunctionGroupConfig{"demo", {"Off", "Running", "Degraded"}, ""},
    };

    exec::AppSpec first = app_spec("app1", "demo", "/bin/app1", exec::ProcessType::Oneshot, false);
    first.instance = "1";
    first.startup_configs = {startup("Running", {"-c", "one"})};
    manifest.apps.push_back(std::move(first));

    exec::AppSpec second = app_spec("app2", "demo", "/bin/app2");
    second.instance = "2";
    second.startup_configs = {startup("Degraded", {"-c", "two"})};
    manifest.apps.push_back(std::move(second));

    // Bound to a group the manifest does not declare: intentionally dropped.
    manifest.apps.push_back(app_spec("orphan", "missing", "/bin/orphan"));
    return manifest;
}

void test_registry_binding() {
    const exec::SuiteManifest manifest = registry_manifest();
    const exec::FunctionGroupRegistry registry(manifest);

    NX_CHECK(registry.group_count() == 2U);
    NX_CHECK(registry.group_name(0) == "RootFG");
    NX_CHECK(registry.group_name(1) == "demo");
    NX_CHECK(registry.is_machine_group(0));
    NX_CHECK(!registry.is_machine_group(1));

    NX_CHECK(registry.group_state(0) == "Off");
    NX_CHECK(registry.group_state(1) == "Off");
    NX_CHECK(registry.has_state(1, "Degraded"));
    NX_CHECK(!registry.has_state(1, "Faulted"));
    NX_CHECK(registry.has_state(0, "Running"));

    const std::vector<std::string>& bound = registry.bound_apps(1);
    NX_CHECK(bound.size() == 2U);
    NX_CHECK(bound[0] == "app1");
    NX_CHECK(bound[1] == "app2");
    NX_CHECK(registry.bound_apps(0).empty());

    // @scenario exec/function-group-state#State selects the processes
    NX_CHECK(registry.apps_in_state(1, "Running").size() == 1U);
    NX_CHECK(registry.apps_in_state(1, "Running").front() == "app1");
    NX_CHECK(registry.apps_in_state(1, "Degraded").front() == "app2");
    // @scenario exec/function-group-state#Off maps no processes
    NX_CHECK(registry.apps_in_state(1, "Off").empty());
    NX_CHECK(registry.apps_in_state(0, "Off").empty());
    NX_CHECK(registry.apps_in_state(1, "Unknown").empty());

    NX_CHECK(registry.find_group("demo") == 1U);
    NX_CHECK(registry.find_group("RootFG") == 0U);
    NX_CHECK(registry.find_group("missing") == static_cast<std::size_t>(-1));

    NX_CHECK(registry.command_of("app1") == "/bin/app1");
    NX_CHECK(registry.command_of("missing").empty());
    NX_CHECK(registry.instance_of("app2") == "2");
    NX_CHECK(registry.instance_of("missing").empty());
    NX_CHECK(!registry.reporting_of("app1"));
    NX_CHECK(registry.reporting_of("app2"));
    NX_CHECK(registry.reporting_of("missing")); // unknown defaults to reporting
    NX_CHECK(registry.type_of("app1") == exec::ProcessType::Oneshot);
    NX_CHECK(registry.type_of("app2") == exec::ProcessType::Daemon);
    NX_CHECK(registry.type_of("missing") == exec::ProcessType::Daemon);
}

void test_registry_startup_config() {
    const exec::SuiteManifest manifest = registry_manifest();
    const exec::FunctionGroupRegistry registry(manifest);

    const exec::StateDependentStartupConfig* running = registry.config_of("app1", "Running");
    NX_CHECK(running != nullptr);
    NX_CHECK(running->args.size() == 2U);
    NX_CHECK(registry.config_of("app1", "Degraded") == nullptr);
    NX_CHECK(registry.config_of("missing", "Running") == nullptr);
    NX_CHECK(registry.config_of("orphan", "Running") == nullptr);

    const std::vector<std::string> command = registry.command_vector("app1", "Running");
    NX_CHECK(command.size() == 3U);
    NX_CHECK(command[0] == "/bin/app1");
    NX_CHECK(command[1] == "-c");
    NX_CHECK(command[2] == "one");

    // A known application without a configuration for the state still launches.
    const std::vector<std::string> bare = registry.command_vector("app2", "Running");
    NX_CHECK(bare.size() == 1U);
    NX_CHECK(bare.front() == "/bin/app2");
    NX_CHECK(registry.command_vector("missing", "Running").empty());
}

void test_registry_state_changes() {
    const exec::SuiteManifest manifest = registry_manifest();
    exec::FunctionGroupRegistry registry(manifest);

    registry.set_state(1, "Running");
    NX_CHECK(registry.group_state(1) == "Running");
    registry.set_state(1, "Unknown");
    NX_CHECK(registry.group_state(1) == "Running");

    registry.set_undefined(1);
    NX_CHECK(registry.group_state(1) == "Undefined");
    registry.set_state(1, "Degraded");
    NX_CHECK(registry.group_state(1) == "Degraded");

    registry.set_undefined(0);
    NX_CHECK(registry.group_state(0) == "Undefined");
    registry.reset_state(0);
    NX_CHECK(registry.group_state(0) == "Off");

    NX_CHECK(registry.is_off_target("Off"));
    NX_CHECK(registry.is_off_target("Stopped"));
    NX_CHECK(registry.is_off_target("Shutdown"));
    NX_CHECK(registry.is_off_target("Update"));
    NX_CHECK(!registry.is_off_target("Running"));

    const std::string rendered = registry.to_string();
    NX_CHECK(rendered.find("RootFG=Off") != std::string::npos);
    NX_CHECK(rendered.find("demo=Degraded") != std::string::npos);
    NX_CHECK(rendered.find("])") != std::string::npos);
}

void test_registry_authorization() {
    exec::SuiteManifest manifest = registry_manifest();
    exec::FunctionGroupRegistry open(manifest);
    NX_CHECK(open.is_authorized("anyone", "demo")); // empty mapping accepts all

    manifest.function_group_port_mapping = {
        exec::FunctionGroupPortMapping{"sm", "demo"},
        exec::FunctionGroupPortMapping{"sm", "RootFG"},
    };
    exec::FunctionGroupRegistry restricted(manifest);
    NX_CHECK(restricted.is_authorized("sm", "demo"));
    NX_CHECK(restricted.is_authorized("sm", "RootFG"));
    NX_CHECK(!restricted.is_authorized("sm", "missing"));
    NX_CHECK(!restricted.is_authorized("other", "demo"));
}

void test_execution_dependency_json() {
    exec::ExecutionDependency dependency;
    dependency.process = "app1";
    dependency.state = exec::ProcessState::Terminated;

    const std::string rendered = dependency.to_string();
    NX_CHECK(rendered.find("process=app1") != std::string::npos);
    NX_CHECK(rendered.find("terminated") != std::string::npos);
    NX_CHECK(exec::to_string(dependency) == rendered);

    nlohmann::json encoded;
    exec::to_json(encoded, dependency);
    NX_CHECK(encoded["process"] == "app1");
    NX_CHECK(encoded["state"] == "terminated");

    exec::ExecutionDependency parsed;
    exec::from_json(encoded, parsed);
    NX_CHECK(parsed.process == "app1");
    NX_CHECK(parsed.state == exec::ProcessState::Terminated);

    // Hostile inputs leave the destination untouched.
    exec::ExecutionDependency unchanged;
    unchanged.process = "keep";
    exec::from_json(nlohmann::json::array(), unchanged);
    NX_CHECK(unchanged.process == "keep");
    exec::from_json(nlohmann::json{{"process", 7}, {"state", 3}}, unchanged);
    NX_CHECK(unchanged.process == "keep");
    exec::from_json(nlohmann::json{{"state", "not-a-state"}}, unchanged);
    NX_CHECK(unchanged.state == exec::ProcessState::Running);
    exec::from_json(nlohmann::json{{"process", "only"}}, unchanged);
    NX_CHECK(unchanged.process == "only");
}

void test_root_state_query_json() {
    nexigen::contracts::InitialRootStateTransitionResultResponse response;
    response.result = nexigen::contracts::StateResult::OperationFailed;
    NX_CHECK(response.to_string().find("operation_failed") != std::string::npos);
    NX_CHECK(nexigen::contracts::to_string(response) == response.to_string());

    nlohmann::json encoded;
    nexigen::contracts::to_json(encoded, response);
    NX_CHECK(encoded["result"] == "operation_failed");

    nexigen::contracts::InitialRootStateTransitionResultResponse parsed;
    nexigen::contracts::from_json(encoded, parsed);
    NX_CHECK(parsed.result == nexigen::contracts::StateResult::OperationFailed);

    // @scenario exec/root-function-group#Hostile JSON leaves the response unchanged
    nexigen::contracts::InitialRootStateTransitionResultResponse kept;
    kept.result = nexigen::contracts::StateResult::Success;
    nexigen::contracts::from_json(nlohmann::json::array(), kept);
    NX_CHECK(kept.result == nexigen::contracts::StateResult::Success);
    nexigen::contracts::from_json(nlohmann::json{{"result", 42}}, kept);
    NX_CHECK(kept.result == nexigen::contracts::StateResult::Success);
    nexigen::contracts::from_json(nlohmann::json{{"result", "bogus"}}, kept);
    NX_CHECK(kept.result == nexigen::contracts::StateResult::Success);
    nexigen::contracts::from_json(nlohmann::json::object(), kept);
    NX_CHECK(kept.result == nexigen::contracts::StateResult::Success);
}

exec::Machine valid_machine() {
    exec::Machine machine;
    machine.name = "Host";
    machine.cpu_count = 4U;
    machine.memory_mb = 2048U;
    machine.function_groups = {exec::MachineFunctionGroup{"demo", "FG_Demo", {"Off", "Running"}}};
    exec::MachineProcess process;
    process.name = "app1";
    process.executable = "/bin/app1";
    process.function_group_ref = "/Host/FunctionGroups/FG_Demo";
    process.function_group = "demo";
    process.args = {"-c", "one"};
    machine.processes = {process};
    return machine;
}

void test_machine_manifest_model() {
    exec::MachineManifest manifest;
    manifest.machines = {valid_machine()};

    NX_CHECK(manifest.find_machine("Host") != nullptr);
    NX_CHECK(manifest.find_machine("Other") == nullptr);
    NX_CHECK(manifest.machines.front().find_process("app1") != nullptr);
    NX_CHECK(manifest.machines.front().find_process("other") == nullptr);
    NX_CHECK(manifest.machines.front().find_function_group("demo") != nullptr);
    NX_CHECK(manifest.machines.front().find_function_group("FG_Demo") != nullptr);
    NX_CHECK(manifest.machines.front().find_function_group("FG_Other") == nullptr);

    NX_CHECK(manifest.machines.front().to_string().find("Host") != std::string::npos);
    NX_CHECK(manifest.machines.front().processes.front().to_string().find("/bin/app1") !=
             std::string::npos);
    NX_CHECK(manifest.machines.front().function_groups.front().to_string().find("FG_Demo") !=
             std::string::npos);
    NX_CHECK(manifest.to_string().find("MachineManifest") != std::string::npos);

    NX_CHECK(manifest.resolve_references().has_value());
    NX_CHECK(manifest.validate().has_value());

    // @scenario exec/admission-control#A manifest override wins
    const exec::HostCapacity capacity = manifest.machines.front().capacity();
    NX_CHECK(capacity.cpu_count == 4U);
    NX_CHECK(capacity.memory_bytes == 2048ULL * 1024ULL * 1024ULL);

    exec::Machine wildcard;
    wildcard.memory_mb = std::numeric_limits<std::uint64_t>::max();
    NX_CHECK(wildcard.capacity().memory_bytes == std::numeric_limits<std::uint64_t>::max());
    // A zero override keeps the host value instead of zeroing it.
    exec::Machine zero;
    const exec::HostCapacity host = exec::HostCapacity::query();
    // @scenario exec/admission-control#Host capacity is the default
    // @scenario exec/machine-manifest#Zero capacity means the host default
    NX_CHECK(zero.capacity().cpu_count == host.cpu_count);
    NX_CHECK(zero.capacity().memory_bytes == host.memory_bytes);
}

void test_machine_manifest_validation() {
    auto validates = [](const exec::Machine& machine) {
        exec::MachineManifest candidate;
        candidate.machines = {machine};
        return candidate.validate().has_value();
    };

    exec::MachineManifest empty;
    NX_CHECK(!empty.validate().has_value());

    exec::MachineManifest valid;
    valid.machines = {valid_machine()};
    NX_CHECK(valid.validate().has_value());

    exec::Machine duplicate = valid_machine();
    duplicate.name.clear();
    NX_CHECK(!validates(duplicate));

    exec::MachineManifest repeated;
    repeated.machines = {valid_machine(), valid_machine()};
    // @scenario exec/machine-manifest#Duplicate machine is rejected
    NX_CHECK(!repeated.validate().has_value());

    exec::Machine group_unnamed = valid_machine();
    group_unnamed.function_groups.front().name.clear();
    NX_CHECK(!validates(group_unnamed));

    exec::Machine group_no_id = valid_machine();
    group_no_id.function_groups.front().id.clear();
    NX_CHECK(!validates(group_no_id));

    exec::Machine group_dup_id = valid_machine();
    group_dup_id.function_groups.push_back(exec::MachineFunctionGroup{"other", "FG_Demo", {"Off"}});
    NX_CHECK(!validates(group_dup_id));

    exec::Machine group_dup_name = valid_machine();
    group_dup_name.function_groups.push_back(
        exec::MachineFunctionGroup{"demo", "FG_Other", {"Off"}});
    NX_CHECK(!validates(group_dup_name));

    exec::Machine process_unnamed = valid_machine();
    process_unnamed.processes.front().name.clear();
    NX_CHECK(!validates(process_unnamed));

    exec::Machine process_no_exe = valid_machine();
    process_no_exe.processes.front().executable.clear();
    NX_CHECK(!validates(process_no_exe));

    exec::Machine process_dup = valid_machine();
    process_dup.processes.push_back(process_dup.processes.front());
    NX_CHECK(!validates(process_dup));

    exec::Machine process_unknown_group = valid_machine();
    process_unknown_group.processes.front().function_group = "missing";
    // @scenario exec/machine-manifest#Unresolved process is rejected
    NX_CHECK(!validates(process_unknown_group));

    // Reference resolution rejects every malformed shape.
    const std::vector<std::string> malformed = {
        "",
        "Host/FunctionGroups/FG_Demo",
        "/Host",
        "/Host/Other/FG_Demo",
        "/Host/FunctionGroups/",
        "/Other/FunctionGroups/FG_Demo",
        "/Host/FunctionGroups/Missing",
    };
    for (const std::string& reference : malformed) {
        exec::Machine machine = valid_machine();
        machine.processes.front().function_group_ref = reference;
        exec::MachineManifest manifest;
        manifest.machines = {machine};
        NX_CHECK(!manifest.resolve_references().has_value());
    }

    exec::SuiteManifest execution;
    exec::AppSpec app = app_spec("app1", "demo", "/bin/app1");
    execution.apps.push_back(app);

    // @scenario exec/machine-manifest#Matching manifests pass
    NX_CHECK(exec::validate_execution_against_machine(execution, valid, "Host").has_value());
    NX_CHECK(exec::validate_execution_against_machine(execution, valid, "").has_value());
    NX_CHECK(!exec::validate_execution_against_machine(execution, valid, "Other").has_value());
    NX_CHECK(!exec::validate_execution_against_machine(execution, empty, "").has_value());

    exec::SuiteManifest unknown_group = execution;
    unknown_group.apps.front().function_group = "missing";
    NX_CHECK(!exec::validate_execution_against_machine(unknown_group, valid).has_value());

    exec::SuiteManifest unknown_process = execution;
    unknown_process.apps.front().app = "missing";
    // @scenario exec/machine-manifest#Missing process fails
    NX_CHECK(!exec::validate_execution_against_machine(unknown_process, valid).has_value());

    exec::SuiteManifest wrong_command = execution;
    wrong_command.apps.front().command = "/bin/other";
    // @scenario exec/machine-manifest#Command mismatch fails
    NX_CHECK(!exec::validate_execution_against_machine(wrong_command, valid).has_value());

    exec::SuiteManifest mismatch = execution;
    mismatch.apps.front().function_group = "demo";
    exec::Machine wrong_group = valid_machine();
    wrong_group.processes.front().function_group = "other";
    exec::MachineManifest wrong_group_manifest;
    wrong_group_manifest.machines = {wrong_group};
    NX_CHECK(!exec::validate_execution_against_machine(mismatch, wrong_group_manifest).has_value());
}

void test_machine_manifest_json() {
    exec::MachineManifest manifest;
    manifest.machines = {valid_machine()};

    nlohmann::json encoded;
    exec::to_json(encoded, manifest);
    NX_CHECK(encoded["machines"].is_array());
    NX_CHECK(encoded["machines"][0]["function_groups"][0]["id"] == "FG_Demo");
    NX_CHECK(encoded["machines"][0]["processes"][0]["args"].size() == 2U);

    exec::MachineManifest parsed;
    exec::from_json(encoded, parsed);
    NX_CHECK(parsed.machines.size() == 1U);
    NX_CHECK(parsed.machines.front().processes.front().function_group_ref ==
             "/Host/FunctionGroups/FG_Demo");
    NX_CHECK(parsed.machines.front().capacity().cpu_count == 4U);

    // Unknown or wrong-typed fields are ignored without throwing.
    exec::MachineManifest hostile;
    exec::from_json(nlohmann::json::array(), hostile);
    NX_CHECK(hostile.machines.empty());
    exec::from_json(nlohmann::json{{"machines", 5}}, hostile);
    NX_CHECK(hostile.machines.empty());
    exec::from_json(nlohmann::json{{"machines", nlohmann::json::array({5, "x"})}}, hostile);
    NX_CHECK(hostile.machines.size() == 2U);

    exec::Machine machine;
    exec::from_json(
        nlohmann::json{{"name", 7}, {"cpu_count", "x"}, {"function_groups", 3}, {"processes", 4}},
        machine);
    // @scenario exec/machine-manifest#Hostile JSON leaves the machine unchanged
    NX_CHECK(machine.name.empty());
    NX_CHECK(machine.function_groups.empty());
    NX_CHECK(machine.processes.empty());

    exec::Machine groups_and_processes;
    exec::from_json(
        nlohmann::json{
            {"function_groups",
             nlohmann::json::array(
                 {nlohmann::json{{"states", 1}},
                  nlohmann::json{{"states", nlohmann::json::array({1, "Off"})}}})},
            {"processes",
             nlohmann::json::array({nlohmann::json{{"args", "none"}},
                                    nlohmann::json{{"args", nlohmann::json::array({1, "-x"})}}})}},
        groups_and_processes);
    NX_CHECK(groups_and_processes.function_groups.size() == 2U);
    NX_CHECK(groups_and_processes.function_groups[1].states.size() == 1U);
    NX_CHECK(groups_and_processes.processes[1].args.size() == 1U);
}

void test_startup_config_json() {
    exec::StateDependentStartupConfig config;
    config.state = "Running";
    config.args = {"-c", "echo hi"};
    config.env = {{"A", "1"}, {"B", "2"}};
    config.startup_timeout_ms = 1500;
    config.termination_timeout_ms = 250;
    config.restart_attempts = 3;
    config.restart_delay_s = 7;
    config.dependencies = {exec::ExecutionDependency{"app0", exec::ProcessState::Running}};

    const std::string rendered = config.to_string();
    NX_CHECK(rendered.find("state=Running") != std::string::npos);
    NX_CHECK(rendered.find("args=2") != std::string::npos);
    NX_CHECK(rendered.find("dependencies=1") != std::string::npos);

    nlohmann::json encoded;
    exec::to_json(encoded, config);
    NX_CHECK(encoded["env"]["A"] == "1");
    NX_CHECK(encoded["dependencies"].size() == 1U);

    exec::StateDependentStartupConfig parsed;
    exec::from_json(encoded, parsed);
    // @scenario exec/app-suite#Startup configuration round-trips
    NX_CHECK(parsed.state == "Running");
    NX_CHECK(parsed.args.size() == 2U);
    NX_CHECK(parsed.args[1] == "echo hi");
    NX_CHECK(parsed.env.size() == 2U);
    NX_CHECK(parsed.startup_timeout_ms == 1500U);
    NX_CHECK(parsed.termination_timeout_ms == 250U);
    NX_CHECK(parsed.restart_attempts == 3U);
    NX_CHECK(parsed.restart_delay_s == 7U);
    NX_CHECK(parsed.dependencies.size() == 1U);
    NX_CHECK(parsed.dependencies.front().process == "app0");
    NX_CHECK(std::format("{}", parsed) == parsed.to_string());

    exec::StateDependentStartupConfig kept;
    kept.state = "Off";
    kept.args = {"keep"};
    exec::from_json(nlohmann::json::array(), kept);
    NX_CHECK(kept.state == "Off");
    // A non-string argument aborts the parse before any later field.
    exec::from_json(nlohmann::json{{"state", "Running"},
                                   {"args", nlohmann::json::array({1})},
                                   {"startup_timeout_ms", 9}},
                    kept);
    NX_CHECK(kept.state == "Running");
    NX_CHECK(kept.args.size() == 1U);
    NX_CHECK(kept.args.front() == "keep");
    NX_CHECK(kept.startup_timeout_ms == 0U);

    nlohmann::json dependencies = nlohmann::json::array();
    dependencies.push_back(5);
    dependencies.push_back(nlohmann::json{{"process", "p"}});
    exec::from_json(nlohmann::json{{"env", 5},
                                   {"startup_timeout_ms", "x"},
                                   {"dependencies", dependencies},
                                   {"args", nlohmann::json::array({"a"})}},
                    kept);
    NX_CHECK(kept.env.empty());
    NX_CHECK(kept.args.size() == 1U);
    NX_CHECK(kept.dependencies.size() == 2U);
    NX_CHECK(kept.dependencies[1].process == "p");
}

void test_suite_launch_plan() {
    exec::SuiteManifest manifest;
    manifest.suite_id = "suite";
    manifest.run_id = "run-1";
    manifest.run_dir = "/run/dir";
    manifest.artifacts_path = "/artifacts";
    manifest.manifest_path = "/etc/suite/manifest.json";
    manifest.settings_path = "/suite-settings";
    manifest.log_level = core::LogLevel::Info;

    exec::ResourceGroupConfig group;
    group.name = "rg";
    group.memory_limit_mb = 64U;
    group.cpus = nexigen::runtime::CpuSet::from_core_mask(0x1U);
    group.working_dir = "/work";
    group.cpu_quota_us = 50000U;
    manifest.resource_groups = {group};

    exec::AppSpec spec = app_spec("app1", "demo", "/bin/app1");
    spec.instance = "1";
    spec.app_id = "Valid-1";
    spec.resource_group = "rg";
    spec.settings_path = "relative-settings";
    spec.log_level = core::LogLevel::Debug;
    spec.executable_digest = "abc";
    spec.uid = 1000U;
    spec.gid = 1000U;
    spec.allow_rt_priority = true;
    manifest.trusted_platform.require_non_root = true;

    exec::StateDependentStartupConfig config = startup("Running", {"-c", "echo"});
    config.env = {{"K", "V"}};

    const exec::detail::SuiteLaunchPlan plan =
        exec::detail::resolve_suite_launch(manifest, spec, config, 2U, "/run/dir/inst");
    NX_CHECK(plan.app_id.to_string() == "Valid-1");
    NX_CHECK(plan.options.app_id.to_string() == "Valid-1");
    NX_CHECK(!plan.artifact_dir.empty());
    NX_CHECK(plan.artifact_dir.find("app1") != std::string::npos);
    NX_CHECK(plan.options.settings_dir == "/etc/suite/relative-settings");
    NX_CHECK(plan.options.log_level == core::LogLevel::Debug);
    NX_CHECK(plan.options.env.size() == 1U);
    // @scenario exec/resource-groups#Group defaults apply
    NX_CHECK(plan.options.cpus.contains(0U));
    NX_CHECK(plan.options.memory_limit_bytes == 64ULL * 1024ULL * 1024ULL);
    NX_CHECK(plan.options.working_dir == "/work");
    NX_CHECK(!plan.options.cgroup_path.empty());
    NX_CHECK(plan.options.expected_executable_digest == "abc");
    NX_CHECK(plan.options.uid == 1000U);
    NX_CHECK(plan.options.gid == 1000U);
    NX_CHECK(plan.options.require_non_root);
    NX_CHECK(plan.options.allow_rt_priority);
    NX_CHECK(plan.identity.run_id == "run-1");
    NX_CHECK(plan.identity.instance_id == "1");
    NX_CHECK(plan.command.size() == 3U);
    NX_CHECK(plan.command.front() == "/bin/app1");

    // An absolute settings path is kept verbatim.
    spec.settings_path = "/abs/settings";
    NX_CHECK(
        exec::detail::resolve_suite_launch(manifest, spec, config, 1U, "/i").options.settings_dir ==
        "/abs/settings");

    // An application CPU set wins over the resource group.
    spec.cpus = nexigen::runtime::CpuSet::from_core_mask(0x2U);
    const auto with_cpus = exec::detail::resolve_suite_launch(manifest, spec, config, 1U, "/i");
    // @scenario exec/resource-groups#Application CPU override wins
    NX_CHECK(!with_cpus.options.cpus.contains(0U));
    NX_CHECK(with_cpus.options.cpus.contains(1U));

    // The suite log level applies when the application has none.
    spec.log_level.reset();
    NX_CHECK(
        exec::detail::resolve_suite_launch(manifest, spec, config, 1U, "/i").options.log_level ==
        core::LogLevel::Info);

    // A memory budget that cannot be represented saturates.
    manifest.resource_groups.front().memory_limit_mb = std::numeric_limits<std::uint64_t>::max();
    NX_CHECK(exec::detail::resolve_suite_launch(manifest, spec, config, 1U, "/i")
                 .options.memory_limit_bytes == std::numeric_limits<std::uint64_t>::max());

    // No matching resource group leaves the defaults untouched.
    spec.resource_group = "missing";
    const auto bare = exec::detail::resolve_suite_launch(manifest, spec, config, 1U, "/i");
    NX_CHECK(bare.options.memory_limit_bytes == 0U);
    NX_CHECK(bare.options.working_dir.empty());
    NX_CHECK(!bare.options.cgroup_path.empty());
    NX_CHECK(bare.options.cgroup_path.find("/nexigen/run-1/suite/groups/missing/apps/app1/1") !=
             std::string::npos);
    NX_CHECK(!bare.options.cgroup_required);

    // An invalid app id is rejected instead of truncated.
    spec.app_id = "invalid app id";
    const auto rejected = exec::detail::resolve_suite_launch(manifest, spec, config, 1U, "/i");
    NX_CHECK(rejected.app_id.to_string().empty());
    NX_CHECK(rejected.options.app_id.to_string().empty());

    // An empty app id falls back to the application name.
    spec.app_id.clear();
    NX_CHECK(
        exec::detail::resolve_suite_launch(manifest, spec, config, 1U, "/i").app_id.to_string() ==
        "app1");
}

exec::SuiteManifest edge_manifest() {
    exec::SuiteManifest manifest;
    manifest.version = 1;
    manifest.suite_id = "suite";
    manifest.run_id = "run-1";
    manifest.run_dir = "/tmp/nexigen-registry-run";
    manifest.artifacts_path = "/tmp/nexigen-registry-artifacts";
    manifest.manifest_path = "/tmp/nexigen-registry-run/manifest.json";
    manifest.suite_restart_delay_s = 0;
    manifest.function_groups = {
        exec::FunctionGroupConfig{"default", {"Off", "Running"}, "Running"},
        exec::FunctionGroupConfig{
            "RootFG", {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"}, "Startup"}};
    exec::AppSpec app = app_spec("app1", "default", "/bin/sh");
    app.app_id = "APP_1";
    app.startup_configs = {startup("Running", {})};
    exec::AppSpec recorder = app_spec("recd", "RootFG", "/bin/true");
    recorder.app_id = "RECD";
    recorder.reporting = false;
    recorder.startup_configs = {startup("Startup", {})};
    manifest.apps = {app, recorder};
    manifest.recorder.process = "recd";
    return manifest;
}

void test_manifest_edges() {
    exec::SuiteManifest base = edge_manifest();
    NX_CHECK(exec::validate_suite_manifest(base).has_value());

    const exec::FunctionGroupConfig group = base.function_groups.front();
    NX_CHECK(group.to_string().find("default") != std::string::npos);

    exec::SuiteManifest invalid_name = base;
    exec::ResourceGroupConfig bad_name;
    bad_name.name = "bad name";
    invalid_name.resource_groups = {bad_name};
    NX_CHECK(!exec::validate_suite_manifest(invalid_name).has_value());

    exec::SuiteManifest relative_dir = base;
    exec::ResourceGroupConfig relative;
    relative.name = "rg";
    relative.working_dir = "relative/path";
    relative_dir.resource_groups = {relative};
    NX_CHECK(!exec::validate_suite_manifest(relative_dir).has_value());

    exec::SuiteManifest duplicate_mapping = base;
    duplicate_mapping.function_group_port_mapping = {
        exec::FunctionGroupPortMapping{"sm", "default"},
        exec::FunctionGroupPortMapping{"sm", "default"},
    };
    NX_CHECK(!exec::validate_suite_manifest(duplicate_mapping).has_value());

    exec::SuiteManifest unknown_mapping = base;
    unknown_mapping.function_group_port_mapping = {exec::FunctionGroupPortMapping{"sm", "missing"}};
    NX_CHECK(!exec::validate_suite_manifest(unknown_mapping).has_value());

    exec::SuiteManifest bad_dependency = base;
    bad_dependency.apps.front().startup_configs.front().dependencies = {
        exec::ExecutionDependency{"app1", exec::ProcessState::Idle}};
    NX_CHECK(!exec::validate_suite_manifest(bad_dependency).has_value());

    exec::SuiteManifest digest_relative = base;
    digest_relative.apps.front().command = "sh";
    digest_relative.apps.front().executable_digest = std::string(64, 'a');
    NX_CHECK(!exec::validate_suite_manifest(digest_relative).has_value());

    // Port mappings survive a full manifest JSON round trip.
    exec::SuiteManifest with_mapping = base;
    with_mapping.function_group_port_mapping = {exec::FunctionGroupPortMapping{"sm", "default"}};
    nlohmann::json encoded;
    exec::to_json(encoded, with_mapping);
    NX_CHECK(encoded["function_group_port_mapping"].size() == 1U);
    exec::SuiteManifest parsed;
    exec::from_json(encoded, parsed);
    NX_CHECK(parsed.function_group_port_mapping.size() == 1U);
    NX_CHECK(parsed.function_group_port_mapping.front().requester_id == "sm");
    NX_CHECK(parsed.function_group_port_mapping.front().function_group == "default");

    // A scalar in the function-group array is skipped, not fatal.
    exec::SuiteManifest partial;
    exec::from_json(nlohmann::json{{"function_groups",
                                    nlohmann::json::array({5, nlohmann::json{{"name", "g"}}})}},
                    partial);
    NX_CHECK(partial.function_groups.size() == 1U);
    NX_CHECK(partial.function_groups.front().name == "g");
}

void test_cpu_stat() {
    exec::detail::CpuStat stat;
    NX_CHECK(
        exec::detail::parse_cpu_stat("usage_usec 12\nnr_throttled 4\nthrottled_usec 900\n", stat)
            .has_value());
    NX_CHECK(stat.nr_throttled == 4U);
    NX_CHECK(stat.throttled_usec == 900U);
    NX_CHECK(stat.to_string().find("nr_throttled=4") != std::string::npos);

    // Tabs, CRLF, padding and unknown keys are accepted.
    NX_CHECK(
        exec::detail::parse_cpu_stat("nr_throttled\t7\r\nthrottled_usec   8\r\nother 1\r\n", stat)
            .has_value());
    NX_CHECK(stat.nr_throttled == 7U);
    NX_CHECK(stat.throttled_usec == 8U);

    // A required key is missing.
    NX_CHECK(!exec::detail::parse_cpu_stat("nr_throttled 1\n", stat).has_value());
    NX_CHECK(!exec::detail::parse_cpu_stat("", stat).has_value());
    // A value is malformed or incomplete.
    NX_CHECK(!exec::detail::parse_cpu_stat("nr_throttled x\nthrottled_usec 1\n", stat).has_value());
    NX_CHECK(
        !exec::detail::parse_cpu_stat("nr_throttled 1x\nthrottled_usec 1\n", stat).has_value());
    NX_CHECK(!exec::detail::parse_cpu_stat("nr_throttled\nthrottled_usec 1\n", stat).has_value());
    // Empty and key-only lines are skipped.
    NX_CHECK(!exec::detail::parse_cpu_stat("\nkeyonly\nthrottled_usec 1\n", stat).has_value());

    exec::detail::CpuStat read;
    NX_CHECK(!exec::detail::read_cpu_stat("", read).has_value());
    NX_CHECK(!exec::detail::read_cpu_stat("/tmp/nexigen-missing-cgroup", read).has_value());
}

bool write_text_file(const std::string& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    return out.good();
}

void test_manifest_accessor_edges() {
    NX_CHECK(exec::ManifestAccessor::detect("manifest.xml", "") == exec::ManifestFormat::Arxml);
    NX_CHECK(exec::ManifestAccessor::detect("manifest.txt", "   \n\t ") ==
             exec::ManifestFormat::Json);
    NX_CHECK(exec::ManifestAccessor::detect("manifest.txt", "  {\"a\":1}") ==
             exec::ManifestFormat::Json);
    NX_CHECK(exec::ManifestAccessor::detect("manifest.txt", " <SUITE-MANIFEST") ==
             exec::ManifestFormat::Arxml);

    exec::SuiteManifest suite;
    NX_CHECK(!exec::ManifestAccessor::load("", suite).has_value());
    NX_CHECK(!exec::ManifestAccessor::load("/tmp/opencode/nexigen-missing-manifest.json", suite)
                  .has_value());

    const std::string json_path = "/tmp/opencode/nexigen-bad-manifest.json";
    NX_CHECK(write_text_file(json_path, "{ bad json"));
    NX_CHECK(!exec::ManifestAccessor::load(json_path, suite).has_value());
    NX_CHECK(!exec::load_suite_manifest_auto(json_path, suite).has_value());

    const std::string xml_path = "/tmp/opencode/nexigen-bad-manifest.arxml";
    NX_CHECK(write_text_file(xml_path, "<WRONG/>"));
    NX_CHECK(!exec::ManifestAccessor::load(xml_path, suite).has_value());
    NX_CHECK(!exec::load_suite_manifest_auto(xml_path, suite).has_value());

    exec::MachineManifest machine;
    NX_CHECK(!exec::ManifestAccessor::load_machine("", machine).has_value());
    NX_CHECK(
        !exec::ManifestAccessor::load_machine("/tmp/opencode/nexigen-missing-machine.json", machine)
             .has_value());
    NX_CHECK(write_text_file(json_path, "{ bad json"));
    NX_CHECK(!exec::ManifestAccessor::load_machine(json_path, machine).has_value());
    NX_CHECK(!exec::load_machine_manifest_auto(json_path, machine).has_value());
    NX_CHECK(write_text_file(xml_path, "<WRONG/>"));
    NX_CHECK(!exec::ManifestAccessor::load_machine(xml_path, machine).has_value());
    NX_CHECK(!exec::load_machine_manifest_auto(xml_path, machine).has_value());
}

void test_execution_manager_metrics() {
    exec::ExecutionManagerMetrics metrics(4U, "run");
    NX_CHECK(!metrics.register_group("").has_value());
    NX_CHECK(metrics.register_group("group_a").has_value());
    NX_CHECK(metrics.register_group("group_b").has_value());
    NX_CHECK(!metrics.register_group("group_a").has_value());
    NX_CHECK(metrics.has_group("group_a"));
    NX_CHECK(!metrics.has_group("missing"));
    metrics.add_throttled_usec("group_a", 7U);
    NX_CHECK(metrics.throttled_usec("group_a") == 7U);
    NX_CHECK(metrics.throttled_usec("missing") == 0U);
    NX_CHECK(metrics.to_string().find("group_a") != std::string::npos);
    NX_CHECK(!metrics.metric_name("x").empty());
    const auto started = metrics.start();
    static_cast<void>(started);
}

void test_deterministic_cycle() {
    exec::DeterministicConfig config;
    config.cycle_period_ns = 1'000'000;
    config.seed = 42;
    exec::DeterministicClient client(config);
    const std::uint64_t start = client.cycle_time_ns();
    // @scenario exec/deterministic-execution#Cycle index advances once per wait
    NX_CHECK(client.wait_for_next_cycle() == 1U);
    NX_CHECK(client.wait_for_next_cycle() == 2U);
    NX_CHECK(client.wait_for_next_cycle() == 3U);
    NX_CHECK(client.cycle_index() == 3U);
    NX_CHECK(client.cycle_time_ns() == start + 3U * config.cycle_period_ns);

    exec::DeterministicClient late_client(config);
    const std::uint64_t late_start = late_client.cycle_time_ns();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    // @scenario exec/deterministic-execution#Late cycle does not burst
    NX_CHECK(late_client.wait_for_next_cycle() == 1U);
    NX_CHECK(late_client.cycle_index() == 1U);
    NX_CHECK(late_client.cycle_time_ns() == late_start + config.cycle_period_ns);
    NX_CHECK(late_client.wait_for_next_cycle() == 2U);
    NX_CHECK(late_client.cycle_index() == 2U);
    NX_CHECK(late_client.cycle_time_ns() == late_start + 2U * config.cycle_period_ns);
}

void test_process_lifecycle_vocabulary() {
    const std::array<exec::ProcessLifecycleState, 4> states{
        exec::ProcessLifecycleState::Running, exec::ProcessLifecycleState::Terminating,
        exec::ProcessLifecycleState::Terminated, exec::ProcessLifecycleState::Failed};
    // @scenario exec/process-lifecycle-events#Lifecycle state round-trips
    for (const exec::ProcessLifecycleState value : states) {
        const std::string_view text = exec::to_string(value);
        exec::ProcessLifecycleState parsed = std::bit_cast<exec::ProcessLifecycleState>(
            static_cast<std::underlying_type_t<exec::ProcessLifecycleState>>(0xff));
        NX_CHECK(exec::from_string(text, parsed));
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == text);
        nlohmann::json json;
        exec::to_json(json, value);
        exec::from_json(json, parsed);
        NX_CHECK(parsed == value);
    }
    // @scenario exec/process-lifecycle-events#Failed is distinguished from Terminated
    NX_CHECK(exec::to_string(exec::ProcessLifecycleState::Failed) == "Failed");
    NX_CHECK(exec::to_string(exec::ProcessLifecycleState::Failed) != "Terminated");

    exec::ProcessLifecycleEvent event{};
    std::snprintf(event.app, sizeof(event.app), "%s", "alpha");
    std::snprintf(event.function_group, sizeof(event.function_group), "%s", "Vehicle");
    event.state = exec::ProcessLifecycleState::Terminating;
    // @scenario exec/process-lifecycle-events#Lifecycle event round-trips
    NX_CHECK(event.to_string().find("Vehicle") != std::string::npos);
    NX_CHECK(std::format("{}", event) == event.to_string());
    nlohmann::json json;
    exec::to_json(json, event);
    exec::ProcessLifecycleEvent parsed{};
    exec::from_json(json, parsed);
    NX_CHECK(std::string(parsed.app) == "alpha");
    NX_CHECK(std::string(parsed.function_group) == "Vehicle");
    NX_CHECK(parsed.state == exec::ProcessLifecycleState::Terminating);

    // @scenario exec/process-lifecycle-events#Hostile JSON leaves the event unchanged
    for (const nlohmann::json& hostile :
         {nlohmann::json::array(), nlohmann::json{{"app", "other"}},
          nlohmann::json{{"app", "other"}, {"function_group", "Other"}, {"state", "Bogus"}},
          nlohmann::json{{"app", 3}, {"function_group", "Other"}, {"state", "Running"}}}) {
        exec::from_json(hostile, parsed);
        NX_CHECK(std::string(parsed.app) == "alpha");
        NX_CHECK(std::string(parsed.function_group) == "Vehicle");
        NX_CHECK(parsed.state == exec::ProcessLifecycleState::Terminating);
    }
}

void test_trusted_executable_policy() {
    exec::SuiteManifest manifest = edge_manifest();
    manifest.trusted_platform.require_executable_digest = true;
    for (exec::AppSpec& app : manifest.apps) {
        app.executable_digest = std::string(64, 'a');
    }
    // @scenario exec/trusted-executable#Policy accepts a complete manifest
    NX_CHECK(exec::validate_suite_manifest(manifest).has_value());

    manifest.apps.front().executable_digest.clear();
    // @scenario exec/trusted-executable#Policy requires digests
    NX_CHECK(!exec::validate_suite_manifest(manifest).has_value());
}

void test_resource_group_hostile_json() {
    exec::ResourceGroupConfig group;
    group.name = "keep";
    group.memory_limit_mb = 32U;
    group.working_dir = "/work";
    NX_CHECK(group.cpus.add(0U).has_value());
    exec::from_json(nlohmann::json::array(), group);
    exec::from_json(nlohmann::json{{"name", 7}, {"memory_limit_mb", "x"}, {"working_dir", false}},
                    group);
    exec::from_json(nlohmann::json{{"cpus", "not-an-array"}, {"name", 7}}, group);
    // @scenario exec/resource-groups#Hostile JSON leaves the group unchanged
    NX_CHECK(group.name == "keep");
    NX_CHECK(group.memory_limit_mb == 32U);
    NX_CHECK(group.cpus.count() == 1U);
    NX_CHECK(group.cpus.contains(0U));
    NX_CHECK(group.working_dir == "/work");
}

void test_root_state_response_roundtrip() {
    for (const nexigen::contracts::StateResult value :
         {nexigen::contracts::StateResult::Success, nexigen::contracts::StateResult::InProgress,
          nexigen::contracts::StateResult::OperationFailed,
          nexigen::contracts::StateResult::OperationCanceled,
          nexigen::contracts::StateResult::UnexpectedTermination,
          nexigen::contracts::StateResult::InvalidTransition,
          nexigen::contracts::StateResult::InvalidArgument,
          nexigen::contracts::StateResult::AccessDenied}) {
        nexigen::contracts::InitialRootStateTransitionResultResponse response{};
        response.result = value;
        const std::string canonical(nexigen::contracts::to_string(value));
        // @scenario exec/root-function-group#Result response round-trips
        NX_CHECK(response.to_string().find(canonical) != std::string::npos);
        NX_CHECK(std::format("{}", response) == response.to_string());
        nlohmann::json encoded;
        nexigen::contracts::to_json(encoded, response);
        NX_CHECK(encoded["result"] == canonical);
        nexigen::contracts::InitialRootStateTransitionResultResponse parsed{};
        parsed.result = nexigen::contracts::StateResult::AccessDenied;
        nexigen::contracts::from_json(encoded, parsed);
        NX_CHECK(parsed.result == value);
    }
}

void test_machine_reference_resolution() {
    exec::Machine by_id = valid_machine();
    by_id.processes.front().function_group.clear();
    exec::MachineManifest id_manifest;
    id_manifest.machines = {by_id};
    // @scenario exec/machine-manifest#Reference resolves by id
    NX_CHECK(id_manifest.resolve_references().has_value());
    NX_CHECK(id_manifest.machines.front().processes.front().function_group == "demo");

    exec::Machine by_name = valid_machine();
    by_name.processes.front().function_group_ref = "/Host/FunctionGroups/demo";
    by_name.processes.front().function_group.clear();
    exec::MachineManifest name_manifest;
    name_manifest.machines = {by_name};
    // @scenario exec/machine-manifest#Reference resolves by name
    NX_CHECK(name_manifest.resolve_references().has_value());
    NX_CHECK(name_manifest.machines.front().processes.front().function_group == "demo");

    exec::Machine missing = valid_machine();
    missing.processes.front().function_group_ref = "/Host/FunctionGroups/Missing";
    missing.processes.front().function_group.clear();
    exec::MachineManifest missing_manifest;
    missing_manifest.machines = {missing};
    const core::Status missing_status = missing_manifest.resolve_references();
    // @scenario exec/machine-manifest#Missing target is rejected
    NX_CHECK(!missing_status.has_value());
    NX_CHECK(missing_status.has_value() ||
             missing_status.error() == core::ErrorCode::InvalidArgument);
}

void test_machine_manifest_roundtrip() {
    const exec::Machine original = valid_machine();
    nlohmann::json encoded;
    exec::to_json(encoded, original);
    exec::Machine parsed;
    exec::from_json(encoded, parsed);
    // @scenario exec/machine-manifest#Machine round-trips
    NX_CHECK(parsed.name == "Host");
    NX_CHECK(parsed.function_groups.size() == 1U);
    if (!parsed.function_groups.empty()) {
        NX_CHECK(parsed.function_groups.front().name == "demo");
        NX_CHECK(parsed.function_groups.front().id == "FG_Demo");
        NX_CHECK(parsed.function_groups.front().states == original.function_groups.front().states);
    }
    NX_CHECK(parsed.processes.size() == 1U);
    if (!parsed.processes.empty()) {
        const exec::MachineProcess& process = parsed.processes.front();
        NX_CHECK(process.name == "app1");
        NX_CHECK(process.executable == "/bin/app1");
        NX_CHECK(process.function_group_ref == "/Host/FunctionGroups/FG_Demo");
        NX_CHECK(process.function_group == "demo");
        NX_CHECK(process.args == original.processes.front().args);
        NX_CHECK(std::format("{}", process) == process.to_string());
        NX_CHECK(process.to_string().find("/bin/app1") != std::string::npos);
    }
    const std::string text = parsed.to_string();
    NX_CHECK(exec::to_string(parsed) == text);
    NX_CHECK(std::format("{}", parsed) == text);
    NX_CHECK(text.find("Host") != std::string::npos);
    if (!parsed.function_groups.empty()) {
        const exec::MachineFunctionGroup& group = parsed.function_groups.front();
        NX_CHECK(std::format("{}", group) == group.to_string());
        NX_CHECK(group.to_string().find("FG_Demo") != std::string::npos);
    }

    // @scenario exec/machine-manifest#Host capacity round-trips
    NX_CHECK(encoded["cpu_count"] == 4U);
    NX_CHECK(encoded["memory_mb"] == 2048U);
    NX_CHECK(parsed.cpu_count == 4U);
    NX_CHECK(parsed.memory_mb == 2048U);
    NX_CHECK(text.find("cpu_count=4") != std::string::npos);
    NX_CHECK(text.find("memory_mb=2048") != std::string::npos);
    NX_CHECK(std::format("{}", parsed).find("cpu_count=4") != std::string::npos);
}

} // namespace

int main() {
    run_suite("registry_binding", test_registry_binding);
    run_suite("registry_config", test_registry_startup_config);
    run_suite("registry_states", test_registry_state_changes);
    run_suite("registry_auth", test_registry_authorization);
    run_suite("dependency_json", test_execution_dependency_json);
    run_suite("root_state_json", test_root_state_query_json);
    run_suite("machine_model", test_machine_manifest_model);
    run_suite("machine_validation", test_machine_manifest_validation);
    run_suite("machine_json", test_machine_manifest_json);
    run_suite("startup_config_json", test_startup_config_json);
    run_suite("suite_launch_plan", test_suite_launch_plan);
    run_suite("manifest_edges", test_manifest_edges);
    run_suite("deterministic_cycle", test_deterministic_cycle);
    run_suite("process_lifecycle", test_process_lifecycle_vocabulary);
    run_suite("trusted_policy", test_trusted_executable_policy);
    run_suite("resource_group_hostile", test_resource_group_hostile_json);
    run_suite("root_state_roundtrip", test_root_state_response_roundtrip);
    run_suite("cpu_stat", test_cpu_stat);
    run_suite("manifest_accessor", test_manifest_accessor_edges);
    run_suite("execution_metrics", test_execution_manager_metrics);
    run_suite("machine_references", test_machine_reference_resolution);
    run_suite("machine_roundtrip", test_machine_manifest_roundtrip);

    std::printf("nexigen_exec_registry_tests: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
