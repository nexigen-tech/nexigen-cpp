#include "sm_test_support.hpp"

void test_lsm_runtime() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    sm::SmManifest manifest = make_lsm_manifest();
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result) {
        return;
    }
    sm::StateManager& manager = *manager_result;
    const std::size_t index = manager.find_group_index("lsm_group");
    auto publication = sm::StatePublication::create(*node, manifest);
    NX_CHECK(publication.has_value());
    const auto field_name = com::ServiceName::create("Nexigen/SM/Status");
    NX_CHECK(field_name.has_value());
    auto field_listener =
        com::FieldListener<nexigen::contracts::SmStatusSnapshot>::open(*node, *field_name);
    NX_CHECK(field_listener.has_value());
    const auto em_name = com::ServiceName::create("Nexigen/Test/LsmEm");
    NX_CHECK(em_name.has_value());
    auto em_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    auto em_client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    NX_CHECK(em_server.has_value() && em_client.has_value());
    std::atomic<bool> stop{false};
    std::atomic<int> mode{0};
    std::vector<std::string> commands;
    std::thread serve([&] {
        while (!stop.load(std::memory_order_acquire)) {
            auto request = em_server->receive();
            if (request && request->has_value()) {
                const auto& payload = (*request)->payload();
                commands.push_back(std::string(payload.function_group) + ":" +
                                   std::string(payload.target_state) + ":" +
                                   std::string(payload.requester_id));
                const int current = mode.load(std::memory_order_relaxed);
                const auto result = current == 0 ? nexigen::contracts::StateResult::Success
                                    : current == 2
                                        ? nexigen::contracts::StateResult::InProgress
                                        : nexigen::contracts::StateResult::OperationFailed;
                static_cast<void>((*request)->send_copy(nexigen::contracts::StateAck{1U, result}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    NX_CHECK(publication->to_string().find("groups=") != std::string::npos);
    sm::SmManifest unknown_group = make_lsm_manifest();
    unknown_group.state_machines.front().function_group = "nope";
    NX_CHECK(!sm::LsmRuntime::create(unknown_group, manager, *em_client, *publication).has_value());
    sm::SmManifest invalid_machine = make_lsm_manifest();
    invalid_machine.state_machines.front().transitions.push_back({"Ghost", "Off", {}});
    NX_CHECK(
        !sm::LsmRuntime::create(invalid_machine, manager, *em_client, *publication).has_value());
    auto runtime = sm::LsmRuntime::create(manifest, manager, *em_client, *publication);
    NX_CHECK(runtime.has_value());
    if (runtime) {
        NX_CHECK(runtime->to_string().find("LsmRuntime") != std::string::npos);
        // Move assignment keeps the runtime usable.
        sm::LsmRuntime moved = std::move(*runtime);
        *runtime = std::move(moved);
        NX_CHECK(runtime->handles(index));
    }
    if (!runtime) {
        stop.store(true, std::memory_order_release);
        serve.join();
        return;
    }
    NX_CHECK(runtime->handles(index));
    NX_CHECK(!runtime->handles(manager.find_group_index("adas")));
    // @scenario sm/lsm-runtime#Bound group uses the table
    NX_CHECK(runtime->request(index, "Active", "app") ==
             nexigen::contracts::TransitionResult::Success);
    // "Off" is off-like but not an allowed transition from Active.
    NX_CHECK(runtime->request(index, "Off", "app") ==
             nexigen::contracts::TransitionResult::InvalidGraph);
    NX_CHECK(manager.state(index) == "Active");
    mode.store(1, std::memory_order_relaxed);
    // @scenario sm/lsm-runtime#Recovery fallback is visible
    NX_CHECK(runtime->request(index, "Fallback", "app") ==
             nexigen::contracts::TransitionResult::ActionFailed);
    NX_CHECK(manager.state(index) == "Fallback");
    if (field_listener) {
        const auto snapshot = field_listener->get();
        NX_CHECK(snapshot.group_count == 3U && snapshot.groups[2].name_text() == "lsm_group" &&
                 snapshot.groups[2].state_text() == "Fallback");
        // @scenario sm/lsm-runtime#Publish action updates the field
    }
    stop.store(true, std::memory_order_release);
    serve.join();
    NX_CHECK(commands.size() >= 2U);
    NX_CHECK(commands[0] == "lsm_group:Active:app");
    NX_CHECK(commands[1] == "lsm_group:Fallback:app");
    // @scenario sm/lsm-runtime#Request action reaches the EM
    NX_CHECK(runtime->to_string().find("lsm_group") != std::string::npos);
}
void test_json_validation_wave4() {
    // StartRequirement diagnostics and guard formatting.
    const sm::StartRequirement start{"motion_control", "Active"};
    NX_CHECK(start.to_string().find("motion_control") != std::string::npos);
    sm::FunctionGroup guards;
    guards.name = "guarded";
    guards.states = {"Off"};
    guards.start_requires = {{"group_a", "Off"}, {"group_b", "Active"}};
    NX_CHECK(guards.to_string().find("group_a:Off, group_b:Active") != std::string::npos);

    // StartRequirement JSON reader accepts valid objects and ignores hostile ones.
    sm::StartRequirement requirement{};
    requirement.group = "keep";
    requirement.state = "keep";
    sm::from_json(nlohmann::json(5), requirement);
    NX_CHECK(requirement.group == "keep" && requirement.state == "keep");
    sm::from_json(nlohmann::json{{"group", "only"}}, requirement);
    NX_CHECK(requirement.group == "keep" && requirement.state == "keep");
    sm::from_json(nlohmann::json{{"group", "G"}, {"state", "S"}}, requirement);
    NX_CHECK(requirement.group == "G" && requirement.state == "S");

    // FunctionGroup reader rejects wrong-typed fields without partial updates.
    sm::FunctionGroup group;
    group.name = "keep";
    sm::from_json(nlohmann::json{{"name", 5}}, group);
    NX_CHECK(group.name == "keep");
    sm::from_json(nlohmann::json{{"transition_max_time_ms", "bad"}}, group);
    NX_CHECK(group.name == "keep");
    sm::from_json(nlohmann::json{{"application_group", 5}}, group);
    NX_CHECK(group.name == "keep");
    sm::from_json(nlohmann::json{{"states", 5}}, group);
    NX_CHECK(group.name == "keep");
    sm::from_json(nlohmann::json{{"allowed_transitions", 5}}, group);
    NX_CHECK(group.name == "keep");
    sm::from_json(nlohmann::json{{"allowed_transitions", {5}}}, group);
    NX_CHECK(group.name == "keep");

    sm::SmManifest invalid_guard;
    sm::FunctionGroup bad_group;
    bad_group.name = "bad_guard";
    bad_group.states = {"Off"};
    bad_group.application_group = false;
    bad_group.start_requires = {{"", ""}};
    invalid_guard.function_groups.push_back(bad_group);
    NX_CHECK(!sm::validate(invalid_guard).has_value());

    // Transition/LSM JSON readers ignore malformed arrays and objects.
    sm::LsmTransition transition{"from", "to", {1U}};
    sm::from_json(nlohmann::json{{"actions", 5}}, transition);
    NX_CHECK(transition.from == "from" && transition.to == "to");
    sm::LsmOnState on_state{};
    on_state.state = "keep";
    on_state.actions = {1U};
    sm::from_json(nlohmann::json(5), on_state);
    NX_CHECK(on_state.state == "keep");
    sm::from_json(nlohmann::json{{"state", "Active"}}, on_state);
    NX_CHECK(on_state.state == "keep");
    sm::from_json(nlohmann::json{{"state", "Active"}, {"actions", {0U, "bad"}}}, on_state);
    NX_CHECK(on_state.state == "keep");
    sm::from_json(nlohmann::json{{"state", "Active"}, {"actions", {0U, 2U}}}, on_state);
    NX_CHECK(on_state.state == "Active" && on_state.actions.size() == 2U);

    sm::LightweightStateMachineConfig config;
    config.name = "keep";
    sm::from_json(nlohmann::json{{"on_state", {5}}}, config);
    NX_CHECK(config.on_state.empty());
    sm::from_json(nlohmann::json{{"on_state", {{{"state", "Active"}}}}}, config);
    NX_CHECK(config.on_state.empty());
    sm::from_json(nlohmann::json{{"on_state", {{{"state", "Active"}, {"actions", {1U, "bad"}}}}}},
                  config);
    NX_CHECK(config.on_state.empty());
    sm::from_json(nlohmann::json{{"on_state", {{{"state", "Active"}, {"actions", {0U, 2U}}}}}},
                  config);
    NX_CHECK(config.on_state.size() == 1U);
    NX_CHECK(config.on_state.front().state == "Active");
    NX_CHECK(config.on_state.front().actions.size() == 2U);
}
