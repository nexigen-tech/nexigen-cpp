#include "state_client_test_support.hpp"

void test_root_function_group() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateMachineFg");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("machinefg");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig machine;
    machine.name = "RootFG";
    machine.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
    machine.initial_state = "Startup";
    manifest.function_groups.push_back(machine);
    exec::AppSpec app;
    app.app = "platform_app";
    app.instance = "1";
    app.command = "/bin/true";
    app.function_group = "RootFG";
    app.reporting = false;
    exec::StateDependentStartupConfig config;
    config.state = "Startup";
    app.startup_configs.push_back(config);
    manifest.apps.push_back(app);

    exec::FunctionGroupRegistry registry(manifest);
    NX_CHECK(registry.is_machine_group(0));
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());

    // @scenario exec/state-client#RootFG Off remains rejected externally
    NX_CHECK(state_client->request_state("RootFG", "Off") ==
             nexigen::contracts::StateResult::InvalidTransition);
    NX_CHECK(registry.group_state(0) == "Off");
    NX_CHECK(state_client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Startup");

    state_client->shutdown_machine();
    NX_CHECK(registry.group_state(0) == "Off");
}

void test_access_control() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateAccess");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("access");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "auth_group";
    group.states = {"Off", "Run"};
    manifest.function_groups.push_back(group);
    manifest.function_group_port_mapping.push_back({"sm", "auth_group"});
    exec::AppSpec app;
    app.app = "auth_app";
    app.instance = "1";
    app.command = "/bin/true";
    app.function_group = "auth_group";
    app.reporting = false;
    exec::StateDependentStartupConfig config;
    config.state = "Run";
    app.startup_configs.push_back(config);
    manifest.apps.push_back(app);

    exec::FunctionGroupRegistry registry(manifest);
    NX_CHECK(registry.is_authorized("sm", "auth_group"));
    NX_CHECK(!registry.is_authorized("other", "auth_group"));
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());

    nexigen::contracts::StateCommand command{};
    std::snprintf(command.function_group, sizeof(command.function_group), "%s", "auth_group");
    std::snprintf(command.target_state, sizeof(command.target_state), "%s", "Run");
    NX_CHECK(state_client->execute(command) == nexigen::contracts::StateResult::AccessDenied);
    NX_CHECK(registry.group_state(0) == "Off");

    std::snprintf(command.requester_id, sizeof(command.requester_id), "%s", "other");
    NX_CHECK(state_client->execute(command) == nexigen::contracts::StateResult::AccessDenied);

    std::snprintf(command.requester_id, sizeof(command.requester_id), "%s", "sm");
    NX_CHECK(state_client->execute(command) == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Run");
}

void test_request_ids() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateRequestIds");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("request_ids");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "req_group";
    group.states = {"Off", "Run", "Parking"};
    manifest.function_groups.push_back(group);

    auto add_app = [&](const char* app_name, const char* state, bool reporting) {
        exec::AppSpec app;
        app.app = app_name;
        app.instance = "1";
        app.command = "/bin/sh";
        app.function_group = "req_group";
        app.reporting = reporting;
        exec::StateDependentStartupConfig config;
        config.state = state;
        config.args = {"-c", "exec sleep 60"};
        app.startup_configs.push_back(config);
        manifest.apps.push_back(std::move(app));
    };
    add_app("run_app", "Run", true);
    add_app("park_app", "Parking", false);

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());

    auto command = [](const char* target, std::uint64_t request_id) {
        nexigen::contracts::StateCommand cmd{};
        std::snprintf(cmd.function_group, sizeof(cmd.function_group), "%s", "req_group");
        std::snprintf(cmd.target_state, sizeof(cmd.target_state), "%s", target);
        std::snprintf(cmd.requester_id, sizeof(cmd.requester_id), "%s", "sm");
        cmd.request_id = request_id;
        return cmd;
    };

    NX_CHECK(state_client->execute(command("Run", 1)) ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(state_client->execute(command("Run", 1)) ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(state_client->execute(command("Run", 2)) ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(state_client->execute(command("Run", 1)) ==
             nexigen::contracts::StateResult::OperationCanceled);
    NX_CHECK(state_client->execute(command("Parking", 3)) ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Parking");
    NX_CHECK(state_client->execute(command("Parking", 2)) ==
             nexigen::contracts::StateResult::OperationCanceled);
    NX_CHECK(state_client->execute(command("Parking", 4)) ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(state_client->execute(command("Parking", 0)) ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(state_client->execute(command("Run", 5)) ==
             nexigen::contracts::StateResult::InProgress);
}

void test_update_state() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateUpdate");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("update");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "update_group";
    group.states = {"Off", "Run", "Update"};
    manifest.function_groups.push_back(group);
    exec::AppSpec app;
    app.app = "update_app";
    app.instance = "1";
    app.command = "/bin/sh";
    app.function_group = "update_group";
    app.reporting = false;
    exec::StateDependentStartupConfig config;
    config.state = "Run";
    config.args = {"-c", "exec sleep 60"};
    app.startup_configs.push_back(config);
    manifest.apps.push_back(app);

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());

    auto command = [](const char* target) {
        nexigen::contracts::StateCommand cmd{};
        std::snprintf(cmd.function_group, sizeof(cmd.function_group), "%s", "update_group");
        std::snprintf(cmd.target_state, sizeof(cmd.target_state), "%s", target);
        return cmd;
    };
    const auto first = state_client->execute(command("Run"));
    NX_CHECK(first == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Run");
    NX_CHECK(state_client->execute(command("Update")) == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Update");
    NX_CHECK(state_client->execute(command("Run")) == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Run");
}

void test_group_switch_behavior() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateGroupSwitch");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("group_switch");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig adas{};
    adas.name = "ADAS";
    adas.states = {"Off", "Running", "Fallback"};
    manifest.function_groups.push_back(adas);
    exec::FunctionGroupConfig vehicle{};
    vehicle.name = "Vehicle";
    vehicle.states = {"Off", "Driving"};
    manifest.function_groups.push_back(vehicle);

    auto add_app = [&](const char* app_name, const char* group, std::vector<std::string> states) {
        exec::AppSpec app;
        app.app = app_name;
        app.instance = "1";
        app.command = "/bin/sh";
        app.function_group = group;
        app.reporting = false;
        for (const std::string& state : states) {
            exec::StateDependentStartupConfig config;
            config.state = state;
            config.args = {"-c", "exec sleep 60"};
            app.startup_configs.push_back(std::move(config));
        }
        manifest.apps.push_back(std::move(app));
    };
    add_app("adas_run", "ADAS", {"Running"});
    add_app("adas_fallback", "ADAS", {"Fallback"});
    add_app("adas_both", "ADAS", {"Running", "Fallback"});
    add_app("vehicle_app", "Vehicle", {"Driving"});

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());
    if (!state_client) {
        return;
    }
    NX_CHECK(state_client->request_state("Vehicle", "Driving") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(app_running(manager, run_dir, "vehicle_app"));

    // @scenario exec/app-suite#Group switch starts its processes
    NX_CHECK(state_client->request_state("ADAS", "Running") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(app_running(manager, run_dir, "adas_run"));
    NX_CHECK(app_running(manager, run_dir, "adas_both"));
    NX_CHECK(!app_running(manager, run_dir, "adas_fallback"));
    const int both_pid = instance_pid(run_dir + "/adas_both/1");
    NX_CHECK(both_pid > 0);

    // @scenario exec/app-suite#Process unchanged between states keeps running
    NX_CHECK(state_client->request_state("ADAS", "Fallback") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(instance_pid(run_dir + "/adas_both/1") == both_pid);
    NX_CHECK(app_running(manager, run_dir, "adas_fallback"));
    NX_CHECK(!app_running(manager, run_dir, "adas_run"));

    // @scenario exec/app-suite#Group switch stops its processes
    NX_CHECK(state_client->request_state("ADAS", "Off") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(!app_running(manager, run_dir, "adas_both"));
    NX_CHECK(!app_running(manager, run_dir, "adas_fallback"));
    NX_CHECK(app_running(manager, run_dir, "vehicle_app"));
}
