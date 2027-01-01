// nexigen::exec suite tests — split test translation unit.
#include "app_suite_test_support.hpp"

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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }

    exec::SuiteStatus status = read_status(suite_dir);
    // @scenario exec/app-suite#Running suite reports every application
    NX_CHECK(status.state == exec::SuiteState::Running);
    NX_CHECK(status.apps.size() == 3);
    for (const exec::SuiteAppStatus& app : status.apps) {
        if (is_test_recorder_name(app.app)) {
            continue;
        }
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
    NX_CHECK(
        failed_with(start_suite_with_recorder(manifest, duplicate_dir), core::ErrorCode::Conflict));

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
        // @scenario exec/app-suite#COM-only snapshot is generated
        NX_CHECK((*logging_document).contains("sinks"));
        NX_CHECK((*logging_document)["sinks"].contains("com"));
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
            NX_CHECK((*settings_document)["sinks"].contains("com"));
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
        if (is_test_recorder_name(stopped_app.app)) {
            continue;
        }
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
    if (file_exists(suite_dir + "/suite.json")) {
        // @scenario exec/process-types#Daemon expected to stay up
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
    NX_CHECK(start_suite_with_recorder(off_manifest, off_dir).has_value());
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
    NX_CHECK(start_suite_with_recorder(manifest, started_dir).has_value());
    NX_CHECK(started_dir == stale_dir);
    NX_CHECK(exec::stop_suite(started_dir, 1).has_value());

    // A target below /proc cannot be created.
    exec::SuiteManifest denied = manifest;
    denied.run_dir =
        "/proc/nexigen_suite_denied_" + std::to_string(static_cast<long long>(::getpid()));
    std::string denied_dir;
    NX_CHECK(
        failed_with(start_suite_with_recorder(denied, denied_dir), core::ErrorCode::SystemError));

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
    NX_CHECK(start_suite_with_recorder(bad_log, bad_log_dir).has_value());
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
    NX_CHECK(start_suite_with_recorder(mixed_log, mixed_log_dir).has_value());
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
    NX_CHECK(
        failed_with(start_suite_with_recorder(blocked, blocked_out), core::ErrorCode::SystemError));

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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
        nlohmann::json document{{"checkpoint_service", "Nexigen/run-1/PHM/CustomCP"},
                                {"health_service", "Nexigen/run-1/PHM/CustomCP/health"},
                                {"function_group", "SourceGroup"},
                                {"trigger_service", "Nexigen/run-1/SM/CustomTrigger"},
                                {"claim",
                                 {{"channel", "Nexigen/run-1/PHM/CustomClaim"},
                                  {"event", "Nexigen/run-1/PHM/CustomClaimEvent"},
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
            NX_CHECK((*suite_default_supervision)["checkpoint_service"] ==
                     "Nexigen/run-1/PHM/CustomCP");
            NX_CHECK((*suite_default_supervision)["claim"]["channel"] ==
                     "Nexigen/run-1/PHM/CustomClaim");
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
        // @scenario exec/app-suite#COM-only attempt creates only process streams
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
    // @scenario exec/process-types#Manager enters Unrecoverable State
    NX_CHECK(find_app(status, "healthy").state == nexigen::contracts::AppState::Stopped);
    const std::string log_path = artifacts + "/" + manifest.suite_id + "/execution_manager.jsonl";
    NX_CHECK(wait_until([&] { return contains(read_text(log_path), "event=unrecoverable_state"); },
                        5000));
    // @scenario exec/logging#Whole-suite restart is recorded
    // @scenario exec/logging#Application exit is recorded
    // @scenario exec/process-types#Daemon dies mid-phase
    // @scenario exec/process-types#Non-zero exit is a failure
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }

    // @scenario exec/process-types#Oneshot exiting zero is success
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
    if (!file_exists(suite_dir + "/suite.json")) {
        remove_tree(root);
        remove_tree(artifacts);
        return;
    }

    // A daemon exiting 0 without a stop request is an unexpected
    // self-termination, not a normal exit.
    // @scenario exec/process-types#Daemon terminating before readiness is a failure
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
    // @scenario exec/subareas#Existing tracker behavior is unchanged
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

    // @scenario exec/process-types#All processes ready confirms the switch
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
    // @scenario exec/process-types#Reporting process lifecycle
    NX_CHECK(tracker.process_state("reporting_daemon") == exec::ProcessState::Starting);
    // @scenario exec/process-types#Daemon reports readiness before serving
    NX_CHECK(
        tracker.report_execution_state("reporting_daemon", nexigen::contracts::AppState::Running));
    NX_CHECK(tracker.process_state("reporting_daemon") == exec::ProcessState::Running);

    tracker.register_process("nonreporting_daemon", exec::ProcessType::Daemon, false);
    tracker.on_launch("nonreporting_daemon");
    // @scenario exec/process-types#Non-reporting daemon starts running
    NX_CHECK(tracker.process_state("nonreporting_daemon") == exec::ProcessState::Running);
    NX_CHECK(tracker.state("nonreporting_daemon") == nexigen::contracts::AppState::Running);
    NX_CHECK(!tracker.report_execution_state("nonreporting_daemon",
                                             nexigen::contracts::AppState::Running));
    // @scenario exec/process-types#Non-reporting process report is rejected
    NX_CHECK(tracker.process_state("nonreporting_daemon") == exec::ProcessState::Running);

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

    // Non-reporting lifecycle: Running after creation, then Terminating/Terminated.
    {
        exec::ExecutionStateTracker lifecycle;
        lifecycle.register_process("nonreporting_lifecycle", exec::ProcessType::Daemon, false);
        NX_CHECK(lifecycle.process_state("nonreporting_lifecycle") == exec::ProcessState::Idle);
        lifecycle.on_launch("nonreporting_lifecycle");
        // @scenario exec/process-types#Non-reporting process lifecycle
        NX_CHECK(lifecycle.process_state("nonreporting_lifecycle") == exec::ProcessState::Running);
        lifecycle.on_stop("nonreporting_lifecycle");
        NX_CHECK(lifecycle.process_state("nonreporting_lifecycle") ==
                 exec::ProcessState::Terminating);
        lifecycle.on_reaped("nonreporting_lifecycle");
        NX_CHECK(lifecycle.process_state("nonreporting_lifecycle") ==
                 exec::ProcessState::Terminated);
    }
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
        const core::Status started = start_suite_with_recorder(manifest, suite_dir);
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
