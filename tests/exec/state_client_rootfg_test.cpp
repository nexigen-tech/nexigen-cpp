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
    // @scenario exec/root-function-group#External Off is rejected
    // @scenario exec/state-client#RootFG Off is rejected
    NX_CHECK(state_client->request_state("RootFG", "Off") ==
             nexigen::contracts::StateResult::InvalidTransition);
    NX_CHECK(registry.group_state(0) == "Off");
    NX_CHECK(state_client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Startup");

    // @scenario exec/root-function-group#Operator stop reaches Off internally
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
    // @scenario exec/state-client-access-control#Unknown requester is rejected
    NX_CHECK(state_client->execute(command) == nexigen::contracts::StateResult::AccessDenied);
    NX_CHECK(registry.group_state(0) == "Off");

    std::snprintf(command.requester_id, sizeof(command.requester_id), "%s", "sm");
    // @scenario exec/state-client-access-control#Authorized requester switches a group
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
    // @scenario exec/state-request-ids#Retry with the same id advances
    NX_CHECK(state_client->execute(command("Run", 1)) ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(state_client->transition_active("req_group"));
    NX_CHECK(state_client->execute(command("Run", 2)) ==
             nexigen::contracts::StateResult::InProgress);
    // @scenario exec/state-client#Superseded request is canceled
    NX_CHECK(state_client->execute(command("Run", 1)) ==
             nexigen::contracts::StateResult::OperationCanceled);
    // @scenario exec/state-request-ids#Newer target wins
    NX_CHECK(state_client->execute(command("Parking", 3)) ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Parking");
    // @scenario exec/state-request-ids#Stale id after completion is canceled
    NX_CHECK(state_client->execute(command("Parking", 2)) ==
             nexigen::contracts::StateResult::OperationCanceled);
    NX_CHECK(registry.group_state(0) == "Parking");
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

void test_update_state_lifecycle() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/StateUpdateLifecycle");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("update_lifecycle");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "update_group";
    group.states = {"Off", "Run", "Update"};
    manifest.function_groups.push_back(group);
    exec::FunctionGroupConfig plain;
    plain.name = "plain_group";
    plain.states = {"Off", "Run"};
    manifest.function_groups.push_back(plain);

    exec::AppSpec daemon;
    daemon.app = "update_daemon";
    daemon.instance = "1";
    daemon.command = "/bin/true";
    daemon.function_group = "update_group";
    daemon.type = exec::ProcessType::Daemon;
    daemon.reporting = false;
    exec::StateDependentStartupConfig daemon_config;
    daemon_config.state = "Run";
    daemon.startup_configs.push_back(daemon_config);
    manifest.apps.push_back(daemon);

    exec::AppSpec oneshot;
    oneshot.app = "update_oneshot";
    oneshot.instance = "1";
    oneshot.command = "/bin/true";
    oneshot.function_group = "update_group";
    oneshot.type = exec::ProcessType::Oneshot;
    oneshot.reporting = false;
    exec::StateDependentStartupConfig oneshot_config;
    oneshot_config.state = "Run";
    oneshot.startup_configs.push_back(oneshot_config);
    manifest.apps.push_back(oneshot);

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "1", {}};
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());
    if (!state_client.has_value()) {
        return;
    }
    int daemon_starts = 0;
    int oneshot_starts = 0;
    std::vector<std::string> stopped;
    state_client->set_process_handlers(
        [&](std::string_view app_name, std::string_view) -> core::Status {
            if (app_name == "update_daemon") {
                ++daemon_starts;
            } else if (app_name == "update_oneshot") {
                ++oneshot_starts;
                static_cast<void>(tracker.on_exit(app_name, 0));
            }
            return {};
        },
        [&](std::string_view app_name, std::string_view) -> core::Status {
            stopped.emplace_back(app_name);
            return {};
        });

    auto make_state_command = [](const char* group_name, const char* target) {
        nexigen::contracts::StateCommand cmd{};
        std::snprintf(cmd.function_group, sizeof(cmd.function_group), "%s", group_name);
        std::snprintf(cmd.target_state, sizeof(cmd.target_state), "%s", target);
        return cmd;
    };

    // @scenario exec/update-state#Undeclared Update is rejected
    NX_CHECK(state_client->execute(make_state_command("plain_group", "Update")) ==
             nexigen::contracts::StateResult::InvalidTransition);
    NX_CHECK(registry.group_state(1) == "Off");

    NX_CHECK(state_client->execute(make_state_command("update_group", "Run")) ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Run");
    NX_CHECK(daemon_starts == 1);
    NX_CHECK(oneshot_starts == 1);
    NX_CHECK(tracker.state("update_oneshot") == nexigen::contracts::AppState::Exited);

    stopped.clear();
    NX_CHECK(state_client->execute(make_state_command("update_group", "Update")) ==
             nexigen::contracts::StateResult::Success);
    // @scenario exec/update-state#Entering Update stops the group
    NX_CHECK(registry.group_state(0) == "Update");
    bool stopped_daemon = false;
    bool stopped_oneshot = false;
    for (const std::string& app : stopped) {
        if (app == "update_daemon") {
            stopped_daemon = true;
        } else if (app == "update_oneshot") {
            stopped_oneshot = true;
        }
    }
    NX_CHECK(stopped_daemon && stopped_oneshot);
    NX_CHECK(tracker.state("update_daemon") == nexigen::contracts::AppState::Exited);

    // @scenario exec/update-state#Daemon returns after update
    // @scenario exec/update-state#Completed oneshot stays terminal
    NX_CHECK(state_client->execute(make_state_command("update_group", "Run")) ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Run");
    NX_CHECK(daemon_starts == 2);
    NX_CHECK(oneshot_starts == 1);
}

void test_request_ids_independent_and_zero() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/StateRequestIdsIndependent");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("request_ids_independent");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig app_group;
    app_group.name = "app_group";
    app_group.states = {"Off", "Run"};
    manifest.function_groups.push_back(app_group);
    exec::FunctionGroupConfig zero_group;
    zero_group.name = "zero_group";
    zero_group.states = {"Off", "Run"};
    manifest.function_groups.push_back(zero_group);
    exec::FunctionGroupConfig root_group;
    root_group.name = "RootFG";
    root_group.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
    manifest.function_groups.push_back(root_group);

    exec::FunctionGroupRegistry registry(manifest);
    app::RunIdentity identity{"test", run_dir, "1", {}};
    auto state_client = exec::StateClient::create(*node, *name, registry, manager, identity);
    NX_CHECK(state_client.has_value());
    if (!state_client.has_value()) {
        return;
    }
    auto make_state_command = [](const char* group_name, const char* target,
                                 std::uint64_t request_id) {
        nexigen::contracts::StateCommand cmd{};
        std::snprintf(cmd.function_group, sizeof(cmd.function_group), "%s", group_name);
        std::snprintf(cmd.target_state, sizeof(cmd.target_state), "%s", target);
        cmd.request_id = request_id;
        return cmd;
    };

    // @scenario exec/state-request-ids#SM and RootFG ids are independent
    NX_CHECK(state_client->execute(make_state_command("RootFG", "Run", 3U)) ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(2) == "Run");

    // @scenario exec/state-request-ids#Legacy zero id is accepted
    NX_CHECK(state_client->execute(make_state_command("zero_group", "Run", 0U)) ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(1) == "Run");

    NX_CHECK(state_client->execute(make_state_command("app_group", "Run", 3U)) ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(state_client->execute(make_state_command("RootFG", "Verify", 3U)) ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Run");
    NX_CHECK(registry.group_state(2) == "Verify");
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
