// nexigen::exec suite tests — entry point, helpers, and split-TU support.
#include "app_suite_test_support.hpp"

int g_checks = 0;
int g_failures = 0;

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

bool is_test_recorder_name(std::string_view name) {
    return name.rfind("test_recorder", 0) == 0;
}

void ensure_test_recorder(exec::SuiteManifest& manifest) {
    if (!manifest.recorder.process.empty() || manifest.apps.empty()) {
        return;
    }
    bool has_root = false;
    for (const exec::FunctionGroupConfig& group : manifest.function_groups) {
        if (exec::is_root_function_group(group.name)) {
            has_root = true;
            break;
        }
    }
    if (!has_root) {
        exec::FunctionGroupConfig root_group{};
        root_group.name = "RootFG";
        root_group.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
        root_group.initial_state = "Startup";
        manifest.function_groups.push_back(std::move(root_group));
    }
    std::string name = "test_recorder";
    const auto used = [&](std::string_view candidate) {
        for (const exec::AppSpec& app : manifest.apps) {
            if (app.app == candidate) {
                return true;
            }
        }
        return false;
    };
    for (int suffix = 0; used(name); ++suffix) {
        name = "test_recorder" + std::to_string(suffix);
    }
    exec::AppSpec recorder =
        app_spec(name, "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Not_impact);
    recorder.function_group = "RootFG";
    recorder.reporting = false;
    recorder.type = exec::ProcessType::Oneshot;
    if (manifest.trusted_platform.require_executable_digest) {
        recorder.executable_digest = std::string(64, 'a');
    }
    first_config(recorder).state = "Startup";
    manifest.apps.push_back(std::move(recorder));
    manifest.recorder.process = std::move(name);
}

core::Status validate_suite_manifest_with_recorder(exec::SuiteManifest manifest) {
    ensure_test_recorder(manifest);
    return exec::validate_suite_manifest(manifest);
}

core::Status start_suite_with_recorder(exec::SuiteManifest manifest, std::string& suite_dir) {
    ensure_test_recorder(manifest);
    return exec::start_suite(manifest, suite_dir);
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
    exec::SuiteManifest copy = manifest;
    ensure_test_recorder(copy);
    nlohmann::json document;
    exec::to_json(document, copy);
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
    run_suite("manifest_run_id", test_manifest_run_id_contract);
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
    run_suite("rootfg_background_env", test_rootfg_background_env_export);

    // @scenario exec/app-suite#Existing app-suite tests pass unchanged
    NX_CHECK(g_failures == 0);
    std::printf("total: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
