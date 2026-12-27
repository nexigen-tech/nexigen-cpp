#include "state_client_test_support.hpp"

void test_time_base_and_rootfg_gates() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    // --- Control-host time-base dependency gate.
    {
        const auto name = com::ServiceName::create("Nexigen/Test/StateTimeBaseGate");
        NX_CHECK(name.has_value());
        exec::SuiteManifest manifest;
        exec::FunctionGroupConfig group;
        group.name = "tb_group";
        group.states = {"Off", "Run"};
        manifest.function_groups.push_back(group);
        manifest.time_base_process = "chronod";
        manifest.time_base_segment =
            "/nexigen-state-client-tb-" + std::to_string(static_cast<long>(::getpid()));
        auto segment = nexigen::chrono::time_base_access::TimeBaseSegment::create(
            manifest.time_base_segment, 1U);
        NX_CHECK(segment.has_value());
        if (!segment.has_value()) {
            return;
        }

        exec::AppSpec chronod;
        chronod.app = "chronod";
        chronod.instance = "1";
        chronod.command = "/bin/true";
        chronod.function_group = "tb_group";
        chronod.reporting = true;
        exec::StateDependentStartupConfig chronod_config;
        chronod_config.state = "Run";
        chronod.startup_configs.push_back(chronod_config);
        manifest.apps.push_back(chronod);

        exec::AppSpec recd;
        recd.app = "recd";
        recd.instance = "1";
        recd.command = "/bin/true";
        recd.function_group = "tb_group";
        recd.reporting = false;
        exec::StateDependentStartupConfig recd_config;
        recd_config.state = "Run";
        recd_config.dependencies.push_back({"chronod", exec::ProcessState::Running});
        recd.startup_configs.push_back(recd_config);
        manifest.apps.push_back(recd);

        exec::FunctionGroupRegistry registry(manifest);
        exec::ExecutionStateTracker tracker;
        exec::ExecutionManager manager;
        const std::string root =
            "/tmp/opencode/state_tb_gate_" + std::to_string(static_cast<long>(::getpid()));
        std::error_code error;
        std::filesystem::create_directories(root, error);
        app::RunIdentity identity{"test", root, "1", {}};
        auto client =
            exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
        NX_CHECK(client.has_value());
        if (!client.has_value()) {
            return;
        }
        std::vector<std::string> started;
        client->set_process_handlers(
            [&](std::string_view app, std::string_view) -> core::Status {
                started.emplace_back(app);
                if (app == "chronod") {
                    static_cast<void>(
                        tracker.report_execution_state(app, nexigen::contracts::AppState::Running));
                }
                return {};
            },
            [](std::string_view, std::string_view) { return core::Status{}; });

        // chronod becomes Running, but recd waits for the time-base segment.
        // @scenario exec/state-client#Dependent waits for published time base
        NX_CHECK(client->request_state("tb_group", "Run") ==
                 nexigen::contracts::StateResult::InProgress);
        NX_CHECK(tracker.process_state("chronod") == exec::ProcessState::Running);
        NX_CHECK(started.size() == 1U && started.front() == "chronod");
        NX_CHECK(client->request_state("tb_group", "Run") ==
                 nexigen::contracts::StateResult::InProgress);
        NX_CHECK(started.size() == 1U);

        publish_ready_time_base(*segment);
        // @scenario exec/state-client#Dependent launches after time base is ready
        NX_CHECK(client->request_state("tb_group", "Run") ==
                 nexigen::contracts::StateResult::Success);
        NX_CHECK(started.size() == 2U && started[1] == "recd");
        NX_CHECK(registry.group_state(0) == "Run");
        std::filesystem::remove_all(root, error);
    }

    // --- RootFG Run gate for non-RootFG groups.
    {
        const auto name = com::ServiceName::create("Nexigen/Test/StateRootRunGate");
        NX_CHECK(name.has_value());
        exec::SuiteManifest manifest;
        exec::FunctionGroupConfig root;
        root.name = "RootFG";
        root.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
        root.initial_state = "Off";
        manifest.function_groups.push_back(root);
        exec::FunctionGroupConfig group;
        group.name = "app_group";
        group.states = {"Off", "Active"};
        group.initial_state = "Off";
        manifest.function_groups.push_back(group);
        exec::AppSpec app;
        app.app = "app";
        app.instance = "1";
        app.command = "/bin/true";
        app.function_group = "app_group";
        app.reporting = false;
        exec::StateDependentStartupConfig config;
        config.state = "Active";
        app.startup_configs.push_back(config);
        manifest.apps.push_back(app);

        exec::FunctionGroupRegistry registry(manifest);
        exec::ExecutionManager manager;
        app::RunIdentity identity{"test", "/tmp/opencode", "1", {}};
        auto client = exec::StateClient::create(*node, *name, registry, manager, identity);
        NX_CHECK(client.has_value());
        if (!client.has_value()) {
            return;
        }
        client->set_process_handlers(
            [](std::string_view, std::string_view) { return core::Status{}; },
            [](std::string_view, std::string_view) { return core::Status{}; });

        // @scenario exec/state-client#Application group transition before RootFG Run is rejected
        // @scenario exec/root-function-group#Application group waits for RootFG Run
        NX_CHECK(client->request_state("app_group", "Active") ==
                 nexigen::contracts::StateResult::InvalidTransition);
        NX_CHECK(registry.group_state(1) == "Off");
        NX_CHECK(client->request_state("RootFG", "Run") ==
                 nexigen::contracts::StateResult::Success);
        NX_CHECK(registry.group_state(0) == "Run");
        // @scenario exec/state-client#Application group transition after RootFG Run is accepted
        // @scenario exec/root-function-group#RootFG Run permits application start
        NX_CHECK(client->request_state("app_group", "Active") ==
                 nexigen::contracts::StateResult::Success);
        NX_CHECK(registry.group_state(1) == "Active");
    }
}

/// RootFG foundation processes are ordinary apps: dependencies order their
/// launch, the time-base gate delays the dependent, Startup confirms only
/// after all report ready, and identical configs survive consecutive RootFG
/// states until a state without a configuration stops them.
void test_rootfg_foundation_launch_and_lifetime() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string suffix = std::to_string(static_cast<long>(::getpid()));
    const auto name = com::ServiceName::create(("Nexigen/Test/RootFgFoundation" + suffix).c_str());
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig root;
    root.name = "RootFG";
    root.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
    root.initial_state = "Startup";
    manifest.function_groups.push_back(root);
    manifest.time_base_process = "chronod";
    manifest.time_base_segment = "/nexigen-rootfg-foundation-" + suffix;
    auto segment =
        nexigen::chrono::time_base_access::TimeBaseSegment::create(manifest.time_base_segment, 1U);
    NX_CHECK(segment.has_value());
    if (!segment.has_value()) {
        return;
    }

    const auto add_foundation = [&](const char* app_name,
                                    std::vector<exec::ExecutionDependency> dependencies) {
        exec::AppSpec app;
        app.app = app_name;
        app.instance = "1";
        app.command = "/bin/true";
        app.function_group = "RootFG";
        app.reporting = true;
        app.type = exec::ProcessType::Daemon;
        app.impact = exec::ImpactOnAppSuiteOperability::Not_impact;
        for (const char* state : {"Startup", "Verify", "Run", "Shutdown"}) {
            exec::StateDependentStartupConfig config;
            config.state = state;
            config.dependencies = dependencies;
            config.startup_timeout_ms = 500;
            app.startup_configs.push_back(std::move(config));
        }
        manifest.apps.push_back(std::move(app));
    };
    add_foundation("chronod", {});
    add_foundation("recd", {{"chronod", exec::ProcessState::Running}});
    add_foundation("sm", {{"recd", exec::ProcessState::Running}});
    add_foundation("phmd", {{"recd", exec::ProcessState::Running}});

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    exec::ExecutionManager manager;
    const std::string run_dir = make_unique_run_dir("rootfg_foundation");
    app::RunIdentity identity{"test", run_dir, "1", {}};
    auto client = exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(client.has_value());
    if (!client.has_value()) {
        remove_test_dir(run_dir);
        return;
    }
    std::vector<std::string> started;
    std::vector<std::string> stopped;
    client->set_process_handlers(
        [&](std::string_view app, std::string_view) -> core::Status {
            started.emplace_back(app);
            return {};
        },
        [&](std::string_view app, std::string_view) -> core::Status {
            stopped.emplace_back(app);
            return {};
        });

    // Startup launches only the dependency-free chronod first.
    NX_CHECK(client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::InProgress);
    // @scenario exec/root-function-group#Dependencies order the foundation
    NX_CHECK(started.size() == 1U && started.front() == "chronod");

    // chronod Running is not enough: recd also waits for the published base.
    NX_CHECK(tracker.report_execution_state("chronod", nexigen::contracts::AppState::Running));
    NX_CHECK(client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::InProgress);
    // @scenario exec/root-function-group#Time-base readiness gates dependents
    NX_CHECK(started.size() == 1U && started.front() == "chronod");

    publish_ready_time_base(*segment);
    NX_CHECK(client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(started.size() == 2U && started[1] == "recd");

    NX_CHECK(tracker.report_execution_state("recd", nexigen::contracts::AppState::Running));
    NX_CHECK(client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(started.size() == 4U && started[2] == "sm" && started[3] == "phmd");

    NX_CHECK(tracker.report_execution_state("sm", nexigen::contracts::AppState::Running));
    NX_CHECK(client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(tracker.report_execution_state("phmd", nexigen::contracts::AppState::Running));
    // @scenario exec/root-function-group#All foundation processes ready confirms Startup
    NX_CHECK(client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Startup");

    // Identical startup configs keep the foundation alive across RootFG states.
    for (const char* state : {"Verify", "Run", "Shutdown"}) {
        NX_CHECK(client->request_state("RootFG", state) ==
                 nexigen::contracts::StateResult::Success);
        NX_CHECK(registry.group_state(0) == state);
    }
    // @scenario exec/root-function-group#Foundation survives consecutive RootFG states
    NX_CHECK(stopped.empty());
    NX_CHECK(started.size() == 4U);

    // A state where the foundation has no configuration stops them.
    NX_CHECK(client->request_state("RootFG", "Restart") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Restart");
    NX_CHECK(stopped.size() == 4U);
    remove_test_dir(run_dir);
}
