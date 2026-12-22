// nexigen::exec suite tests — manifest, policy, artifacts, and CLI-facing state.
#include <type_traits>
#include <bit>
#include <chrono>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <sched.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include "../support/test_temp.hpp"

#include <nexigen/core/integrity/sha256.hpp>
#include <nexigen/app/stop_reason.hpp>
#include <nexigen/chrono/time_base_host_domain.hpp>
#include <nexigen/chrono/time_base_status.hpp>
#include <nexigen/chrono/time_base_access.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/exec/state/detail/time_base_gate.hpp>
#include <nexigen/exec/resource/admission_control.hpp>
#include <nexigen/exec/resource/cgroup_budget.hpp>
#include <nexigen/exec/resource/host_capacity.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/exec/suite/app_suite.hpp>
#include <nexigen/exec/control/control_host.hpp>
#include <nexigen/exec/state/execution_state_tracker.hpp>
#include <nexigen/exec/instance/instance_lifecycle.hpp>
#include <nexigen/exec/control/execution_manager.hpp>
#include <nexigen/exec/process/process_state.hpp>
#include <nexigen/exec/process/process_lifecycle.hpp>
#include <nexigen/exec/control/platform_controls.hpp>
#include <nexigen/exec/instance/deterministic_client.hpp>
#include <nexigen/exec/suite/detail/suite_launch_plan.hpp>
#include <nexigen/exec/instance/manifest_accessor.hpp>
#include <nexigen/exec/instance/machine_manifest.hpp>
#include <nexigen/contracts/state_result.hpp>
#include <nexigen/exec/state/unrecoverable_state.hpp>
#include <nexigen/core/fault_injection.hpp>

namespace core = nexigen::core;
namespace exec = nexigen::exec;
namespace app = nexigen::app;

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

[[nodiscard]] nexigen::runtime::CpuSet invalid_cpu_set() {
    nexigen::runtime::CpuSet cpus{};
    static_cast<void>(cpus.add(1023));
    return cpus;
}

std::string unique_dir(std::string_view tag) {
    static int counter = 0;
    ++counter;
    return "/tmp/opencode/nexigen_suite_" + std::string(tag) + "_" +
           std::to_string(static_cast<long long>(::getpid())) + "_" + std::to_string(counter);
}

void remove_tree(const std::string& path) {
    std::error_code error;
    static_cast<void>(std::filesystem::remove_all(path, error));
}

bool file_exists(const std::string& path) {
    std::error_code error;
    return std::filesystem::exists(path, error);
}

std::string read_text(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input.is_open()) {
        return {};
    }
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

bool contains(std::string_view text, std::string_view needle) {
    return text.find(needle) != std::string_view::npos;
}

struct ScopedEnv {
    std::string name{};
    std::optional<std::string> previous{};

    explicit ScopedEnv(const char* variable) : name(variable) {
        const char* existing = std::getenv(variable);
        if (existing != nullptr) {
            previous = std::string(existing);
        }
    }
    ~ScopedEnv() {
        if (previous.has_value()) {
            static_cast<void>(::setenv(name.c_str(), previous->c_str(), 1));
        } else {
            static_cast<void>(::unsetenv(name.c_str()));
        }
    }
    void set(std::string_view value) {
        static_cast<void>(::setenv(name.c_str(), std::string(value).c_str(), 1));
    }
    void clear() { static_cast<void>(::unsetenv(name.c_str())); }
};

bool all_lines_are_json_objects(std::string_view text) {
    bool any = false;
    std::size_t offset = 0;
    while (offset < text.size()) {
        const std::size_t end = text.find('\n', offset);
        const std::size_t line_end = end == std::string_view::npos ? text.size() : end;
        const std::string_view line = text.substr(offset, line_end - offset);
        offset = line_end + 1;
        if (line.empty()) {
            continue;
        }
        const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
        if (parsed.is_discarded() || !parsed.is_object()) {
            return false;
        }
        any = true;
    }
    return any;
}

bool cpu_is_set(int cpu, const cpu_set_t& mask) {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-conversion"
    const bool set = CPU_ISSET(cpu, &mask) != 0;
#pragma GCC diagnostic pop
    return set;
}

int first_allowed_cpu() {
    cpu_set_t mask;
    CPU_ZERO(&mask);
    if (::sched_getaffinity(0, sizeof(mask), &mask) != 0) {
        return -1;
    }
    for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
        if (cpu_is_set(cpu, mask)) {
            return cpu;
        }
    }
    return -1;
}

template <class Predicate> bool wait_until(Predicate predicate, int timeout_ms) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    while (std::chrono::steady_clock::now() < deadline) {
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return predicate();
}

bool failed_with(const core::Status& result, core::ErrorCode expected) {
    return !result.has_value() && result.error() == expected;
}

exec::StateDependentStartupConfig& first_config(exec::AppSpec& spec) {
    if (spec.startup_configs.empty()) {
        spec.startup_configs.push_back(exec::StateDependentStartupConfig{});
        spec.startup_configs.front().state = "Running";
    }
    return spec.startup_configs.front();
}

exec::AppSpec app_spec(std::string app_name, std::string instance, std::string command,
                       exec::ImpactOnAppSuiteOperability impact) {
    exec::AppSpec spec{};
    spec.app = std::move(app_name);
    spec.instance = std::move(instance);
    spec.command = std::move(command);
    spec.impact = impact;
    spec.function_group = "default";
    spec.startup_configs.push_back(exec::StateDependentStartupConfig{});
    spec.startup_configs.front().state = "Running";
    return spec;
}

exec::SuiteManifest base_manifest(const std::string& root, const std::string& artifacts) {
    exec::SuiteManifest manifest{};
    manifest.version = 1;
    manifest.suite_id = "suite";
    manifest.run_id = "run-1";
    manifest.run_dir = root;
    manifest.artifacts_path = artifacts;
    manifest.manifest_path = root + "/manifest.json";
    manifest.suite_restart_attempts = 0;
    manifest.suite_restart_delay_s = 0;
    exec::FunctionGroupConfig group{};
    group.name = "default";
    group.states = {"Off", "Running"};
    group.initial_state = "Running";
    manifest.function_groups.push_back(std::move(group));
    return manifest;
}

exec::SuiteManifest two_app_manifest(const std::string& root, const std::string& artifacts) {
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    exec::AppSpec alpha =
        app_spec("alpha", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Degrade);
    alpha.app_id = "CN_LOOP_1";
    first_config(alpha).args = {"-c", "echo alpha-out; exec sleep 60"};
    exec::AppSpec beta =
        app_spec("beta", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    beta.app_id = "CN_LOOP_2";
    first_config(beta).args = {"-c", "echo beta-out; exec sleep 60"};
    manifest.apps.push_back(std::move(alpha));
    manifest.apps.push_back(std::move(beta));
    return manifest;
}

bool write_manifest(const std::string& path, const exec::SuiteManifest& manifest) {
    nlohmann::json document;
    exec::to_json(document, manifest);
    return exec::write_json_file(path, document).has_value();
}

exec::SuiteStatus read_status(const std::string& suite_dir) {
    exec::SuiteStatus status{};
    static_cast<void>(exec::suite_status(suite_dir, status));
    return status;
}

exec::SuiteMetadata read_metadata(const std::string& suite_dir) {
    exec::SuiteMetadata metadata{};
    const core::Result<nlohmann::json> document = exec::read_json_file(suite_dir + "/suite.json");
    if (document) {
        exec::from_json(*document, metadata);
    }
    return metadata;
}

exec::SuiteAppStatus find_app(const exec::SuiteStatus& status, std::string_view app_name) {
    for (const exec::SuiteAppStatus& app : status.apps) {
        if (app.app == app_name) {
            return app;
        }
    }
    return {};
}

void test_enums_and_serialization() {
    for (const auto value :
         {exec::ImpactOnAppSuiteOperability::Failure, exec::ImpactOnAppSuiteOperability::Degrade,
          exec::ImpactOnAppSuiteOperability::Not_impact}) {
        const std::string_view text = exec::to_string(value);
        exec::ImpactOnAppSuiteOperability parsed = std::bit_cast<exec::ImpactOnAppSuiteOperability>(
            static_cast<std::underlying_type_t<exec::ImpactOnAppSuiteOperability>>(0xff));
        NX_CHECK(exec::from_string(text, parsed));
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == text);
        nlohmann::json json;
        exec::to_json(json, value);
        exec::from_json(json, parsed);
        NX_CHECK(parsed == value);
    }
    NX_CHECK(exec::to_string(std::bit_cast<exec::ImpactOnAppSuiteOperability>(
                 static_cast<std::underlying_type_t<exec::ImpactOnAppSuiteOperability>>(0x7f))) ==
             "unknown");

    for (const auto value : {exec::ProcessType::Daemon, exec::ProcessType::Oneshot}) {
        const std::string_view text = exec::to_string(value);
        exec::ProcessType parsed = std::bit_cast<exec::ProcessType>(
            static_cast<std::underlying_type_t<exec::ProcessType>>(0xff));
        NX_CHECK(exec::from_string(text, parsed));
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == text);
        nlohmann::json json;
        exec::to_json(json, value);
        exec::from_json(json, parsed);
        NX_CHECK(parsed == value);
    }
    NX_CHECK(exec::to_string(std::bit_cast<exec::ProcessType>(
                 static_cast<std::underlying_type_t<exec::ProcessType>>(0x7f))) == "unknown");

    for (const auto value :
         {exec::ProcessState::Idle, exec::ProcessState::Starting, exec::ProcessState::Running,
          exec::ProcessState::Terminating, exec::ProcessState::Terminated}) {
        const std::string_view text = exec::to_string(value);
        exec::ProcessState parsed = std::bit_cast<exec::ProcessState>(
            static_cast<std::underlying_type_t<exec::ProcessState>>(0xff));
        NX_CHECK(exec::from_string(text, parsed));
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == text);
        nlohmann::json json;
        exec::to_json(json, value);
        exec::from_json(json, parsed);
        NX_CHECK(parsed == value);
    }
    NX_CHECK(exec::to_string(std::bit_cast<exec::ProcessState>(
                 static_cast<std::underlying_type_t<exec::ProcessState>>(0x7f))) == "unknown");

    for (const auto value :
         {nexigen::contracts::StateResult::Success, nexigen::contracts::StateResult::InProgress,
          nexigen::contracts::StateResult::OperationFailed,
          nexigen::contracts::StateResult::OperationCanceled,
          nexigen::contracts::StateResult::UnexpectedTermination,
          nexigen::contracts::StateResult::InvalidTransition,
          nexigen::contracts::StateResult::InvalidArgument,
          nexigen::contracts::StateResult::AccessDenied}) {
        const std::string_view text = nexigen::contracts::to_string(value);
        nexigen::contracts::StateResult parsed = std::bit_cast<nexigen::contracts::StateResult>(
            static_cast<std::underlying_type_t<nexigen::contracts::StateResult>>(0xff));
        NX_CHECK(nexigen::contracts::from_string(text, parsed));
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == text);
        nlohmann::json json;
        nexigen::contracts::to_json(json, value);
        nexigen::contracts::from_json(json, parsed);
        NX_CHECK(parsed == value);
    }
    NX_CHECK(nexigen::contracts::to_string(std::bit_cast<nexigen::contracts::StateResult>(
                 static_cast<std::underlying_type_t<nexigen::contracts::StateResult>>(0x7f))) ==
             "unknown");

    for (const auto value :
         {exec::SuiteState::Running, exec::SuiteState::Degraded, exec::SuiteState::Failed,
          exec::SuiteState::Stopped, exec::SuiteState::Unknown}) {
        exec::SuiteState parsed = std::bit_cast<exec::SuiteState>(
            static_cast<std::underlying_type_t<exec::SuiteState>>(0xff));
        NX_CHECK(exec::from_string(exec::to_string(value), parsed));
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == exec::to_string(value));
        nlohmann::json state_json;
        exec::to_json(state_json, value);
        NX_CHECK(state_json.is_string());
        exec::SuiteState state_round = std::bit_cast<exec::SuiteState>(
            static_cast<std::underlying_type_t<exec::SuiteState>>(0xff));
        exec::from_json(state_json, state_round);
        NX_CHECK(state_round == value);
    }
    for (const auto value :
         {nexigen::contracts::AppState::Running, nexigen::contracts::AppState::Restarting,
          nexigen::contracts::AppState::Exited, nexigen::contracts::AppState::Stopped,
          nexigen::contracts::AppState::Failed, nexigen::contracts::AppState::Unknown}) {
        nexigen::contracts::AppState parsed = std::bit_cast<nexigen::contracts::AppState>(
            static_cast<std::underlying_type_t<nexigen::contracts::AppState>>(0xff));
        NX_CHECK(nexigen::contracts::from_string(nexigen::contracts::to_string(value), parsed));
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == nexigen::contracts::to_string(value));
        nlohmann::json state_json;
        nexigen::contracts::to_json(state_json, value);
        NX_CHECK(state_json.is_string());
    }

    exec::AppSpec spec =
        app_spec("app", "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Failure);
    first_config(spec).args = {"--a", "b"};
    first_config(spec).env = {{"A", "1"}, {"B", "2"}};
    spec.cpus = nexigen::runtime::CpuSet::from_core_mask(1ULL);
    NX_CHECK(spec.cpus.add(64).has_value());
    spec.background_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(0b10ULL);
    first_config(spec).restart_attempts = 3;
    first_config(spec).restart_delay_s = 4;
    spec.log_level = core::LogLevel::Warning;
    spec.settings_path = "/etc/nexigen";
    spec.type = exec::ProcessType::Oneshot;
    nlohmann::json spec_json;
    exec::to_json(spec_json, spec);
    exec::AppSpec spec_round;
    exec::from_json(spec_json, spec_round);
    NX_CHECK(spec_round.app == "app");
    NX_CHECK(first_config(spec_round).args.size() == 2 && first_config(spec_round).args[1] == "b");
    NX_CHECK(first_config(spec_round).env.size() == 2);
    NX_CHECK(spec_round.cpus.count() == 2U && spec_round.cpus.contains(64U));
    NX_CHECK(spec_round.background_cpu_affinity ==
             nexigen::runtime::CpuSet::from_core_mask(0b10ULL));
    NX_CHECK(spec_round.log_level == core::LogLevel::Warning);
    NX_CHECK(spec_round.type == exec::ProcessType::Oneshot);
    NX_CHECK(spec_json["type"] == "oneshot");
    NX_CHECK(!spec.to_string().empty());
    NX_CHECK(!std::format("{}", spec).empty());

    exec::SuiteManifest manifest{};
    manifest.version = 1;
    manifest.suite_id = "s";
    manifest.run_dir = "/runs";
    manifest.artifacts_path = "/artifacts";
    manifest.settings_path = "/etc/nexigen";
    manifest.log_level = core::LogLevel::Debug;
    manifest.suite_restart_attempts = 2;
    manifest.suite_restart_delay_s = 3;
    manifest.manifest_path = "/etc/nexigen/suite.json";
    manifest.execution_manager_control_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(3));
    NX_CHECK(manifest.execution_manager_control_thread.set_name("control").has_value());
    NX_CHECK(manifest.execution_manager_control_thread
                 .set_scheduler(nexigen::runtime::SchedulingPolicy::Other, 0)
                 .has_value());
    manifest.execution_manager_control_thread.set_apply_mode(
        nexigen::runtime::ThreadApplyMode::Required);
    manifest.execution_manager_logger_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(2));
    manifest.background_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(0b100ULL);
    manifest.apps.push_back(spec);
    nlohmann::json manifest_json;
    exec::to_json(manifest_json, manifest);
    exec::SuiteManifest manifest_round;
    exec::from_json(manifest_json, manifest_round);
    NX_CHECK(manifest_round.suite_id == "s");
    NX_CHECK(manifest_round.log_level == core::LogLevel::Debug);
    NX_CHECK(manifest_round.execution_manager_control_thread.cpus().count() == 2U);
    NX_CHECK(manifest_round.execution_manager_control_thread.name() == "control");
    NX_CHECK(manifest_round.execution_manager_control_thread.scheduler_configured());
    NX_CHECK(manifest_round.execution_manager_logger_thread.cpus().count() == 1U);
    NX_CHECK(manifest_round.background_cpu_affinity ==
             nexigen::runtime::CpuSet::from_core_mask(0b100ULL));
    NX_CHECK(manifest_round.apps.size() == 1);
    // @scenario exec/app-suite#Background pool round-trips through the manifest
    NX_CHECK(spec_round.to_string().find("background_cpu_affinity=1") != std::string::npos);
    NX_CHECK(manifest_round.to_string().find("background_cpu_affinity=1") != std::string::npos);

    exec::SuiteStatus status{};
    status.state = exec::SuiteState::Degraded;
    status.suite_id = "s";
    status.run_dir = "/runs";
    status.artifacts_path = "/artifacts";
    status.suite_restarts_used = 1;
    exec::SuiteAppStatus app_status{};
    app_status.app = "app";
    app_status.instance = "1";
    app_status.artifact_dir = "/artifacts/s/app/1/attempt-0002";
    app_status.attempt = 2;
    app_status.state = nexigen::contracts::AppState::Failed;
    app_status.restarts_used = 1;
    status.apps.push_back(app_status);
    nlohmann::json status_json;
    exec::to_json(status_json, status);
    exec::SuiteStatus status_round;
    exec::from_json(status_json, status_round);
    NX_CHECK(status_round.state == exec::SuiteState::Degraded);
    NX_CHECK(status_round.apps.size() == 1);
    NX_CHECK(status_round.apps[0].attempt == 2);
    NX_CHECK(status_round.apps[0].state == nexigen::contracts::AppState::Failed);

    exec::AppSpec hostile = spec;
    exec::from_json(nlohmann::json::array(), hostile);
    NX_CHECK(hostile.app == "app");
    NX_CHECK(hostile.log_level == core::LogLevel::Warning);
    nlohmann::json wrong_spec{{"app", 1},
                              {"instance", 2},
                              {"command", 3},
                              {"function_group", 4},
                              {"startup_configs", 5},
                              {"cpus", 6},
                              {"impact_on_app_suite_operability", 7},
                              {"idle_timeout_s", "x"},
                              {"log_level", 8},
                              {"settings_path", 9}};
    exec::from_json(wrong_spec, hostile);
    NX_CHECK(hostile.app == "app");
    NX_CHECK(first_config(hostile).args.size() == 2);
    NX_CHECK(first_config(hostile).env.size() == 2);
    NX_CHECK(hostile.cpus.count() == 2U);
    NX_CHECK(first_config(hostile).restart_attempts == 3);
    NX_CHECK(hostile.log_level == core::LogLevel::Warning);

    exec::from_json(nlohmann::json::object(), hostile);
    exec::from_json(nlohmann::json{{"startup_configs", 3}}, hostile);
    exec::from_json(nlohmann::json{{"cpus", nlohmann::json::array({-1})}}, hostile);
    exec::from_json(nlohmann::json{{"cpus", nlohmann::json::array({0, 0})}}, hostile);
    NX_CHECK(hostile.cpus.count() == 2U); // duplicates leave the old set intact
    exec::from_json(nlohmann::json{{"cpus", nlohmann::json::array({std::uint64_t{4294967296ULL}})}},
                    hostile);
    exec::from_json(nlohmann::json{{"startup_configs", 4}}, hostile);
    exec::from_json(nlohmann::json{{"startup_configs", 5}}, hostile);
    exec::from_json(nlohmann::json{{"log_level", "chatty"}}, hostile);
    NX_CHECK(hostile.log_level == core::LogLevel::Warning);

    exec::SuiteAppMetadata app_metadata{};
    app_metadata.app = "app";
    app_metadata.instance = "1";
    app_metadata.instance_dir = "/runs/app/1";
    app_metadata.stop_grace_s = 7;
    nlohmann::json app_metadata_json;
    exec::to_json(app_metadata_json, app_metadata);
    exec::SuiteAppMetadata app_metadata_round;
    exec::from_json(app_metadata_json, app_metadata_round);
    NX_CHECK(app_metadata_round.app == "app");
    NX_CHECK(app_metadata_round.stop_grace_s == 7);

    exec::SuiteMetadata metadata{};
    metadata.suite_id = "s";
    metadata.run_id = "r";
    metadata.run_dir = "/runs";
    metadata.settings_path = "/etc/nexigen";
    metadata.artifacts_path = "/artifacts";
    metadata.pid = 42;
    metadata.start_time_rfc3339 = "2026-11-01T00:00:00.000000000Z";
    metadata.start_time_mono_ns = 123;
    metadata.manifest_path = "/etc/nexigen/suite.json";
    metadata.execution_manager_control_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1));
    metadata.execution_manager_logger_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(2));
    metadata.apps.push_back(app_metadata);
    nlohmann::json metadata_json;
    exec::to_json(metadata_json, metadata);
    exec::SuiteMetadata metadata_round;
    exec::from_json(metadata_json, metadata_round);
    NX_CHECK(metadata_round.pid == 42);
    NX_CHECK(metadata_round.apps.size() == 1);
    NX_CHECK(metadata_round.artifacts_path == "/artifacts");
    NX_CHECK(metadata_round.execution_manager_control_thread.cpus().count() == 1U);
    NX_CHECK(metadata_round.execution_manager_logger_thread.cpus().count() == 1U);

    // Legacy persisted lists remain compatibility inputs for both manifest and
    // suite metadata; canonical specs are emitted by the new writer instead.
    nlohmann::json legacy_manifest_json;
    legacy_manifest_json["execution_manager_control_cpus"] = {0U, 1U};
    legacy_manifest_json["execution_manager_logger_cpus"] = {2U};
    exec::SuiteManifest legacy_manifest{};
    exec::from_json(legacy_manifest_json, legacy_manifest);
    NX_CHECK(legacy_manifest.execution_manager_control_thread.cpus().count() == 2U);
    NX_CHECK(legacy_manifest.execution_manager_logger_thread.cpus().contains(2U));
    nlohmann::json legacy_metadata_json;
    legacy_metadata_json["execution_manager_control_cpus"] = {0U};
    legacy_metadata_json["execution_manager_logger_cpus"] = {1U};
    exec::SuiteMetadata legacy_metadata{};
    exec::from_json(legacy_metadata_json, legacy_metadata);
    NX_CHECK(legacy_metadata.execution_manager_control_thread.cpus().contains(0U));
    NX_CHECK(legacy_metadata.execution_manager_logger_thread.cpus().contains(1U));

    exec::SuiteExit suite_exit{};
    suite_exit.state = exec::SuiteState::Failed;
    suite_exit.reason = "restart_exhausted";
    suite_exit.uptime_s = 9;
    nlohmann::json suite_exit_json;
    exec::to_json(suite_exit_json, suite_exit);
    exec::SuiteExit suite_exit_round;
    exec::from_json(suite_exit_json, suite_exit_round);
    NX_CHECK(suite_exit_round.state == exec::SuiteState::Failed);
    NX_CHECK(suite_exit_round.reason == "restart_exhausted");
    NX_CHECK(suite_exit_round.uptime_s == 9);

    nlohmann::json app_status_json;
    exec::to_json(app_status_json, app_status);
    exec::SuiteAppStatus app_status_round;
    exec::from_json(app_status_json, app_status_round);
    NX_CHECK(app_status_round.artifact_dir == "/artifacts/s/app/1/attempt-0002");
    NX_CHECK(app_status_round.restarts_used == 1);

    exec::SuiteManifest hostile_manifest = manifest_round;
    exec::from_json(nlohmann::json::array(), hostile_manifest);
    NX_CHECK(hostile_manifest.suite_id == "s");
    NX_CHECK(hostile_manifest.apps.size() == 1);
    exec::SuiteMetadata hostile_metadata = metadata_round;
    exec::from_json(nlohmann::json::array(), hostile_metadata);
    NX_CHECK(hostile_metadata.suite_id == "s");
    exec::SuiteStatus hostile_status = status_round;
    exec::from_json(nlohmann::json::array(), hostile_status);
    NX_CHECK(hostile_status.state == exec::SuiteState::Degraded);
    NX_CHECK(hostile_status.apps.size() == 1);

    nlohmann::json wrong_manifest{{"version", "x"},
                                  {"suite_id", 1},
                                  {"run_id", 2},
                                  {"run_dir", 3},
                                  {"settings_path", 4},
                                  {"artifacts_path", 5},
                                  {"log_level", 6},
                                  {"suite_restart_attempts", "x"},
                                  {"suite_restart_delay_s", "x"},
                                  {"manifest_path", 7},
                                  {"execution_manager_control_cpus", 8},
                                  {"execution_manager_logger_cpus", 9},
                                  {"apps", 10}};
    exec::from_json(wrong_manifest, hostile_manifest);
    NX_CHECK(hostile_manifest.suite_id == "s");

    nlohmann::json wrong_metadata{{"suite_id", 1},
                                  {"run_id", 2},
                                  {"run_dir", 3},
                                  {"settings_path", 4},
                                  {"artifacts_path", 5},
                                  {"pid", "x"},
                                  {"start_time_rfc3339", 6},
                                  {"start_time_mono_ns", "x"},
                                  {"manifest_path", 7},
                                  {"execution_manager_control_cpus", 8},
                                  {"execution_manager_logger_cpus", 9},
                                  {"apps", 10}};
    exec::from_json(wrong_metadata, hostile_metadata);
    NX_CHECK(hostile_metadata.suite_id == "s");
    exec::from_json(nlohmann::json{{"pid", std::int64_t{1} << 40}}, hostile_metadata);
    NX_CHECK(hostile_metadata.suite_id == "s");

    nlohmann::json wrong_status{{"state", 1},
                                {"suite_id", 2},
                                {"run_dir", 3},
                                {"artifacts_path", 4},
                                {"suite_restarts_used", "x"},
                                {"apps", 5}};
    exec::from_json(wrong_status, hostile_status);
    NX_CHECK(hostile_status.state == exec::SuiteState::Degraded);

    NX_CHECK(!manifest.to_string().empty());
    NX_CHECK(!app_metadata.to_string().empty());
    NX_CHECK(!metadata.to_string().empty());
    NX_CHECK(!suite_exit.to_string().empty());
    NX_CHECK(!status.to_string().empty());
    NX_CHECK(!app_status.to_string().empty());
    NX_CHECK(!std::format("{}", manifest).empty());
    NX_CHECK(!std::format("{}", app_metadata).empty());
    NX_CHECK(!std::format("{}", metadata).empty());
    NX_CHECK(!std::format("{}", suite_exit).empty());
    NX_CHECK(!std::format("{}", status).empty());
    NX_CHECK(!std::format("{}", app_status).empty());
}

void test_manifest_validation() {
    const std::string root = unique_dir("manifest");
    const std::string artifacts = unique_dir("manifest_artifacts");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    exec::SuiteManifest manifest = two_app_manifest(root, artifacts);
    NX_CHECK(exec::validate_suite_manifest(manifest).has_value());

    exec::SuiteManifest bad = manifest;
    bad.version = 2;
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.artifacts_path = "relative";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Duplicate application identity is rejected
    bad = manifest;
    bad.apps.push_back(bad.apps.front());
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Duplicate identifier is rejected
    bad = manifest;
    bad.apps.front().app_id = "CN_LOOP_1";
    bad.apps.back().app_id = "CN_LOOP_1";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));
    // @scenario exec/app-suite#Duplicate identifiers fail suite validation
    std::string duplicate_id_dir;
    NX_CHECK(
        failed_with(exec::start_suite(bad, duplicate_id_dir), core::ErrorCode::InvalidArgument));
    NX_CHECK(duplicate_id_dir.empty());
    NX_CHECK(!file_exists(root + "/.suite"));

    // @scenario exec/app-suite#Identifier longer than sixteen bytes is rejected
    bad = manifest;
    bad.apps.front().app_id = "ABCDEFGHIJKLMNOPQ";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Identifier with forbidden characters is rejected
    bad = manifest;
    bad.apps.front().app_id = "CN.LOOP";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().app_id.clear();
    bad.apps.front().app = "APPLICATION_NAME_TOO_LONG";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    // Uniqueness is scoped to one suite: a second manifest may reuse the id.
    exec::SuiteManifest other =
        base_manifest(unique_dir("manifest-other"), unique_dir("manifest-other-artifacts"));
    exec::AppSpec other_app =
        app_spec("alpha", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Degrade);
    other_app.app_id = "CN_LOOP_1";
    other.apps.push_back(other_app);
    exec::SuiteManifest first = manifest;
    first.apps.front().app_id = "CN_LOOP_1";
    NX_CHECK(exec::validate_suite_manifest(first).has_value());
    NX_CHECK(exec::validate_suite_manifest(other).has_value());

    // @scenario exec/app-suite#Unknown impact value is rejected
    bad = manifest;
    bad.apps.front().impact = std::bit_cast<exec::ImpactOnAppSuiteOperability>(
        static_cast<std::underlying_type_t<exec::ImpactOnAppSuiteOperability>>(0x7f));
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Invalid settings paths are rejected
    bad = manifest;
    bad.apps.front().settings_path = "/absolute/../escape";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().settings_path = "../escape";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#CPU index outside the online set is rejected
    bad = manifest;
    static_cast<void>(bad.apps.front().cpus.add(1023));
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    // Background core pool: inherited from the suite, overridable per app, and
    // required to stay inside the application's CPU set.
    exec::SuiteManifest pooled = manifest;
    // @scenario exec/app-suite#Background pool within the application CPUs is accepted
    pooled.apps.front().cpus = nexigen::runtime::CpuSet::from_core_mask(0b11ULL);
    pooled.background_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(0b01ULL);
    NX_CHECK(exec::validate_suite_manifest(pooled).has_value());
    // @scenario exec/app-suite#Suite pool is inherited by every application
    NX_CHECK(exec::resolved_background_cpus(pooled, pooled.apps.front()) ==
             nexigen::runtime::CpuSet::from_core_mask(0b01ULL));

    // @scenario exec/app-suite#Background pool outside the application CPUs is rejected
    pooled.background_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(0b100ULL);
    NX_CHECK(failed_with(exec::validate_suite_manifest(pooled), core::ErrorCode::InvalidArgument));

    pooled.apps.front().background_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(0b10ULL);
    NX_CHECK(exec::validate_suite_manifest(pooled).has_value());
    // @scenario exec/app-suite#Per-application override wins
    NX_CHECK(exec::resolved_background_cpus(pooled, pooled.apps.front()) ==
             nexigen::runtime::CpuSet::from_core_mask(0b10ULL));

    pooled.apps.front().background_cpu_affinity =
        nexigen::runtime::CpuSet::from_core_mask(0b100ULL);
    NX_CHECK(failed_with(exec::validate_suite_manifest(pooled), core::ErrorCode::InvalidArgument));

    pooled.apps.front().background_cpu_affinity = nexigen::runtime::CpuSet{};
    pooled.background_cpu_affinity = nexigen::runtime::CpuSet{};
    NX_CHECK(exec::validate_suite_manifest(pooled).has_value());
    // @scenario exec/app-suite#Absent field means no background pinning
    NX_CHECK(exec::resolved_background_cpus(pooled, pooled.apps.front()).empty());

    // A joined resource group supplies the application CPU set when the app
    // does not name one itself.
    exec::SuiteManifest grouped = manifest;
    exec::ResourceGroupConfig group{};
    group.name = "bg-group";
    group.cpus = nexigen::runtime::CpuSet::from_core_mask(0b11ULL);
    grouped.resource_groups.push_back(group);
    grouped.apps.front().resource_group = "bg-group";
    grouped.apps.front().cpus = nexigen::runtime::CpuSet{};
    grouped.background_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(0b10ULL);
    NX_CHECK(exec::validate_suite_manifest(grouped).has_value());
    // @scenario exec/app-suite#Background pool is a subset of a resource-group CPU set
    NX_CHECK(exec::resolved_background_cpus(grouped, grouped.apps.front()) ==
             nexigen::runtime::CpuSet::from_core_mask(0b10ULL));
    grouped.background_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(0b100ULL);
    NX_CHECK(failed_with(exec::validate_suite_manifest(grouped), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.execution_manager_control_thread.set_cpus(invalid_cpu_set());
    NX_CHECK(exec::validate_suite_manifest(bad).has_value());
    bad = manifest;
    bad.execution_manager_logger_thread.set_cpus(invalid_cpu_set());
    NX_CHECK(exec::validate_suite_manifest(bad).has_value());

    bad = manifest;
    bad.apps.clear();
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Unknown log level is rejected
    bad = manifest;
    bad.log_level =
        std::bit_cast<core::LogLevel>(static_cast<std::underlying_type_t<core::LogLevel>>(0x7f));
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Unsafe identity or relative run directory is rejected
    bad = manifest;
    bad.suite_id = "bad/id";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));
    bad = manifest;
    bad.run_dir = "relative/run";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.run_dir = std::string("/tmp/\0bad", 9);
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.settings_path = "relative";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.suite_restart_attempts = 1001;
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.suite_restart_delay_s = 86401;
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.resize(257, manifest.apps.front());
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().app = ".suite";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().command = std::string("a\0b", 3);
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).args = {std::string("a\0b", 3)};
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).env = {{"", "x"}};
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).env = {{"A=B", "x"}};
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).env = {{"A", std::string("x\0y", 3)}};
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().log_level =
        std::bit_cast<core::LogLevel>(static_cast<std::underlying_type_t<core::LogLevel>>(0x7f));
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).restart_attempts = 1001;
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().idle_timeout_s = 86401;
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).termination_timeout_ms = 86401000;
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().settings_path = "/absolute/../escape";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    static_cast<void>(bad.apps.front().cpus.add(1023));
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.run_dir = "/" + std::string(510, 'r');
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.artifacts_path = "/" + std::string(510, 'a');
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.artifacts_path = std::string("/tmp/\0bad", 9);
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.settings_path = std::string("/tmp/\0bad", 9);
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().instance = "bad/instance";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).restart_delay_s = 86401;
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).env = {{std::string("A\0B", 3), "x"}};
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.back()).env = {{"C", "d"}};
    NX_CHECK(exec::validate_suite_manifest(bad).has_value());

    // @scenario exec/app-suite#Unknown initial state is rejected
    bad = manifest;
    bad.function_groups.front().initial_state = "Missing";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().function_group.clear();
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().function_group = "missing";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().startup_configs.clear();
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Off startup configuration is rejected
    bad = manifest;
    first_config(bad.apps.front()).state = "Off";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).state = "Missing";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Cross-group state is rejected
    bad = manifest;
    bad.function_groups.push_back({"other", {"Off", "Driving"}, "Driving"});
    first_config(bad.apps.front()).state = "Driving";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Duplicate state is rejected
    bad = manifest;
    bad.apps.front().startup_configs.push_back(first_config(bad.apps.front()));
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).dependencies.push_back({"ghost", exec::ProcessState::Running});
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.back().function_group = "other";
    bad.function_groups.push_back({"other", {"Off", "Running"}, "Running"});
    first_config(bad.apps.front()).dependencies.push_back({"beta", exec::ProcessState::Running});
    // @scenario exec/process-supervision#Cross-state dependency is rejected
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).dependencies.push_back({"beta", exec::ProcessState::Running});
    first_config(bad.apps.back()).dependencies.push_back({"alpha", exec::ProcessState::Running});
    // @scenario exec/process-supervision#Mutual dependency is rejected
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    const std::string path = root + "/manifest.json";
    NX_CHECK(write_manifest(path, manifest));
    // @scenario exec/app-suite#JSON source is unchanged
    exec::SuiteManifest loaded{};
    NX_CHECK(exec::load_suite_manifest(path, loaded).has_value());
    NX_CHECK(loaded.manifest_path == path);
    NX_CHECK(loaded.apps.size() == 2);

    // Time-base binding (change add-time-base-service): explicit process and
    // segment round-trip; an omitted segment defaults from the suite id.
    exec::SuiteManifest bound = manifest;
    bound.time_base_process = "alpha";
    bound.time_base_segment = "/nexigen-timebase-test";
    NX_CHECK(exec::validate_suite_manifest(bound).has_value());
    NX_CHECK(write_manifest(root + "/time_base.json", bound));
    exec::SuiteManifest bound_loaded{};
    NX_CHECK(exec::load_suite_manifest(root + "/time_base.json", bound_loaded).has_value());
    // @scenario exec/app-suite#Binding names the daemon and the segment
    NX_CHECK(bound_loaded.time_base_process == "alpha");
    NX_CHECK(bound_loaded.time_base_segment == "/nexigen-timebase-test");

    exec::SuiteManifest defaulted = bound;
    defaulted.time_base_segment.clear();
    NX_CHECK(write_manifest(root + "/time_base_default.json", defaulted));
    exec::SuiteManifest defaulted_loaded{};
    NX_CHECK(
        exec::load_suite_manifest(root + "/time_base_default.json", defaulted_loaded).has_value());
    // @scenario exec/app-suite#Segment defaults from the suite id
    NX_CHECK(defaulted_loaded.time_base_segment == "/nexigen-timebase-suite");

    // @scenario exec/app-suite#Unknown daemon process is rejected
    bad = manifest;
    bad.time_base_process = "ghost";
    bad.time_base_segment = "/nexigen-timebase-test";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Segment without a process is rejected
    bad = manifest;
    bad.time_base_segment = "/nexigen-timebase-test";
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Malformed segment is rejected
    for (const char* malformed : {"relative", "/two/slashes", ""}) {
        bad = bound;
        bad.time_base_segment = malformed;
        NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));
    }
    bad = bound;
    bad.time_base_segment = "/" + std::string(255U, 's');
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    exec::SuiteManifest unbound = manifest;
    unbound.time_base_process.clear();
    unbound.time_base_segment.clear();
    // @scenario exec/app-suite#Absent binding disables the gate
    NX_CHECK(unbound.time_base_process.empty());
    NX_CHECK(unbound.time_base_segment.empty());
    NX_CHECK(exec::validate_suite_manifest(unbound).has_value());

    std::ofstream invalid(root + "/bad.json", std::ios::binary | std::ios::trunc);
    invalid << "{not json";
    invalid.close();
    NX_CHECK(failed_with(exec::load_suite_manifest(root + "/bad.json", loaded),
                         core::ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(exec::load_suite_manifest(root + "/missing.json", loaded),
                         core::ErrorCode::SystemError));

    nlohmann::json document;
    exec::to_json(document, manifest);
    document["apps"][0]["impact_on_app_suite_operability"] = "bogus";
    NX_CHECK(exec::write_json_file(root + "/bad_impact.json", document).has_value());
    NX_CHECK(failed_with(exec::load_suite_manifest(root + "/bad_impact.json", loaded),
                         core::ErrorCode::InvalidArgument));

    exec::to_json(document, manifest);
    document["log_level"] = "chatty";
    NX_CHECK(exec::write_json_file(root + "/bad_level.json", document).has_value());
    NX_CHECK(failed_with(exec::load_suite_manifest(root + "/bad_level.json", loaded),
                         core::ErrorCode::InvalidArgument));

    exec::to_json(document, manifest);
    document["execution_manager_control_cpus"] = "bad";
    NX_CHECK(
        exec::write_json_file(root + "/bad_execution_manager_cpus.json", document).has_value());
    NX_CHECK(
        failed_with(exec::load_suite_manifest(root + "/bad_execution_manager_cpus.json", loaded),
                    core::ErrorCode::InvalidArgument));

    int case_index = 0;
    auto rejected = [&](const nlohmann::json& candidate) {
        ++case_index;
        const std::string case_path = root + "/loader_case_" + std::to_string(case_index) + ".json";
        if (!exec::write_json_file(case_path, candidate).has_value()) {
            return false;
        }
        return failed_with(exec::load_suite_manifest(case_path, loaded),
                           core::ErrorCode::InvalidArgument);
    };

    NX_CHECK(rejected(nlohmann::json::array()));
    exec::to_json(document, manifest);
    document["log_level"] = 7;
    NX_CHECK(rejected(document));
    exec::to_json(document, manifest);
    document["execution_manager_control_cpus"] = nlohmann::json::array({-1});
    NX_CHECK(rejected(document));
    exec::to_json(document, manifest);
    document["execution_manager_logger_cpus"] =
        nlohmann::json::array({std::uint64_t{4294967296ULL}});
    NX_CHECK(rejected(document));
    exec::to_json(document, manifest);
    document.erase("apps");
    NX_CHECK(rejected(document));
    exec::to_json(document, manifest);
    document["apps"] = nlohmann::json::object();
    NX_CHECK(rejected(document));
    exec::to_json(document, manifest);
    document["apps"] = nlohmann::json::array({42});
    NX_CHECK(rejected(document));
    exec::to_json(document, manifest);
    document["apps"][0].erase("impact_on_app_suite_operability");
    NX_CHECK(rejected(document));
    exec::to_json(document, manifest);
    document["apps"][0]["impact_on_app_suite_operability"] = 3;
    NX_CHECK(rejected(document));
    exec::to_json(document, manifest);
    document["apps"][0]["type"] = "batch";
    NX_CHECK(rejected(document));
    exec::to_json(document, manifest);
    document["apps"][0]["type"] = 3;
    NX_CHECK(rejected(document));
    exec::to_json(document, manifest);
    document["apps"][0]["log_level"] = "chatty";
    NX_CHECK(rejected(document));
    exec::to_json(document, manifest);
    document["settings_path"] = "relative";
    NX_CHECK(rejected(document));

    // Focused json_enum_fields_valid rejection paths for the decomposed helpers.
    exec::to_json(document, manifest);
    document["execution_manager_control_thread"] = nlohmann::json{{"cpus", "bad"}};
    NX_CHECK(rejected(document));
    exec::to_json(document, manifest);
    document["execution_manager_logger_thread"] = nlohmann::json{{"policy", "bad"}};
    NX_CHECK(rejected(document));
    exec::to_json(document, manifest);
    document["log_level"] = nlohmann::json::array();
    NX_CHECK(rejected(document));
    exec::to_json(document, manifest);
    document["apps"][0]["log_level"] = nlohmann::json::object();
    NX_CHECK(rejected(document));

    exec::SuiteStatus missing{};
    NX_CHECK(exec::suite_status(root + "/missing_suite", missing).has_value());
    NX_CHECK(missing.state == exec::SuiteState::Unknown);

    remove_tree(root);
    remove_tree(artifacts);
}

void test_manifest_digest() {
    const std::string root = unique_dir("manifest_digest");
    const std::string artifacts = unique_dir("manifest_digest_artifacts");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    exec::SuiteManifest manifest = two_app_manifest(root, artifacts);
    const std::string path = root + "/manifest.json";
    NX_CHECK(write_manifest(path, manifest));

    const auto digest = nexigen::core::integrity::sha256_file(path);
    NX_CHECK(digest.has_value());

    exec::SuiteManifest verified{};
    NX_CHECK(exec::load_suite_manifest(path, *digest, verified).has_value());
    NX_CHECK(verified.apps.size() == 2U);

    exec::SuiteManifest tampered{};
    const core::Status mismatch = exec::load_suite_manifest(path, std::string(64, '0'), tampered);
    NX_CHECK(!mismatch.has_value() && mismatch.error() == core::ErrorCode::SecurityError);

    // An empty digest keeps the unverified path.
    exec::SuiteManifest plain{};
    NX_CHECK(exec::load_suite_manifest(path, std::string_view{}, plain).has_value());

    std::filesystem::remove_all(root, error);
    std::filesystem::remove_all(artifacts, error);
}

void test_settings_digests() {
    const std::string root = unique_dir("settings_digests");
    const std::string artifacts = unique_dir("settings_digests_artifacts");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    const std::string settings_path = root + "/logging.json";
    const std::string content = "{\"initial_log_level\":\"debug\"}\n";
    {
        std::ofstream out(settings_path, std::ios::binary | std::ios::trunc);
        out << content;
    }
    const std::string digest = nexigen::core::integrity::sha256_hex(std::string_view(content));

    exec::SuiteManifest manifest = two_app_manifest(root, artifacts);
    manifest.settings_digests.push_back(exec::SettingsDigest{settings_path, digest});
    NX_CHECK(exec::validate_suite_manifest(manifest).has_value());

    // Round-trip preserves the section.
    nlohmann::json document;
    exec::to_json(document, manifest);
    exec::SuiteManifest parsed{};
    exec::from_json(document, parsed);
    NX_CHECK(parsed.settings_digests.size() == 1U);
    NX_CHECK(parsed.settings_digests[0].path == settings_path);
    NX_CHECK(parsed.settings_digests[0].sha256 == digest);

    // A non-object document leaves the digest untouched (ADR 0032 unit).
    exec::SettingsDigest hostile_digest = parsed.settings_digests[0];
    exec::from_json(nlohmann::json(7), hostile_digest);
    NX_CHECK(hostile_digest.path == settings_path);
    NX_CHECK(hostile_digest.sha256 == digest);

    // Matching file verifies; a changed file fails and names the path.
    std::string verify_error;
    NX_CHECK(exec::verify_settings_digests(manifest, verify_error));
    NX_CHECK(verify_error.empty());
    {
        std::ofstream out(settings_path, std::ios::binary | std::ios::trunc);
        out << "{\"initial_log_level\":\"trace\"}\n";
    }
    NX_CHECK(!exec::verify_settings_digests(manifest, verify_error));
    NX_CHECK(verify_error.find(settings_path) != std::string::npos);

    // An absent section is the compatible default.
    exec::SuiteManifest plain = two_app_manifest(root, artifacts);
    NX_CHECK(exec::verify_settings_digests(plain, verify_error));

    // Relative path and malformed digest are rejected.
    // @scenario exec/app-suite#Malformed entries are rejected
    exec::SuiteManifest relative = two_app_manifest(root, artifacts);
    relative.settings_digests.push_back(exec::SettingsDigest{"relative.json", digest});
    NX_CHECK(!exec::validate_suite_manifest(relative).has_value());

    exec::SuiteManifest bad_digest = two_app_manifest(root, artifacts);
    bad_digest.settings_digests.push_back(exec::SettingsDigest{settings_path, "not-a-digest"});
    NX_CHECK(!exec::validate_suite_manifest(bad_digest).has_value());

    std::filesystem::remove_all(root, error);
    std::filesystem::remove_all(artifacts, error);
}

void test_app_credentials() {
    const std::string root = unique_dir("credentials");
    const std::string artifacts = unique_dir("credentials_artifacts");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    exec::SuiteManifest manifest = two_app_manifest(root, artifacts);
    manifest.apps[0].uid = 1000U;
    manifest.apps[0].gid = 1000U;
    NX_CHECK(exec::validate_suite_manifest(manifest).has_value());

    nlohmann::json document;
    exec::to_json(document, manifest);
    exec::SuiteManifest parsed{};
    exec::from_json(document, parsed);
    NX_CHECK(parsed.apps[0].uid.has_value() && *parsed.apps[0].uid == 1000U);
    NX_CHECK(parsed.apps[0].gid.has_value() && *parsed.apps[0].gid == 1000U);

    exec::SuiteManifest bad = manifest;
    bad.apps[0].uid = 0U;
    // @scenario exec/process-supervision#UID zero is rejected
    NX_CHECK(!exec::validate_suite_manifest(bad).has_value());
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps[0].uid.reset();
    // @scenario exec/process-supervision#GID without UID is rejected
    NX_CHECK(!exec::validate_suite_manifest(bad).has_value()); // gid without uid
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps[0].gid = 0U;
    NX_CHECK(!exec::validate_suite_manifest(bad).has_value());
    NX_CHECK(failed_with(exec::validate_suite_manifest(bad), core::ErrorCode::InvalidArgument));

    // RT priority is opt-in and round-trips.
    manifest.apps[0].uid.reset();
    manifest.apps[0].gid.reset();
    NX_CHECK(!manifest.apps[0].allow_rt_priority);
    manifest.apps[0].allow_rt_priority = true;
    exec::to_json(document, manifest);
    exec::from_json(document, parsed);
    NX_CHECK(parsed.apps[0].allow_rt_priority);

    // The opt-in reaches the child launch options.
    const exec::detail::SuiteLaunchPlan plan = exec::detail::resolve_suite_launch(
        manifest, manifest.apps[0], first_config(manifest.apps[0]), 1U, root + "/rt-instance");
    NX_CHECK(plan.options.allow_rt_priority);
    NX_CHECK(!plan.options.uid.has_value());

    // An explicit app_id overrides the application name in the launch plan.
    manifest.apps[0].app_id = "CN_LOOP_1";
    const exec::detail::SuiteLaunchPlan id_plan = exec::detail::resolve_suite_launch(
        manifest, manifest.apps[0], first_config(manifest.apps[0]), 1U, root + "/id-instance");
    // @scenario exec/app-suite#Explicit identifier overrides the application name
    NX_CHECK(id_plan.app_id.text() == "CN_LOOP_1");
    NX_CHECK(id_plan.options.app_id.text() == "CN_LOOP_1");
    manifest.apps[0].app_id.clear();

    // A non-root target cannot keep the capability: the combination is invalid.
    manifest.apps[0].uid = 1000U;
    // @scenario exec/process-supervision#The opt-in cannot target a non-root uid
    NX_CHECK(!exec::validate_suite_manifest(manifest).has_value());
    NX_CHECK(
        failed_with(exec::validate_suite_manifest(manifest), core::ErrorCode::InvalidArgument));
    manifest.apps[0].uid.reset();

    // Non-root policy round-trips.
    NX_CHECK(!manifest.trusted_platform.require_non_root);
    manifest.trusted_platform.require_non_root = true;
    exec::to_json(document, manifest);
    exec::from_json(document, parsed);
    NX_CHECK(parsed.trusted_platform.require_non_root);

    std::filesystem::remove_all(root, error);
    std::filesystem::remove_all(artifacts, error);
}

void test_cgroup_budgets() {
    const std::string root = unique_dir("cgroup");
    const std::string artifacts = unique_dir("cgroup_artifacts");
    std::error_code error;
    std::filesystem::create_directories(root, error);

    exec::SuiteManifest manifest = two_app_manifest(root, artifacts);
    manifest.cgroup_root = root + "/cg";
    exec::ResourceGroupConfig group{};
    group.name = "budgeted";
    group.cpu_quota_us = 50000U;
    group.cpu_period_us = 100000U;
    group.memory_max_mb = 16U;
    manifest.resource_groups.push_back(group);
    const int background_cpu = first_allowed_cpu();
    if (background_cpu >= 0) {
        manifest.background_cpu_affinity = nexigen::runtime::CpuSet{};
        NX_CHECK(manifest.background_cpu_affinity.add(background_cpu).has_value());
    }
    NX_CHECK(exec::validate_suite_manifest(manifest).has_value());

    // JSON round-trip preserves the budgets and the background pool.
    nlohmann::json document;
    exec::to_json(document, manifest);
    exec::SuiteManifest parsed{};
    exec::from_json(document, parsed);
    NX_CHECK(parsed.resource_groups.size() == 1U);
    NX_CHECK(parsed.resource_groups[0].cpu_quota_us == 50000U);
    NX_CHECK(parsed.resource_groups[0].cpu_period_us == 100000U);
    NX_CHECK(parsed.resource_groups[0].memory_max_mb == 16U);
    NX_CHECK(parsed.cgroup_root == manifest.cgroup_root);
    NX_CHECK(parsed.background_cpu_affinity == manifest.background_cpu_affinity);

    // Preparation writes the kernel limits.
    NX_CHECK(exec::prepare_resource_groups(manifest).has_value());
    const std::string dir = exec::resource_group_cgroup_path(manifest, group);
    NX_CHECK(std::filesystem::exists(dir + "/cpu.max"));
    NX_CHECK(std::filesystem::exists(dir + "/memory.max"));
    {
        std::ifstream cpu(dir + "/cpu.max");
        std::string line;
        std::getline(cpu, line);
        NX_CHECK(line == "50000 100000");
    }
    {
        std::ifstream memory(dir + "/memory.max");
        std::string line;
        std::getline(memory, line);
        NX_CHECK(line == std::to_string(16ULL * 1024ULL * 1024ULL));
    }

    // Groups without budgets touch nothing.
    exec::SuiteManifest plain = two_app_manifest(root, artifacts);
    plain.cgroup_root = root + "/cg-plain";
    NX_CHECK(exec::prepare_resource_groups(plain).has_value());
    NX_CHECK(!std::filesystem::exists(root + "/cg-plain/nexigen"));

    // Validation: relative root and an out-of-range period.
    exec::SuiteManifest relative = manifest;
    relative.cgroup_root = "relative";
    NX_CHECK(!exec::validate_suite_manifest(relative).has_value());
    exec::SuiteManifest short_period = manifest;
    short_period.resource_groups[0].cpu_period_us = 500U;
    NX_CHECK(!exec::validate_suite_manifest(short_period).has_value());

    // A budgeted group name must fit the execution-time metric name; a
    // non-budgeted group keeps the old unrestricted length.
    exec::SuiteManifest long_name = two_app_manifest(root, artifacts);
    exec::ResourceGroupConfig long_group{};
    long_group.name = std::string(39U, 'a');
    long_group.cpu_quota_us = 50000U;
    long_name.resource_groups.push_back(long_group);
    NX_CHECK(exec::validate_suite_manifest(long_name).has_value());
    long_name.resource_groups[0].name = std::string(40U, 'a');
    NX_CHECK(!exec::validate_suite_manifest(long_name).has_value());
    long_name.resource_groups[0].cpu_quota_us = 0U;
    NX_CHECK(exec::validate_suite_manifest(long_name).has_value());

    std::filesystem::remove_all(root, error);
    std::filesystem::remove_all(artifacts, error);
}

exec::ResourceGroupConfig cpu_budget(std::string name, std::uint64_t quota_us,
                                     std::uint64_t period_us) {
    exec::ResourceGroupConfig group{};
    group.name = std::move(name);
    group.cpu_quota_us = quota_us;
    group.cpu_period_us = period_us;
    return group;
}

exec::ResourceGroupConfig pinned_cpu_budget(std::string name, std::uint64_t quota_us,
                                            std::uint64_t period_us, std::uint32_t cpu) {
    exec::ResourceGroupConfig group = cpu_budget(std::move(name), quota_us, period_us);
    static_cast<void>(group.cpus.add(cpu));
    return group;
}

void test_host_capacity() {
    const exec::HostCapacity host = exec::HostCapacity::query();
    const long cpus = ::sysconf(_SC_NPROCESSORS_ONLN);
    const long pages = ::sysconf(_SC_PHYS_PAGES);
    const long page_size = ::sysconf(_SC_PAGESIZE);
    NX_CHECK(host.cpu_count > 0U);
    NX_CHECK(host.memory_bytes > 0U);
    if (cpus > 0) {
        NX_CHECK(host.cpu_count == static_cast<std::uint32_t>(cpus));
    }
    if (pages > 0 && page_size > 0) {
        NX_CHECK(host.memory_bytes ==
                 static_cast<std::uint64_t>(pages) * static_cast<std::uint64_t>(page_size));
    }
    NX_CHECK(host.to_string().find("cpu_count") != std::string::npos);
    NX_CHECK(std::format("{}", host) == host.to_string());

    exec::Machine machine{};
    machine.name = "Host";
    NX_CHECK(machine.capacity().cpu_count == host.cpu_count);
    NX_CHECK(machine.capacity().memory_bytes == host.memory_bytes);

    machine.cpu_count = 2U;
    machine.memory_mb = 1024U;
    NX_CHECK(machine.capacity().cpu_count == 2U);
    NX_CHECK(machine.capacity().memory_bytes == 1024ULL * 1024ULL * 1024ULL);

    nlohmann::json document;
    exec::to_json(document, machine);
    NX_CHECK(document.at("cpu_count") == 2U);
    NX_CHECK(document.at("memory_mb") == 1024U);
    exec::Machine parsed{};
    exec::from_json(document, parsed);
    NX_CHECK(parsed.cpu_count == 2U);
    NX_CHECK(parsed.memory_mb == 1024U);
    NX_CHECK(machine.to_string().find("cpu_count=2") != std::string::npos);
    NX_CHECK(machine.to_string().find("memory_mb=1024") != std::string::npos);
    NX_CHECK(std::format("{}", machine) == machine.to_string());

    machine.cpu_count = 0U;
    machine.memory_mb = 0U;
    NX_CHECK(machine.capacity().cpu_count == host.cpu_count);
    NX_CHECK(machine.capacity().memory_bytes == host.memory_bytes);
}

void test_admission_control() {
    const std::string root = unique_dir("admission");
    const std::string artifacts = unique_dir("admission_artifacts");
    const std::uint64_t mib = 1024ULL * 1024ULL;
    const exec::HostCapacity one_cpu{1U, 4ULL * 1024ULL * mib};
    const exec::HostCapacity two_cpus{2U, 4ULL * 1024ULL * mib};

    const exec::SuiteManifest empty = two_app_manifest(root, artifacts);
    NX_CHECK(exec::validate_admission(empty, exec::HostCapacity{0U, 0U}).has_value());

    // A single full budget is admitted on a single CPU.
    exec::SuiteManifest single = empty;
    single.resource_groups.push_back(cpu_budget("one", 100000U, 100000U));
    NX_CHECK(exec::validate_admission(single, one_cpu).has_value());

    // Two full budgets cannot share one CPU.
    exec::SuiteManifest two_on_one = single;
    two_on_one.resource_groups.push_back(cpu_budget("two", 100000U, 100000U));
    NX_CHECK(failed_with(exec::validate_admission(two_on_one, one_cpu),
                         core::ErrorCode::InvalidArgument));

    // Disjoint pins use two CPUs.
    exec::SuiteManifest disjoint = empty;
    disjoint.resource_groups.push_back(pinned_cpu_budget("first", 100000U, 100000U, 0U));
    disjoint.resource_groups.push_back(pinned_cpu_budget("second", 100000U, 100000U, 1U));
    NX_CHECK(exec::validate_admission(disjoint, two_cpus).has_value());

    // Overlapping pins over-subscribe one CPU even on a two-CPU machine.
    exec::SuiteManifest overlapping = empty;
    overlapping.resource_groups.push_back(pinned_cpu_budget("first", 100000U, 100000U, 0U));
    overlapping.resource_groups.push_back(pinned_cpu_budget("second", 100000U, 100000U, 0U));
    NX_CHECK(failed_with(exec::validate_admission(overlapping, two_cpus),
                         core::ErrorCode::InvalidArgument));

    // An unpinned group is charged to every CPU, so it collides with a pin.
    exec::SuiteManifest unpinned_plus_pin = empty;
    unpinned_plus_pin.resource_groups.push_back(cpu_budget("anywhere", 100000U, 100000U));
    unpinned_plus_pin.resource_groups.push_back(pinned_cpu_budget("pinned", 100000U, 100000U, 1U));
    NX_CHECK(failed_with(exec::validate_admission(unpinned_plus_pin, two_cpus),
                         core::ErrorCode::InvalidArgument));

    // Two half budgets fill, but do not exceed, one CPU.
    exec::SuiteManifest halves = empty;
    halves.resource_groups.push_back(cpu_budget("half-a", 50000U, 100000U));
    halves.resource_groups.push_back(cpu_budget("half-b", 50000U, 100000U));
    NX_CHECK(exec::validate_admission(halves, one_cpu).has_value());

    // Memory budgets are summed against physical memory.
    exec::SuiteManifest memory_fits = empty;
    memory_fits.resource_groups.push_back(cpu_budget("mem", 0U, 100000U));
    memory_fits.resource_groups[0].memory_max_mb = 2048U;
    NX_CHECK(exec::validate_admission(memory_fits, one_cpu).has_value());

    exec::SuiteManifest memory_over = memory_fits;
    memory_over.resource_groups[0].memory_max_mb = 4097U;
    NX_CHECK(failed_with(exec::validate_admission(memory_over, one_cpu),
                         core::ErrorCode::InvalidArgument));

    exec::SuiteManifest memory_unknown = memory_fits;
    memory_unknown.resource_groups[0].memory_max_mb = 1U;
    NX_CHECK(failed_with(exec::validate_admission(memory_unknown, exec::HostCapacity{1U, 0U}),
                         core::ErrorCode::InvalidArgument));

    // A Machine Manifest override wins over the host query.
    exec::Machine machine{};
    machine.name = "Host";
    machine.cpu_count = 1U;
    machine.memory_mb = 4096U;
    machine.function_groups.push_back({"default", "FG_Default", {"Off", "Running"}});
    for (const exec::AppSpec& app : memory_fits.apps) {
        exec::MachineProcess process{};
        process.name = app.app;
        process.executable = app.command;
        process.function_group = app.function_group;
        process.function_group_ref = "/Host/FunctionGroups/FG_Default";
        machine.processes.push_back(std::move(process));
    }
    exec::MachineManifest manifest_with_override{};
    manifest_with_override.machines.push_back(machine);
    NX_CHECK(
        exec::validate_execution_against_machine(memory_fits, manifest_with_override).has_value());
    machine.memory_mb = 1U;
    manifest_with_override.machines.front() = machine;
    NX_CHECK(
        failed_with(exec::validate_execution_against_machine(memory_fits, manifest_with_override),
                    core::ErrorCode::InvalidArgument));

    // Rejection happens before the suite directory is created.
    // @scenario exec/app-suite#Validation failure starts nothing
    exec::SuiteManifest rejected = two_on_one;
    std::string suite_dir;
    NX_CHECK(failed_with(exec::start_suite(rejected, suite_dir, one_cpu),
                         core::ErrorCode::InvalidArgument));
    NX_CHECK(suite_dir.empty());
    NX_CHECK(!file_exists(root + "/.suite"));
    NX_CHECK(!file_exists(root + "/alpha/1/resource.json"));
    NX_CHECK(!file_exists(root + "/beta/1/resource.json"));

    remove_tree(root);
    remove_tree(artifacts);
}

void check_attempt_settings_documents(const exec::SuiteAppStatus& app) {
    for (const auto* name : {"logging.json", "metrics.json", "tracing.json", "chrono.json",
                             "supervision.json", "application.json"}) {
        const auto settings_document =
            exec::read_json_file(app.instance_dir + "/settings/" + std::string(name));
        NX_CHECK(settings_document.has_value());
        if (settings_document) {
            NX_CHECK(settings_document->is_object());
        }
    }
}

void check_background_cpu_application_settings(const exec::SuiteAppStatus& app,
                                               int background_cpu) {
    if (background_cpu < 0) {
        return;
    }
    const core::Result<nlohmann::json> application_document =
        exec::read_json_file(app.instance_dir + "/settings/application.json");
    NX_CHECK(application_document.has_value());
    if (application_document) {
        const auto& cpus = (*application_document)["background_cpus"];
        NX_CHECK(cpus.is_array());
        NX_CHECK(cpus.size() == 1U);
        NX_CHECK(cpus.at(0) == static_cast<std::uint64_t>(background_cpu));
    }
}

void check_suite_exit_document(const std::string& suite_dir) {
    const auto exit_document = exec::read_json_file(suite_dir + "/suite-exit.json");
    NX_CHECK(exit_document.has_value());
    if (exit_document) {
        NX_CHECK((*exit_document)["reason"] == "operator_stop");
        NX_CHECK((*exit_document)["state"] == "stopped");
    }
}

void test_start_status_stop() {
    const std::string root = unique_dir("lifecycle");
    const std::string artifacts = unique_dir("lifecycle_artifacts");
    exec::SuiteManifest manifest = two_app_manifest(root, artifacts);
    const int background_cpu = first_allowed_cpu();
    if (background_cpu >= 0) {
        manifest.background_cpu_affinity = nexigen::runtime::CpuSet{};
        NX_CHECK(manifest.background_cpu_affinity.add(background_cpu).has_value());
    }
    std::string suite_dir;
    // @scenario exec/app-suite#An absent section keeps plain behavior
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }

    exec::SuiteStatus status = read_status(suite_dir);
    // @scenario exec/app-suite#Running suite reports every application
    NX_CHECK(status.state == exec::SuiteState::Running);
    NX_CHECK(status.apps.size() == 2);
    for (const exec::SuiteAppStatus& app : status.apps) {
        // @scenario exec/app-suite#First attempt uses attempt-0001
        NX_CHECK(app.attempt == 1);
        // @scenario exec/instance-lifecycle#Separate artifact root moves runtime streams
        NX_CHECK(file_exists(app.artifact_dir + "/stdout.log"));
        NX_CHECK(file_exists(app.artifact_dir + "/stderr.log"));
        // @scenario exec/app-suite#File telemetry streams are not pre-created
        NX_CHECK(!file_exists(app.artifact_dir + "/app.jsonl"));
        NX_CHECK(!file_exists(app.artifact_dir + "/metrics.jsonl"));
        NX_CHECK(!file_exists(app.artifact_dir + "/traces.jsonl"));
        // @scenario exec/instance-lifecycle#Four settings files are written
        NX_CHECK(file_exists(app.instance_dir + "/settings/logging.json"));
        NX_CHECK(file_exists(app.instance_dir + "/settings/metrics.json"));
        NX_CHECK(file_exists(app.instance_dir + "/settings/tracing.json"));
        NX_CHECK(file_exists(app.instance_dir + "/settings/chrono.json"));
        NX_CHECK(file_exists(app.instance_dir + "/settings/supervision.json"));
        NX_CHECK(file_exists(app.instance_dir + "/settings/application.json"));
        // @scenario exec/app-suite#Six settings files are written
        check_attempt_settings_documents(app);
    }

    // @scenario exec/app-suite#Suite supervisor is a separate process
    const exec::SuiteMetadata supervisor_metadata = read_metadata(suite_dir);
    NX_CHECK(supervisor_metadata.pid > 0);
    NX_CHECK(supervisor_metadata.pid != ::getpid());
    for (const exec::SuiteAppStatus& app : status.apps) {
        const auto resource_document = exec::read_json_file(app.instance_dir + "/resource.json");
        NX_CHECK(resource_document.has_value());
        if (resource_document) {
            NX_CHECK((*resource_document)["pid"].get<std::int32_t>() != supervisor_metadata.pid);
        }
    }

    // A second start while the supervisor is alive is rejected.
    std::string duplicate_dir;
    // @scenario exec/app-suite#Already-running suite is detected
    NX_CHECK(failed_with(exec::start_suite(manifest, duplicate_dir), core::ErrorCode::Conflict));

    // @scenario exec/app-suite#Start returns while applications keep running
    NX_CHECK(wait_until(
        [&] {
            const exec::SuiteStatus current = read_status(suite_dir);
            return contains(read_text(find_app(current, "alpha").artifact_dir + "/stdout.log"),
                            "alpha-out") &&
                   contains(read_text(find_app(current, "beta").artifact_dir + "/stdout.log"),
                            "beta-out");
        },
        5000));

    const exec::SuiteAppStatus alpha = find_app(read_status(suite_dir), "alpha");
    const core::Result<nlohmann::json> logging_document =
        exec::read_json_file(alpha.instance_dir + "/settings/logging.json");
    NX_CHECK(logging_document.has_value());
    if (logging_document) {
        // @scenario exec/app-suite#Iceoryx2-only snapshot is generated
        NX_CHECK((*logging_document).contains("sinks"));
        NX_CHECK((*logging_document)["sinks"].contains("iceoryx2"));
        NX_CHECK(!(*logging_document)["sinks"].contains("file"));
        NX_CHECK(!logging_document->contains("log_root_directory"));
        NX_CHECK(!logging_document->contains("sink"));
    }
    for (const auto* name : {"metrics.json", "tracing.json"}) {
        const auto settings_document =
            exec::read_json_file(alpha.instance_dir + "/settings/" + std::string(name));
        NX_CHECK(settings_document.has_value());
        if (settings_document) {
            NX_CHECK((*settings_document).contains("sinks"));
            NX_CHECK((*settings_document)["sinks"].contains("iceoryx2"));
            NX_CHECK(!(*settings_document)["sinks"].contains("file"));
            NX_CHECK(!settings_document->contains("sink"));
        }
    }

    check_background_cpu_application_settings(alpha, background_cpu);

    // @scenario exec/app-suite#Graceful stop succeeds quickly
    NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
    // @scenario exec/app-suite#Stopped suite reports stopped
    status = read_status(suite_dir);
    NX_CHECK(status.state == exec::SuiteState::Stopped);
    NX_CHECK(find_app(status, "alpha").state == nexigen::contracts::AppState::Stopped);
    NX_CHECK(file_exists(suite_dir + "/suite-exit.json"));
    check_suite_exit_document(suite_dir);
    // @scenario exec/app-suite#Stop terminates every application
    for (const exec::SuiteAppStatus& stopped_app : status.apps) {
        NX_CHECK(stopped_app.state == nexigen::contracts::AppState::Stopped);
        // @scenario exec/app-suite#Operator stop does not restart
        NX_CHECK(stopped_app.attempt == 1U);
    }
    const std::string exit_before_repeat = read_text(suite_dir + "/suite-exit.json");
    NX_CHECK(exec::stop_suite(suite_dir, 0).has_value());
    // @scenario exec/app-suite#Stop is idempotent
    NX_CHECK(read_text(suite_dir + "/suite-exit.json") == exit_before_repeat);
    NX_CHECK(read_status(suite_dir).state == exec::SuiteState::Stopped);

    remove_tree(root);
    remove_tree(artifacts);
}

void test_initial_state_selection() {
    const std::string root = unique_dir("initial_state");
    const std::string artifacts = unique_dir("initial_state_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.function_groups.front().initial_state.clear();
    exec::AppSpec spec =
        app_spec("initial_app", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(spec).args = {"-c", "exec sleep 60"};
    manifest.apps.push_back(spec);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (file_exists(suite_dir + "/suite.json")) {
        NX_CHECK(wait_until(
            [&] {
                return find_app(read_status(suite_dir), "initial_app").state ==
                       nexigen::contracts::AppState::Running;
            },
            5000));
        NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
    }
    remove_tree(root);
    remove_tree(artifacts);

    const std::string off_root = unique_dir("initial_off");
    const std::string off_artifacts = unique_dir("initial_off_artifacts");
    exec::SuiteManifest off_manifest = base_manifest(off_root, off_artifacts);
    off_manifest.function_groups.front().initial_state = "Off";
    exec::AppSpec off_spec =
        app_spec("off_app", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(off_spec).args = {"-c", "exec sleep 60"};
    off_manifest.apps.push_back(off_spec);
    std::string off_dir;
    NX_CHECK(exec::start_suite(off_manifest, off_dir).has_value());
    if (file_exists(off_dir + "/suite.json")) {
        NX_CHECK(find_app(read_status(off_dir), "off_app").state ==
                 nexigen::contracts::AppState::Stopped);
        NX_CHECK(exec::stop_suite(off_dir, 2).has_value());
    }
    remove_tree(off_root);
    remove_tree(off_artifacts);
}

void test_suite_edge_paths() {
    exec::SuiteStatus status{};
    NX_CHECK(failed_with(exec::stop_suite(""), core::ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(exec::suite_status("", status), core::ErrorCode::InvalidArgument));

    const std::string directory = unique_dir("suite_edges");
    std::error_code error;
    // @scenario exec/app-suite#Unknown suite has no record
    std::filesystem::create_directories(directory, error);
    NX_CHECK(failed_with(exec::stop_suite(directory), core::ErrorCode::InvalidArgument));
    NX_CHECK(exec::suite_status(directory, status).has_value());
    NX_CHECK(status.state == exec::SuiteState::Unknown);

    const std::string root = unique_dir("suite_edges_root");
    const std::string artifacts = unique_dir("suite_edges_artifacts");
    std::filesystem::create_directories(root, error);
    exec::SuiteMetadata metadata{};
    metadata.suite_id = "edges";
    metadata.run_dir = root;
    metadata.artifacts_path = artifacts;
    metadata.pid = 999999;
    exec::SuiteAppMetadata app{};
    app.app = "alpha";
    app.instance = "1";
    app.instance_dir = root + "/alpha/1";
    app.stop_grace_s = 0;
    metadata.apps.push_back(app);
    nlohmann::json metadata_json;
    exec::to_json(metadata_json, metadata);
    NX_CHECK(exec::write_json_file(directory + "/suite.json", metadata_json).has_value());
    NX_CHECK(exec::suite_status(directory, status).has_value());
    NX_CHECK(status.state == exec::SuiteState::Unknown);
    NX_CHECK(status.apps.size() == 1);
    NX_CHECK(exec::stop_suite(directory).has_value());
    NX_CHECK(file_exists(directory + "/suite-exit.json"));
    NX_CHECK(exec::stop_suite(directory).has_value());

    // Stale metadata with a dead supervisor is replaced by a new start.
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.suite_id = "stale";
    manifest.apps.push_back(
        app_spec("alpha", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Degrade));
    first_config(manifest.apps.front()).args = {"-c", "exec sleep 60"};
    const std::string stale_dir = root + "/.suite/stale";
    std::filesystem::create_directories(stale_dir, error);
    exec::SuiteMetadata stale{};
    stale.suite_id = "stale";
    stale.run_dir = root;
    stale.artifacts_path = artifacts;
    stale.pid = 999999;
    nlohmann::json stale_json;
    exec::to_json(stale_json, stale);
    NX_CHECK(exec::write_json_file(stale_dir + "/suite.json", stale_json).has_value());
    std::string started_dir;
    NX_CHECK(exec::start_suite(manifest, started_dir).has_value());
    NX_CHECK(started_dir == stale_dir);
    NX_CHECK(exec::stop_suite(started_dir, 1).has_value());

    // A target below /proc cannot be created.
    exec::SuiteManifest denied = manifest;
    denied.run_dir =
        "/proc/nexigen_suite_denied_" + std::to_string(static_cast<long long>(::getpid()));
    std::string denied_dir;
    NX_CHECK(failed_with(exec::start_suite(denied, denied_dir), core::ErrorCode::SystemError));

    // The ExecutionManager facade rejects an invalid manifest before forking.
    exec::ExecutionManager suite_runner;
    exec::SuiteManifest invalid_manifest{};
    std::string invalid_dir;
    // @scenario exec/app-suite#Invalid manifest returns before any fork
    NX_CHECK(failed_with(suite_runner.start_suite(invalid_manifest, invalid_dir),
                         core::ErrorCode::InvalidArgument));
    NX_CHECK(invalid_dir.empty());

    // Invalid global logging settings fall back to defaults with a warning.
    const std::string log_root = unique_dir("suite_bad_log");
    const std::string log_artifacts = unique_dir("suite_bad_log_artifacts");
    const std::string log_settings = unique_dir("suite_bad_settings");
    std::filesystem::create_directories(log_root, error);
    std::filesystem::create_directories(log_settings, error);
    {
        std::ofstream output(log_settings + "/logging.json", std::ios::binary | std::ios::trunc);
        output << "{not-json";
    }
    exec::SuiteManifest bad_log = base_manifest(log_root, log_artifacts);
    bad_log.suite_id = "bad_log";
    bad_log.settings_path = log_settings;
    exec::AppSpec bad_log_app =
        app_spec("alpha", "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Degrade);
    bad_log_app.type = exec::ProcessType::Oneshot;
    bad_log.apps.push_back(bad_log_app);
    std::string bad_log_dir;
    NX_CHECK(exec::start_suite(bad_log, bad_log_dir).has_value());
    NX_CHECK(exec::stop_suite(bad_log_dir, 1).has_value());
    remove_tree(log_root);
    remove_tree(log_artifacts);
    remove_tree(log_settings);

    // An invalid field next to a valid one is non-fatal, and the merged level
    // applies when the manifest omits it: the error level filters the Info start
    // record while the suite still starts and stops.
    const std::string mixed_root = unique_dir("suite_mixed_log");
    const std::string mixed_artifacts = unique_dir("suite_mixed_log_artifacts");
    const std::string mixed_settings = unique_dir("suite_mixed_settings");
    std::filesystem::create_directories(mixed_root, error);
    std::filesystem::create_directories(mixed_settings, error);
    {
        std::ofstream output(mixed_settings + "/logging.json", std::ios::binary | std::ios::trunc);
        output << R"({"initial_log_level":"error","max_file_size_bytes":"oops"})";
    }
    exec::SuiteManifest mixed_log = base_manifest(mixed_root, mixed_artifacts);
    mixed_log.suite_id = "mixed_log";
    mixed_log.settings_path = mixed_settings;
    exec::AppSpec mixed_log_app =
        app_spec("alpha", "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Degrade);
    mixed_log_app.type = exec::ProcessType::Oneshot;
    mixed_log.apps.push_back(mixed_log_app);
    std::string mixed_log_dir;
    NX_CHECK(exec::start_suite(mixed_log, mixed_log_dir).has_value());
    if (!mixed_log_dir.empty()) {
        const std::string mixed_log_path =
            mixed_artifacts + "/" + mixed_log.suite_id + "/execution_manager.jsonl";
        NX_CHECK(wait_until([&] { return file_exists(mixed_log_path); }, 5000));
        NX_CHECK(exec::stop_suite(mixed_log_dir, 1).has_value());
        // @scenario exec/logging#Settings level applies when the manifest omits it
        NX_CHECK(!contains(read_text(mixed_log_path), "event=suite_started"));
    }
    remove_tree(mixed_root);
    remove_tree(mixed_artifacts);
    remove_tree(mixed_settings);

    // A live supervisor PID is terminated and a forced exit record is written.
    const pid_t live_supervisor = ::fork();
    if (live_supervisor == 0) {
        ::execl("/bin/sleep", "sleep", "60", nullptr);
        _exit(127);
    }
    NX_CHECK(live_supervisor > 0);
    if (live_supervisor > 0) {
        const std::string live_dir = root + "/.suite/live";
        std::filesystem::create_directories(live_dir, error);
        exec::SuiteMetadata live{};
        live.suite_id = "live";
        live.run_dir = root;
        live.artifacts_path = artifacts;
        live.pid = live_supervisor;
        exec::SuiteAppMetadata live_app{};
        live_app.app = "alpha";
        live_app.instance = "1";
        live_app.instance_dir = root + "/alpha/1";
        live_app.stop_grace_s = 0;
        live.apps.push_back(live_app);
        nlohmann::json live_json;
        exec::to_json(live_json, live);
        NX_CHECK(exec::write_json_file(live_dir + "/suite.json", live_json).has_value());
        NX_CHECK(exec::stop_suite(live_dir).has_value());
        NX_CHECK(file_exists(live_dir + "/suite-exit.json"));
        int live_status = 0;
        static_cast<void>(::waitpid(live_supervisor, &live_status, 0));
    }

    // A suite.json path that is a directory fails the supervisor's metadata
    // write and is reported back as a start failure.
    exec::SuiteManifest blocked = manifest;
    blocked.suite_id = "blocked";
    const std::string blocked_dir = root + "/.suite/blocked";
    std::filesystem::create_directories(blocked_dir + "/suite.json", error);
    std::string blocked_out;
    // @scenario exec/app-suite#Manifest or supervisor failure fails start
    NX_CHECK(failed_with(exec::start_suite(blocked, blocked_out), core::ErrorCode::SystemError));

    remove_tree(directory);
    remove_tree(root);
    remove_tree(artifacts);
}

void test_relative_manifest_path() {
    const std::string root = unique_dir("relative_manifest");
    const std::string artifacts = unique_dir("relative_artifacts");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    exec::SuiteManifest manifest = two_app_manifest(root, artifacts);
    manifest.manifest_path = root + "/manifest.json";
    NX_CHECK(write_manifest(manifest.manifest_path, manifest));

    char previous[4096]{};
    NX_CHECK(::getcwd(previous, sizeof(previous)) != nullptr);
    NX_CHECK(::chdir(root.c_str()) == 0);
    exec::SuiteManifest loaded{};
    NX_CHECK(exec::load_suite_manifest("manifest.json", loaded).has_value());
    NX_CHECK(loaded.manifest_path == root + "/manifest.json");
    NX_CHECK(::chdir(previous) == 0);

    remove_tree(root);
    remove_tree(artifacts);
}

void test_env_affinity_and_log_level() {
    const std::string root = unique_dir("env");
    const std::string artifacts = unique_dir("env_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    exec::AppSpec spec =
        app_spec("envapp", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    spec.app_id = "CN_LOOP_1";
    first_config(spec).args = {"-c",
                               "echo SUITE_ENV=$SUITE_ENV; "
                               "echo LEVEL=$NEXIGEN_LOG_LEVEL; "
                               "echo RUN_ID=$NEXIGEN_RUN_ID; "
                               "echo APP_NAME_ENV=$NEXIGEN_APP_NAME; "
                               "echo APP_ID_ENV=${NEXIGEN_APP_ID-unset}; "
                               "printf 'ARG=%s\\n' \"$@\"; exec sleep 60",
                               "sh"};
    first_config(spec).env = {{"SUITE_ENV", "visible"},
                              {"NEXIGEN_LOG_LEVEL", "debug"},
                              {"NEXIGEN_RUN_ID", "caller-spoof"},
                              {"NEXIGEN_APP_NAME", "caller-spoof"}};
    spec.cpus = nexigen::runtime::CpuSet::from_core_mask(1ULL);
    spec.log_level = core::LogLevel::Error;
    manifest.apps.push_back(spec);
    exec::AppSpec no_env =
        app_spec("noenv", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    no_env.app_id = "CN_LOOP_2";
    first_config(no_env).args = {"-c", "echo NOENV_LEVEL=${NEXIGEN_LOG_LEVEL-unset}; "
                                       "exec sleep 60"};
    no_env.log_level = core::LogLevel::Debug;
    manifest.apps.push_back(no_env);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }

    exec::SuiteStatus status = read_status(suite_dir);
    const exec::SuiteAppStatus app = find_app(status, "envapp");
    // @scenario exec/app-suite#Environment additions are visible to the child
    NX_CHECK(wait_until(
        [&] {
            const std::string output = read_text(app.artifact_dir + "/stdout.log");
            return contains(output, "SUITE_ENV=visible") && contains(output, "LEVEL=debug") &&
                   contains(output, "RUN_ID=run-1") && contains(output, "APP_NAME_ENV=envapp") &&
                   contains(output, "APP_ID_ENV=unset") && contains(output, "ARG=--app-name") &&
                   contains(output, "ARG=envapp") && contains(output, "ARG=--app-id") &&
                   contains(output, "ARG=CN_LOOP_1");
        },
        5000));

    const std::string child_output = read_text(app.artifact_dir + "/stdout.log");
    // The explicit startup env override wins over the snapshot level.
    NX_CHECK(contains(child_output, "LEVEL=debug"));
    // The execution manager no longer exports an automatic NEXIGEN_LOG_LEVEL.
    const exec::SuiteAppStatus no_env_app = find_app(status, "noenv");
    NX_CHECK(wait_until(
        [&] {
            return contains(read_text(no_env_app.artifact_dir + "/stdout.log"),
                            "NOENV_LEVEL=unset");
        },
        5000));
    const auto no_env_logging =
        exec::read_json_file(no_env_app.instance_dir + "/settings/logging.json");
    NX_CHECK(no_env_logging.has_value());
    if (no_env_logging) {
        NX_CHECK((*no_env_logging)["initial_log_level"] == "debug");
    }
    // @scenario exec/app-suite#Identity variables take precedence
    // @scenario exec/process-supervision#ExecutionManager identity takes precedence
    NX_CHECK(contains(child_output, "RUN_ID=run-1"));
    NX_CHECK(contains(child_output, "APP_NAME_ENV=envapp"));
    // @scenario exec/process-supervision#Application name is passed via argv
    NX_CHECK(contains(child_output, "ARG=--app-name"));
    NX_CHECK(contains(child_output, "ARG=envapp"));
    // @scenario exec/app-suite#Resolved identifier is passed via argv
    // @scenario exec/process-supervision#Application identifier is passed via argv
    NX_CHECK(contains(child_output, "ARG=--app-id"));
    NX_CHECK(contains(child_output, "ARG=CN_LOOP_1"));
    NX_CHECK(contains(child_output, "APP_ID_ENV=unset"));

    const core::Result<nlohmann::json> resource =
        exec::read_json_file(app.instance_dir + "/resource.json");
    NX_CHECK(resource.has_value());
    if (resource) {
        const std::int32_t pid = (*resource)["pid"].get<std::int32_t>();
        cpu_set_t mask;
        CPU_ZERO(&mask);
        NX_CHECK(::sched_getaffinity(pid, sizeof(mask), &mask) == 0);
        // @scenario exec/app-suite#CPU affinity is restricted
        // @scenario exec/process-supervision#CPU affinity restricts the child
        NX_CHECK(CPU_ISSET(0, &mask));
        NX_CHECK(CPU_COUNT(&mask) == 1);
    }

    const core::Result<nlohmann::json> logging_document =
        exec::read_json_file(app.instance_dir + "/settings/logging.json");
    NX_CHECK(logging_document.has_value());
    if (logging_document) {
        // @scenario exec/app-suite#Generated logging settings carry the level
        NX_CHECK((*logging_document)["initial_log_level"] == "error");
    }
    const std::string em_log = artifacts + "/" + manifest.suite_id + "/execution_manager.jsonl";
    // @scenario exec/logging#Application level does not affect the execution_manager
    NX_CHECK(wait_until([&] { return contains(read_text(em_log), "event=suite_started"); }, 5000));

    NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
    remove_tree(root);
    remove_tree(artifacts);
}

void test_settings_precedence() {
    const std::string root = unique_dir("settings");
    const std::string artifacts = unique_dir("settings_artifacts");
    const std::string global = root + "/global";
    const std::string local = root + "/local";
    const std::string app_global = root + "/app_global";
    std::error_code error;
    std::filesystem::create_directories(global, error);
    std::filesystem::create_directories(local, error);
    std::filesystem::create_directories(app_global, error);
    {
        nlohmann::json document{
            {"initial_log_level", "debug"},
            {"sinks",
             {{"file", {{"log_root_directory", global}, {"max_file_size_bytes", 104857600}}}}}};
        NX_CHECK(exec::write_json_file(global + "/logging.json", document).has_value());
    }
    {
        nlohmann::json document{
            {"sinks",
             {{"file", {{"path", global + "/outside-metrics.jsonl"}, {"append", false}}}}}};
        NX_CHECK(exec::write_json_file(global + "/metrics.json", document).has_value());
    }
    {
        nlohmann::json document{
            {"sinks",
             {{"file", {{"path", global + "/outside-traces.jsonl"}, {"rotation", "None"}}}}}};
        NX_CHECK(exec::write_json_file(global + "/tracing.json", document).has_value());
    }
    {
        nlohmann::json document{{"segment_name", "/nexigen-settings-timebase"},
                                {"required_domains", nlohmann::json::array({1U, 2U})},
                                {"stale_after_ns", 1234},
                                {"holdover_ns", 5678}};
        NX_CHECK(exec::write_json_file(global + "/chrono.json", document).has_value());
    }
    {
        nlohmann::json document{{"checkpoint_service", "Nexigen/PHM/CustomCP"},
                                {"health_service", "Nexigen/PHM/CustomCP/health"},
                                {"function_group", "SourceGroup"},
                                {"trigger_service", "Nexigen/SM/CustomTrigger"},
                                {"claim",
                                 {{"channel", "Nexigen/PHM/CustomClaim"},
                                  {"event", "Nexigen/PHM/CustomClaimEvent"},
                                  {"interval_ms", 500}}}};
        NX_CHECK(exec::write_json_file(global + "/supervision.json", document).has_value());
    }
    {
        nlohmann::json document{{"initial_log_level", "warning"},
                                {"sinks", {{"file", {{"log_root_directory", local}}}}}};
        NX_CHECK(exec::write_json_file(local + "/logging.json", document).has_value());
    }
    {
        nlohmann::json document{{"initial_log_level", "fatal"},
                                {"sinks", {{"file", {{"log_root_directory", app_global}}}}}};
        NX_CHECK(exec::write_json_file(app_global + "/logging.json", document).has_value());
    }

    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.settings_path = global;
    exec::AppSpec suite_default =
        app_spec("suite_default", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(suite_default).args = {"-c", "exec sleep 60"};
    exec::AppSpec inherited =
        app_spec("inherited", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(inherited).args = {"-c", "exec sleep 60"};
    inherited.settings_path = "local";
    exec::AppSpec overridden =
        app_spec("overridden", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(overridden).args = {"-c", "exec sleep 60"};
    overridden.settings_path = "local";
    overridden.log_level = core::LogLevel::Error;
    exec::AppSpec replaced =
        app_spec("replaced", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(replaced).args = {"-c", "exec sleep 60"};
    replaced.settings_path = app_global;
    manifest.apps.push_back(suite_default);
    manifest.apps.push_back(inherited);
    manifest.apps.push_back(overridden);
    manifest.apps.push_back(replaced);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (file_exists(suite_dir + "/suite.json")) {
        const exec::SuiteStatus status = read_status(suite_dir);
        const exec::SuiteAppStatus suite_default_app = find_app(status, "suite_default");
        const exec::SuiteAppStatus inherited_app = find_app(status, "inherited");
        const auto suite_default_logging =
            exec::read_json_file(suite_default_app.instance_dir + "/settings/logging.json");
        const auto suite_default_metrics =
            exec::read_json_file(suite_default_app.instance_dir + "/settings/metrics.json");
        const auto suite_default_tracing =
            exec::read_json_file(suite_default_app.instance_dir + "/settings/tracing.json");
        const auto suite_default_chrono =
            exec::read_json_file(suite_default_app.instance_dir + "/settings/chrono.json");
        const auto suite_default_supervision =
            exec::read_json_file(suite_default_app.instance_dir + "/settings/supervision.json");
        const auto inherited_logging =
            exec::read_json_file(inherited_app.instance_dir + "/settings/logging.json");
        const auto overridden_logging = exec::read_json_file(
            find_app(status, "overridden").instance_dir + "/settings/logging.json");
        const auto replaced_logging = exec::read_json_file(
            find_app(status, "replaced").instance_dir + "/settings/logging.json");
        NX_CHECK(suite_default_logging.has_value());
        NX_CHECK(suite_default_metrics.has_value());
        NX_CHECK(suite_default_tracing.has_value());
        NX_CHECK(suite_default_chrono.has_value());
        NX_CHECK(suite_default_supervision.has_value());
        NX_CHECK(inherited_logging.has_value());
        NX_CHECK(overridden_logging.has_value());
        NX_CHECK(replaced_logging.has_value());
        // @scenario exec/app-suite#Missing settings files keep defaults
        NX_CHECK(status.state == exec::SuiteState::Running);
        if (suite_default_logging) {
            // @scenario exec/app-suite#Suite settings apply by default
            NX_CHECK((*suite_default_logging)["initial_log_level"] == "debug");
            // @scenario exec/app-suite#Sink paths point into the attempt directory
            // @scenario exec/instance-lifecycle#Artifact root relocates sink paths
            // @scenario exec/app-suite#Explicit file sink remains possible
            NX_CHECK((*suite_default_logging)["sinks"]["file"]["log_root_directory"] ==
                     suite_default_app.artifact_dir);
            // @scenario exec/app-suite#External sink paths are overridden
            NX_CHECK((*suite_default_logging)["sinks"]["file"]["log_root_directory"] ==
                     suite_default_app.artifact_dir);
        }
        if (suite_default_metrics) {
            NX_CHECK((*suite_default_metrics)["sinks"]["file"]["path"] ==
                     suite_default_app.artifact_dir + "/metrics.jsonl");
        }
        if (suite_default_tracing) {
            NX_CHECK((*suite_default_tracing)["sinks"]["file"]["path"] ==
                     suite_default_app.artifact_dir + "/traces.jsonl");
        }
        if (suite_default_chrono) {
            // @scenario exec/app-suite#Chrono attachment settings are preserved
            NX_CHECK((*suite_default_chrono)["segment_name"] == "/nexigen-settings-timebase");
            NX_CHECK((*suite_default_chrono)["required_domains"].size() == 2U);
            NX_CHECK((*suite_default_chrono)["stale_after_ns"] == 1234);
            NX_CHECK((*suite_default_chrono)["holdover_ns"] == 5678);
        }
        if (suite_default_supervision) {
            // @scenario exec/app-suite#Supervision function group is written
            NX_CHECK((*suite_default_supervision)["function_group"] == "default");
            NX_CHECK((*suite_default_supervision)["checkpoint_service"] == "Nexigen/PHM/CustomCP");
            NX_CHECK((*suite_default_supervision)["claim"]["channel"] == "Nexigen/PHM/CustomClaim");
        }
        if (inherited_logging) {
            NX_CHECK((*inherited_logging)["initial_log_level"] == "warning");
            NX_CHECK((*inherited_logging)["sinks"]["file"]["log_root_directory"] ==
                     inherited_app.artifact_dir);
        }
        if (overridden_logging) {
            NX_CHECK((*overridden_logging)["initial_log_level"] == "error");
        }
        if (replaced_logging) {
            // @scenario exec/app-suite#Application directory replaces the suite directory
            NX_CHECK((*replaced_logging)["initial_log_level"] == "fatal");
            NX_CHECK((*replaced_logging)["sinks"]["file"]["log_root_directory"] ==
                     find_app(status, "replaced").artifact_dir);
        }
        NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
    }

    remove_tree(root);
    remove_tree(artifacts);
}

void test_not_impact_retries_new_attempts() {
    const std::string root = unique_dir("not_impact");
    const std::string artifacts = unique_dir("not_impact_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    exec::AppSpec spec =
        app_spec("crash", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    const std::string run_counter = root + "/crash.count";
    first_config(spec).args = {"-c", "n=$(cat '" + run_counter +
                                         "' 2>/dev/null || echo 0); n=$((n+1)); echo $n > '" +
                                         run_counter + "'; echo out-$n; echo err-$n >&2; exit 1"};
    first_config(spec).restart_attempts = 2;
    first_config(spec).restart_delay_s = 0;
    manifest.apps.push_back(spec);
    exec::AppSpec steady =
        app_spec("steady", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(steady).args = {"-c", "exec sleep 60"};
    manifest.apps.push_back(steady);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }
    const exec::SuiteStatus initial_status = read_status(suite_dir);

    NX_CHECK(wait_until(
        [&] {
            const exec::SuiteStatus status = read_status(suite_dir);
            const exec::SuiteAppStatus app = find_app(status, "crash");
            return app.state == nexigen::contracts::AppState::Failed && app.attempt == 3;
        },
        15000));
    const exec::SuiteStatus status = read_status(suite_dir);
    NX_CHECK(status.state == exec::SuiteState::Running);
    // @scenario exec/app-suite#Not-impact retries never change suite state
    NX_CHECK(initial_status.state == status.state);
    // @scenario exec/app-suite#Exhausted per-application retries mark the application failed
    NX_CHECK(find_app(status, "crash").state == nexigen::contracts::AppState::Failed);
    // @scenario exec/app-suite#Not-impact exhaustion leaves the suite running
    NX_CHECK(find_app(status, "steady").state == nexigen::contracts::AppState::Running);
    NX_CHECK(find_app(status, "steady").attempt == 1U);
    NX_CHECK(file_exists(exec::attempt_dir_path(artifacts, manifest.suite_id, "crash", "1", 1) +
                         "/stdout.log"));
    // @scenario exec/app-suite#Restart creates the next attempt directory
    NX_CHECK(file_exists(exec::attempt_dir_path(artifacts, manifest.suite_id, "crash", "1", 2) +
                         "/stdout.log"));
    NX_CHECK(file_exists(exec::attempt_dir_path(artifacts, manifest.suite_id, "crash", "1", 3) +
                         "/stdout.log"));
    // @scenario exec/app-suite#Retries create new artifact files
    // @scenario exec/process-supervision#Restarted attempts use a new log file
    for (std::uint32_t attempt = 1U; attempt <= 3U; ++attempt) {
        const std::string attempt_dir =
            exec::attempt_dir_path(artifacts, manifest.suite_id, "crash", "1", attempt);
        const std::string number = std::to_string(attempt);
        NX_CHECK(read_text(attempt_dir + "/stdout.log") == "out-" + number + "\n");
        NX_CHECK(read_text(attempt_dir + "/stderr.log") == "err-" + number + "\n");
        // @scenario exec/app-suite#Iceoryx2-only attempt creates only process streams
        for (const char* stream : {"app.jsonl", "metrics.jsonl", "traces.jsonl"}) {
            NX_CHECK(!file_exists(attempt_dir + "/" + stream));
        }
    }
    // @scenario exec/app-suite#Control files stay in the instance directory
    const exec::SuiteAppStatus crash_app = find_app(status, "crash");
    NX_CHECK(file_exists(crash_app.instance_dir + "/resource.json"));
    NX_CHECK(file_exists(crash_app.instance_dir + "/exit.json"));
    NX_CHECK(file_exists(crash_app.instance_dir + "/settings/logging.json"));
    const auto resource_document = exec::read_json_file(crash_app.instance_dir + "/resource.json");
    NX_CHECK(resource_document.has_value());
    if (resource_document) {
        NX_CHECK((*resource_document)["pid"].get<std::int32_t>() > 0);
    }
    for (std::uint32_t attempt = 1U; attempt <= 3U; ++attempt) {
        const std::string attempt_dir =
            exec::attempt_dir_path(artifacts, manifest.suite_id, "crash", "1", attempt);
        NX_CHECK(!file_exists(attempt_dir + "/resource.json"));
        NX_CHECK(!file_exists(attempt_dir + "/exit.json"));
        NX_CHECK(!file_exists(attempt_dir + "/settings"));
    }
    NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());

    remove_tree(root);
    remove_tree(artifacts);
}

void test_failure_impact_restarts_suite() {
    const std::string root = unique_dir("failure");
    const std::string artifacts = unique_dir("failure_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.suite_restart_attempts = 1;
    manifest.suite_restart_delay_s = 0;
    exec::AppSpec crashing =
        app_spec("crashing", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Failure);
    first_config(crashing).args = {"-c", "exit 1"};
    first_config(crashing).restart_attempts = 5;
    first_config(crashing).restart_delay_s = 0;
    exec::AppSpec healthy =
        app_spec("healthy", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(healthy).args = {"-c", "exec sleep 60"};
    manifest.apps.push_back(crashing);
    manifest.apps.push_back(healthy);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }

    NX_CHECK(wait_until(
        [&] {
            return file_exists(suite_dir + "/suite-exit.json") &&
                   read_status(suite_dir).state == exec::SuiteState::Failed;
        },
        20000));

    const exec::SuiteStatus status = read_status(suite_dir);
    // @scenario exec/app-suite#Exhausted suite budget fails the suite
    NX_CHECK(status.state == exec::SuiteState::Failed);
    // @scenario exec/app-suite#Abnormal Failure-impact app triggers suite restart
    NX_CHECK(status.suite_restarts_used == 1U);
    // @scenario exec/app-suite#Failure application ignores its own retry budget
    NX_CHECK(find_app(status, "crashing").attempt == 2U);
    // @scenario exec/app-suite#Failure application crash restarts every application
    NX_CHECK(find_app(status, "healthy").attempt == 2U);
    NX_CHECK(file_exists(exec::attempt_dir_path(artifacts, manifest.suite_id, "healthy", "1", 2) +
                         "/stdout.log"));
    const core::Result<nlohmann::json> exit_document =
        exec::read_json_file(suite_dir + "/suite-exit.json");
    NX_CHECK(exit_document.has_value());
    if (exit_document) {
        NX_CHECK((*exit_document)["state"] == "failed");
        NX_CHECK((*exit_document)["reason"] == "restart_exhausted");
    }
    // Unrecoverable State (spec exec/process-types): the failure path must
    // terminate the still-running managed process and invoke the project hook.
    NX_CHECK(find_app(status, "healthy").state == nexigen::contracts::AppState::Stopped);
    const std::string log_path = artifacts + "/" + manifest.suite_id + "/execution_manager.jsonl";
    NX_CHECK(wait_until([&] { return contains(read_text(log_path), "event=unrecoverable_state"); },
                        5000));
    // @scenario exec/logging#Whole-suite restart is recorded
    // @scenario exec/logging#Application exit is recorded
    NX_CHECK(wait_until(
        [&] {
            const std::string text = read_text(log_path);
            return contains(text, "event=app_exit app=crashing instance=1 attempt=1 exit_code=1") &&
                   contains(text, "event=suite_restart trigger=failure used=1 limit=1") &&
                   contains(text, "event=app_launch app=crashing instance=1 attempt=2");
        },
        5000));
    const std::string final_log = read_text(log_path);
    const std::size_t started_pos = final_log.find("event=suite_started");
    const std::size_t exit_pos =
        final_log.find("event=app_exit app=crashing instance=1 attempt=1 exit_code=1");
    const std::size_t restart_pos =
        final_log.find("event=suite_restart trigger=failure used=1 limit=1");
    const std::size_t relaunch_pos =
        final_log.find("event=app_launch app=crashing instance=1 attempt=2");
    // @scenario exec/logging#Pre-restart records are durable
    NX_CHECK(started_pos != std::string::npos && exit_pos != std::string::npos &&
             restart_pos != std::string::npos && relaunch_pos != std::string::npos);
    NX_CHECK(started_pos < exit_pos && exit_pos < restart_pos && restart_pos < relaunch_pos);
    NX_CHECK(contains(final_log, "event=suite_failed suite=suite reason=restart_exhausted"));

    remove_tree(root);
    remove_tree(artifacts);
}

void test_clean_exit_is_final() {
    const std::string root = unique_dir("clean");
    const std::string artifacts = unique_dir("clean_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    exec::AppSpec spec =
        app_spec("clean", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(spec).args = {"-c", "exit 0"};
    spec.type = exec::ProcessType::Oneshot;
    first_config(spec).restart_attempts = 3;
    first_config(spec).restart_delay_s = 0;
    manifest.apps.push_back(spec);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }

    NX_CHECK(wait_until(
        [&] {
            const exec::SuiteAppStatus app = find_app(read_status(suite_dir), "clean");
            return app.state == nexigen::contracts::AppState::Exited;
        },
        10000));
    const exec::SuiteStatus status = read_status(suite_dir);
    NX_CHECK(status.state == exec::SuiteState::Running);
    // @scenario exec/app-suite#Normal exit does not restart
    NX_CHECK(find_app(status, "clean").attempt == 1);
    // @scenario exec/app-suite#Normal app exit transitions to Exited
    NX_CHECK(find_app(status, "clean").state == nexigen::contracts::AppState::Exited);
    NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());

    remove_tree(root);
    remove_tree(artifacts);
}

void test_daemon_exit_is_unexpected() {
    const std::string root = unique_dir("daemon_exit");
    const std::string artifacts = unique_dir("daemon_exit_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    exec::AppSpec spec =
        app_spec("daemon", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(spec).args = {"-c", "exit 0"};
    spec.type = exec::ProcessType::Daemon;
    first_config(spec).restart_attempts = 0;
    manifest.apps.push_back(spec);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }

    // A daemon exiting 0 without a stop request is an unexpected
    // self-termination, not a normal exit.
    NX_CHECK(wait_until(
        [&] {
            return find_app(read_status(suite_dir), "daemon").state ==
                   nexigen::contracts::AppState::Failed;
        },
        10000));
    const exec::SuiteStatus status = read_status(suite_dir);
    NX_CHECK(find_app(status, "daemon").state == nexigen::contracts::AppState::Failed);
    NX_CHECK(find_app(status, "daemon").attempt == 1);
    NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());

    remove_tree(root);
    remove_tree(artifacts);
}

void test_execution_state_tracker() {
    exec::ExecutionStateTracker tracker;
    tracker.register_process("sensor", exec::ProcessType::Daemon);
    tracker.register_process("setup", exec::ProcessType::Oneshot);
    NX_CHECK(tracker.process_count() == 2U);
    NX_CHECK(!tracker.ready("sensor"));
    NX_CHECK(tracker.state("sensor") == nexigen::contracts::AppState::Unknown);
    NX_CHECK(!tracker.run_confirmed());

    // A daemon that never reports stays non-running; a oneshot does not report.
    NX_CHECK(!tracker.report_execution_state("setup", nexigen::contracts::AppState::Running));
    NX_CHECK(!tracker.report_execution_state("missing", nexigen::contracts::AppState::Running));
    NX_CHECK(tracker.state("setup") == nexigen::contracts::AppState::Unknown);

    // A daemon reporting Run reaches running but the oneshot still blocks.
    tracker.on_launch("sensor");
    NX_CHECK(tracker.report_execution_state("sensor", nexigen::contracts::AppState::Running));
    NX_CHECK(tracker.ready("sensor"));
    NX_CHECK(tracker.state("sensor") == nexigen::contracts::AppState::Running);
    NX_CHECK(!tracker.run_confirmed());

    NX_CHECK(tracker.on_exit("setup", 0));
    NX_CHECK(tracker.state("setup") == nexigen::contracts::AppState::Exited);
    NX_CHECK(tracker.run_confirmed());
    const std::vector<std::string> bound{"sensor", "setup"};
    NX_CHECK(tracker.run_confirmed(bound));

    // A daemon exiting without a stop request is a failure.
    NX_CHECK(!tracker.on_exit("sensor", 0));
    NX_CHECK(tracker.state("sensor") == nexigen::contracts::AppState::Failed);
    NX_CHECK(!tracker.run_confirmed());

    // A requested stop resets readiness; re-registration keeps the record.
    tracker.on_stop("sensor");
    NX_CHECK(tracker.state("sensor") == nexigen::contracts::AppState::Unknown);
    tracker.register_process("sensor", exec::ProcessType::Daemon);
    NX_CHECK(tracker.process_count() == 2U);

    // A relaunch resets a stale `Exited` oneshot so the new launch must exit
    // again before the switch can be confirmed.
    NX_CHECK(tracker.state("setup") == nexigen::contracts::AppState::Exited);
    tracker.on_start("setup");
    NX_CHECK(tracker.state("setup") == nexigen::contracts::AppState::Unknown);
    NX_CHECK(!tracker.run_confirmed());
    tracker.on_launch("sensor");
    NX_CHECK(tracker.report_execution_state("sensor", nexigen::contracts::AppState::Running));
    NX_CHECK(tracker.on_exit("setup", 0));
    NX_CHECK(tracker.run_confirmed());

    // A non-zero oneshot exit is a failure too.
    tracker.register_process("setup2", exec::ProcessType::Oneshot);
    NX_CHECK(!tracker.on_exit("setup2", 3));
    NX_CHECK(tracker.state("setup2") == nexigen::contracts::AppState::Failed);
    NX_CHECK(std::format("{}", tracker) == tracker.to_string());

    // Reporting and non-reporting are independent of termination behavior.
    tracker.register_process("reporting_daemon", exec::ProcessType::Daemon, true);
    tracker.on_launch("reporting_daemon");
    NX_CHECK(tracker.process_state("reporting_daemon") == exec::ProcessState::Starting);
    NX_CHECK(
        tracker.report_execution_state("reporting_daemon", nexigen::contracts::AppState::Running));
    NX_CHECK(tracker.process_state("reporting_daemon") == exec::ProcessState::Running);

    tracker.register_process("nonreporting_daemon", exec::ProcessType::Daemon, false);
    tracker.on_launch("nonreporting_daemon");
    NX_CHECK(tracker.process_state("nonreporting_daemon") == exec::ProcessState::Running);
    NX_CHECK(tracker.state("nonreporting_daemon") == nexigen::contracts::AppState::Running);
    NX_CHECK(!tracker.report_execution_state("nonreporting_daemon",
                                             nexigen::contracts::AppState::Running));

    tracker.on_stop("reporting_daemon");
    NX_CHECK(tracker.process_state("reporting_daemon") == exec::ProcessState::Terminating);
    tracker.on_reaped("reporting_daemon");
    NX_CHECK(tracker.process_state("reporting_daemon") == exec::ProcessState::Terminated);
    NX_CHECK(tracker.state("reporting_daemon") == nexigen::contracts::AppState::Exited);
    NX_CHECK(!tracker.on_exit("nonreporting_daemon", 0));
    NX_CHECK(tracker.process_state("nonreporting_daemon") == exec::ProcessState::Terminated);

    exec::StateDependentStartupConfig config;
    config.state = "Run";
    tracker.register_process("configured_daemon", exec::ProcessType::Daemon, false, &config, 2);
    tracker.on_launch("configured_daemon", &config, 2);
    NX_CHECK(tracker.config("configured_daemon") == &config);
    NX_CHECK(tracker.attempt("configured_daemon") == 2U);
    NX_CHECK(std::format("{}", tracker) == tracker.to_string());
}

void test_unrecoverable_state() {
    exec::UnrecoverableState unrecoverable;
    int terminations = 0;
    int project_hooks = 0;
    unrecoverable.set_process_terminator([&] { ++terminations; });
    unrecoverable.set_project_hook([&] { ++project_hooks; });
    NX_CHECK(unrecoverable.active());
    NX_CHECK(!unrecoverable.entered());

    // An unresolvable failure terminates all managed processes and invokes the
    // project-specific hook exactly once.
    unrecoverable.enter();
    NX_CHECK(unrecoverable.entered());
    NX_CHECK(!unrecoverable.active());
    NX_CHECK(terminations == 1);
    NX_CHECK(project_hooks == 1);

    // Re-entering stops further action: the manager does not act again.
    unrecoverable.enter();
    NX_CHECK(terminations == 1);
    NX_CHECK(project_hooks == 1);
    NX_CHECK(std::format("{}", unrecoverable) == unrecoverable.to_string());
    NX_CHECK(unrecoverable.to_string().find("entered=true") != std::string::npos);

    // A state without installed hooks still latches cleanly.
    exec::UnrecoverableState bare;
    bare.enter();
    NX_CHECK(bare.entered());
    NX_CHECK(!bare.active());
}

void test_execution_manager_logging_and_affinity() {
    const std::string root = unique_dir("execution_manager_log");
    const std::string artifacts = unique_dir("execution_manager_log_artifacts");
    const int cpu = first_allowed_cpu();
    if (cpu < 0) {
        return;
    }
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.log_level = core::LogLevel::Debug;
    manifest.execution_manager_name = "suite-em";
    // The settings file asks for a stricter level; the manifest must win, so
    // the Info start record is still written at Debug.
    const std::string settings = unique_dir("execution_manager_log_settings");
    std::error_code error;
    std::filesystem::create_directories(settings, error);
    {
        std::ofstream output(settings + "/logging.json", std::ios::binary | std::ios::trunc);
        output << R"({"initial_log_level":"error","sinks":{"file":{"log_root_directory":)"
                  R"("/tmp/opencode/not-this-dir"}},"app_name":"from-settings"})";
    }
    manifest.settings_path = settings;
    manifest.execution_manager_control_thread.set_cpus(
        nexigen::runtime::CpuSet::from_core_mask(1ULL << cpu));
    manifest.execution_manager_logger_thread.set_cpus(
        nexigen::runtime::CpuSet::from_core_mask(1ULL << cpu));
    exec::AppSpec spec =
        app_spec("logged", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(spec).args = {"-c", "exec sleep 60"};
    manifest.apps.push_back(spec);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        remove_tree(settings);
        return;
    }

    const std::string log_path = artifacts + "/" + manifest.suite_id + "/execution_manager.jsonl";
    NX_CHECK(wait_until([&] { return file_exists(log_path); }, 5000));
    // @scenario exec/logging#Explicit suite level wins
    NX_CHECK(
        wait_until([&] { return contains(read_text(log_path), "event=suite_started"); }, 5000));

    const exec::SuiteMetadata metadata = read_metadata(suite_dir);
    NX_CHECK(metadata.execution_manager_control_thread.cpus().count() == 1U);
    NX_CHECK(metadata.execution_manager_logger_thread.cpus().count() == 1U);
    NX_CHECK(metadata.pid > 0);

    cpu_set_t control_mask;
    CPU_ZERO(&control_mask);
    NX_CHECK(::sched_getaffinity(metadata.pid, sizeof(control_mask), &control_mask) == 0);
    // @scenario exec/logging#Control thread is pinned
    NX_CHECK(CPU_COUNT(&control_mask) == 1);
    NX_CHECK(cpu_is_set(cpu, control_mask));

    const exec::SuiteStatus status = read_status(suite_dir);
    const exec::SuiteAppStatus app = find_app(status, "logged");
    NX_CHECK(app.state == nexigen::contracts::AppState::Running);
    const auto resource = exec::read_json_file(app.instance_dir + "/resource.json");
    NX_CHECK(resource.has_value());
    if (resource) {
        const std::int32_t child_pid = (*resource)["pid"].get<std::int32_t>();
        cpu_set_t app_mask;
        CPU_ZERO(&app_mask);
        NX_CHECK(::sched_getaffinity(child_pid, sizeof(app_mask), &app_mask) == 0);
        const long online = ::sysconf(_SC_NPROCESSORS_ONLN);
        if (online > 1) {
            // @scenario exec/process-supervision#Empty CPU set retains existing reset behavior
            // @scenario exec/logging#Applications keep their own affinity
            NX_CHECK(CPU_COUNT(&app_mask) > 1);
        }
    }

    NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
    // @scenario exec/logging#Final records survive process exit
    NX_CHECK(
        wait_until([&] { return contains(read_text(log_path), "event=suite_stopped"); }, 5000));
    NX_CHECK(contains(read_text(log_path), "event=stop_requested"));
    const std::string log_text = read_text(log_path);
    // @scenario exec/logging#Suite run writes execution_manager.jsonl
    NX_CHECK(all_lines_are_json_objects(log_text));
    // @scenario exec/logging#ExecutionManager identity is not overridden by the file
    NX_CHECK(contains(log_text, "\"app\":\"suite-em\""));
    NX_CHECK(!contains(log_text, "\"app\":\"from-settings\""));

    remove_tree(root);
    remove_tree(artifacts);
    remove_tree(settings);
}

void test_required_affinity_failure() {
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    const int cpu = first_allowed_cpu();
    NX_CHECK(cpu >= 0);
    if (cpu < 0) {
        return;
    }
    auto fail_affinity = [](nexigen::core::fault_injection::FaultPoint point) noexcept {
        return point == nexigen::core::fault_injection::FaultPoint::Thread_set_affinity;
    };

    for (int logger_case = 0; logger_case < 2; ++logger_case) {
        const std::string root = unique_dir("required_affinity");
        const std::string artifacts = unique_dir("required_affinity_artifacts");
        exec::SuiteManifest manifest = base_manifest(root, artifacts);
        nexigen::runtime::ThreadSpec spec{};
        spec.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL << cpu));
        spec.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
        if (logger_case == 0) {
            manifest.execution_manager_control_thread = spec;
        } else {
            manifest.execution_manager_logger_thread = spec;
        }
        exec::AppSpec spec_app = app_spec("must_not_start", "1", "/bin/sh",
                                          exec::ImpactOnAppSuiteOperability::Not_impact);
        first_config(spec_app).args = {"-c", "exec sleep 60"};
        manifest.apps.push_back(spec_app);

        nexigen::core::fault_injection::set_fault_hook(fail_affinity);
        std::string suite_dir;
        const core::Status started = exec::start_suite(manifest, suite_dir);
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        // @scenario exec/app-suite#Rejected affinity is a launch failure
        // @scenario exec/logging#Required control or logger failure aborts initialization
        NX_CHECK(!started.has_value());
        NX_CHECK(started.error() == core::ErrorCode::SystemError);
        NX_CHECK(!file_exists(suite_dir + "/suite.json"));
        remove_tree(root);
        remove_tree(artifacts);
    }
#else
    std::printf("required_affinity_failure: fault injection disabled; skipped\n");
#endif
}

void test_invalid_affinity_nonfatal() {
    const std::string root = unique_dir("bad_affinity");
    const std::string artifacts = unique_dir("bad_affinity_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.execution_manager_control_thread.set_cpus(invalid_cpu_set());
    manifest.execution_manager_logger_thread.set_cpus(invalid_cpu_set());
    exec::AppSpec spec =
        app_spec("bad_pin", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(spec).args = {"-c", "exec sleep 60"};
    manifest.apps.push_back(spec);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (file_exists(suite_dir + "/suite.json")) {
        NX_CHECK(read_status(suite_dir).state == exec::SuiteState::Running);
        const exec::SuiteAppStatus app = find_app(read_status(suite_dir), "bad_pin");
        const auto resource = exec::read_json_file(app.instance_dir + "/resource.json");
        NX_CHECK(resource.has_value());
        if (resource) {
            const std::int32_t child_pid = (*resource)["pid"].get<std::int32_t>();
            cpu_set_t mask;
            CPU_ZERO(&mask);
            NX_CHECK(::sched_getaffinity(child_pid, sizeof(mask), &mask) == 0);
            const long online = ::sysconf(_SC_NPROCESSORS_ONLN);
            if (online > 1) {
                // @scenario exec/logging#Applications are not affected by a failed pin
                NX_CHECK(CPU_COUNT(&mask) > 1);
            }
        }
        NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
        NX_CHECK(read_status(suite_dir).state == exec::SuiteState::Stopped);
    }
    remove_tree(root);
    remove_tree(artifacts);
}

void test_setup_failure() {
    const std::string root = unique_dir("setup");
    const std::string artifacts = unique_dir("setup_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    exec::AppSpec spec =
        app_spec("setup", "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Not_impact);
    manifest.apps.push_back(spec);

    const app::RunIdentity identity{manifest.run_id, manifest.run_dir, "1", root + "/setup/1"};
    exec::StartOptions options{};
    options.artifact_dir =
        "/proc/nexigen_suite_denied_" + std::to_string(static_cast<long long>(::getpid()));
    exec::ExecutionManager execution_manager;
    NX_CHECK(failed_with(execution_manager.start(identity, "setup", {"/bin/true"}, 0, options),
                         core::ErrorCode::SystemError));
    NX_CHECK(!file_exists(root + "/setup/1/resource.json"));

    remove_tree(root);
    remove_tree(artifacts);
}

void test_forced_stop() {
    const std::string root = unique_dir("forced");
    const std::string artifacts = unique_dir("forced_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    exec::AppSpec spec =
        app_spec("forced", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(spec).args = {"-c", "exec sleep 60"};
    manifest.apps.push_back(spec);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }

    const auto metadata_document = exec::read_json_file(suite_dir + "/suite.json");
    NX_CHECK(metadata_document.has_value());
    if (metadata_document) {
        exec::SuiteMetadata metadata{};
        exec::from_json(*metadata_document, metadata);
        const exec::SuiteAppStatus app = find_app(read_status(suite_dir), "forced");
        const auto resource = exec::read_json_file(app.instance_dir + "/resource.json");
        NX_CHECK(resource.has_value());
        if (resource) {
            const std::int32_t child_pid = (*resource)["pid"].get<std::int32_t>();
            // @scenario exec/app-suite#Stop succeeds when the suite supervisor is gone
            NX_CHECK(::kill(metadata.pid, SIGKILL) == 0);
            NX_CHECK(exec::stop_suite(suite_dir, 0).has_value());
            NX_CHECK(file_exists(suite_dir + "/suite-exit.json"));
            const auto exit_document = exec::read_json_file(suite_dir + "/suite-exit.json");
            NX_CHECK(exit_document.has_value());
            // @scenario exec/app-suite#Forced stop writes terminal files
            if (exit_document) {
                // @scenario exec/logging#Stop and forced stop are recorded
                NX_CHECK((*exit_document)["reason"] == "forced_stop");
                NX_CHECK((*exit_document)["state"] == "stopped");
            }
            const auto state_document = exec::read_json_file(suite_dir + "/suite-state.json");
            NX_CHECK(state_document.has_value());
            if (state_document) {
                NX_CHECK((*state_document)["state"] == "stopped");
            }
            NX_CHECK(::kill(child_pid, 0) != 0);
        }
    }

    remove_tree(root);
    remove_tree(artifacts);
}

void test_root_function_group_validation() {
    const std::string root = unique_dir("machinefg");
    const std::string artifacts = unique_dir("machinefg_artifacts");
    const std::string root2 = unique_dir("machinefg_root2");
    const std::string artifacts2 = unique_dir("machinefg_artifacts2");

    exec::SuiteManifest good = base_manifest(root, artifacts);
    exec::FunctionGroupConfig machine{};
    machine.name = "RootFG";
    machine.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
    machine.initial_state = "Startup";
    good.function_groups.push_back(machine);
    exec::AppSpec platform =
        app_spec("platform_init", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    platform.function_group = "RootFG";
    platform.reporting = false;
    platform.type = exec::ProcessType::Oneshot;
    first_config(platform).state = "Startup";
    first_config(platform).args = {"-c", "exit 0"};
    good.apps.push_back(std::move(platform));
    NX_CHECK(exec::validate_suite_manifest(good).has_value());

    // RootFG foundation processes are ordinary manifest apps with same-group
    // process dependencies.
    exec::SuiteManifest foundation = base_manifest(root, artifacts);
    exec::FunctionGroupConfig foundation_root{};
    foundation_root.name = "RootFG";
    foundation_root.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
    foundation_root.initial_state = "Startup";
    foundation.function_groups.push_back(foundation_root);
    const auto add_foundation_app = [&](const char* name, const char* dependency) {
        exec::AppSpec app =
            app_spec(name, "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Not_impact);
        app.function_group = "RootFG";
        app.reporting = true;
        app.startup_configs.clear();
        exec::StateDependentStartupConfig config;
        config.state = "Startup";
        if (dependency != nullptr) {
            config.dependencies.push_back(
                exec::ExecutionDependency{dependency, exec::ProcessState::Running});
        }
        app.startup_configs.push_back(std::move(config));
        foundation.apps.push_back(std::move(app));
    };
    add_foundation_app("chronod", nullptr);
    add_foundation_app("recd", "chronod");
    add_foundation_app("sm", "recd");
    add_foundation_app("phmd", "recd");
    // @scenario exec/root-function-group#Foundation processes are RootFG applications
    NX_CHECK(exec::validate_suite_manifest(foundation).has_value());

    exec::SuiteManifest missing = good;
    missing.function_groups.back().states = {"Off", "Startup", "Run", "Shutdown", "Restart"};
    NX_CHECK(failed_with(exec::validate_suite_manifest(missing), core::ErrorCode::InvalidArgument));

    exec::SuiteManifest bad_initial = good;
    bad_initial.function_groups.back().initial_state = "Run";
    NX_CHECK(
        failed_with(exec::validate_suite_manifest(bad_initial), core::ErrorCode::InvalidArgument));

    exec::SuiteManifest legacy = base_manifest(root2, artifacts2);
    legacy.apps.push_back(
        app_spec("legacy_app", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact));
    first_config(legacy.apps.front()).args = {"-c", "exec sleep 60"};
    // @scenario exec/app-suite#Existing manifest stays valid
    NX_CHECK(exec::validate_suite_manifest(legacy).has_value());
}

void test_process_lifecycle_serialization() {
    for (const auto value :
         {exec::ProcessLifecycleState::Running, exec::ProcessLifecycleState::Terminating,
          exec::ProcessLifecycleState::Terminated}) {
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
    NX_CHECK(exec::to_string(std::bit_cast<exec::ProcessLifecycleState>(
                 static_cast<std::underlying_type_t<exec::ProcessLifecycleState>>(0x7f))) ==
             "Unknown");

    exec::ProcessLifecycleEvent event{};
    std::snprintf(event.app, sizeof(event.app), "%s", "alpha");
    event.state = exec::ProcessLifecycleState::Terminating;
    NX_CHECK(event.to_string().find("alpha") != std::string::npos);
    NX_CHECK(std::format("{}", event) == event.to_string());
    nlohmann::json json;
    exec::to_json(json, event);
    exec::ProcessLifecycleEvent parsed{};
    exec::from_json(json, parsed);
    NX_CHECK(std::string(parsed.app) == "alpha");
    NX_CHECK(parsed.state == exec::ProcessLifecycleState::Terminating);

    nlohmann::json hostile = "not-an-object";
    exec::from_json(hostile, parsed);
    NX_CHECK(std::string(parsed.app) == "alpha");
    NX_CHECK(parsed.state == exec::ProcessLifecycleState::Terminating);
}

void test_platform_controls_serialization() {
    exec::ResourceGroupConfig group;
    group.name = "rt";
    group.memory_limit_mb = 64;
    group.working_dir = "/tmp/opencode/rt";
    static_cast<void>(group.cpus.add(0));
    NX_CHECK(group.to_string().find("rt") != std::string::npos);
    nlohmann::json json;
    exec::to_json(json, group);
    exec::ResourceGroupConfig parsed;
    exec::from_json(json, parsed);
    NX_CHECK(parsed.name == "rt" && parsed.memory_limit_mb == 64);
    NX_CHECK(std::format("{}", group) == group.to_string());

    exec::TrustedPlatformConfig trusted;
    trusted.require_executable_digest = true;
    exec::to_json(json, trusted);
    exec::TrustedPlatformConfig trusted_parsed;
    exec::from_json(json, trusted_parsed);
    NX_CHECK(trusted_parsed.require_executable_digest);
    NX_CHECK(std::format("{}", trusted) == trusted.to_string());

    exec::FunctionGroupPortMapping mapping;
    mapping.requester_id = "sm";
    mapping.function_group = "default";
    exec::to_json(json, mapping);
    exec::FunctionGroupPortMapping mapping_parsed;
    exec::from_json(json, mapping_parsed);
    NX_CHECK(mapping_parsed.requester_id == "sm");
    NX_CHECK(mapping_parsed.function_group == "default");
    NX_CHECK(std::format("{}", mapping) == mapping.to_string());

    NX_CHECK(exec::is_sha256_hex(std::string(64, 'a')));
    NX_CHECK(!exec::is_sha256_hex("short"));
    NX_CHECK(!exec::is_sha256_hex(std::string(64, 'z')));

    exec::SuiteManifest manifest =
        base_manifest("/tmp/opencode/p2_roundtrip", "/tmp/opencode/p2_roundtrip_artifacts");
    exec::ResourceGroupConfig round_group{};
    round_group.name = "rt";
    round_group.memory_limit_mb = 64;
    round_group.working_dir = "/tmp/opencode/p2_roundtrip/rt";
    static_cast<void>(round_group.cpus.add(0));
    manifest.resource_groups.push_back(round_group);
    manifest.trusted_platform.require_executable_digest = true;
    manifest.trusted_platform.require_non_root = true;
    manifest.function_group_port_mapping.push_back({"sm", "default"});
    exec::AppSpec round_app =
        app_spec("p2_app", "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Not_impact);
    round_app.resource_group = "rt";
    round_app.executable_digest = std::string(64, 'a');
    first_config(round_app).args = {};
    manifest.apps.push_back(round_app);
    nlohmann::json round_json;
    exec::to_json(round_json, manifest);
    exec::SuiteManifest manifest_round;
    exec::from_json(round_json, manifest_round);
    // @scenario exec/app-suite#New fields round-trip
    NX_CHECK(manifest_round.resource_groups.size() == 1U);
    NX_CHECK(manifest_round.resource_groups.front().name == "rt");
    NX_CHECK(manifest_round.resource_groups.front().memory_limit_mb == 64U);
    NX_CHECK(manifest_round.trusted_platform.require_executable_digest);
    NX_CHECK(manifest_round.trusted_platform.require_non_root);
    NX_CHECK(manifest_round.function_group_port_mapping.size() == 1U);
    NX_CHECK(manifest_round.function_group_port_mapping.front().requester_id == "sm");
    NX_CHECK(manifest_round.function_group_port_mapping.front().function_group == "default");
    NX_CHECK(manifest_round.apps.size() == 1U);
    NX_CHECK(manifest_round.apps.front().resource_group == "rt");
    NX_CHECK(manifest_round.apps.front().executable_digest == std::string(64, 'a'));
}

void test_platform_controls_validation() {
    const std::string root = unique_dir("p2_validation");
    const std::string artifacts = unique_dir("p2_validation_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    exec::ResourceGroupConfig group;
    group.name = "rt";
    group.memory_limit_mb = 64;
    group.working_dir = root + "/rt";
    manifest.resource_groups.push_back(group);
    exec::AppSpec app =
        app_spec("p2_app", "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Not_impact);
    app.resource_group = "rt";
    first_config(app).args = {};
    manifest.apps.push_back(app);
    manifest.function_group_port_mapping.push_back({"sm", "default"});
    NX_CHECK(exec::validate_suite_manifest(manifest).has_value());

    // @scenario exec/app-suite#Duplicate resource group is rejected
    exec::SuiteManifest duplicate = manifest;
    duplicate.resource_groups.push_back(group);
    NX_CHECK(
        failed_with(exec::validate_suite_manifest(duplicate), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Undeclared group reference is rejected
    exec::SuiteManifest missing = manifest;
    missing.apps.front().resource_group = "missing";
    NX_CHECK(failed_with(exec::validate_suite_manifest(missing), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Port mapping to an unknown group is rejected
    exec::SuiteManifest bad_mapping = manifest;
    bad_mapping.function_group_port_mapping.front().function_group = "missing";
    NX_CHECK(
        failed_with(exec::validate_suite_manifest(bad_mapping), core::ErrorCode::InvalidArgument));

    exec::SuiteManifest trusted = manifest;
    trusted.trusted_platform.require_executable_digest = true;
    trusted.apps.front().executable_digest = std::string(64, 'a');
    NX_CHECK(exec::validate_suite_manifest(trusted).has_value());
    // @scenario exec/app-suite#Trusted policy rejects a relative command
    trusted.apps.front().command = "relative";
    NX_CHECK(failed_with(exec::validate_suite_manifest(trusted), core::ErrorCode::InvalidArgument));
}

void test_deterministic_client() {
    exec::DeterministicConfig config;
    config.cycle_period_ns = 1'000'000;
    config.seed = 42;
    NX_CHECK(config.to_string().find("42") != std::string::npos);
    nlohmann::json json;
    exec::to_json(json, config);
    exec::DeterministicConfig parsed;
    exec::from_json(json, parsed);
    NX_CHECK(parsed.cycle_period_ns == config.cycle_period_ns && parsed.seed == 42);

    exec::DeterministicClient first(config);
    exec::DeterministicClient second(config);
    for (int i = 0; i < 5; ++i) {
        NX_CHECK(first.random_u64() == second.random_u64());
    }
    exec::DeterministicConfig other = config;
    other.seed = 43;
    exec::DeterministicClient divergent(other);
    NX_CHECK(divergent.random_u64() != first.random_u64());

    NX_CHECK(first.cycle_index() == 0U);
    NX_CHECK(first.wait_for_next_cycle() == 1U);
    NX_CHECK(first.wait_for_next_cycle() == 2U);
    NX_CHECK(first.cycle_time_ns() > 0U);
    NX_CHECK(first.to_string().find("cycle=2") != std::string::npos);
    NX_CHECK(std::format("{}", first) == first.to_string());
}

void test_arxml_manifest() {
    NX_CHECK(exec::ManifestAccessor::detect("manifest.arxml", "") == exec::ManifestFormat::Arxml);
    NX_CHECK(exec::ManifestAccessor::detect("manifest.json", "{}") == exec::ManifestFormat::Json);
    NX_CHECK(exec::ManifestAccessor::detect("manifest.txt", "  <SUITE-MANIFEST/>") ==
             exec::ManifestFormat::Arxml);
    NX_CHECK(exec::to_string(exec::ManifestFormat::Arxml) == "Arxml");
    nlohmann::json format_json;
    exec::to_json(format_json, exec::ManifestFormat::Json);
    exec::ManifestFormat format_parsed = exec::ManifestFormat::Arxml;
    exec::from_json(format_json, format_parsed);
    NX_CHECK(format_parsed == exec::ManifestFormat::Json);

    const std::string root = unique_dir("arxml");
    const std::string artifacts = unique_dir("arxml_artifacts");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    std::filesystem::create_directories(artifacts, error);
    const std::string path = root + "/manifest.arxml";
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output
        << "<?xml version=\"1.0\"?>\n"
           "<SUITE-MANIFEST xmlns=\"urn:nexigen:test\">\n"
           "  <VERSION>1</VERSION>\n"
           "  <SUITE-ID>arxml_suite</SUITE-ID>\n"
           "  <RUN-ID>run-arxml</RUN-ID>\n"
           "  <RUN-DIR>"
        << root
        << "</RUN-DIR>\n"
           "  <ARTIFACTS-PATH>"
        << artifacts
        << "</ARTIFACTS-PATH>\n"
           "  <FUNCTION-GROUPS>\n"
           "    <FUNCTION-GROUP>\n"
           "      <NAME>demo</NAME>\n"
           "      <STATES><STATE>Off</STATE><STATE>Running</STATE></STATES>\n"
           "      <INITIAL-STATE>Running</INITIAL-STATE>\n"
           "    </FUNCTION-GROUP>\n"
           "  </FUNCTION-GROUPS>\n"
           "  <APPLICATIONS>\n"
           "    <APPLICATION>\n"
           "      <APP>arxml_app</APP>\n"
           "      <INSTANCE>1</INSTANCE>\n"
           "      <COMMAND>/bin/sh</COMMAND>\n"
           "      <FUNCTION-GROUP>demo</FUNCTION-GROUP>\n"
           "      <REPORTING>false</REPORTING>\n"
           "      <IMPACT-ON-APP-SUITE-OPERABILITY>not_impact</IMPACT-ON-APP-SUITE-OPERABILITY>\n"
           "      <STARTUP-CONFIGS>\n"
           "        <STARTUP-CONFIG>\n"
           "          <STATE>Running</STATE>\n"
           "          <ARGS><ARG>-c</ARG><ARG>exit 0</ARG></ARGS>\n"
           "        </STARTUP-CONFIG>\n"
           "      </STARTUP-CONFIGS>\n"
           "    </APPLICATION>\n"
           "  </APPLICATIONS>\n"
           "</SUITE-MANIFEST>\n";
    output.close();

    exec::SuiteManifest loaded{};
    NX_CHECK(exec::load_suite_manifest_auto(path, loaded).has_value());
    NX_CHECK(loaded.suite_id == "arxml_suite");
    NX_CHECK(loaded.function_groups.size() == 1U);
    NX_CHECK(loaded.apps.size() == 1U);
    NX_CHECK(loaded.apps.front().app == "arxml_app");
    NX_CHECK(!loaded.apps.front().reporting);
    NX_CHECK(!loaded.manifest_path.empty());

    nlohmann::json equivalent_group = {{"name", "demo"},
                                       {"states", nlohmann::json::array({"Off", "Running"})},
                                       {"initial_state", "Running"}};
    nlohmann::json equivalent_config = {{"state", "Running"},
                                        {"args", nlohmann::json::array({"-c", "exit 0"})}};
    nlohmann::json equivalent_app = {
        {"app", "arxml_app"},
        {"instance", "1"},
        {"command", "/bin/sh"},
        {"function_group", "demo"},
        {"reporting", false},
        {"impact_on_app_suite_operability", "not_impact"},
        {"startup_configs", nlohmann::json::array({equivalent_config})}};
    nlohmann::json equivalent = {{"version", 1},
                                 {"suite_id", "arxml_suite"},
                                 {"run_id", "run-arxml"},
                                 {"run_dir", root},
                                 {"artifacts_path", artifacts},
                                 {"function_groups", nlohmann::json::array({equivalent_group})},
                                 {"apps", nlohmann::json::array({equivalent_app})}};
    const std::string json_path = root + "/equivalent.json";
    NX_CHECK(exec::write_json_file(json_path, equivalent).has_value());
    exec::SuiteManifest json_loaded{};
    NX_CHECK(exec::load_suite_manifest(json_path, json_loaded).has_value());
    nlohmann::json arxml_json;
    exec::to_json(arxml_json, loaded);
    nlohmann::json json_document;
    exec::to_json(json_document, json_loaded);
    arxml_json.erase("manifest_path");
    json_document.erase("manifest_path");
    // @scenario exec/app-suite#ARXML source is normalized
    NX_CHECK(arxml_json == json_document);

    const std::string bad_path = root + "/bad.arxml";
    std::ofstream bad(bad_path, std::ios::binary | std::ios::trunc);
    bad << "<SUITE-MANIFEST><VERSION>1</VERSION></WRONG>";
    bad.close();
    exec::SuiteManifest rejected{};
    NX_CHECK(failed_with(exec::load_suite_manifest_auto(bad_path, rejected),
                         core::ErrorCode::InvalidArgument));

    remove_tree(root);
    remove_tree(artifacts);
}

void test_machine_manifest() {
    const std::string root = unique_dir("machine");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    const std::string path = root + "/machine.arxml";
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << "<?xml version=\"1.0\"?>\n"
              "<MACHINE-MANIFEST>\n"
              "  <MACHINES>\n"
              "    <MACHINE>\n"
              "      <NAME>Host</NAME>\n"
              "      <FUNCTION-GROUPS>\n"
              "        <FUNCTION-GROUP>\n"
              "          <NAME>demo</NAME>\n"
              "          <ID>FG_Demo</ID>\n"
              "          <STATES><STATE>Off</STATE><STATE>Running</STATE></STATES>\n"
              "        </FUNCTION-GROUP>\n"
              "      </FUNCTION-GROUPS>\n"
              "      <PROCESSES>\n"
              "        <PROCESS>\n"
              "          <NAME>arxml_app</NAME>\n"
              "          <EXECUTABLE>/bin/sh</EXECUTABLE>\n"
              "          <FUNCTION-GROUP-REF>/Host/FunctionGroups/FG_Demo</FUNCTION-GROUP-REF>\n"
              "          <ARGS><ARG>-c</ARG><ARG>exit 0</ARG></ARGS>\n"
              "        </PROCESS>\n"
              "      </PROCESSES>\n"
              "    </MACHINE>\n"
              "  </MACHINES>\n"
              "</MACHINE-MANIFEST>\n";
    output.close();

    exec::MachineManifest machine{};
    NX_CHECK(exec::load_machine_manifest_auto(path, machine).has_value());
    NX_CHECK(machine.machines.size() == 1U);
    NX_CHECK(machine.machines.front().processes.front().function_group == "demo");
    NX_CHECK(machine.find_machine("Host") != nullptr);
    NX_CHECK(machine.machines.front().find_function_group("FG_Demo") != nullptr);

    exec::SuiteManifest execution = base_manifest(root + "/run", root + "/artifacts");
    execution.function_groups.front().name = "demo";
    exec::AppSpec app =
        app_spec("arxml_app", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    app.function_group = "demo";
    execution.apps.push_back(std::move(app));
    NX_CHECK(exec::validate_execution_against_machine(execution, machine).has_value());

    exec::SuiteManifest mismatch = execution;
    mismatch.apps.front().command = "/bin/true";
    NX_CHECK(failed_with(exec::validate_execution_against_machine(mismatch, machine),
                         core::ErrorCode::InvalidArgument));

    machine.machines.front().processes.front().function_group_ref = "/Host/FunctionGroups/Missing";
    NX_CHECK(failed_with(machine.resolve_references(), core::ErrorCode::InvalidArgument));

    exec::MachineManifest duplicate;
    duplicate.machines.push_back(machine.machines.front());
    duplicate.machines.push_back(machine.machines.front());
    NX_CHECK(failed_with(duplicate.validate(), core::ErrorCode::InvalidArgument));

    remove_tree(root);
}

/// @brief Stand-in factory proving the COM-free slot round-trips.
[[nodiscard]] std::unique_ptr<exec::ControlHost> dummy_control_factory(const exec::SuiteManifest&,
                                                                       const app::RunIdentity&) {
    return nullptr;
}

void test_control_host_factory_slot() {
    NX_CHECK(exec::control_host_factory() == nullptr);
    exec::set_control_host_factory(&dummy_control_factory);
    NX_CHECK(exec::control_host_factory() == &dummy_control_factory);
    NX_CHECK(exec::control_host_factory()(exec::SuiteManifest{}, app::RunIdentity{}) == nullptr);
    exec::set_control_host_factory(nullptr);
    NX_CHECK(exec::control_host_factory() == nullptr);
}

void test_time_base_dependency_orders_start() {
    const std::string root = unique_dir("tb_order");
    const std::string artifacts = unique_dir("tb_order_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.time_base_process = "alpha";
    manifest.time_base_segment =
        "/nexigen-tb-order-" + std::to_string(static_cast<long>(::getpid()));

    exec::AppSpec alpha =
        app_spec("alpha", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Degrade);
    first_config(alpha).args = {"-c", "printf a > " + root + "/alpha.started; exec sleep 60"};
    exec::AppSpec beta =
        app_spec("beta", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(beta).args = {"-c", "printf b > " + root + "/beta.started; exec sleep 60"};
    first_config(beta).dependencies.push_back({"alpha", exec::ProcessState::Running});
    manifest.apps.push_back(std::move(alpha));
    manifest.apps.push_back(std::move(beta));

    auto created =
        nexigen::chrono::time_base_access::TimeBaseSegment::create(manifest.time_base_segment, 1U);
    NX_CHECK(created.has_value());
    if (!created) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }
    nexigen::chrono::time_base_access::TimeBaseSegment segment = std::move(*created);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    // alpha starts, beta is gated on the base being Ready.
    NX_CHECK(wait_until([&] { return file_exists(root + "/alpha.started"); }, 5000));
    std::this_thread::sleep_for(std::chrono::milliseconds{200});
    // @scenario exec/process-supervision#Time-base dependency waits for readiness
    NX_CHECK(!file_exists(root + "/beta.started"));

    const auto now = nexigen::chrono::Timestamp::now();
    NX_CHECK(now.has_value());
    if (now.has_value()) {
        nexigen::chrono::TimeBaseBlock block{};
        block.status = nexigen::chrono::TimeBaseStatus::Ready;
        block.boot_token = 1U;
        block.domain_count = 1U;
        block.rows[0].domain_id = nexigen::chrono::k_monotonic_raw_domain_id;
        block.rows[0].domain_class = nexigen::chrono::TimeDomainClass::SystemClock;
        block.rows[0].lock = nexigen::chrono::LockState::Locked;
        block.rows[0].scale_fwd_q32 = 1ULL << 32U;
        block.rows[0].native_anchor = now->nanoseconds();
        block.rows[0].canonical_anchor_ns = static_cast<std::int64_t>(now->nanoseconds());
        block.rows[0].valid_from_native = now->nanoseconds();
        block.rows[0].valid_to_native = now->nanoseconds() + 60'000'000'000ULL;
        block.rows[0].valid_from_canonical = now->nanoseconds();
        block.rows[0].valid_to_canonical = now->nanoseconds() + 60'000'000'000ULL;
        nexigen::chrono::time_base_access::TimeBaseWriter{*segment.block()}.publish(
            block, now->nanoseconds());
    }

    // Once the base reports Ready, the dependent starts under the configured
    // restart policy.
    NX_CHECK(wait_until([&] { return file_exists(root + "/beta.started"); }, 10000));
    NX_CHECK(exec::stop_suite(suite_dir, 1).has_value());
    remove_tree(root);
    remove_tree(artifacts);
}

void test_time_base_retry_hold() {
    const std::string root = unique_dir("tb_retry");
    const std::string artifacts = unique_dir("tb_retry_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.time_base_process = "alpha";
    manifest.time_base_segment =
        "/nexigen-tb-retry-" + std::to_string(static_cast<long>(::getpid()));

    exec::AppSpec alpha =
        app_spec("alpha", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Degrade);
    first_config(alpha).args = {"-c", "exec sleep 60"};
    exec::AppSpec beta =
        app_spec("beta", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(beta).args = {"-c", "printf b >> " + root + "/beta.runs; exit 75"};
    first_config(beta).restart_attempts = 3;
    first_config(beta).restart_delay_s = 0;
    manifest.apps.push_back(std::move(alpha));
    manifest.apps.push_back(std::move(beta));

    auto created =
        nexigen::chrono::time_base_access::TimeBaseSegment::create(manifest.time_base_segment, 1U);
    NX_CHECK(created.has_value());
    if (!created) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }
    nexigen::chrono::time_base_access::TimeBaseSegment segment = std::move(*created);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    NX_CHECK(wait_until([&] { return file_exists(root + "/beta.runs"); }, 5000));
    const std::size_t first_count = read_text(root + "/beta.runs").size();
    NX_CHECK(first_count == 1U);

    // The base is not Ready: the retry is held and no relaunch happens even
    // though the restart delay is zero.
    std::this_thread::sleep_for(std::chrono::milliseconds{200});
    // @scenario exec/process-supervision#Retry is held until the daemon returns
    NX_CHECK(read_text(root + "/beta.runs").size() == 1U);
    const exec::SuiteStatus held_status = read_status(suite_dir);
    NX_CHECK(find_app(held_status, "beta").restarts_used == 0U);
    NX_CHECK(find_app(held_status, "beta").attempt == 1U);

    const auto now = nexigen::chrono::Timestamp::now();
    NX_CHECK(now.has_value());
    if (now.has_value()) {
        nexigen::chrono::TimeBaseBlock block{};
        block.status = nexigen::chrono::TimeBaseStatus::Ready;
        block.boot_token = 1U;
        block.domain_count = 1U;
        block.rows[0].domain_id = nexigen::chrono::k_monotonic_raw_domain_id;
        block.rows[0].domain_class = nexigen::chrono::TimeDomainClass::SystemClock;
        block.rows[0].lock = nexigen::chrono::LockState::Locked;
        block.rows[0].scale_fwd_q32 = 1ULL << 32U;
        block.rows[0].native_anchor = now->nanoseconds();
        block.rows[0].canonical_anchor_ns = static_cast<std::int64_t>(now->nanoseconds());
        block.rows[0].valid_from_native = now->nanoseconds();
        block.rows[0].valid_to_native = now->nanoseconds() + 60'000'000'000ULL;
        block.rows[0].valid_from_canonical = now->nanoseconds();
        block.rows[0].valid_to_canonical = now->nanoseconds() + 60'000'000'000ULL;
        nexigen::chrono::time_base_access::TimeBaseWriter{*segment.block()}.publish(
            block, now->nanoseconds());
    }

    // @scenario exec/process-supervision#Retry resumes after readiness
    NX_CHECK(wait_until([&] { return read_text(root + "/beta.runs").size() >= 2U; }, 10000));
    NX_CHECK(exec::stop_suite(suite_dir, 1).has_value());
    remove_tree(root);
    remove_tree(artifacts);
}

void test_manifest_schema_contract() {
    const std::string root = unique_dir("schema");
    const std::string artifacts = unique_dir("schema_artifacts");
    std::error_code error;
    std::filesystem::create_directories(root, error);

    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.execution_manager_name = "suite-em";
    manifest.settings_path = "/etc/nexigen";
    manifest.log_level = core::LogLevel::Debug;
    manifest.suite_restart_attempts = 2;
    manifest.suite_restart_delay_s = 3;
    manifest.background_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(0b10ULL);
    exec::AppSpec spec =
        app_spec("alpha", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Failure);
    spec.app_id = "CN_LOOP_1";
    spec.cpus = nexigen::runtime::CpuSet::from_core_mask(0b11ULL);
    first_config(spec).args = {"-c", "exit 0"};
    first_config(spec).env = {{"A", "1"}, {"B", "2"}};
    first_config(spec).startup_timeout_ms = 1500;
    first_config(spec).termination_timeout_ms = 250;
    first_config(spec).restart_attempts = 3;
    first_config(spec).restart_delay_s = 4;
    spec.idle_timeout_s = 7;
    spec.settings_path = "/etc/nexigen/app";
    spec.log_level = core::LogLevel::Warning;
    spec.type = exec::ProcessType::Oneshot;
    spec.reporting = false;
    manifest.apps.push_back(spec);

    nlohmann::json document;
    exec::to_json(document, manifest);
    document["unknown_suite_field"] = {{"ignored", true}};
    document["apps"][0]["unknown_app_field"] = 42;
    const std::string path = root + "/manifest.json";
    NX_CHECK(exec::write_json_file(path, document).has_value());
    exec::SuiteManifest loaded{};
    NX_CHECK(exec::load_suite_manifest(path, loaded).has_value());
    // @scenario exec/app-suite#Complete manifest is accepted
    NX_CHECK(loaded.execution_manager_name == "suite-em");
    NX_CHECK(loaded.settings_path == "/etc/nexigen");
    NX_CHECK(loaded.log_level == core::LogLevel::Debug);
    NX_CHECK(loaded.suite_restart_attempts == 2U);
    NX_CHECK(loaded.suite_restart_delay_s == 3U);
    NX_CHECK(loaded.apps.size() == 1U);
    if (!loaded.apps.empty()) {
        const exec::AppSpec& app = loaded.apps.front();
        NX_CHECK(app.app_id == "CN_LOOP_1");
        NX_CHECK(app.command == "/bin/sh");
        NX_CHECK(app.startup_configs.size() == 1U);
        if (!app.startup_configs.empty()) {
            const exec::StateDependentStartupConfig& config = app.startup_configs.front();
            NX_CHECK(config.args.size() == 2U && config.args[1] == "exit 0");
            NX_CHECK(config.env.size() == 2U);
            NX_CHECK(config.startup_timeout_ms == 1500U);
            NX_CHECK(config.termination_timeout_ms == 250U);
            NX_CHECK(config.restart_attempts == 3U);
            NX_CHECK(config.restart_delay_s == 4U);
        }
        NX_CHECK(app.cpus.contains(0U) && app.cpus.contains(1U));
        NX_CHECK(app.background_cpu_affinity.empty());
        NX_CHECK(app.idle_timeout_s == 7U);
        NX_CHECK(app.settings_path == "/etc/nexigen/app");
        NX_CHECK(app.log_level == core::LogLevel::Warning);
        NX_CHECK(app.impact == exec::ImpactOnAppSuiteOperability::Failure);
        NX_CHECK(app.type == exec::ProcessType::Oneshot);
    }
    // @scenario exec/app-suite#Unknown fields are ignored
    NX_CHECK(loaded.suite_id == "suite");
    NX_CHECK(loaded.apps.size() == 1U && loaded.apps.front().app == "alpha");

    nlohmann::json minimal_group = {{"name", "default"},
                                    {"states", nlohmann::json::array({"Off", "Running"})},
                                    {"initial_state", "Running"}};
    nlohmann::json minimal_config = {{"state", "Running"}};
    nlohmann::json minimal_app = {{"app", "minimal"},
                                  {"instance", "1"},
                                  {"command", "/bin/sh"},
                                  {"function_group", "default"},
                                  {"startup_configs", nlohmann::json::array({minimal_config})},
                                  {"impact_on_app_suite_operability", "not_impact"}};
    nlohmann::json minimal = {{"version", 1},
                              {"suite_id", "defaults"},
                              {"run_id", "run-defaults"},
                              {"run_dir", root},
                              {"artifacts_path", artifacts},
                              {"settings_path", "/etc/nexigen"},
                              {"log_level", "debug"},
                              {"function_groups", nlohmann::json::array({minimal_group})},
                              {"apps", nlohmann::json::array({minimal_app})}};
    const std::string minimal_path = root + "/defaults.json";
    NX_CHECK(exec::write_json_file(minimal_path, minimal).has_value());
    exec::SuiteManifest defaults{};
    NX_CHECK(exec::load_suite_manifest(minimal_path, defaults).has_value());
    // @scenario exec/app-suite#Optional fields default deterministically
    NX_CHECK(defaults.apps.size() == 1U);
    if (!defaults.apps.empty()) {
        const exec::detail::SuiteLaunchPlan plan = exec::detail::resolve_suite_launch(
            defaults, defaults.apps.front(), defaults.apps.front().startup_configs.front(), 1U,
            root + "/minimal/1");
        NX_CHECK(plan.options.env.empty());
        NX_CHECK(plan.options.cpus.empty());
        NX_CHECK(plan.options.settings_dir == "/etc/nexigen");
        NX_CHECK(plan.options.log_level == core::LogLevel::Debug);
        NX_CHECK(plan.app_id.text() == "minimal");
    }

    remove_tree(root);
    remove_tree(artifacts);
}

void test_cpu_above_63_validation() {
    nlohmann::json app_document{{"cpus", nlohmann::json::array({64U})}};
    exec::AppSpec parsed{};
    exec::from_json(app_document, parsed);
    NX_CHECK(parsed.cpus.contains(64U));
    const long online = ::sysconf(_SC_NPROCESSORS_ONLN);
    if (online > 64) {
        const std::string root = unique_dir("cpu_above_63");
        const std::string artifacts = unique_dir("cpu_above_63_artifacts");
        std::error_code error;
        std::filesystem::create_directories(root, error);
        exec::SuiteManifest manifest = base_manifest(root, artifacts);
        exec::AppSpec spec =
            app_spec("wide", "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Not_impact);
        static_cast<void>(spec.cpus.add(64));
        manifest.apps.push_back(spec);
        // @scenario exec/app-suite#CPU above 63 is not rejected merely for its width
        NX_CHECK(exec::validate_suite_manifest(manifest).has_value());
        NX_CHECK(manifest.apps.front().cpus.contains(64U));
        remove_tree(root);
        remove_tree(artifacts);
    }
}

void test_suite_metadata_directory() {
    const std::string root = unique_dir("suite_dir_meta");
    const std::string artifacts = unique_dir("suite_dir_meta_artifacts");
    exec::SuiteManifest manifest = two_app_manifest(root, artifacts);
    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }
    // @scenario exec/app-suite#Suite directory is created on start
    NX_CHECK(suite_dir == exec::suite_dir_path(root, manifest.suite_id));
    const exec::SuiteMetadata metadata = read_metadata(suite_dir);
    NX_CHECK(metadata.suite_id == manifest.suite_id);
    NX_CHECK(metadata.artifacts_path == artifacts);
    NX_CHECK(metadata.apps.size() == 2U);
    for (const exec::SuiteAppMetadata& app : metadata.apps) {
        NX_CHECK(app.instance_dir == root + "/" + app.app + "/" + app.instance);
    }
    const auto state_document = exec::read_json_file(suite_dir + "/suite-state.json");
    NX_CHECK(state_document.has_value());
    if (state_document) {
        exec::SuiteStatus recorded{};
        exec::from_json(*state_document, recorded);
        NX_CHECK(recorded.apps.size() == 2U);
        for (const exec::SuiteAppStatus& app : recorded.apps) {
            NX_CHECK(app.attempt == 1U);
            NX_CHECK(app.artifact_dir == exec::attempt_dir_path(artifacts, manifest.suite_id,
                                                                app.app, app.instance, 1U));
        }
    }
    NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
    remove_tree(root);
    remove_tree(artifacts);
}

void test_abnormal_exit_delayed_retry() {
    const std::string root = unique_dir("delayed_retry");
    const std::string artifacts = unique_dir("delayed_retry_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.suite_restart_attempts = 0;
    exec::AppSpec crash =
        app_spec("crash", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(crash).args = {"-c", "exit 1"};
    first_config(crash).restart_attempts = 1;
    first_config(crash).restart_delay_s = 1;
    manifest.apps.push_back(crash);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }
    // @scenario exec/app-suite#Abnormal exit triggers a delayed retry
    NX_CHECK(wait_until(
        [&] {
            const exec::SuiteAppStatus app = find_app(read_status(suite_dir), "crash");
            return app.state == nexigen::contracts::AppState::Restarting && app.attempt == 1U;
        },
        5000));
    const exec::SuiteStatus waiting = read_status(suite_dir);
    NX_CHECK(waiting.state == exec::SuiteState::Running);
    NX_CHECK(find_app(waiting, "crash").attempt == 1U);
    NX_CHECK(find_app(waiting, "crash").restarts_used == 1U);
    // @scenario exec/app-suite#App restart timer expires
    NX_CHECK(wait_until(
        [&] {
            const exec::SuiteAppStatus app = find_app(read_status(suite_dir), "crash");
            return app.attempt == 2U && app.state == nexigen::contracts::AppState::Failed;
        },
        10000));
    const exec::SuiteStatus retried = read_status(suite_dir);
    NX_CHECK(find_app(retried, "crash").attempt == 2U);
    NX_CHECK(find_app(retried, "crash").artifact_dir ==
             exec::attempt_dir_path(artifacts, manifest.suite_id, "crash", "1", 2U));
    const std::string log_path = artifacts + "/" + manifest.suite_id + "/execution_manager.jsonl";
    // @scenario exec/logging#Retry and failure decisions are recorded
    NX_CHECK(wait_until(
        [&] {
            const std::string text = read_text(log_path);
            return contains(text, "event=retry_scheduled app=crash instance=1 attempt=1 "
                                  "impact=not_impact delay_s=1") &&
                   contains(text, "event=app_failed app=crash instance=1 impact=not_impact "
                                  "suite_state=running");
        },
        5000));
    NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
    remove_tree(root);
    remove_tree(artifacts);
}

[[nodiscard]] bool both_apps_running(const std::string& suite_dir) {
    const exec::SuiteStatus status = read_status(suite_dir);
    return find_app(status, "first").state == nexigen::contracts::AppState::Running &&
           find_app(status, "second").state == nexigen::contracts::AppState::Running;
}

[[nodiscard]] bool restart_state_matches(const std::string& suite_dir, std::uint32_t restarts_used,
                                         std::uint32_t attempt) {
    const exec::SuiteStatus status = read_status(suite_dir);
    if (status.suite_restarts_used != restarts_used) {
        return false;
    }
    if (find_app(status, "first").attempt != attempt) {
        return false;
    }
    if (find_app(status, "second").attempt != attempt) {
        return false;
    }
    return both_apps_running(suite_dir);
}

[[nodiscard]] bool suite_failed_with_exit(const std::string& suite_dir) {
    return file_exists(suite_dir + "/suite-exit.json") &&
           read_status(suite_dir).state == exec::SuiteState::Failed;
}

void check_shared_restart_attempt_files(const std::string& artifacts, const std::string& suite_id) {
    for (const char* name : {"first", "second"}) {
        for (std::uint32_t attempt = 1U; attempt <= 3U; ++attempt) {
            const std::string attempt_dir =
                exec::attempt_dir_path(artifacts, suite_id, name, "1", attempt);
            const std::string number = std::to_string(attempt);
            NX_CHECK(read_text(attempt_dir + "/stdout.log") ==
                     std::string(name) + "-" + number + "\n");
            NX_CHECK(read_text(attempt_dir + "/stderr.log") ==
                     std::string(name) + "-err-" + number + "\n");
            for (const char* stream : {"app.jsonl", "metrics.jsonl", "traces.jsonl"}) {
                NX_CHECK(!file_exists(attempt_dir + "/" + stream));
            }
        }
    }
}

void write_gate_file(const std::string& path) {
    std::ofstream gate(path, std::ios::binary | std::ios::trunc);
    gate << "1";
}

void test_shared_suite_restart_artifacts() {
    const std::string root = unique_dir("shared_budget");
    const std::string artifacts = unique_dir("shared_budget_artifacts");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.suite_restart_attempts = 2;
    manifest.suite_restart_delay_s = 0;
    auto add_failure_app = [&](const std::string& name) {
        exec::AppSpec app =
            app_spec(name, "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Failure);
        const std::string counter = root + "/" + name + ".count";
        const std::string gate = root + "/" + name + ".gate";
        first_config(app).args = {
            "-c", "n=$(cat '" + counter + "' 2>/dev/null || echo 0); n=$((n+1)); echo $n > '" +
                      counter + "'; echo " + name + "-$n; echo " + name +
                      "-err-$n >&2; while [ ! -f '" + gate + "' ]; do sleep 0.02; done; rm -f '" +
                      gate + "'; exit 1"};
        manifest.apps.push_back(std::move(app));
    };
    add_failure_app("first");
    add_failure_app("second");

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }
    NX_CHECK(wait_until([&] { return both_apps_running(suite_dir); }, 10000));
    write_gate_file(root + "/first.gate");
    // @scenario exec/app-suite#Suite restart budget is shared
    NX_CHECK(wait_until([&] { return restart_state_matches(suite_dir, 1U, 2U); }, 10000));
    write_gate_file(root + "/second.gate");
    NX_CHECK(wait_until([&] { return restart_state_matches(suite_dir, 2U, 3U); }, 10000));
    write_gate_file(root + "/first.gate");
    NX_CHECK(wait_until([&] { return suite_failed_with_exit(suite_dir); }, 10000));
    const exec::SuiteStatus status = read_status(suite_dir);
    NX_CHECK(status.state == exec::SuiteState::Failed);
    // @scenario exec/app-suite#Suite restart creates new attempt files for every application
    check_shared_restart_attempt_files(artifacts, manifest.suite_id);
    remove_tree(root);
    remove_tree(artifacts);
}

void test_degrade_impact_policy() {
    const std::string root = unique_dir("degrade_policy");
    const std::string artifacts = unique_dir("degrade_policy_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.suite_restart_attempts = 2;
    exec::AppSpec failing =
        app_spec("degraded", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Degrade);
    first_config(failing).args = {"-c", "exit 1"};
    first_config(failing).restart_attempts = 0;
    exec::AppSpec steady =
        app_spec("steady", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(steady).args = {"-c", "exec sleep 60"};
    manifest.apps.push_back(failing);
    manifest.apps.push_back(steady);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }
    NX_CHECK(wait_until(
        [&] {
            return find_app(read_status(suite_dir), "degraded").state ==
                   nexigen::contracts::AppState::Failed;
        },
        10000));
    const exec::SuiteStatus status = read_status(suite_dir);
    // @scenario exec/app-suite#Degrade exhaustion degrades the suite
    NX_CHECK(status.state == exec::SuiteState::Degraded);
    NX_CHECK(find_app(status, "steady").state == nexigen::contracts::AppState::Running);
    // @scenario exec/app-suite#Degraded and failed suites are distinguishable
    NX_CHECK(exec::to_string(status.state) == "degraded");
    // @scenario exec/app-suite#Neither level restarts the suite
    NX_CHECK(status.suite_restarts_used == 0U);
    NX_CHECK(find_app(status, "steady").attempt == 1U);
    NX_CHECK(!file_exists(suite_dir + "/suite-exit.json"));
    NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
    remove_tree(root);
    remove_tree(artifacts);
}

void test_arguments_passed_exactly() {
    const std::string root = unique_dir("arguments_exact");
    const std::string artifacts = unique_dir("arguments_exact_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    exec::AppSpec spec =
        app_spec("args_app", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(spec).args = {"-c",
                               "printf 'ARG=<%s>\\n' \"$@\"; exec sleep 60",
                               "sh",
                               "two words",
                               "single'quote",
                               "double\"quote",
                               "--option-like",
                               "*"};
    manifest.apps.push_back(spec);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }
    const exec::SuiteAppStatus app = find_app(read_status(suite_dir), "args_app");
    // @scenario exec/app-suite#Arguments are passed exactly
    NX_CHECK(wait_until(
        [&] {
            const std::string output = read_text(app.artifact_dir + "/stdout.log");
            return contains(output, "ARG=<two words>") && contains(output, "ARG=<single'quote>") &&
                   contains(output, "ARG=<double\"quote>") &&
                   contains(output, "ARG=<--option-like>") && contains(output, "ARG=<*>");
        },
        5000));
    NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
    remove_tree(root);
    remove_tree(artifacts);
}

void test_effective_log_level_scenarios() {
    const std::string root = unique_dir("log_level_scenarios");
    const std::string artifacts = unique_dir("log_level_scenarios_artifacts");
    const std::string external_settings = root + "/settings_external";
    std::error_code error;
    std::filesystem::create_directories(external_settings, error);
    {
        nlohmann::json document{{"initial_log_level", "error"}};
        NX_CHECK(exec::write_json_file(external_settings + "/logging.json", document).has_value());
    }
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.log_level = core::LogLevel::Debug;
    exec::AppSpec inherit =
        app_spec("inherit", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(inherit).args = {"-c", "echo LEVEL=${NEXIGEN_LOG_LEVEL-unset}; exec sleep 60"};
    exec::AppSpec override =
        app_spec("override", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(override).args = {"-c", "echo LEVEL=${NEXIGEN_LOG_LEVEL-unset}; exec sleep 60"};
    override.settings_path = external_settings;
    override.log_level = core::LogLevel::Warning;
    first_config(override).env = {{"NEXIGEN_LOG_LEVEL", "trace"}};
    manifest.apps.push_back(inherit);
    manifest.apps.push_back(override);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }
    const exec::SuiteStatus status = read_status(suite_dir);
    const exec::SuiteAppStatus inherit_app = find_app(status, "inherit");
    const exec::SuiteAppStatus override_app = find_app(status, "override");
    // @scenario exec/app-suite#Suite level applies by default
    NX_CHECK(wait_until(
        [&] {
            return contains(read_text(inherit_app.artifact_dir + "/stdout.log"), "LEVEL=unset");
        },
        5000));
    const auto inherit_logging =
        exec::read_json_file(inherit_app.instance_dir + "/settings/logging.json");
    NX_CHECK(inherit_logging.has_value());
    if (inherit_logging) {
        NX_CHECK((*inherit_logging)["initial_log_level"] == "debug");
    }
    // @scenario exec/app-suite#Application level overrides the suite
    NX_CHECK(wait_until(
        [&] {
            return contains(read_text(override_app.artifact_dir + "/stdout.log"), "LEVEL=trace");
        },
        5000));
    const auto override_logging =
        exec::read_json_file(override_app.instance_dir + "/settings/logging.json");
    NX_CHECK(override_logging.has_value());
    if (override_logging) {
        NX_CHECK((*override_logging)["initial_log_level"] == "warning");
    }
    // The explicit child environment override wins over the snapshot value.
    // @scenario exec/app-suite#Explicit child environment override wins over snapshot
    NX_CHECK(contains(read_text(override_app.artifact_dir + "/stdout.log"), "LEVEL=trace"));
    NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
    remove_tree(root);
    remove_tree(artifacts);

    const std::string plain_root = unique_dir("log_level_absent");
    const std::string plain_artifacts = unique_dir("log_level_absent_artifacts");
    const std::string plain_settings = plain_root + "/settings";
    std::filesystem::create_directories(plain_settings, error);
    {
        nlohmann::json document{{"initial_log_level", "warning"}};
        NX_CHECK(exec::write_json_file(plain_settings + "/logging.json", document).has_value());
    }
    exec::SuiteManifest plain_manifest = base_manifest(plain_root, plain_artifacts);
    exec::AppSpec plain =
        app_spec("plain", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(plain).args = {"-c", "echo LEVEL=${NEXIGEN_LOG_LEVEL-unset}; exec sleep 60"};
    plain.settings_path = plain_settings;
    plain_manifest.apps.push_back(plain);
    std::string plain_dir;
    NX_CHECK(exec::start_suite(plain_manifest, plain_dir).has_value());
    if (file_exists(plain_dir + "/suite.json")) {
        const exec::SuiteAppStatus plain_app = find_app(read_status(plain_dir), "plain");
        NX_CHECK(wait_until(
            [&] {
                return contains(read_text(plain_app.artifact_dir + "/stdout.log"), "LEVEL=unset");
            },
            5000));
        const auto plain_logging =
            exec::read_json_file(plain_app.instance_dir + "/settings/logging.json");
        // @scenario exec/app-suite#Absent level preserves settings
        NX_CHECK(plain_logging.has_value());
        if (plain_logging) {
            NX_CHECK((*plain_logging)["initial_log_level"] == "warning");
        }
        NX_CHECK(exec::stop_suite(plain_dir, 2).has_value());
    }
    remove_tree(plain_root);
    remove_tree(plain_artifacts);
}

void test_idle_timeout_application() {
    const std::string root = unique_dir("idle_timeout_suite");
    const std::string artifacts = unique_dir("idle_timeout_suite_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    exec::AppSpec slow =
        app_spec("slow", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Degrade);
    first_config(slow).args = {"-c", "exec sleep 60"};
    first_config(slow).restart_attempts = 0;
    slow.idle_timeout_s = 1;
    manifest.apps.push_back(slow);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }
    NX_CHECK(wait_until(
        [&] {
            const exec::SuiteStatus status = read_status(suite_dir);
            return status.state == exec::SuiteState::Degraded &&
                   find_app(status, "slow").state == nexigen::contracts::AppState::Failed;
        },
        15000));
    // @scenario exec/app-suite#Idle timeout terminates the application
    const exec::SuiteStatus status = read_status(suite_dir);
    NX_CHECK(find_app(status, "slow").state == nexigen::contracts::AppState::Failed);
    NX_CHECK(status.state == exec::SuiteState::Degraded);
    const exec::SuiteAppStatus app = find_app(status, "slow");
    const auto exit_document = exec::read_json_file(app.instance_dir + "/exit.json");
    NX_CHECK(exit_document.has_value());
    if (exit_document) {
        NX_CHECK((*exit_document)["terminated_by"] == "execution_manager");
        NX_CHECK((*exit_document)["signal"] == SIGTERM);
    }
    NX_CHECK(exec::stop_suite(suite_dir, 1).has_value());
    remove_tree(root);
    remove_tree(artifacts);
}

void test_attempt_settings_paths_for_attempt2() {
    const std::string root = unique_dir("attempt2_settings");
    const std::string artifacts = unique_dir("attempt2_settings_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    exec::AppSpec spec =
        app_spec("sink_app", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(spec).args = {"-c", "exit 0"};
    const std::string instance_dir = root + "/sink_app/1";
    const exec::detail::SuiteLaunchPlan plan = exec::detail::resolve_suite_launch(
        manifest, spec, spec.startup_configs.front(), 2U, instance_dir);
    NX_CHECK(plan.artifact_dir ==
             exec::attempt_dir_path(artifacts, manifest.suite_id, "sink_app", "1", 2U));
    NX_CHECK(exec::create_instance_dir(instance_dir).has_value());
    const app::TelemetryPaths resolved{"/outside/metrics.jsonl", "/outside/traces.jsonl"};
    NX_CHECK(exec::generate_settings(instance_dir, plan.artifact_dir, resolved).has_value());
    const auto logging = exec::read_json_file(instance_dir + "/settings/logging.json");
    const auto metrics = exec::read_json_file(instance_dir + "/settings/metrics.json");
    const auto tracing = exec::read_json_file(instance_dir + "/settings/tracing.json");
    NX_CHECK(logging.has_value());
    NX_CHECK(metrics.has_value());
    NX_CHECK(tracing.has_value());
    if (logging) {
        NX_CHECK((*logging)["sinks"]["file"]["log_root_directory"] == plan.artifact_dir);
        NX_CHECK((*logging)["sinks"]["iceoryx2"].contains("service_name"));
        NX_CHECK(!logging->contains("log_root_directory"));
        NX_CHECK(!logging->contains("sink"));
    }
    if (metrics) {
        NX_CHECK((*metrics)["sinks"]["file"]["path"] == plan.artifact_dir + "/metrics.jsonl");
        NX_CHECK(!metrics->contains("sink"));
    }
    if (tracing) {
        NX_CHECK((*tracing)["sinks"]["file"]["path"] == plan.artifact_dir + "/traces.jsonl");
        NX_CHECK(!tracing->contains("sink"));
    }
    remove_tree(root);
    remove_tree(artifacts);
}

void test_suite_status_merge_and_live() {
    const std::string root = unique_dir("status_merge");
    const std::string artifacts = unique_dir("status_merge_artifacts");
    std::error_code error;
    const std::string suite_dir = exec::suite_dir_path(root, "merge");
    std::filesystem::create_directories(suite_dir, error);

    exec::ExecutionManager alpha_manager;
    exec::ExecutionManager beta_manager;
    const app::RunIdentity alpha_identity{"run-merge", root, "1", root + "/alpha/1"};
    const app::RunIdentity beta_identity{"run-merge", root, "1", root + "/beta/1"};
    const std::vector<std::string> command{"/bin/sh", "-c", "exec sleep 60"};
    NX_CHECK(alpha_manager.start(alpha_identity, "alpha", command, 0).has_value());
    NX_CHECK(beta_manager.start(beta_identity, "beta", command, 0).has_value());

    exec::SuiteMetadata metadata{};
    metadata.suite_id = "merge";
    metadata.run_id = "run-merge";
    metadata.run_dir = root;
    metadata.artifacts_path = artifacts;
    metadata.pid = 999999;
    metadata.apps.push_back({"alpha", "1", alpha_identity.instance_dir, 5});
    metadata.apps.push_back({"beta", "1", beta_identity.instance_dir, 5});
    nlohmann::json metadata_json;
    exec::to_json(metadata_json, metadata);
    NX_CHECK(exec::write_json_file(suite_dir + "/suite.json", metadata_json).has_value());

    exec::SuiteStatus recorded{};
    recorded.state = exec::SuiteState::Running;
    exec::SuiteAppStatus alpha_recorded{};
    alpha_recorded.app = "alpha";
    alpha_recorded.instance = "1";
    alpha_recorded.instance_dir = alpha_identity.instance_dir;
    alpha_recorded.artifact_dir = exec::attempt_dir_path(artifacts, "merge", "alpha", "1", 2U);
    alpha_recorded.attempt = 2U;
    alpha_recorded.state = nexigen::contracts::AppState::Failed;
    exec::SuiteAppStatus beta_recorded{};
    beta_recorded.app = "beta";
    beta_recorded.instance = "1";
    beta_recorded.instance_dir = beta_identity.instance_dir;
    beta_recorded.artifact_dir = exec::attempt_dir_path(artifacts, "merge", "beta", "1", 1U);
    beta_recorded.attempt = 1U;
    beta_recorded.state = nexigen::contracts::AppState::Restarting;
    recorded.apps.push_back(alpha_recorded);
    recorded.apps.push_back(beta_recorded);
    nlohmann::json recorded_json;
    exec::to_json(recorded_json, recorded);
    NX_CHECK(exec::write_json_file(suite_dir + "/suite-state.json", recorded_json).has_value());

    exec::SuiteStatus merged{};
    NX_CHECK(exec::suite_status(suite_dir, merged).has_value());
    // @scenario exec/app-suite#Sticky Failed/Restarting states are preserved
    NX_CHECK(find_app(merged, "alpha").state == nexigen::contracts::AppState::Failed);
    NX_CHECK(find_app(merged, "beta").state == nexigen::contracts::AppState::Restarting);
    NX_CHECK(find_app(merged, "alpha").attempt == 2U);
    NX_CHECK(find_app(merged, "alpha").artifact_dir == alpha_recorded.artifact_dir);
    NX_CHECK(alpha_manager.stop(alpha_identity.instance_dir, 2).has_value());
    NX_CHECK(beta_manager.stop(beta_identity.instance_dir, 2).has_value());
    remove_tree(root);
    remove_tree(artifacts);

    const std::string live_root = unique_dir("status_live");
    const std::string live_artifacts = unique_dir("status_live_artifacts");
    const std::string live_suite_dir = exec::suite_dir_path(live_root, "live");
    std::filesystem::create_directories(live_suite_dir, error);
    exec::ExecutionManager live_manager;
    const app::RunIdentity live_identity{"run-live", live_root, "1", live_root + "/live/1"};
    NX_CHECK(live_manager.start(live_identity, "live", command, 0).has_value());
    exec::SuiteMetadata live_metadata{};
    live_metadata.suite_id = "live";
    live_metadata.run_id = "run-live";
    live_metadata.run_dir = live_root;
    live_metadata.artifacts_path = live_artifacts;
    live_metadata.pid = 999999;
    live_metadata.apps.push_back({"live", "1", live_identity.instance_dir, 5});
    nlohmann::json live_metadata_json;
    exec::to_json(live_metadata_json, live_metadata);
    NX_CHECK(exec::write_json_file(live_suite_dir + "/suite.json", live_metadata_json).has_value());
    exec::SuiteStatus live_merged{};
    NX_CHECK(exec::suite_status(live_suite_dir, live_merged).has_value());
    // @scenario exec/app-suite#Live running instance overrides unknown recorded state
    NX_CHECK(live_merged.apps.size() == 1U);
    NX_CHECK(live_merged.apps.front().state == nexigen::contracts::AppState::Running);
    NX_CHECK(live_manager.stop(live_identity.instance_dir, 2).has_value());
    remove_tree(live_root);
    remove_tree(live_artifacts);
}

void test_settings_digest_launch() {
    const std::string root = unique_dir("digest_launch");
    const std::string artifacts = unique_dir("digest_launch_artifacts");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    const std::string settings_file = root + "/logging.json";
    const std::string content = "{\"initial_log_level\":\"info\"}\n";
    {
        std::ofstream output(settings_file, std::ios::binary | std::ios::trunc);
        output << content;
    }
    const std::string digest = nexigen::core::integrity::sha256_hex(std::string_view(content));
    exec::SuiteManifest manifest = two_app_manifest(root, artifacts);
    manifest.settings_digests.push_back(exec::SettingsDigest{settings_file, digest});
    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }
    // @scenario exec/app-suite#Matching settings start the suite
    const exec::SuiteStatus status = read_status(suite_dir);
    NX_CHECK(status.state == exec::SuiteState::Running);
    NX_CHECK(status.apps.size() == 2U);
    NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
    remove_tree(root);
    remove_tree(artifacts);

    const std::string bad_root = unique_dir("digest_changed");
    const std::string bad_artifacts = unique_dir("digest_changed_artifacts");
    std::filesystem::create_directories(bad_root, error);
    const std::string bad_file = bad_root + "/logging.json";
    {
        std::ofstream output(bad_file, std::ios::binary | std::ios::trunc);
        output << content;
    }
    exec::SuiteManifest bad_manifest = two_app_manifest(bad_root, bad_artifacts);
    bad_manifest.settings_digests.push_back(exec::SettingsDigest{bad_file, digest});
    {
        std::ofstream output(bad_file, std::ios::binary | std::ios::trunc);
        output << "{\"initial_log_level\":\"trace\"}\n";
    }
    std::string bad_suite_dir;
    // @scenario exec/app-suite#A changed settings file starts nothing
    NX_CHECK(!exec::start_suite(bad_manifest, bad_suite_dir).has_value());
    NX_CHECK(!file_exists(bad_root + "/alpha/1/resource.json"));
    NX_CHECK(!file_exists(bad_root + "/beta/1/resource.json"));
    NX_CHECK(!file_exists(bad_artifacts + "/" + bad_manifest.suite_id +
                          "/alpha/1/attempt-0001/stdout.log"));
    NX_CHECK(
        !file_exists(bad_artifacts + "/" + bad_manifest.suite_id + "/execution_manager.jsonl"));
    remove_tree(bad_root);
    remove_tree(bad_artifacts);
}

void test_application_settings_failures() {
    std::error_code error;
    const std::string unread_root = unique_dir("settings_unreadable");
    const std::string unread_artifacts = unique_dir("settings_unreadable_artifacts");
    const std::string unread_settings = unread_root + "/settings";
    std::filesystem::create_directories(unread_settings + "/logging.json", error);
    exec::SuiteManifest unread_manifest = base_manifest(unread_root, unread_artifacts);
    exec::AppSpec unread_app =
        app_spec("unreadable", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Degrade);
    first_config(unread_app).args = {"-c", "exit 0"};
    unread_app.settings_path = unread_settings;
    unread_manifest.apps.push_back(unread_app);
    const exec::detail::SuiteLaunchPlan unread_plan = exec::detail::resolve_suite_launch(
        unread_manifest, unread_manifest.apps.front(),
        unread_manifest.apps.front().startup_configs.front(), 1U, unread_root + "/unreadable/1");
    exec::ExecutionManager unread_manager;
    // @scenario exec/app-suite#Unreadable settings file fails the launch
    NX_CHECK(failed_with(unread_manager.start(unread_plan.identity, "unreadable",
                                              unread_plan.command, 0, unread_plan.options),
                         core::ErrorCode::SystemError));
    std::string unread_suite_dir;
    NX_CHECK(exec::start_suite(unread_manifest, unread_suite_dir).has_value());
    if (file_exists(unread_suite_dir + "/suite.json")) {
        NX_CHECK(wait_until(
            [&] {
                const exec::SuiteStatus status = read_status(unread_suite_dir);
                return status.state == exec::SuiteState::Degraded &&
                       find_app(status, "unreadable").state == nexigen::contracts::AppState::Failed;
            },
            10000));
        const exec::SuiteStatus unread_status = read_status(unread_suite_dir);
        NX_CHECK(unread_status.state == exec::SuiteState::Degraded);
        NX_CHECK(find_app(unread_status, "unreadable").state ==
                 nexigen::contracts::AppState::Failed);
        NX_CHECK(exec::stop_suite(unread_suite_dir, 1).has_value());
    }
    remove_tree(unread_root);
    remove_tree(unread_artifacts);

    const std::string invalid_root = unique_dir("settings_invalid");
    const std::string invalid_artifacts = unique_dir("settings_invalid_artifacts");
    const std::string invalid_settings = invalid_root + "/settings";
    std::filesystem::create_directories(invalid_settings, error);
    {
        std::ofstream output(invalid_settings + "/logging.json",
                             std::ios::binary | std::ios::trunc);
        output << R"({"max_file_size_bytes":"oops"})";
    }
    exec::SuiteManifest invalid_manifest = base_manifest(invalid_root, invalid_artifacts);
    exec::AppSpec invalid_app =
        app_spec("invalid", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Degrade);
    first_config(invalid_app).args = {"-c", "exit 0"};
    invalid_app.settings_path = invalid_settings;
    invalid_manifest.apps.push_back(invalid_app);
    const exec::detail::SuiteLaunchPlan invalid_plan = exec::detail::resolve_suite_launch(
        invalid_manifest, invalid_manifest.apps.front(),
        invalid_manifest.apps.front().startup_configs.front(), 1U, invalid_root + "/invalid/1");
    exec::ExecutionManager invalid_manager;
    // @scenario exec/app-suite#Invalid settings values fail the launch
    NX_CHECK(failed_with(invalid_manager.start(invalid_plan.identity, "invalid",
                                               invalid_plan.command, 0, invalid_plan.options),
                         core::ErrorCode::InvalidArgument));
    std::string invalid_suite_dir;
    NX_CHECK(exec::start_suite(invalid_manifest, invalid_suite_dir).has_value());
    if (file_exists(invalid_suite_dir + "/suite.json")) {
        NX_CHECK(wait_until(
            [&] {
                const exec::SuiteStatus status = read_status(invalid_suite_dir);
                return status.state == exec::SuiteState::Degraded &&
                       find_app(status, "invalid").state == nexigen::contracts::AppState::Failed;
            },
            10000));
        const exec::SuiteStatus invalid_status = read_status(invalid_suite_dir);
        NX_CHECK(invalid_status.state == exec::SuiteState::Degraded);
        NX_CHECK(find_app(invalid_status, "invalid").state == nexigen::contracts::AppState::Failed);
        NX_CHECK(exec::stop_suite(invalid_suite_dir, 1).has_value());
    }
    remove_tree(invalid_root);
    remove_tree(invalid_artifacts);
}

void test_identifier_reuse_across_suites() {
    const std::string root_a = unique_dir("reuse_a");
    const std::string artifacts_a = unique_dir("reuse_a_artifacts");
    const std::string root_b = unique_dir("reuse_b");
    const std::string artifacts_b = unique_dir("reuse_b_artifacts");
    exec::SuiteManifest manifest_a = base_manifest(root_a, artifacts_a);
    manifest_a.suite_id = "suite-a";
    exec::AppSpec alpha =
        app_spec("alpha", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    alpha.app_id = "CN_LOOP_1";
    first_config(alpha).args = {"-c", "exec sleep 60"};
    manifest_a.apps.push_back(alpha);
    exec::SuiteManifest manifest_b = base_manifest(root_b, artifacts_b);
    manifest_b.suite_id = "suite-b";
    exec::AppSpec beta =
        app_spec("beta", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    beta.app_id = "CN_LOOP_1";
    first_config(beta).args = {"-c", "exec sleep 60"};
    manifest_b.apps.push_back(beta);

    std::string suite_a;
    NX_CHECK(exec::start_suite(manifest_a, suite_a).has_value());
    std::string suite_b;
    NX_CHECK(exec::start_suite(manifest_b, suite_b).has_value());
    if (file_exists(suite_a + "/suite.json") && file_exists(suite_b + "/suite.json")) {
        // @scenario exec/app-suite#Another suite may reuse the identifier
        NX_CHECK(read_status(suite_a).state == exec::SuiteState::Running);
        NX_CHECK(read_status(suite_b).state == exec::SuiteState::Running);
        NX_CHECK(exec::stop_suite(suite_a, 2).has_value());
        NX_CHECK(exec::stop_suite(suite_b, 2).has_value());
    }
    remove_tree(root_a);
    remove_tree(artifacts_a);
    remove_tree(root_b);
    remove_tree(artifacts_b);
}

void test_suite_serialization_contract() {
    // @scenario exec/app-suite#Impact and state enums round-trip through text and JSON
    NX_CHECK(exec::to_string(exec::ImpactOnAppSuiteOperability::Failure) == "failure");
    NX_CHECK(exec::to_string(exec::ImpactOnAppSuiteOperability::Degrade) == "degrade");
    NX_CHECK(exec::to_string(exec::ImpactOnAppSuiteOperability::Not_impact) == "not_impact");
    for (const auto value :
         {exec::ImpactOnAppSuiteOperability::Failure, exec::ImpactOnAppSuiteOperability::Degrade,
          exec::ImpactOnAppSuiteOperability::Not_impact}) {
        const std::string_view text = exec::to_string(value);
        NX_CHECK(std::format("{}", value) == text);
        nlohmann::json document;
        exec::to_json(document, value);
        exec::ImpactOnAppSuiteOperability parsed = std::bit_cast<exec::ImpactOnAppSuiteOperability>(
            static_cast<std::underlying_type_t<exec::ImpactOnAppSuiteOperability>>(0xff));
        exec::from_json(document, parsed);
        NX_CHECK(parsed == value);
    }
    for (const auto value :
         {exec::SuiteState::Running, exec::SuiteState::Degraded, exec::SuiteState::Failed,
          exec::SuiteState::Stopped, exec::SuiteState::Unknown}) {
        const std::string_view text = exec::to_string(value);
        NX_CHECK(std::format("{}", value) == text);
        nlohmann::json document;
        exec::to_json(document, value);
        exec::SuiteState parsed = std::bit_cast<exec::SuiteState>(
            static_cast<std::underlying_type_t<exec::SuiteState>>(0xff));
        exec::from_json(document, parsed);
        NX_CHECK(parsed == value);
    }
    for (const auto value :
         {nexigen::contracts::AppState::Running, nexigen::contracts::AppState::Restarting,
          nexigen::contracts::AppState::Exited, nexigen::contracts::AppState::Stopped,
          nexigen::contracts::AppState::Failed, nexigen::contracts::AppState::Unknown}) {
        const std::string_view text = nexigen::contracts::to_string(value);
        NX_CHECK(std::format("{}", value) == text);
        nlohmann::json document;
        nexigen::contracts::to_json(document, value);
        nexigen::contracts::AppState parsed = std::bit_cast<nexigen::contracts::AppState>(
            static_cast<std::underlying_type_t<nexigen::contracts::AppState>>(0xff));
        nexigen::contracts::from_json(document, parsed);
        NX_CHECK(parsed == value);
    }

    exec::AppSpec spec =
        app_spec("app", "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Failure);
    first_config(spec).args = {"--a", "b"};
    first_config(spec).env = {{"A", "1"}};
    spec.cpus = nexigen::runtime::CpuSet::from_core_mask(0b11ULL);
    spec.settings_path = "/etc/nexigen";
    spec.log_level = core::LogLevel::Warning;
    nlohmann::json spec_json;
    exec::to_json(spec_json, spec);
    exec::AppSpec spec_round{};
    exec::from_json(spec_json, spec_round);
    exec::SuiteManifest manifest = base_manifest("/runs", "/artifacts");
    manifest.settings_path = "/etc/nexigen";
    manifest.log_level = core::LogLevel::Debug;
    manifest.apps.push_back(spec);
    nlohmann::json manifest_json;
    exec::to_json(manifest_json, manifest);
    exec::SuiteManifest manifest_round{};
    exec::from_json(manifest_json, manifest_round);
    exec::SuiteMetadata metadata{};
    metadata.suite_id = "s";
    metadata.run_id = "r";
    metadata.run_dir = "/runs";
    metadata.artifacts_path = "/artifacts";
    metadata.settings_path = "/etc/nexigen";
    metadata.start_time_rfc3339 = "2026-11-01T00:00:00.000000000Z";
    nlohmann::json metadata_json;
    exec::to_json(metadata_json, metadata);
    exec::SuiteMetadata metadata_round{};
    exec::from_json(metadata_json, metadata_round);
    exec::SuiteStatus status{};
    status.state = exec::SuiteState::Degraded;
    status.suite_id = "s";
    status.run_dir = "/runs";
    status.artifacts_path = "/artifacts";
    exec::SuiteAppStatus app_status{};
    app_status.app = "app";
    app_status.instance = "1";
    app_status.instance_dir = "/runs/app/1";
    app_status.artifact_dir = "/artifacts/s/app/1/attempt-0002";
    app_status.attempt = 2U;
    app_status.state = nexigen::contracts::AppState::Failed;
    status.apps.push_back(app_status);
    nlohmann::json status_json;
    exec::to_json(status_json, status);
    exec::SuiteStatus status_round{};
    exec::from_json(status_json, status_round);
    // @scenario exec/app-suite#Manifest and status structures round-trip
    NX_CHECK(spec_round.settings_path == "/etc/nexigen");
    NX_CHECK(spec_round.log_level == core::LogLevel::Warning);
    NX_CHECK(manifest_round.settings_path == "/etc/nexigen");
    NX_CHECK(manifest_round.log_level == core::LogLevel::Debug);
    NX_CHECK(metadata_round.settings_path == "/etc/nexigen");
    NX_CHECK(status_round.apps.size() == 1U);
    NX_CHECK(status_round.apps.front().attempt == 2U);
    NX_CHECK(status_round.apps.front().artifact_dir == "/artifacts/s/app/1/attempt-0002");
    NX_CHECK(status_round.apps.front().state == nexigen::contracts::AppState::Failed);
    NX_CHECK(status_round.state == exec::SuiteState::Degraded);

    exec::SuiteManifest hostile_manifest = manifest_round;
    const std::string manifest_suite_id = hostile_manifest.suite_id;
    const std::size_t manifest_app_count = hostile_manifest.apps.size();
    exec::from_json(nlohmann::json::array(), hostile_manifest);
    exec::from_json(nlohmann::json{{"suite_id", 7}, {"apps", 9}}, hostile_manifest);
    exec::from_json(nlohmann::json{{"future_field", true}}, hostile_manifest);
    exec::SuiteStatus hostile_status = status_round;
    const std::string status_suite_id = hostile_status.suite_id;
    const exec::SuiteState status_state = hostile_status.state;
    const std::size_t status_app_count = hostile_status.apps.size();
    exec::from_json(nlohmann::json::array(), hostile_status);
    exec::from_json(nlohmann::json{{"state", 4}, {"apps", 8}}, hostile_status);
    exec::from_json(nlohmann::json{{"future_field", true}}, hostile_status);
    // @scenario exec/app-suite#Hostile suite JSON is ignored
    NX_CHECK(hostile_manifest.suite_id == manifest_suite_id);
    NX_CHECK(hostile_manifest.apps.size() == manifest_app_count);
    NX_CHECK(hostile_status.suite_id == status_suite_id);
    NX_CHECK(hostile_status.state == status_state);
    NX_CHECK(hostile_status.apps.size() == status_app_count);
    NX_CHECK(hostile_status.apps.front().artifact_dir == "/artifacts/s/app/1/attempt-0002");
}

} // namespace

void test_launch_settings_path_resolution() {
    const std::string root = unique_dir("launch_settings");
    const std::string artifacts = unique_dir("launch_settings_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.settings_path = "/etc/nexigen";

    exec::AppSpec relative =
        app_spec("app", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    relative.settings_path = "config/plant";
    exec::StateDependentStartupConfig config{};
    const exec::detail::SuiteLaunchPlan relative_plan =
        exec::detail::resolve_suite_launch(manifest, relative, config, 1, root + "/instance");
    // @scenario exec/app-suite#Application path is resolved from the manifest directory
    NX_CHECK(relative_plan.options.settings_dir == root + "/config/plant");
    NX_CHECK(relative_plan.options.settings_snapshot_dir == root + "/instance/settings");
    NX_CHECK(relative_plan.options.function_group == relative.function_group);
    NX_CHECK(relative_plan.options.time_base_segment.empty());
    NX_CHECK(relative_plan.options.to_string().find(root + "/instance/settings") !=
             std::string::npos);

    exec::AppSpec absolute = relative;
    absolute.settings_path = "/opt/plant";
    const exec::detail::SuiteLaunchPlan absolute_plan =
        exec::detail::resolve_suite_launch(manifest, absolute, config, 1, root + "/instance");
    NX_CHECK(absolute_plan.options.settings_dir == "/opt/plant");

    exec::AppSpec inherit = relative;
    inherit.settings_path.clear();
    const exec::detail::SuiteLaunchPlan inherit_plan =
        exec::detail::resolve_suite_launch(manifest, inherit, config, 1, root + "/instance");
    NX_CHECK(inherit_plan.options.settings_dir == "/etc/nexigen");

    manifest.time_base_process = "time_base_app";
    manifest.time_base_segment = "/nexigen-timebase-plan";
    const exec::detail::SuiteLaunchPlan time_base_plan =
        exec::detail::resolve_suite_launch(manifest, inherit, config, 1, root + "/instance");
    NX_CHECK(time_base_plan.options.time_base_segment == "/nexigen-timebase-plan");
}

void test_suite_settings_snapshot_contract() {
    const std::string root = unique_dir("snapshot_timebase");
    const std::string artifacts = unique_dir("snapshot_timebase_artifacts");
    const std::string settings = root + "/settings";
    std::error_code error;
    std::filesystem::create_directories(settings, error);
    {
        nlohmann::json chrono{{"segment_name", "/source-timebase"},
                              {"required_domains", nlohmann::json::array({2U, 5U})},
                              {"stale_after_ns", 111},
                              {"holdover_ns", 222}};
        NX_CHECK(exec::write_json_file(settings + "/chrono.json", chrono).has_value());
    }
    {
        nlohmann::json supervision{{"checkpoint_service", "Nexigen/PHM/SourceCP"},
                                   {"function_group", "SourceGroup"},
                                   {"claim",
                                    {{"channel", "Nexigen/PHM/SourceClaim"},
                                     {"event", "Nexigen/PHM/SourceClaimEvent"},
                                     {"interval_ms", 250}}}};
        NX_CHECK(exec::write_json_file(settings + "/supervision.json", supervision).has_value());
    }
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.settings_path = settings;
    manifest.time_base_process = "time_base_app";
    manifest.time_base_segment = "/nexigen-timebase-suite";
    exec::AppSpec spec =
        app_spec("snapshot_app", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    spec.function_group = "Vehicle";
    first_config(spec).args = {"-c", "exec sleep 60"};
    manifest.apps.push_back(spec);

    const std::string instance_dir = root + "/snapshot_app/1";
    const exec::detail::SuiteLaunchPlan plan = exec::detail::resolve_suite_launch(
        manifest, manifest.apps.front(), manifest.apps.front().startup_configs.front(), 1U,
        instance_dir);
    NX_CHECK(plan.options.settings_snapshot_dir == instance_dir + "/settings");
    NX_CHECK(plan.options.function_group == "Vehicle");
    NX_CHECK(plan.options.time_base_segment == "/nexigen-timebase-suite");

    exec::ExecutionManager manager;
    NX_CHECK(
        manager.start(plan.identity, "snapshot_app", plan.command, 0, plan.options).has_value());
    check_attempt_settings_documents(
        exec::SuiteAppStatus{"snapshot_app", "1", instance_dir, plan.artifact_dir, 1U, {}});
    const auto chrono = exec::read_json_file(instance_dir + "/settings/chrono.json");
    const auto supervision = exec::read_json_file(instance_dir + "/settings/supervision.json");
    NX_CHECK(chrono.has_value());
    NX_CHECK(supervision.has_value());
    if (chrono) {
        // @scenario exec/app-suite#Suite time-base segment is applied
        NX_CHECK((*chrono)["segment_name"] == "/nexigen-timebase-suite");
        NX_CHECK((*chrono)["required_domains"].size() == 2U);
        NX_CHECK((*chrono)["stale_after_ns"] == 111);
        NX_CHECK((*chrono)["holdover_ns"] == 222);
    }
    if (supervision) {
        NX_CHECK((*supervision)["function_group"] == "Vehicle");
        NX_CHECK((*supervision)["checkpoint_service"] == "Nexigen/PHM/SourceCP");
        NX_CHECK((*supervision)["claim"]["channel"] == "Nexigen/PHM/SourceClaim");
    }
    NX_CHECK(manager.stop(instance_dir, 2).has_value());

    // With no resolved Function Group the source supervision value survives.
    exec::AppSpec source_group =
        app_spec("source_group", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    source_group.function_group.clear();
    first_config(source_group).args = {"-c", "exec sleep 60"};
    const std::string source_instance = root + "/source_group/1";
    const exec::detail::SuiteLaunchPlan source_plan = exec::detail::resolve_suite_launch(
        manifest, source_group, source_group.startup_configs.front(), 1U, source_instance);
    NX_CHECK(source_plan.options.function_group.empty());
    NX_CHECK(manager
                 .start(source_plan.identity, "source_group", source_plan.command, 0,
                        source_plan.options)
                 .has_value());
    const auto source_supervision =
        exec::read_json_file(source_instance + "/settings/supervision.json");
    NX_CHECK(source_supervision.has_value());
    if (source_supervision) {
        NX_CHECK((*source_supervision)["function_group"] == "SourceGroup");
        NX_CHECK((*source_supervision)["checkpoint_service"] == "Nexigen/PHM/SourceCP");
    }
    NX_CHECK(manager.stop(source_instance, 2).has_value());

    remove_tree(root);
    remove_tree(artifacts);
}

void test_launch_argv_settings_snapshot() {
    const std::string root = unique_dir("snapshot_argv");
    const std::string artifacts = unique_dir("snapshot_argv_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    const std::string script = "printf 'ARG=<%s>\\n' \"$@\"; exec sleep 60";
    exec::AppSpec plain =
        app_spec("plain", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    plain.app_id = "PLAIN1";
    first_config(plain).args = {"-c", script, "sh", "manifest-arg"};
    exec::AppSpec legacy =
        app_spec("legacy", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    legacy.app_id = "LEGACY1";
    first_config(legacy).args = {"-c", script, "sh", "--settings", "/old/settings"};
    manifest.apps.push_back(plain);
    manifest.apps.push_back(legacy);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }
    const exec::SuiteStatus status = read_status(suite_dir);
    const exec::SuiteAppStatus plain_app = find_app(status, "plain");
    const exec::SuiteAppStatus legacy_app = find_app(status, "legacy");
    const std::string plain_snapshot = plain_app.instance_dir + "/settings";
    const std::string legacy_snapshot = legacy_app.instance_dir + "/settings";
    // @scenario exec/app-suite#Generated settings directory is always passed
    NX_CHECK(wait_until(
        [&] {
            return contains(read_text(plain_app.artifact_dir + "/stdout.log"),
                            "ARG=<" + plain_snapshot + ">") &&
                   contains(read_text(legacy_app.artifact_dir + "/stdout.log"),
                            "ARG=<" + legacy_snapshot + ">");
        },
        5000));
    const std::string plain_out = read_text(plain_app.artifact_dir + "/stdout.log");
    const std::size_t plain_positional = plain_out.find("ARG=<manifest-arg>");
    const std::size_t plain_name = plain_out.find("ARG=<--app-name>");
    const std::size_t plain_id = plain_out.find("ARG=<--app-id>");
    const std::size_t plain_settings = plain_out.rfind("ARG=<--settings>");
    const std::size_t plain_path = plain_out.find("ARG=<" + plain_snapshot + ">");
    NX_CHECK(plain_positional != std::string::npos && plain_name != std::string::npos &&
             plain_id != std::string::npos && plain_settings != std::string::npos &&
             plain_path != std::string::npos);
    NX_CHECK(plain_positional < plain_name);
    NX_CHECK(plain_name < plain_id);
    NX_CHECK(plain_id < plain_settings);
    NX_CHECK(plain_settings < plain_path);

    const std::string legacy_out = read_text(legacy_app.artifact_dir + "/stdout.log");
    const std::size_t legacy_old = legacy_out.find("ARG=</old/settings>");
    const std::size_t legacy_settings = legacy_out.rfind("ARG=<--settings>");
    const std::size_t legacy_path = legacy_out.find("ARG=<" + legacy_snapshot + ">");
    NX_CHECK(legacy_old != std::string::npos && legacy_settings != std::string::npos &&
             legacy_path != std::string::npos);
    NX_CHECK(legacy_old < legacy_settings);
    NX_CHECK(legacy_settings < legacy_path);

    NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
    remove_tree(root);
    remove_tree(artifacts);
}

void test_snapshot_isolated_from_em_environment() {
    ScopedEnv log_env{"NEXIGEN_LOG_LEVEL"};
    ScopedEnv interval_env{"NEXIGEN_METRICS_COLLECT_INTERVAL_NS"};
    ScopedEnv chrono_env{"NEXIGEN_CHRONO_COLLECT_INTERVAL_NS"};
    log_env.set("trace");
    interval_env.set("not-a-number");
    chrono_env.set("not-a-number");

    // No manifest level: the source value survives and the invalid
    // environment variables do not fail the snapshot build.
    {
        const std::string root = unique_dir("snapshot_em_env");
        const std::string artifacts = unique_dir("snapshot_em_env_artifacts");
        const std::string settings = root + "/settings";
        std::error_code error;
        std::filesystem::create_directories(settings, error);
        {
            nlohmann::json logging{{"initial_log_level", "warning"}};
            NX_CHECK(exec::write_json_file(settings + "/logging.json", logging).has_value());
        }
        {
            nlohmann::json metrics{{"collect_interval_ns", 50000000}};
            NX_CHECK(exec::write_json_file(settings + "/metrics.json", metrics).has_value());
        }
        exec::SuiteManifest manifest = base_manifest(root, artifacts);
        manifest.settings_path = settings;
        exec::AppSpec spec =
            app_spec("envapp", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
        first_config(spec).args = {"-c", "exec sleep 60"};
        manifest.apps.push_back(spec);
        std::string suite_dir;
        NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
        if (file_exists(suite_dir + "/suite.json")) {
            NX_CHECK(wait_until(
                [&] {
                    const exec::SuiteStatus status = read_status(suite_dir);
                    return status.state == exec::SuiteState::Running &&
                           find_app(status, "envapp").state ==
                               nexigen::contracts::AppState::Running;
                },
                5000));
            const exec::SuiteAppStatus app = find_app(read_status(suite_dir), "envapp");
            const auto logging = exec::read_json_file(app.instance_dir + "/settings/logging.json");
            const auto metrics = exec::read_json_file(app.instance_dir + "/settings/metrics.json");
            NX_CHECK(logging.has_value());
            NX_CHECK(metrics.has_value());
            if (logging) {
                // @scenario exec/app-suite#Execution-manager environment does not leak
                NX_CHECK((*logging)["initial_log_level"] == "warning");
            }
            if (metrics) {
                NX_CHECK((*metrics)["collect_interval_ns"] == 50000000);
                NX_CHECK((*metrics)["diagnostics"].empty());
            }
            NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
        }
        remove_tree(root);
        remove_tree(artifacts);
    }

    // Manifest level beats both the source file and the EM environment.
    {
        const std::string root = unique_dir("snapshot_em_level");
        const std::string artifacts = unique_dir("snapshot_em_level_artifacts");
        const std::string settings = root + "/settings";
        std::error_code error;
        std::filesystem::create_directories(settings, error);
        {
            nlohmann::json logging{{"initial_log_level", "warning"}};
            NX_CHECK(exec::write_json_file(settings + "/logging.json", logging).has_value());
        }
        exec::SuiteManifest manifest = base_manifest(root, artifacts);
        manifest.settings_path = settings;
        manifest.log_level = core::LogLevel::Debug;
        exec::AppSpec spec =
            app_spec("levelapp", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
        first_config(spec).args = {"-c", "exec sleep 60"};
        manifest.apps.push_back(spec);
        std::string suite_dir;
        NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
        if (file_exists(suite_dir + "/suite.json")) {
            NX_CHECK(wait_until(
                [&] {
                    const exec::SuiteStatus status = read_status(suite_dir);
                    return find_app(status, "levelapp").state ==
                           nexigen::contracts::AppState::Running;
                },
                5000));
            const exec::SuiteAppStatus app = find_app(read_status(suite_dir), "levelapp");
            const auto logging = exec::read_json_file(app.instance_dir + "/settings/logging.json");
            NX_CHECK(logging.has_value());
            if (logging) {
                // @scenario exec/app-suite#Effective level beats settings and environment
                NX_CHECK((*logging)["initial_log_level"] == "debug");
            }
            NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
        }
        remove_tree(root);
        remove_tree(artifacts);
    }
}

void test_time_base_gate() {
    const std::string name = "/nexigen-tb-gate-" + std::to_string(static_cast<long>(::getpid()));
    auto created = nexigen::chrono::time_base_access::TimeBaseSegment::create(name, 1U);
    NX_CHECK(created.has_value());
    if (!created) {
        return;
    }
    nexigen::chrono::time_base_access::TimeBaseSegment segment = std::move(*created);
    nexigen::chrono::time_base_access::TimeBaseWriter writer{*segment.block()};

    const auto now = nexigen::chrono::Timestamp::now();
    NX_CHECK(now.has_value());
    if (!now) {
        return;
    }
    const std::uint64_t mono = now->nanoseconds();

    nexigen::chrono::TimeBaseBlock block{};
    block.boot_token = 1U;
    block.domain_count = 1U;
    block.rows[0].domain_id = nexigen::chrono::k_monotonic_raw_domain_id;
    block.rows[0].domain_class = nexigen::chrono::TimeDomainClass::SystemClock;
    block.rows[0].lock = nexigen::chrono::LockState::Locked;
    block.rows[0].scale_fwd_q32 = 1ULL << 32U;
    block.rows[0].native_anchor = mono;
    block.rows[0].canonical_anchor_ns = static_cast<std::int64_t>(mono);
    block.rows[0].valid_from_native = mono;
    block.rows[0].valid_to_native = mono + 10'000'000'000ULL;
    block.rows[0].valid_from_canonical = mono;
    block.rows[0].valid_to_canonical = mono + 10'000'000'000ULL;

    block.status = nexigen::chrono::TimeBaseStatus::Ready;
    writer.publish(block, mono);
    NX_CHECK(exec::detail::time_base_ready(name));
    NX_CHECK(!exec::detail::hold_retry_for_time_base(name, /*daemon_running=*/true,
                                                     nexigen::app::time_base_lost_exit_code));

    block.status = nexigen::chrono::TimeBaseStatus::NotReady;
    writer.publish(block, mono);
    NX_CHECK(!exec::detail::time_base_ready(name));
    NX_CHECK(exec::detail::hold_retry_for_time_base(name, /*daemon_running=*/true,
                                                    nexigen::app::time_base_lost_exit_code));

    NX_CHECK(exec::detail::hold_retry_for_time_base(name, /*daemon_running=*/false,
                                                    nexigen::app::time_base_lost_exit_code));
    // @scenario exec/process-supervision#Other exit reasons are unaffected
    NX_CHECK(!exec::detail::hold_retry_for_time_base(name, /*daemon_running=*/false, 1));
    NX_CHECK(!exec::detail::time_base_ready("/nexigen-tb-gate-missing"));
}

void test_state_write_warning_logs() {
    std::error_code error;
    {
        const std::string root = unique_dir("state_log");
        const std::string artifacts = unique_dir("state_log_artifacts");
        exec::SuiteManifest manifest = base_manifest(root, artifacts);
        exec::AppSpec spec =
            app_spec("state_app", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
        first_config(spec).args = {"-c", "exec sleep 60"};
        manifest.apps.push_back(spec);
        std::string suite_dir;
        NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
        if (file_exists(suite_dir + "/suite.json")) {
            const std::string log_path =
                artifacts + "/" + manifest.suite_id + "/execution_manager.jsonl";
            NX_CHECK(wait_until(
                [&] { return contains(read_text(log_path), "event=suite_started"); }, 5000));
            std::filesystem::remove(suite_dir + "/suite-state.json", error);
            std::filesystem::create_directories(suite_dir + "/suite-state.json", error);
            NX_CHECK(exec::stop_suite(suite_dir, 1).has_value());
            // @scenario exec/logging#Failed suite state write is recorded
            NX_CHECK(wait_until(
                [&] {
                    const std::string text = read_text(log_path);
                    return contains(text, "event=json_write_failed") &&
                           contains(text, "path=" + suite_dir + "/suite-state.json");
                },
                5000));
        }
        remove_tree(root);
        remove_tree(artifacts);
    }
    {
        const std::string root = unique_dir("exit_log");
        const std::string artifacts = unique_dir("exit_log_artifacts");
        exec::SuiteManifest manifest = base_manifest(root, artifacts);
        exec::AppSpec spec =
            app_spec("exit_app", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
        first_config(spec).args = {"-c", "exec sleep 60"};
        manifest.apps.push_back(spec);
        std::string suite_dir;
        NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
        if (file_exists(suite_dir + "/suite.json")) {
            const std::string log_path =
                artifacts + "/" + manifest.suite_id + "/execution_manager.jsonl";
            NX_CHECK(wait_until(
                [&] { return contains(read_text(log_path), "event=suite_started"); }, 5000));
            const exec::SuiteMetadata metadata = read_metadata(suite_dir);
            NX_CHECK(metadata.pid > 0);
            std::filesystem::create_directories(
                suite_dir + "/suite-exit.json.tmp." + std::to_string(metadata.pid), error);
            NX_CHECK(exec::stop_suite(suite_dir, 1).has_value());
            // @scenario exec/logging#Failed suite exit write is recorded
            NX_CHECK(wait_until(
                [&] {
                    const std::string text = read_text(log_path);
                    return contains(text, "event=json_write_failed") &&
                           contains(text, "path=" + suite_dir + "/suite-exit.json") &&
                           contains(text, "event=suite_stopped");
                },
                5000));
        }
        remove_tree(root);
        remove_tree(artifacts);
    }
}

void test_runtime_log_failure_continues() {
    const std::string root = unique_dir("runtime_log_fail");
    const std::string artifacts = unique_dir("runtime_log_fail_artifacts");
    const std::string settings = unique_dir("runtime_log_fail_settings");
    std::error_code error;
    std::filesystem::create_directories(settings, error);
    {
        std::ofstream output(settings + "/logging.json", std::ios::binary | std::ios::trunc);
        output << R"({"sinks":{"file":{"log_root_directory":"./logs","max_file_size_bytes":64}}})";
    }
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.settings_path = settings;
    manifest.log_level = core::LogLevel::Info;
    exec::AppSpec spec =
        app_spec("rotating", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(spec).args = {"-c", "exit 1"};
    first_config(spec).restart_attempts = 1;
    first_config(spec).restart_delay_s = 0;
    manifest.apps.push_back(spec);
    const std::string suite_artifacts = artifacts + "/" + manifest.suite_id;
    std::filesystem::create_directories(suite_artifacts + "/execution_manager.1.jsonl", error);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (file_exists(suite_dir + "/suite.json")) {
        // @scenario exec/logging#Runtime write failure does not stop supervision
        NX_CHECK(wait_until(
            [&] {
                const exec::SuiteAppStatus app = find_app(read_status(suite_dir), "rotating");
                return app.attempt == 2U && app.state == nexigen::contracts::AppState::Failed;
            },
            10000));
        NX_CHECK(std::filesystem::is_directory(suite_artifacts + "/execution_manager.1.jsonl"));
        NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
    }
    remove_tree(root);
    remove_tree(artifacts);
    remove_tree(settings);
}

void test_execution_manager_log_writer_boundary() {
    const std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (const char* directory : {"include/nexigen", "src", "tools"}) {
        const std::filesystem::path base = root / directory;
        NX_CHECK(std::filesystem::is_directory(base));
        for (const auto& entry : std::filesystem::recursive_directory_iterator(base, error)) {
            if (entry.is_regular_file()) {
                files.push_back(entry.path());
            }
        }
    }
    NX_CHECK(!files.empty());
    bool only_writer_sources = true;
    for (const std::filesystem::path& path : files) {
        const std::string text = read_text(path.string());
        const bool references = contains(text, "execution_manager_logging.hpp") ||
                                contains(text, "log_execution_manager(") ||
                                contains(text, "warn_execution_manager(") ||
                                contains(text, "init_execution_manager_logging(");
        if (!references) {
            continue;
        }
        const std::string relative = path.lexically_relative(root).generic_string();
        const bool allowed =
            relative.rfind("src/exec/", 0) == 0 ||
            relative == "include/nexigen/exec/control/execution_manager_logging.hpp" ||
            relative.rfind("tools/nexigen-exec/", 0) == 0;
        if (!allowed) {
            only_writer_sources = false;
        }
    }
    // @scenario exec/logging#Only execution_manager processes write the execution_manager log
    NX_CHECK(only_writer_sources);
}

void test_application_tick_purity() {
    const std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (const char* directory : {"include/nexigen/app", "src/app"}) {
        const std::filesystem::path base = root / directory;
        NX_CHECK(std::filesystem::is_directory(base));
        for (const auto& entry : std::filesystem::recursive_directory_iterator(base, error)) {
            if (entry.is_regular_file()) {
                files.push_back(entry.path());
            }
        }
    }
    NX_CHECK(!files.empty());
    const std::array<std::string_view, 11> forbidden{"fork(",   "fork (",  "vfork(",  "execv(",
                                                     "execvp(", "execl(",  "execlp(", "kill(",
                                                     "kill (",  "waitid(", "waitid ("};
    const std::array<std::string_view, 5> forbidden_logging{
        "execution_manager_logging.hpp", "execution_manager.jsonl", "log_execution_manager",
        "warn_execution_manager", "init_execution_manager_logging"};
    bool clean = true;
    bool logging_clean = true;
    for (const std::filesystem::path& path : files) {
        const std::string text = read_text(path.string());
        for (const std::string_view token : forbidden) {
            if (text.find(token) != std::string::npos) {
                clean = false;
            }
        }
        for (const std::string_view token : forbidden_logging) {
            if (text.find(token) != std::string::npos) {
                logging_clean = false;
            }
        }
    }
    // @scenario exec/app-suite#No supervision work on application hot paths
    // @scenario exec/process-supervision#Supervision APIs are not called from application ticks
    NX_CHECK(clean);
    // @scenario exec/logging#Application hot paths are untouched
    NX_CHECK(logging_clean);
}

void test_rootfg_launch_and_startup_gate() {
    // --- RootFG launch plan omits application flags and snapshot.
    const std::string root = unique_dir("rootfg_launch");
    const std::string artifacts = unique_dir("rootfg_launch_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    exec::FunctionGroupConfig root_group;
    root_group.name = "RootFG";
    root_group.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
    root_group.initial_state = "Startup";
    manifest.function_groups.push_back(root_group);

    exec::AppSpec recd =
        app_spec("recd", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    recd.function_group = "RootFG";
    recd.app_id = "RECD";
    first_config(recd).state = "Startup";
    first_config(recd).args = {"-c",
                               "printf 'ARGV='; printf '%s ' \"$@\"; printf '\\n'; "
                               "printf 'CUSTOM=%s\\n' \"$CUSTOM_ENV\"; exit 0",
                               "sh", "explicit-arg"};
    first_config(recd).env = {{"CUSTOM_ENV", "visible"}};
    manifest.apps.push_back(recd);

    const exec::detail::SuiteLaunchPlan plan = exec::detail::resolve_suite_launch(
        manifest, recd, first_config(recd), 1U, root + "/recd/1");
    // @scenario exec/app-suite#RootFG daemon receives only its manifest arguments
    NX_CHECK(plan.options.settings_snapshot_dir.empty());
    NX_CHECK(plan.options.app_id.text().empty());
    NX_CHECK(std::find(plan.command.begin(), plan.command.end(), "--settings") ==
             plan.command.end());
    NX_CHECK(std::find(plan.command.begin(), plan.command.end(), "--app-id") == plan.command.end());
    NX_CHECK(std::find(plan.command.begin(), plan.command.end(), "--app-name") ==
             plan.command.end());
    NX_CHECK(std::find(plan.command.begin(), plan.command.end(), "explicit-arg") !=
             plan.command.end());

    exec::ExecutionManager rootfg_manager;
    NX_CHECK(
        rootfg_manager.start(plan.identity, "recd", plan.command, 0, plan.options).has_value());
    NX_CHECK(wait_until([&] { return file_exists(plan.artifact_dir + "/stdout.log"); }, 5000));
    NX_CHECK(wait_until(
        [&] {
            return file_exists(plan.identity.instance_dir + "/exit.json") &&
                   contains(read_text(plan.artifact_dir + "/stdout.log"), "CUSTOM=visible");
        },
        5000));
    const std::string rootfg_output = read_text(plan.artifact_dir + "/stdout.log");
    // @scenario exec/app-suite#RootFG daemon rejects nothing due to EM flags
    NX_CHECK(contains(rootfg_output, "explicit-arg"));
    NX_CHECK(!contains(rootfg_output, "--settings"));
    NX_CHECK(!contains(rootfg_output, "--app-id"));
    NX_CHECK(!contains(rootfg_output, "--app-name"));
    NX_CHECK(contains(rootfg_output, "CUSTOM=visible"));
    NX_CHECK(!file_exists(root + "/recd/1/settings/logging.json"));
    remove_tree(root);
    remove_tree(artifacts);

    // --- A regular application still receives the snapshot path and flags.
    {
        const std::string reg_root = unique_dir("regular_launch");
        const std::string reg_artifacts = unique_dir("regular_launch_artifacts");
        exec::SuiteManifest regular_manifest = base_manifest(reg_root, reg_artifacts);
        exec::AppSpec regular =
            app_spec("worker", "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Not_impact);
        regular.app_id = "WRKR";
        regular_manifest.apps.push_back(regular);
        const exec::detail::SuiteLaunchPlan regular_plan = exec::detail::resolve_suite_launch(
            regular_manifest, regular, first_config(regular), 1U, reg_root + "/worker/1");
        // @scenario exec/app-suite#Regular application still receives the snapshot path
        NX_CHECK(regular_plan.options.settings_snapshot_dir == reg_root + "/worker/1/settings");
        NX_CHECK(regular_plan.options.app_id.text() == "WRKR");
        remove_tree(reg_root);
        remove_tree(reg_artifacts);
    }

    // --- RootFG Startup fails when the bound foundation process never reports.
#if defined(NEXIGEN_TEST_HAS_COM)
    exec::install_control_host_factory();
    {
        const std::string fail_root = unique_dir("rootfg_fail");
        const std::string fail_artifacts = unique_dir("rootfg_fail_artifacts");
        const std::string marker = fail_root + "/worker.started";
        exec::SuiteManifest fail_manifest = base_manifest(fail_root, fail_artifacts);
        exec::FunctionGroupConfig root_fg;
        root_fg.name = "RootFG";
        root_fg.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
        root_fg.initial_state = "Startup";
        fail_manifest.function_groups.push_back(root_fg);
        exec::AppSpec bound =
            app_spec("recd", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
        bound.function_group = "RootFG";
        bound.reporting = true;
        first_config(bound).state = "Startup";
        first_config(bound).startup_timeout_ms = 60;
        first_config(bound).restart_attempts = 0;
        first_config(bound).args = {"-c", "exec sleep 60"};
        fail_manifest.apps.push_back(bound);
        exec::AppSpec worker =
            app_spec("worker", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
        first_config(worker).args = {"-c", "echo started > " + marker + "; exec sleep 60"};
        fail_manifest.apps.push_back(worker);

        std::string fail_suite_dir;
        NX_CHECK(exec::start_suite(fail_manifest, fail_suite_dir).has_value());
        if (file_exists(fail_suite_dir + "/suite.json")) {
            // @scenario exec/root-function-group#Unready foundation blocks Startup
            NX_CHECK(wait_until(
                [&] {
                    const exec::SuiteStatus status = read_status(fail_suite_dir);
                    return status.state == exec::SuiteState::Degraded &&
                           find_app(status, "worker").state !=
                               nexigen::contracts::AppState::Running;
                },
                5000));
            NX_CHECK(find_app(read_status(fail_suite_dir), "worker").state !=
                     nexigen::contracts::AppState::Running);
            NX_CHECK(!file_exists(marker));
            NX_CHECK(exec::stop_suite(fail_suite_dir, 1).has_value());
        }
        remove_tree(fail_root);
        remove_tree(fail_artifacts);
    }
    exec::set_control_host_factory(nullptr);
#endif
}

void test_rootfg_startup_does_not_auto_start_groups() {
#if defined(NEXIGEN_TEST_HAS_COM)
    exec::install_control_host_factory();
    const std::string root = unique_dir("rootfg_only_startup");
    const std::string artifacts = unique_dir("rootfg_only_startup_artifacts");
    const std::string marker = root + "/worker.started";
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    exec::FunctionGroupConfig root_group;
    root_group.name = "RootFG";
    root_group.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
    root_group.initial_state = "Startup";
    manifest.function_groups.push_back(root_group);
    exec::AppSpec platform =
        app_spec("platform", "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Not_impact);
    platform.function_group = "RootFG";
    platform.type = exec::ProcessType::Oneshot;
    platform.reporting = false;
    first_config(platform).state = "Startup";
    manifest.apps.push_back(platform);
    exec::AppSpec worker =
        app_spec("worker", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(worker).args = {"-c", "echo started > " + marker + "; exec sleep 60"};
    manifest.apps.push_back(worker);

    std::string suite_dir;
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    if (file_exists(suite_dir + "/suite.json")) {
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        // @scenario exec/root-function-group#Suite start does not auto-start application groups
        // @scenario exec/app-suite#Application groups stay Off during RootFG Startup
        NX_CHECK(!file_exists(marker));
        const exec::SuiteStatus status = read_status(suite_dir);
        NX_CHECK(find_app(status, "worker").state != nexigen::contracts::AppState::Running);
        NX_CHECK(exec::stop_suite(suite_dir, 1).has_value());
    }
    remove_tree(root);
    remove_tree(artifacts);
    exec::set_control_host_factory(nullptr);
#endif
}

int main() {
    run_suite("control_host_factory", test_control_host_factory_slot);
    run_suite("machinefg_validation", test_root_function_group_validation);
    run_suite("process_lifecycle", test_process_lifecycle_serialization);
    run_suite("platform_controls_serialization", test_platform_controls_serialization);
    run_suite("platform_controls_validation", test_platform_controls_validation);
    run_suite("deterministic_client", test_deterministic_client);
    run_suite("arxml_manifest", test_arxml_manifest);
    run_suite("machine_manifest", test_machine_manifest);
    run_suite("enums_serialization", test_enums_and_serialization);
    run_suite("manifest_validation", test_manifest_validation);
    run_suite("time_base_gate", test_time_base_gate);
    run_suite("time_base_dependency_order", test_time_base_dependency_orders_start);
    run_suite("time_base_retry_hold", test_time_base_retry_hold);
    run_suite("manifest_digest", test_manifest_digest);
    run_suite("settings_digests", test_settings_digests);
    run_suite("app_credentials", test_app_credentials);
    run_suite("cgroup_budgets", test_cgroup_budgets);
    run_suite("host_capacity", test_host_capacity);
    run_suite("admission_control", test_admission_control);
    run_suite("start_status_stop", test_start_status_stop);
    run_suite("initial_state", test_initial_state_selection);
    run_suite("suite_edge_paths", test_suite_edge_paths);
    run_suite("relative_manifest", test_relative_manifest_path);
    run_suite("env_affinity_level", test_env_affinity_and_log_level);
    run_suite("settings_precedence", test_settings_precedence);
    run_suite("launch_settings_resolution", test_launch_settings_path_resolution);
    run_suite("suite_settings_snapshot", test_suite_settings_snapshot_contract);
    run_suite("launch_argv_settings", test_launch_argv_settings_snapshot);
    run_suite("snapshot_em_env_isolation", test_snapshot_isolated_from_em_environment);
    run_suite("not_impact_retries", test_not_impact_retries_new_attempts);
    run_suite("failure_restarts_suite", test_failure_impact_restarts_suite);
    run_suite("clean_exit_is_final", test_clean_exit_is_final);
    run_suite("daemon_exit_unexpected", test_daemon_exit_is_unexpected);
    run_suite("execution_state_tracker", test_execution_state_tracker);
    run_suite("unrecoverable_state", test_unrecoverable_state);
    run_suite("execution_manager_logging_affinity", test_execution_manager_logging_and_affinity);
    run_suite("invalid_affinity", test_invalid_affinity_nonfatal);
    run_suite("required_affinity_failure", test_required_affinity_failure);
    run_suite("setup_failure", test_setup_failure);
    run_suite("forced_stop", test_forced_stop);
    run_suite("state_write_warning_logs", test_state_write_warning_logs);
    run_suite("runtime_log_failure_continues", test_runtime_log_failure_continues);
    run_suite("log_writer_boundary", test_execution_manager_log_writer_boundary);
    run_suite("application_tick_purity", test_application_tick_purity);
    run_suite("manifest_schema_contract", test_manifest_schema_contract);
    run_suite("cpu_above_63", test_cpu_above_63_validation);
    run_suite("suite_metadata_directory", test_suite_metadata_directory);
    run_suite("delayed_retry", test_abnormal_exit_delayed_retry);
    run_suite("shared_restart_artifacts", test_shared_suite_restart_artifacts);
    run_suite("degrade_impact_policy", test_degrade_impact_policy);
    run_suite("arguments_passed_exactly", test_arguments_passed_exactly);
    run_suite("idle_timeout_application", test_idle_timeout_application);
    run_suite("effective_log_level", test_effective_log_level_scenarios);
    run_suite("attempt2_settings_paths", test_attempt_settings_paths_for_attempt2);
    run_suite("suite_status_merge", test_suite_status_merge_and_live);
    run_suite("settings_digest_launch", test_settings_digest_launch);
    run_suite("application_settings_failures", test_application_settings_failures);
    run_suite("identifier_reuse", test_identifier_reuse_across_suites);
    run_suite("suite_serialization_contract", test_suite_serialization_contract);
    run_suite("rootfg_launch_and_startup_gate", test_rootfg_launch_and_startup_gate);
    run_suite("rootfg_startup_no_auto_start", test_rootfg_startup_does_not_auto_start_groups);

    // @scenario exec/app-suite#Existing app-suite tests pass unchanged
    NX_CHECK(g_failures == 0);
    std::printf("total: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
