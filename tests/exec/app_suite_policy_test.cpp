// nexigen::exec suite tests — split test translation unit.
#include "app_suite_test_support.hpp"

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
    good.recorder.process = "platform_init";
    // @scenario exec/root-function-group#RootFG declares the mandatory vocabulary
    NX_CHECK(validate_suite_manifest_with_recorder(good).has_value());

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
    add_foundation_app("recorder", nullptr);
    foundation.recorder.process = "recorder";
    // @scenario exec/root-function-group#Foundation processes are RootFG applications
    NX_CHECK(validate_suite_manifest_with_recorder(foundation).has_value());

    exec::SuiteManifest missing = good;
    // @scenario exec/root-function-group#Missing RootFG state is rejected
    missing.function_groups.back().states = {"Off", "Startup", "Run", "Shutdown", "Restart"};
    NX_CHECK(failed_with(validate_suite_manifest_with_recorder(missing),
                         core::ErrorCode::InvalidArgument));

    exec::SuiteManifest bad_initial = good;
    // @scenario exec/root-function-group#Invalid RootFG initial state is rejected
    bad_initial.function_groups.back().initial_state = "Run";
    NX_CHECK(failed_with(validate_suite_manifest_with_recorder(bad_initial),
                         core::ErrorCode::InvalidArgument));

    exec::SuiteManifest legacy = base_manifest(root2, artifacts2);
    legacy.apps.push_back(
        app_spec("legacy_app", "1", "/bin/sh", exec::ImpactOnAppSuiteOperability::Not_impact));
    first_config(legacy.apps.front()).args = {"-c", "exec sleep 60"};
    // @scenario exec/app-suite#Existing manifest stays valid
    // @scenario exec/root-function-group#Suite without RootFG remains valid
    NX_CHECK(validate_suite_manifest_with_recorder(legacy).has_value());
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
    // @scenario exec/resource-groups#Resource group round-trips
    NX_CHECK(group.to_string().find("rt") != std::string::npos);
    nlohmann::json json;
    exec::to_json(json, group);
    exec::ResourceGroupConfig parsed;
    exec::from_json(json, parsed);
    NX_CHECK(parsed.name == "rt" && parsed.memory_limit_mb == 64);
    NX_CHECK(parsed.working_dir == group.working_dir);
    NX_CHECK(parsed.cpus.count() == 1U && parsed.cpus.contains(0U));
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
    NX_CHECK(validate_suite_manifest_with_recorder(manifest).has_value());

    // @scenario exec/app-suite#Duplicate resource group is rejected
    exec::SuiteManifest duplicate = manifest;
    duplicate.resource_groups.push_back(group);
    NX_CHECK(failed_with(validate_suite_manifest_with_recorder(duplicate),
                         core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Undeclared group reference is rejected
    exec::SuiteManifest missing = manifest;
    // @scenario exec/resource-groups#Unknown group is rejected
    missing.apps.front().resource_group = "missing";
    NX_CHECK(failed_with(validate_suite_manifest_with_recorder(missing),
                         core::ErrorCode::InvalidArgument));

    // @scenario exec/app-suite#Port mapping to an unknown group is rejected
    exec::SuiteManifest bad_mapping = manifest;
    bad_mapping.function_group_port_mapping.front().function_group = "missing";
    NX_CHECK(failed_with(validate_suite_manifest_with_recorder(bad_mapping),
                         core::ErrorCode::InvalidArgument));

    exec::SuiteManifest trusted = manifest;
    trusted.trusted_platform.require_executable_digest = true;
    trusted.apps.front().executable_digest = std::string(64, 'a');
    NX_CHECK(validate_suite_manifest_with_recorder(trusted).has_value());
    // @scenario exec/app-suite#Trusted policy rejects a relative command
    trusted.apps.front().command = "relative";
    NX_CHECK(failed_with(validate_suite_manifest_with_recorder(trusted),
                         core::ErrorCode::InvalidArgument));
}

void test_deterministic_client() {
    exec::DeterministicConfig config;
    config.cycle_period_ns = 1'000'000;
    config.seed = 42;
    // @scenario exec/deterministic-execution#Config round-trips
    NX_CHECK(config.to_string().find("42") != std::string::npos);
    NX_CHECK(std::format("{}", config) == config.to_string());
    nlohmann::json json;
    exec::to_json(json, config);
    exec::DeterministicConfig parsed;
    exec::from_json(json, parsed);
    NX_CHECK(parsed.cycle_period_ns == config.cycle_period_ns && parsed.seed == 42);

    exec::DeterministicClient first(config);
    exec::DeterministicClient second(config);
    // @scenario exec/deterministic-execution#Same seed yields the same sequence
    for (int i = 0; i < 5; ++i) {
        NX_CHECK(first.random_u64() == second.random_u64());
    }
    exec::DeterministicConfig other = config;
    other.seed = 43;
    exec::DeterministicClient divergent(other);
    // @scenario exec/deterministic-execution#Different seed diverges
    NX_CHECK(divergent.random_u64() != first.random_u64());

    NX_CHECK(first.cycle_index() == 0U);
    NX_CHECK(first.wait_for_next_cycle() == 1U);
    NX_CHECK(first.wait_for_next_cycle() == 2U);
    NX_CHECK(first.cycle_time_ns() > 0U);
    NX_CHECK(first.to_string().find("period_ns=1000000") != std::string::npos);
    NX_CHECK(first.to_string().find("seed=42") != std::string::npos);
    // @scenario exec/deterministic-execution#Client renders its cycle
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
           "    <FUNCTION-GROUP>\n"
           "      <NAME>RootFG</NAME>\n"
           "      <STATES><STATE>Off</STATE><STATE>Startup</STATE><STATE>Verify</STATE>\n"
           "        <STATE>Run</STATE><STATE>Shutdown</STATE><STATE>Restart</STATE></STATES>\n"
           "      <INITIAL-STATE>Startup</INITIAL-STATE>\n"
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
           "    <APPLICATION>\n"
           "      <APP>recd</APP>\n"
           "      <INSTANCE>1</INSTANCE>\n"
           "      <COMMAND>/bin/true</COMMAND>\n"
           "      <FUNCTION-GROUP>RootFG</FUNCTION-GROUP>\n"
           "      <REPORTING>false</REPORTING>\n"
           "      <TYPE>oneshot</TYPE>\n"
           "      <IMPACT-ON-APP-SUITE-OPERABILITY>not_impact</IMPACT-ON-APP-SUITE-OPERABILITY>\n"
           "      <STARTUP-CONFIGS>\n"
           "        <STARTUP-CONFIG>\n"
           "          <STATE>Startup</STATE>\n"
           "        </STARTUP-CONFIG>\n"
           "      </STARTUP-CONFIGS>\n"
           "    </APPLICATION>\n"
           "  </APPLICATIONS>\n"
           "  <RECORDER><PROCESS>recd</PROCESS></RECORDER>\n"
           "</SUITE-MANIFEST>\n";
    output.close();

    exec::SuiteManifest loaded{};
    NX_CHECK(exec::load_suite_manifest_auto(path, loaded).has_value());
    NX_CHECK(loaded.suite_id == "arxml_suite");
    NX_CHECK(loaded.function_groups.size() == 2U);
    NX_CHECK(loaded.apps.size() == 2U);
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
    nlohmann::json equivalent_root = {
        {"name", "RootFG"},
        {"states",
         nlohmann::json::array({"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"})},
        {"initial_state", "Startup"}};
    nlohmann::json equivalent_recorder_config = {{"state", "Startup"}};
    nlohmann::json equivalent_recorder_app = {
        {"app", "recd"},
        {"instance", "1"},
        {"command", "/bin/true"},
        {"function_group", "RootFG"},
        {"reporting", false},
        {"type", "oneshot"},
        {"impact_on_app_suite_operability", "not_impact"},
        {"startup_configs", nlohmann::json::array({equivalent_recorder_config})}};
    nlohmann::json equivalent = {
        {"version", 1},
        {"suite_id", "arxml_suite"},
        {"run_id", "run-arxml"},
        {"run_dir", root},
        {"artifacts_path", artifacts},
        {"function_groups", nlohmann::json::array({equivalent_group, equivalent_root})},
        {"apps", nlohmann::json::array({equivalent_app, equivalent_recorder_app})},
        {"recorder", {{"process", "recd"}}}};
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
    // @scenario exec/manifest-accessor#ARXML suite loads
    NX_CHECK(arxml_json == json_document);

    const std::string bad_path = root + "/bad.arxml";
    std::ofstream bad(bad_path, std::ios::binary | std::ios::trunc);
    bad << "<SUITE-MANIFEST><VERSION>1</VERSION></WRONG>";
    bad.close();
    exec::SuiteManifest rejected{};
    // @scenario exec/manifest-accessor#Malformed document is rejected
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
    // @scenario exec/manifest-accessor#ARXML machine loads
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
    ensure_test_recorder(manifest);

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
    NX_CHECK(loaded.apps.size() == 2U);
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
    NX_CHECK(loaded.apps.size() == 2U && loaded.apps.front().app == "alpha");

    nlohmann::json minimal_group = {{"name", "default"},
                                    {"states", nlohmann::json::array({"Off", "Running"})},
                                    {"initial_state", "Running"}};
    nlohmann::json minimal_root = {
        {"name", "RootFG"},
        {"states",
         nlohmann::json::array({"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"})},
        {"initial_state", "Startup"}};
    nlohmann::json minimal_config = {{"state", "Running"}};
    nlohmann::json minimal_app = {{"app", "minimal"},
                                  {"instance", "1"},
                                  {"command", "/bin/sh"},
                                  {"function_group", "default"},
                                  {"startup_configs", nlohmann::json::array({minimal_config})},
                                  {"impact_on_app_suite_operability", "not_impact"}};
    nlohmann::json minimal_recorder_config = {{"state", "Startup"}};
    nlohmann::json minimal_recorder = {
        {"app", "recd"},
        {"instance", "1"},
        {"command", "/bin/true"},
        {"function_group", "RootFG"},
        {"type", "oneshot"},
        {"reporting", false},
        {"impact_on_app_suite_operability", "not_impact"},
        {"startup_configs", nlohmann::json::array({minimal_recorder_config})}};
    nlohmann::json minimal = {
        {"version", 1},
        {"suite_id", "defaults"},
        {"run_id", "run-defaults"},
        {"run_dir", root},
        {"artifacts_path", artifacts},
        {"settings_path", "/etc/nexigen"},
        {"log_level", "debug"},
        {"function_groups", nlohmann::json::array({minimal_group, minimal_root})},
        {"apps", nlohmann::json::array({minimal_app, minimal_recorder})},
        {"recorder", {{"process", "recd"}}}};
    const std::string minimal_path = root + "/defaults.json";
    NX_CHECK(exec::write_json_file(minimal_path, minimal).has_value());
    exec::SuiteManifest defaults{};
    NX_CHECK(exec::load_suite_manifest(minimal_path, defaults).has_value());
    // @scenario exec/app-suite#Optional fields default deterministically
    NX_CHECK(defaults.apps.size() == 2U);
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
        NX_CHECK(validate_suite_manifest_with_recorder(manifest).has_value());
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
    NX_CHECK(metadata.apps.size() == 3U);
    for (const exec::SuiteAppMetadata& app : metadata.apps) {
        NX_CHECK(app.instance_dir == root + "/" + app.app + "/" + app.instance);
    }
    const auto state_document = exec::read_json_file(suite_dir + "/suite-state.json");
    NX_CHECK(state_document.has_value());
    if (state_document) {
        exec::SuiteStatus recorded{};
        exec::from_json(*state_document, recorded);
        NX_CHECK(recorded.apps.size() == 3U);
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
    NX_CHECK(start_suite_with_recorder(manifest, suite_dir).has_value());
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
