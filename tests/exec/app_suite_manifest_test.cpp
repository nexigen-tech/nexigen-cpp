// nexigen::exec suite tests — split test translation unit.
#include "app_suite_test_support.hpp"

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

    // @scenario exec/process-types#Process state vocabulary round-trips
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
    {
        const nlohmann::json golden = load_schema_example("suite-manifest/valid/minimal.json");
        NX_CHECK(!golden.is_discarded());
        NX_CHECK(schema_shape_matches(manifest_json, golden));
    }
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
    NX_CHECK(validate_suite_manifest_with_recorder(manifest).has_value());

    exec::SuiteManifest bad = manifest;
    bad.version = 2;
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.artifacts_path = "relative";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Duplicate application identity is rejected
    bad = manifest;
    bad.apps.push_back(bad.apps.front());
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Duplicate identifier is rejected
    // @scenario core/app-id#Duplicate identifiers in one manifest are rejected
    bad = manifest;
    bad.apps.front().app_id = "CN_LOOP_1";
    bad.apps.back().app_id = "CN_LOOP_1";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));
    // @scenario exec/app-suite#Duplicate identifiers fail suite validation
    std::string duplicate_id_dir;
    NX_CHECK(failed_with(start_suite_with_recorder(bad, duplicate_id_dir),
                         core::ErrorCode::InvalidArgument));
    NX_CHECK(duplicate_id_dir.empty());
    NX_CHECK(!file_exists(root + "/.suite"));

    // @scenario exec/app-suite#Identifier longer than sixteen bytes is rejected
    bad = manifest;
    bad.apps.front().app_id = "ABCDEFGHIJKLMNOPQ";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Identifier with forbidden characters is rejected
    bad = manifest;
    bad.apps.front().app_id = "CN.LOOP";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().app_id.clear();
    bad.apps.front().app = "APPLICATION_NAME_TOO_LONG";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    // Uniqueness is scoped to one suite: a second manifest may reuse the id.
    exec::SuiteManifest other =
        base_manifest(unique_dir("manifest-other"), unique_dir("manifest-other-artifacts"));
    exec::AppSpec other_app =
        app_spec("alpha", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Degrade);
    other_app.app_id = "CN_LOOP_1";
    other.apps.push_back(other_app);
    exec::SuiteManifest first = manifest;
    first.apps.front().app_id = "CN_LOOP_1";
    // @scenario core/app-id#Different suites may reuse an identifier
    NX_CHECK(validate_suite_manifest_with_recorder(first).has_value());
    NX_CHECK(validate_suite_manifest_with_recorder(other).has_value());

    // @scenario exec/app-suite#Unknown impact value is rejected
    bad = manifest;
    bad.apps.front().impact = std::bit_cast<exec::ImpactOnAppSuiteOperability>(
        static_cast<std::underlying_type_t<exec::ImpactOnAppSuiteOperability>>(0x7f));
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Invalid settings paths are rejected
    bad = manifest;
    bad.apps.front().settings_path = "/absolute/../escape";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().settings_path = "../escape";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#CPU index outside the online set is rejected
    bad = manifest;
    static_cast<void>(bad.apps.front().cpus.add(1023));
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    // Background core pool: inherited from the suite, overridable per app, and
    // required to stay inside the application's CPU set.
    exec::SuiteManifest pooled = manifest;
    // @scenario exec/app-suite#Background pool within the application CPUs is accepted
    pooled.apps.front().cpus = nexigen::runtime::CpuSet::from_core_mask(0b11ULL);
    pooled.background_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(0b01ULL);
    NX_CHECK(validate_suite_manifest_with_recorder(pooled).has_value());
    // @scenario exec/app-suite#Suite pool is inherited by every application
    NX_CHECK(exec::resolved_background_cpus(pooled, pooled.apps.front()) ==
             nexigen::runtime::CpuSet::from_core_mask(0b01ULL));

    // @scenario exec/app-suite#Background pool outside the application CPUs is rejected
    // @scenario exec/app-suite#Background pool outside application CPUs is rejected
    pooled.background_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(0b100ULL);
    NX_CHECK(failed_with(validate_suite_manifest_with_recorder(pooled),
                         core::ErrorCode::InvalidArgument));

    pooled.apps.front().background_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(0b10ULL);
    NX_CHECK(validate_suite_manifest_with_recorder(pooled).has_value());
    // @scenario exec/app-suite#Per-application override wins
    NX_CHECK(exec::resolved_background_cpus(pooled, pooled.apps.front()) ==
             nexigen::runtime::CpuSet::from_core_mask(0b10ULL));

    pooled.apps.front().background_cpu_affinity =
        nexigen::runtime::CpuSet::from_core_mask(0b100ULL);
    NX_CHECK(failed_with(validate_suite_manifest_with_recorder(pooled),
                         core::ErrorCode::InvalidArgument));

    pooled.apps.front().background_cpu_affinity = nexigen::runtime::CpuSet{};
    pooled.background_cpu_affinity = nexigen::runtime::CpuSet{};
    NX_CHECK(validate_suite_manifest_with_recorder(pooled).has_value());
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
    NX_CHECK(validate_suite_manifest_with_recorder(grouped).has_value());
    // @scenario exec/app-suite#Background pool is a subset of a resource-group CPU set
    NX_CHECK(exec::resolved_background_cpus(grouped, grouped.apps.front()) ==
             nexigen::runtime::CpuSet::from_core_mask(0b10ULL));
    grouped.background_cpu_affinity = nexigen::runtime::CpuSet::from_core_mask(0b100ULL);
    NX_CHECK(failed_with(validate_suite_manifest_with_recorder(grouped),
                         core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.execution_manager_control_thread.set_cpus(invalid_cpu_set());
    NX_CHECK(validate_suite_manifest_with_recorder(bad).has_value());
    bad = manifest;
    bad.execution_manager_logger_thread.set_cpus(invalid_cpu_set());
    NX_CHECK(validate_suite_manifest_with_recorder(bad).has_value());

    bad = manifest;
    bad.apps.clear();
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Unknown log level is rejected
    bad = manifest;
    bad.log_level =
        std::bit_cast<core::LogLevel>(static_cast<std::underlying_type_t<core::LogLevel>>(0x7f));
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Unsafe identity or relative run directory is rejected
    bad = manifest;
    bad.suite_id = "bad/id";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));
    bad = manifest;
    bad.run_dir = "relative/run";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.run_dir = std::string("/tmp/\0bad", 9);
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.settings_path = "relative";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.suite_restart_attempts = 1001;
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.suite_restart_delay_s = 86401;
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.resize(257, manifest.apps.front());
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().app = ".suite";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().command = std::string("a\0b", 3);
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).args = {std::string("a\0b", 3)};
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).env = {{"", "x"}};
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).env = {{"A=B", "x"}};
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).env = {{"A", std::string("x\0y", 3)}};
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().log_level =
        std::bit_cast<core::LogLevel>(static_cast<std::underlying_type_t<core::LogLevel>>(0x7f));
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).restart_attempts = 1001;
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().idle_timeout_s = 86401;
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).termination_timeout_ms = 86401000;
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().settings_path = "/absolute/../escape";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    static_cast<void>(bad.apps.front().cpus.add(1023));
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.run_dir = "/" + std::string(510, 'r');
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.artifacts_path = "/" + std::string(510, 'a');
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.artifacts_path = std::string("/tmp/\0bad", 9);
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.settings_path = std::string("/tmp/\0bad", 9);
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().instance = "bad/instance";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).restart_delay_s = 86401;
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).env = {{std::string("A\0B", 3), "x"}};
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.back()).env = {{"C", "d"}};
    NX_CHECK(validate_suite_manifest_with_recorder(bad).has_value());

    // @scenario exec/app-suite#Unknown initial state is rejected
    bad = manifest;
    bad.function_groups.front().initial_state = "Missing";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().function_group.clear();
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().function_group = "missing";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.front().startup_configs.clear();
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Off startup configuration is rejected
    bad = manifest;
    first_config(bad.apps.front()).state = "Off";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).state = "Missing";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Cross-group state is rejected
    bad = manifest;
    bad.function_groups.push_back({"other", {"Off", "Driving"}, "Driving"});
    first_config(bad.apps.front()).state = "Driving";
    // @scenario exec/function-group-state#Cross-group state is rejected
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Duplicate state is rejected
    bad = manifest;
    bad.apps.front().startup_configs.push_back(first_config(bad.apps.front()));
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).dependencies.push_back({"ghost", exec::ProcessState::Running});
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps.back().function_group = "other";
    bad.function_groups.push_back({"other", {"Off", "Running"}, "Running"});
    first_config(bad.apps.front()).dependencies.push_back({"beta", exec::ProcessState::Running});
    // @scenario exec/process-supervision#Cross-state dependency is rejected
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    first_config(bad.apps.front()).dependencies.push_back({"beta", exec::ProcessState::Running});
    first_config(bad.apps.back()).dependencies.push_back({"alpha", exec::ProcessState::Running});
    // @scenario exec/process-supervision#Mutual dependency is rejected
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    const std::string path = root + "/manifest.json";
    NX_CHECK(write_manifest(path, manifest));
    // @scenario exec/app-suite#JSON source is unchanged
    exec::SuiteManifest loaded{};
    NX_CHECK(exec::load_suite_manifest(path, loaded).has_value());
    NX_CHECK(loaded.manifest_path == path);
    NX_CHECK(loaded.apps.size() == 3U);

    // Time-base binding (change add-time-base-service): explicit process and
    // segment round-trip; an omitted segment defaults from the suite id.
    exec::SuiteManifest bound = manifest;
    bound.time_base_process = "alpha";
    bound.time_base_segment = "/nexigen-timebase-test";
    NX_CHECK(validate_suite_manifest_with_recorder(bound).has_value());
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
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Segment without a process is rejected
    bad = manifest;
    bad.time_base_segment = "/nexigen-timebase-test";
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Malformed segment is rejected
    for (const char* malformed : {"relative", "/two/slashes", ""}) {
        bad = bound;
        bad.time_base_segment = malformed;
        NX_CHECK(failed_with(validate_suite_manifest_with_recorder(bad),
                             core::ErrorCode::InvalidArgument));
    }
    bad = bound;
    bad.time_base_segment = "/" + std::string(255U, 's');
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    exec::SuiteManifest unbound = manifest;
    unbound.time_base_process.clear();
    unbound.time_base_segment.clear();
    // @scenario exec/app-suite#Absent binding disables the gate
    NX_CHECK(unbound.time_base_process.empty());
    NX_CHECK(unbound.time_base_segment.empty());
    NX_CHECK(validate_suite_manifest_with_recorder(unbound).has_value());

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

void test_manifest_run_id_contract() {
    const std::string root = unique_dir("run_id_contract");
    const std::string artifacts = unique_dir("run_id_contract_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.run_id = "run-42";
    manifest.apps.push_back(
        app_spec("app", "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Not_impact));
    NX_CHECK(validate_suite_manifest_with_recorder(manifest).has_value());

    // @scenario exec/app-suite#Manifest run id participates in conversion
    nlohmann::json document;
    exec::to_json(document, manifest);
    NX_CHECK(document["run_id"] == "run-42");
    exec::SuiteManifest decoded;
    exec::from_json(document, decoded);
    NX_CHECK(decoded.run_id == "run-42");
    NX_CHECK(decoded.to_string().find("run_id=run-42") != std::string::npos);
    NX_CHECK(std::format("{}", decoded).find("run-42") != std::string::npos);

    // @scenario exec/app-suite#Run id is mandatory in the schema
    nlohmann::json missing_run_id = document;
    missing_run_id.erase("run_id");
    exec::SuiteManifest missing;
    exec::from_json(missing_run_id, missing);
    NX_CHECK(failed_with(validate_suite_manifest_with_recorder(missing),
                         core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Missing or unsafe run id is rejected
    for (const std::string& invalid :
         {std::string{}, std::string("bad/id"), std::string("bad run"), std::string("a..b"),
          std::string(".."), std::string(129, 'r')}) {
        auto candidate = manifest;
        candidate.run_id = invalid;
        NX_CHECK(failed_with(validate_suite_manifest_with_recorder(candidate),
                             core::ErrorCode::InvalidArgument));
    }
    auto empty_run = manifest;
    empty_run.run_id.clear();
    std::string suite_dir;
    NX_CHECK(failed_with(start_suite_with_recorder(empty_run, suite_dir),
                         core::ErrorCode::InvalidArgument));
    NX_CHECK(suite_dir.empty());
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
    NX_CHECK(verified.apps.size() == 3U);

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
    NX_CHECK(validate_suite_manifest_with_recorder(manifest).has_value());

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
    NX_CHECK(!validate_suite_manifest_with_recorder(relative).has_value());

    exec::SuiteManifest bad_digest = two_app_manifest(root, artifacts);
    bad_digest.settings_digests.push_back(exec::SettingsDigest{settings_path, "not-a-digest"});
    NX_CHECK(!validate_suite_manifest_with_recorder(bad_digest).has_value());

    std::filesystem::remove_all(root, error);
    std::filesystem::remove_all(artifacts, error);
}

void test_app_credentials() {
    // @scenario tools/rootfg-daemon-runtime#RT daemon capability is opt-in
    // @scenario tools/rootfg-daemon-runtime#Non-root deployment grants RT through OS facilities
    const std::string root = unique_dir("credentials");
    const std::string artifacts = unique_dir("credentials_artifacts");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    exec::SuiteManifest manifest = two_app_manifest(root, artifacts);
    manifest.apps[0].uid = 1000U;
    manifest.apps[0].gid = 1000U;
    NX_CHECK(validate_suite_manifest_with_recorder(manifest).has_value());

    nlohmann::json document;
    exec::to_json(document, manifest);
    exec::SuiteManifest parsed{};
    exec::from_json(document, parsed);
    NX_CHECK(parsed.apps[0].uid.has_value() && *parsed.apps[0].uid == 1000U);
    NX_CHECK(parsed.apps[0].gid.has_value() && *parsed.apps[0].gid == 1000U);

    exec::SuiteManifest bad = manifest;
    bad.apps[0].uid = 0U;
    // @scenario exec/process-supervision#UID zero is rejected
    NX_CHECK(!validate_suite_manifest_with_recorder(bad).has_value());
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps[0].uid.reset();
    // @scenario exec/process-supervision#GID without UID is rejected
    NX_CHECK(!validate_suite_manifest_with_recorder(bad).has_value()); // gid without uid
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

    bad = manifest;
    bad.apps[0].gid = 0U;
    NX_CHECK(!validate_suite_manifest_with_recorder(bad).has_value());
    NX_CHECK(
        failed_with(validate_suite_manifest_with_recorder(bad), core::ErrorCode::InvalidArgument));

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
    NX_CHECK(!validate_suite_manifest_with_recorder(manifest).has_value());
    NX_CHECK(failed_with(validate_suite_manifest_with_recorder(manifest),
                         core::ErrorCode::InvalidArgument));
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
    // @scenario tools/rootfg-daemon-runtime#RootFG daemon receives suite limits before exec
    // @scenario tools/rootfg-daemon-runtime#CPU quota does not throttle RT placement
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
    NX_CHECK(validate_suite_manifest_with_recorder(manifest).has_value());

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

    // Accounting-only suites create leaves but write no limit files.
    exec::SuiteManifest plain = two_app_manifest(root, artifacts);
    plain.cgroup_root = root + "/cg-plain";
    NX_CHECK(exec::prepare_resource_groups(plain).has_value());
    for (const exec::AppSpec& entry : plain.apps) {
        const std::string leaf = exec::application_cgroup_path(plain, entry);
        NX_CHECK(!leaf.empty());
        NX_CHECK(std::filesystem::is_directory(leaf));
        NX_CHECK(!std::filesystem::exists(leaf + "/cpu.max"));
        NX_CHECK(!std::filesystem::exists(leaf + "/memory.max"));
    }

    // Validation: relative root and an out-of-range period.
    exec::SuiteManifest relative = manifest;
    relative.cgroup_root = "relative";
    // @scenario exec/resource-groups#A relative cgroup root is rejected
    NX_CHECK(!validate_suite_manifest_with_recorder(relative).has_value());
    exec::SuiteManifest short_period = manifest;
    short_period.resource_groups[0].cpu_period_us = 500U;
    // @scenario exec/resource-groups#A short CPU period is rejected
    NX_CHECK(!validate_suite_manifest_with_recorder(short_period).has_value());

    // A budgeted group name must fit the execution-time metric name; a
    // non-budgeted group keeps the old unrestricted length.
    exec::SuiteManifest long_name = two_app_manifest(root, artifacts);
    exec::ResourceGroupConfig long_group{};
    long_group.name = std::string(39U, 'a');
    long_group.cpu_quota_us = 50000U;
    long_name.resource_groups.push_back(long_group);
    // @scenario exec/resource-groups#A budgeted group name that cannot fit the metric is rejected
    NX_CHECK(validate_suite_manifest_with_recorder(long_name).has_value());
    long_name.resource_groups[0].name = std::string(40U, 'a');
    NX_CHECK(!validate_suite_manifest_with_recorder(long_name).has_value());
    long_name.resource_groups[0].cpu_quota_us = 0U;
    NX_CHECK(validate_suite_manifest_with_recorder(long_name).has_value());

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
    // @scenario exec/admission-control#A single budget within capacity is admitted
    NX_CHECK(exec::validate_admission(single, one_cpu).has_value());

    // Two full budgets cannot share one CPU.
    exec::SuiteManifest two_on_one = single;
    two_on_one.resource_groups.push_back(cpu_budget("two", 100000U, 100000U));
    // @scenario exec/admission-control#Two full budgets on one CPU are rejected
    NX_CHECK(failed_with(exec::validate_admission(two_on_one, one_cpu),
                         core::ErrorCode::InvalidArgument));

    // Disjoint pins use two CPUs.
    exec::SuiteManifest disjoint = empty;
    disjoint.resource_groups.push_back(pinned_cpu_budget("first", 100000U, 100000U, 0U));
    disjoint.resource_groups.push_back(pinned_cpu_budget("second", 100000U, 100000U, 1U));
    // @scenario exec/admission-control#Disjoint CPU pins are admitted
    NX_CHECK(exec::validate_admission(disjoint, two_cpus).has_value());

    // Overlapping pins over-subscribe one CPU even on a two-CPU machine.
    exec::SuiteManifest overlapping = empty;
    overlapping.resource_groups.push_back(pinned_cpu_budget("first", 100000U, 100000U, 0U));
    overlapping.resource_groups.push_back(pinned_cpu_budget("second", 100000U, 100000U, 0U));
    // @scenario exec/admission-control#Overlapping CPU pins are rejected
    NX_CHECK(failed_with(exec::validate_admission(overlapping, two_cpus),
                         core::ErrorCode::InvalidArgument));

    // An unpinned group is charged to every CPU, so it collides with a pin.
    exec::SuiteManifest unpinned_plus_pin = empty;
    unpinned_plus_pin.resource_groups.push_back(cpu_budget("anywhere", 100000U, 100000U));
    unpinned_plus_pin.resource_groups.push_back(pinned_cpu_budget("pinned", 100000U, 100000U, 1U));
    // @scenario exec/admission-control#An unpinned group is charged to every CPU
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
    // @scenario exec/admission-control#A memory budget within capacity is admitted
    NX_CHECK(exec::validate_admission(memory_fits, one_cpu).has_value());

    exec::SuiteManifest memory_over = memory_fits;
    memory_over.resource_groups[0].memory_max_mb = 4097U;
    // @scenario exec/admission-control#Memory budgets over capacity are rejected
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
    ensure_test_recorder(rejected);
    // @scenario exec/admission-control#Rejection starts nothing
    NX_CHECK(failed_with(exec::start_suite(rejected, suite_dir, one_cpu),
                         core::ErrorCode::InvalidArgument));
    NX_CHECK(suite_dir.empty());
    NX_CHECK(!file_exists(root + "/.suite"));
    NX_CHECK(!file_exists(root + "/alpha/1/resource.json"));
    NX_CHECK(!file_exists(root + "/beta/1/resource.json"));

    remove_tree(root);
    remove_tree(artifacts);
}
