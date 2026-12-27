// Shared declarations and helpers for the split app-suite test translation units.
#pragma once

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
#include "../support/schema_example.hpp"

#include "../support/test_temp.hpp"

#include <nexigen/core/integrity/sha256.hpp>
#include <nexigen/app/stop_reason.hpp>
#include <nexigen/chrono/time_base_host_domain.hpp>
#include <nexigen/chrono/time_base_status.hpp>
#include <nexigen/chrono/time_base_access.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/exec/state/detail/time_base_gate.hpp>
#include <nexigen/exec/resource/host_capacity.hpp>
#include <nexigen/exec/resource/cgroup_budget.hpp>
#include <nexigen/exec/resource/host_capacity.hpp>
#include <nexigen/core/result.hpp>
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
#include <nexigen/exec/control/control_host.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/state/execution_state_tracker.hpp>
#include <nexigen/exec/process/exit_metadata.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/instance/instance_settings.hpp>
#include <nexigen/exec/resource/resource_metadata.hpp>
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
using nexigen::test_support::load_schema_example;
using nexigen::test_support::schema_shape_matches;

extern int g_checks;
extern int g_failures;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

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

template <class Predicate> inline bool wait_until(Predicate predicate, int timeout_ms) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    while (std::chrono::steady_clock::now() < deadline) {
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return predicate();
}

void run_suite(const char* name, void (*body)());
[[nodiscard]] nexigen::runtime::CpuSet invalid_cpu_set();
std::string unique_dir(std::string_view tag);
void remove_tree(const std::string& path);
bool file_exists(const std::string& path);
std::string read_text(const std::string& path);
bool contains(std::string_view text, std::string_view needle);
bool all_lines_are_json_objects(std::string_view text);
bool cpu_is_set(int cpu, const cpu_set_t& mask);
int first_allowed_cpu();
bool failed_with(const core::Status& result, core::ErrorCode expected);
exec::StateDependentStartupConfig& first_config(exec::AppSpec& spec);
exec::AppSpec app_spec(std::string app_name, std::string instance, std::string command,
                       exec::ImpactOnAppSuiteOperability impact);
void ensure_test_recorder(exec::SuiteManifest& manifest);
bool is_test_recorder_name(std::string_view name);
core::Status validate_suite_manifest_with_recorder(exec::SuiteManifest manifest);
core::Status start_suite_with_recorder(exec::SuiteManifest manifest, std::string& suite_dir);
exec::SuiteManifest base_manifest(const std::string& root, const std::string& artifacts);
exec::SuiteManifest two_app_manifest(const std::string& root, const std::string& artifacts);
bool write_manifest(const std::string& path, const exec::SuiteManifest& manifest);
exec::SuiteStatus read_status(const std::string& suite_dir);
exec::SuiteMetadata read_metadata(const std::string& suite_dir);
exec::SuiteAppStatus find_app(const exec::SuiteStatus& status, std::string_view app_name);

void test_enums_and_serialization();
void test_manifest_validation();
void test_manifest_run_id_contract();
void test_manifest_digest();
void test_settings_digests();
void test_app_credentials();
void test_cgroup_budgets();
exec::ResourceGroupConfig cpu_budget(std::string name, std::uint64_t quota_us,
                                     std::uint64_t period_us);
exec::ResourceGroupConfig pinned_cpu_budget(std::string name, std::uint64_t quota_us,
                                            std::uint64_t period_us, std::uint32_t cpu);
void test_host_capacity();
void test_admission_control();
void check_attempt_settings_documents(const exec::SuiteAppStatus& app);
void check_background_cpu_application_settings(const exec::SuiteAppStatus& app, int background_cpu);
void check_suite_exit_document(const std::string& suite_dir);
void test_start_status_stop();
void test_initial_state_selection();
void test_suite_edge_paths();
void test_relative_manifest_path();
void test_env_affinity_and_log_level();
void test_settings_precedence();
void test_not_impact_retries_new_attempts();
void test_failure_impact_restarts_suite();
void test_clean_exit_is_final();
void test_daemon_exit_is_unexpected();
void test_execution_state_tracker();
void test_unrecoverable_state();
void test_execution_manager_logging_and_affinity();
void test_required_affinity_failure();
void test_invalid_affinity_nonfatal();
void test_setup_failure();
void test_forced_stop();
void test_root_function_group_validation();
void test_process_lifecycle_serialization();
void test_platform_controls_serialization();
void test_platform_controls_validation();
void test_deterministic_client();
void test_arxml_manifest();
void test_machine_manifest();
[[nodiscard]] std::unique_ptr<exec::ControlHost> dummy_control_factory(const exec::SuiteManifest&,
                                                                       const app::RunIdentity&);
void test_control_host_factory_slot();
void test_time_base_dependency_orders_start();
void test_time_base_retry_hold();
void test_manifest_schema_contract();
void test_cpu_above_63_validation();
void test_suite_metadata_directory();
void test_abnormal_exit_delayed_retry();
[[nodiscard]] bool both_apps_running(const std::string& suite_dir);
[[nodiscard]] bool restart_state_matches(const std::string& suite_dir, std::uint32_t restarts_used,
                                         std::uint32_t attempt);
[[nodiscard]] bool suite_failed_with_exit(const std::string& suite_dir);
void check_shared_restart_attempt_files(const std::string& artifacts, const std::string& suite_id);
void write_gate_file(const std::string& path);
void test_shared_suite_restart_artifacts();
void test_degrade_impact_policy();
void test_arguments_passed_exactly();
void test_effective_log_level_scenarios();
void test_idle_timeout_application();
void test_attempt_settings_paths_for_attempt2();
void test_suite_status_merge_and_live();
void test_settings_digest_launch();
void test_application_settings_failures();
void test_identifier_reuse_across_suites();
void test_suite_serialization_contract();
void test_launch_settings_path_resolution();
void test_suite_settings_snapshot_contract();
void test_launch_argv_settings_snapshot();
void test_snapshot_isolated_from_em_environment();
void test_time_base_gate();
void test_state_write_warning_logs();
void test_runtime_log_failure_continues();
void test_execution_manager_log_writer_boundary();
void test_application_tick_purity();
void test_rootfg_launch_and_startup_gate();
void test_rootfg_startup_does_not_auto_start_groups();
void test_rootfg_background_env_export();
