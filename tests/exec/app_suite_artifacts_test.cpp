// nexigen::exec suite tests — split test translation unit.
#include "app_suite_test_support.hpp"
#include <nexigen/app/telemetry_layout.hpp>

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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
    NX_CHECK(start_suite_with_recorder(plain_manifest, plain_dir).has_value());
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }
    // @scenario exec/app-suite#Matching settings start the suite
    const exec::SuiteStatus status = read_status(suite_dir);
    NX_CHECK(status.state == exec::SuiteState::Running);
    NX_CHECK(status.apps.size() == 3U);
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
    NX_CHECK(!start_suite_with_recorder(bad_manifest, bad_suite_dir).has_value());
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
    NX_CHECK(start_suite_with_recorder(unread_manifest, unread_suite_dir).has_value());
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
    NX_CHECK(start_suite_with_recorder(invalid_manifest, invalid_suite_dir).has_value());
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
    manifest_a.run_id = "run-a";
    exec::AppSpec alpha =
        app_spec("alpha", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    alpha.app_id = "CN_LOOP_1";
    first_config(alpha).args = {"-c", "exec sleep 60"};
    manifest_a.apps.push_back(alpha);
    exec::SuiteManifest manifest_b = base_manifest(root_b, artifacts_b);
    manifest_b.suite_id = "suite-b";
    manifest_b.run_id = "run-b";
    exec::AppSpec beta =
        app_spec("beta", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    beta.app_id = "CN_LOOP_1";
    first_config(beta).args = {"-c", "exec sleep 60"};
    manifest_b.apps.push_back(beta);

    std::string suite_a;
    NX_CHECK(start_suite_with_recorder(manifest_a, suite_a).has_value());
    std::string suite_b;
    NX_CHECK(start_suite_with_recorder(manifest_b, suite_b).has_value());
    if (file_exists(suite_a + "/suite.json") && file_exists(suite_b + "/suite.json")) {
        // @scenario exec/app-suite#Another suite may reuse the identifier
        NX_CHECK(read_status(suite_a).state == exec::SuiteState::Running);
        NX_CHECK(read_status(suite_b).state == exec::SuiteState::Running);
        // @scenario exec/app-suite#Reused identifiers keep distinct streams
        NX_CHECK(read_metadata(suite_a).run_id == "run-a");
        NX_CHECK(read_metadata(suite_b).run_id == "run-b");
        const std::string telemetry_a =
            manifest_a.artifacts_path + "/" + manifest_a.suite_id + "/telemetry/";
        const std::string telemetry_b =
            manifest_b.artifacts_path + "/" + manifest_b.suite_id + "/telemetry/";
        NX_CHECK(contains(read_text(telemetry_a + "logging.json"), "Nexigen/run-a/Log"));
        NX_CHECK(!contains(read_text(telemetry_a + "logging.json"), "Nexigen/run-b/"));
        NX_CHECK(contains(read_text(telemetry_a + "metrics.json"), "Nexigen/run-a/Metrics"));
        NX_CHECK(contains(read_text(telemetry_b + "logging.json"), "Nexigen/run-b/Log"));
        NX_CHECK(!contains(read_text(telemetry_b + "logging.json"), "Nexigen/run-a/"));
        NX_CHECK(contains(read_text(telemetry_b + "tracing.json"), "Nexigen/run-b/Tracing"));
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
