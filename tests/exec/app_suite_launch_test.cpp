// nexigen::exec suite tests — split test translation unit.
#include "app_suite_test_support.hpp"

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

    // Launch-time derivation trims trailing '/' from the run directory.
    const std::string trailing_root = unique_dir("launch_trailing");
    const app::RunIdentity trailing_identity{"run-trailing", trailing_root + "/", "1", {}};
    exec::ExecutionManager trailing_manager;
    const std::vector<std::string> trailing_command{"/bin/true"};
    NX_CHECK(trailing_manager.start(trailing_identity, "trail", trailing_command, 0).has_value());
    const std::string trailing_instance = trailing_root + "/trail/1";
    NX_CHECK(wait_until([&] { return file_exists(trailing_instance + "/exit.json"); }, 5000));
    const auto trailing_resource = exec::read_json_file(trailing_instance + "/resource.json");
    NX_CHECK(trailing_resource.has_value());
    if (trailing_resource) {
        NX_CHECK((*trailing_resource)["instance_dir"].get<std::string>() == trailing_instance);
    }
    remove_tree(trailing_root);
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
        nlohmann::json supervision{{"checkpoint_service", "Nexigen/run-1/PHM/SourceCP"},
                                   {"function_group", "SourceGroup"},
                                   {"claim",
                                    {{"channel", "Nexigen/run-1/PHM/SourceClaim"},
                                     {"event", "Nexigen/run-1/PHM/SourceClaimEvent"},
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
        NX_CHECK((*supervision)["checkpoint_service"] == "Nexigen/run-1/PHM/SourceCP");
        NX_CHECK((*supervision)["claim"]["channel"] == "Nexigen/run-1/PHM/SourceClaim");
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
        NX_CHECK((*source_supervision)["checkpoint_service"] == "Nexigen/run-1/PHM/SourceCP");
    }
    NX_CHECK(manager.stop(source_instance, 2).has_value());

    // An out-of-scope supervision snapshot override fails before launch.
    {
        nlohmann::json invalid_supervision{{"checkpoint_service", "Nexigen/PHM/SourceCP"},
                                           {"function_group", "SourceGroup"}};
        NX_CHECK(
            exec::write_json_file(settings + "/supervision.json", invalid_supervision).has_value());
        const std::string rejected_instance = root + "/rejected_app/1";
        const exec::detail::SuiteLaunchPlan rejected_plan = exec::detail::resolve_suite_launch(
            manifest, spec, spec.startup_configs.front(), 1U, rejected_instance);
        const core::Status started = manager.start(rejected_plan.identity, "rejected_app",
                                                   rejected_plan.command, 0, rejected_plan.options);
        NX_CHECK(!started.has_value() && started.error() == core::ErrorCode::InvalidArgument);
    }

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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
        NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
        NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
        NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
        NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
    const std::array<std::string_view, 4> forbidden_sampling{
        "cpu.stat", "read_cpu_stat", "ExecutionTimeMonitor", "execution_time_monitor"};
    bool clean = true;
    bool logging_clean = true;
    bool sampling_clean = true;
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
        for (const std::string_view token : forbidden_sampling) {
            if (text.find(token) != std::string::npos) {
                sampling_clean = false;
            }
        }
    }
    // @scenario exec/app-suite#No supervision work on application hot paths
    // @scenario exec/process-supervision#Supervision APIs are not called from application ticks
    NX_CHECK(clean);
    // @scenario exec/logging#Application hot paths are untouched
    NX_CHECK(logging_clean);
    // @scenario exec/execution-time-supervision#Sampling runs only on the supervisor tick
    NX_CHECK(sampling_clean);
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
                               "printf 'CUSTOM=%s\\n' \"$CUSTOM_ENV\"; "
                               "printf 'RUN_ID=%s\\n' \"$NEXIGEN_RUN_ID\"; exit 0",
                               "sh", "explicit-arg"};
    first_config(recd).env = {{"CUSTOM_ENV", "visible"}};
    manifest.apps.push_back(recd);
    manifest.recorder.process = "recd";

    const exec::detail::SuiteLaunchPlan plan = exec::detail::resolve_suite_launch(
        manifest, recd, first_config(recd), 1U, root + "/recd/1");
    // @scenario exec/app-suite#RootFG daemon receives only its manifest arguments
    NX_CHECK(plan.options.settings_snapshot_dir.empty());
    NX_CHECK(plan.options.app_id.text().empty());
    NX_CHECK(std::find(plan.command.begin(), plan.command.end(), "--settings") ==
             plan.command.end());
    NX_CHECK(std::find(plan.command.begin(), plan.command.end(), "--app-id") != plan.command.end());
    NX_CHECK(std::find(plan.command.begin(), plan.command.end(), "--config") != plan.command.end());
    NX_CHECK(std::find(plan.command.begin(), plan.command.end(), "--telemetry-settings") ==
             plan.command.end());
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
    // @scenario exec/app-suite#RootFG children receive the run scope
    NX_CHECK(contains(rootfg_output, "RUN_ID=run-1"));
    NX_CHECK(!contains(rootfg_output, "--settings"));
    NX_CHECK(contains(rootfg_output, "--app-id"));
    NX_CHECK(contains(rootfg_output, "--config"));
    NX_CHECK(!contains(rootfg_output, "--telemetry-settings"));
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
        exec::AppSpec recorder =
            app_spec("recorder", "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Not_impact);
        recorder.function_group = "RootFG";
        recorder.reporting = false;
        recorder.type = exec::ProcessType::Oneshot;
        first_config(recorder).state = "Startup";
        fail_manifest.apps.push_back(recorder);
        fail_manifest.recorder.process = "recorder";
        exec::AppSpec worker =
            app_spec("worker", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
        first_config(worker).args = {"-c", "echo started > " + marker + "; exec sleep 60"};
        fail_manifest.apps.push_back(worker);

        std::string fail_suite_dir;
        NX_CHECK(start_suite_with_recorder(fail_manifest, fail_suite_dir).has_value());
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
    exec::AppSpec recorder =
        app_spec("suite_recorder", "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Not_impact);
    recorder.function_group = "RootFG";
    recorder.reporting = false;
    recorder.type = exec::ProcessType::Oneshot;
    first_config(recorder).state = "Startup";
    manifest.apps.push_back(recorder);
    manifest.recorder.process = "suite_recorder";
    exec::AppSpec worker =
        app_spec("worker", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
    first_config(worker).args = {"-c", "echo started > " + marker + "; exec sleep 60"};
    manifest.apps.push_back(worker);

    std::string suite_dir;
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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

void test_rootfg_background_env_export() {
    const auto run_case = [](std::string_view tag, bool rootfg, std::uint64_t suite_mask,
                             std::uint64_t app_mask, std::uint64_t cpus_mask,
                             std::optional<std::string> manifest_env,
                             std::optional<std::string> inherited_env) -> std::string {
        ScopedEnv inherited("NEXIGEN_BACKGROUND_CPUS");
        if (inherited_env.has_value()) {
            inherited.set(*inherited_env);
        } else {
            inherited.clear();
        }
        const std::string root = unique_dir(tag);
        const std::string artifacts = unique_dir(std::string(tag) + "_artifacts");
        exec::SuiteManifest manifest = base_manifest(root, artifacts);
        if (rootfg) {
            exec::FunctionGroupConfig root_group{};
            root_group.name = "RootFG";
            root_group.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
            root_group.initial_state = "Startup";
            manifest.function_groups.push_back(root_group);
        }
        manifest.background_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(suite_mask);
        exec::AppSpec app =
            app_spec("envapp", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact);
        app.app_id = "ENVAPP";
        app.function_group = rootfg ? "RootFG" : "default";
        app.cpus = nexigen::runtime::CpuSet::from_core_mask(cpus_mask);
        app.background_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(app_mask);
        first_config(app).args = {"-c", "printf '%s' \"${NEXIGEN_BACKGROUND_CPUS-unset}\""};
        if (manifest_env.has_value()) {
            first_config(app).env = {{"NEXIGEN_BACKGROUND_CPUS", *manifest_env}};
        }
        manifest.apps.push_back(app);
        const std::string instance_dir = root + "/envapp/1";
        const exec::detail::SuiteLaunchPlan plan =
            exec::detail::resolve_suite_launch(manifest, app, first_config(app), 1U, instance_dir);
        exec::ExecutionManager manager;
        NX_CHECK(manager.start(plan.identity, "envapp", plan.command, 0, plan.options).has_value());
        NX_CHECK(wait_until([&] { return file_exists(instance_dir + "/exit.json"); }, 5000));
        const std::string output = read_text(plan.artifact_dir + "/stdout.log");
        remove_tree(root);
        remove_tree(artifacts);
        return output;
    };

    // @scenario exec/app-suite#Per-application background override wins
    NX_CHECK(run_case("bg_app_override", true, 0b10ULL, 0b101ULL, 0b111ULL, std::string{"[9]"},
                      std::nullopt) == "[0,2]");
    // @scenario exec/app-suite#Suite background pool is inherited
    NX_CHECK(run_case("bg_suite_fallback", true, 0b1100ULL, 0b0ULL, 0b11100ULL, std::nullopt,
                      std::nullopt) == "[2,3]");
    // @scenario exec/app-suite#Empty background pool leaves the variable absent
    NX_CHECK(run_case("bg_empty_unset", true, 0b0ULL, 0b0ULL, 0b11ULL, std::string{"[8]"},
                      std::string{"[9]"}) == "unset");
    // @scenario exec/app-suite#RootFG environment value overrides manifest env
    NX_CHECK(run_case("bg_override_manifest", true, 0b110ULL, 0b0ULL, 0b1110ULL, std::string{"[9]"},
                      std::string{"[9]"}) == "[1,2]");
    // @scenario exec/app-suite#Non-RootFG and RT-priority behavior is unchanged
    NX_CHECK(run_case("bg_non_rootfg_manifest", false, 0b110ULL, 0b0ULL, 0b1110ULL,
                      std::string{"[7]"}, std::string{"[9]"}) == "[7]");
    NX_CHECK(run_case("bg_non_rootfg_inherited", false, 0b0ULL, 0b0ULL, 0b11ULL, std::nullopt,
                      std::string{"[9]"}) == "[9]");
}

// @scenario exec/app-suite#Chronod receives the resolved segment
// @scenario exec/app-suite#Generated recd.json is passed via --config
// @scenario exec/app-suite#Other applications receive no segment flag
// @scenario exec/app-suite#Recorder is launched first without gating others
// @scenario exec/app-suite#RootFG daemons accept identity and profile flags
// @scenario exec/app-suite#RootFG receives no app snapshot
