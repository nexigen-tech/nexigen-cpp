#include "sm_test_support.hpp"

void test_root_lifecycle_client() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());

    const auto query_name = com::ServiceName::create("Nexigen/EM/InitialRootStateTransitionResult");
    const auto command_name = com::ServiceName::create("Nexigen/EM/StateCommand");
    NX_CHECK(query_name.has_value() && command_name.has_value());
    auto query_server =
        com::Server<std::monostate, nexigen::contracts::InitialRootStateTransitionResultResponse>::
            create(*node, *query_name);
    auto command_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *command_name);
    NX_CHECK(query_server.has_value() && command_server.has_value());

    std::atomic<bool> stop{false};
    std::atomic<int> command_calls{0};
    std::string last_requester;
    std::vector<std::uint64_t> request_ids;
    std::thread serve([&] {
        while (!stop.load(std::memory_order_acquire)) {
            auto query = query_server->receive();
            if (query && query->has_value()) {
                static_cast<void>((*query)->send_copy(
                    nexigen::contracts::InitialRootStateTransitionResultResponse{
                        nexigen::contracts::StateResult::Success}));
            }
            auto command = command_server->receive();
            if (command && command->has_value()) {
                last_requester = (*command)->payload().requester_id;
                request_ids.push_back((*command)->payload().request_id);
                const int call = command_calls.fetch_add(1, std::memory_order_relaxed);
                const nexigen::contracts::StateResult result =
                    call == 0 ? nexigen::contracts::StateResult::InProgress
                              : nexigen::contracts::StateResult::Success;
                static_cast<void>((*command)->send_copy(nexigen::contracts::StateAck{1U, result}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });

    auto client = sm::RootLifecycleClient::create(*node, "sm_app");
    NX_CHECK(client.has_value());
    if (client) {
        NX_CHECK(client->available());
        NX_CHECK(client->report_ready().has_value());
        const auto initial = client->initial_transition_result(std::chrono::milliseconds(500));
        NX_CHECK(initial.has_value() && *initial == nexigen::contracts::StateResult::Success);
        const auto verify = client->request_state("Verify", std::chrono::milliseconds(500));
        NX_CHECK(verify.has_value() && *verify == nexigen::contracts::StateResult::Success);
        NX_CHECK(command_calls.load(std::memory_order_relaxed) >= 2);
    }

    stop.store(true, std::memory_order_release);
    serve.join();
    NX_CHECK(last_requester == "sm_app");
    NX_CHECK(request_ids.size() >= 2U);
    if (request_ids.size() >= 2U) {
        NX_CHECK(request_ids[0] != 0U);
        NX_CHECK(request_ids[0] == request_ids[1]);
    }
}

void test_root_lifecycle_timeouts() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto query_name = com::ServiceName::create("Nexigen/EM/InitialRootStateTransitionResult");
    const auto command_name = com::ServiceName::create("Nexigen/EM/StateCommand");
    NX_CHECK(query_name.has_value() && command_name.has_value());
    auto query_server =
        com::Server<std::monostate, nexigen::contracts::InitialRootStateTransitionResultResponse>::
            create(*node, *query_name);
    auto command_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *command_name);
    NX_CHECK(query_server.has_value() && command_server.has_value());
    if (!query_server.has_value() || !command_server.has_value()) {
        return;
    }
    std::atomic<bool> stop{false};
    std::thread serve([&] {
        while (!stop.load(std::memory_order_acquire)) {
            auto query = query_server->receive();
            if (query && query->has_value()) {
                static_cast<void>((*query)->send_copy(
                    nexigen::contracts::InitialRootStateTransitionResultResponse{
                        nexigen::contracts::StateResult::InProgress}));
            }
            auto command = command_server->receive();
            if (command && command->has_value()) {
                static_cast<void>((*command)->send_copy(
                    nexigen::contracts::StateAck{1U, nexigen::contracts::StateResult::InProgress}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
    });

    auto client = sm::RootLifecycleClient::create(*node, "sm_app");
    NX_CHECK(client.has_value());
    if (client) {
        const auto initial = client->initial_transition_result(std::chrono::milliseconds{20});
        NX_CHECK(!initial.has_value());
        if (!initial.has_value()) {
            NX_CHECK(initial.error() == nexigen::com::Error::Timeout);
        }
        const auto verify = client->request_state("Verify", std::chrono::milliseconds{20});
        NX_CHECK(!verify.has_value());
        if (!verify.has_value()) {
            NX_CHECK(verify.error() == nexigen::com::Error::Timeout);
        }
    }
    stop.store(true, std::memory_order_release);
    serve.join();
}

void test_ucm_vocabulary() {
    sm::UpdateRequest request{};
    std::snprintf(request.function_group, sizeof(request.function_group), "%s", "drive");
    std::snprintf(request.update_id, sizeof(request.update_id), "%s", "update-7");
    std::snprintf(request.target_state, sizeof(request.target_state), "%s", "Run");
    request.action = sm::UpdateAction::Complete;

    const std::string request_text = request.to_string();
    NX_CHECK(request_text.find("drive") != std::string::npos);
    NX_CHECK(request_text.find("update-7") != std::string::npos);
    NX_CHECK(request_text.find("Complete") != std::string::npos);
    NX_CHECK(request_text.find("Run") != std::string::npos);

    nlohmann::json request_json = request;
    NX_CHECK(request_json["function_group"] == "drive");
    NX_CHECK(request_json["update_id"] == "update-7");
    NX_CHECK(request_json["action"] == "Complete");
    NX_CHECK(request_json["target_state"] == "Run");

    sm::UpdateRequest decoded{};
    from_json(request_json, decoded);
    NX_CHECK(std::string_view(decoded.function_group) == "drive");
    NX_CHECK(std::string_view(decoded.update_id) == "update-7");
    NX_CHECK(decoded.action == sm::UpdateAction::Complete);
    NX_CHECK(std::string_view(decoded.target_state) == "Run");

    // Hostile documents keep the defaults and never abort: wrong types, an
    // unknown action, and a name longer than the fixed buffer.
    sm::UpdateRequest hostile = decoded;
    from_json(nlohmann::json{{"function_group", 4}, {"action", "Bogus"}, {"target_state", false}},
              hostile);
    NX_CHECK(std::string_view(hostile.function_group) == "drive");
    NX_CHECK(hostile.action == sm::UpdateAction::Complete);
    NX_CHECK(std::string_view(hostile.target_state) == "Run");
    const std::string long_name(80, 'x');
    from_json(nlohmann::json{{"update_id", long_name}}, hostile);
    NX_CHECK(std::string_view(hostile.update_id).size() == sm::k_ucm_name_length - 1U);

    sm::UpdateResponse response{};
    response.result = sm::UpdateResult::Busy;
    std::snprintf(response.function_group, sizeof(response.function_group), "%s", "drive");
    std::snprintf(response.active_update_id, sizeof(response.active_update_id), "%s", "u9");
    const std::string response_text = response.to_string();
    NX_CHECK(response_text.find("Busy") != std::string::npos);
    NX_CHECK(response_text.find("u9") != std::string::npos);

    nlohmann::json response_json = response;
    NX_CHECK(response_json["result"] == "Busy");
    sm::UpdateResponse decoded_response{};
    from_json(response_json, decoded_response);
    NX_CHECK(decoded_response.result == sm::UpdateResult::Busy);
    NX_CHECK(std::string_view(decoded_response.function_group) == "drive");
    NX_CHECK(std::string_view(decoded_response.active_update_id) == "u9");
    from_json(nlohmann::json{{"result", 1}, {"active_update_id", "short"}}, decoded_response);
    NX_CHECK(decoded_response.result == sm::UpdateResult::Busy);
    NX_CHECK(std::string_view(decoded_response.active_update_id) == "short");

    // Enum vocabulary, JSON and the std::formatter contract.
    NX_CHECK(sm::to_string(sm::UpdateAction::Start) == "Start");
    NX_CHECK(sm::to_string(sm::UpdateResult::InvalidGroup) == "InvalidGroup");
    sm::UpdateAction action = sm::UpdateAction::Cancel;
    NX_CHECK(!sm::from_string("Nope", action));
    NX_CHECK(sm::from_string("Start", action));
    NX_CHECK(action == sm::UpdateAction::Start);
    sm::UpdateResult result = sm::UpdateResult::Rejected;
    NX_CHECK(!sm::from_string("Nope", result));
    NX_CHECK(sm::from_string("EmFailure", result));
    NX_CHECK(result == sm::UpdateResult::EmFailure);
    nlohmann::json action_json = sm::UpdateAction::Complete;
    NX_CHECK(action_json == "Complete");
    sm::UpdateAction parsed_action = sm::UpdateAction::Start;
    from_json(action_json, parsed_action);
    NX_CHECK(parsed_action == sm::UpdateAction::Complete);
    nlohmann::json result_json = sm::UpdateResult::InvalidState;
    NX_CHECK(result_json == "InvalidState");
    sm::UpdateResult parsed_result = sm::UpdateResult::Rejected;
    from_json(result_json, parsed_result);
    NX_CHECK(parsed_result == sm::UpdateResult::InvalidState);
    from_json(nlohmann::json(3), parsed_result);
    NX_CHECK(parsed_result == sm::UpdateResult::InvalidState);
    NX_CHECK(std::format("{}", sm::UpdateAction::Cancel) == "Cancel");
    NX_CHECK(std::format("{}", request) == request_text);
    NX_CHECK(std::format("{}", response) == response_text);
}

void test_ucm_coordination() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    sm::SmManifest manifest = make_manifest();
    sm::FunctionGroup ucm;
    ucm.name = "ucm_group";
    ucm.states = {"Off", "Run", "Update"};
    ucm.allowed_transitions = {{"Off", "Run"}, {"Run", "Off"}, {"Run", "Update"}};
    ucm.application_group = true;
    ucm.transition_max_time_ms = 20;
    manifest.function_groups.push_back(ucm);
    sm::FunctionGroup machine;
    machine.name = "RootFG";
    machine.states = {"Off", "Update"};
    machine.application_group = false;
    manifest.function_groups.push_back(machine);

    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result) {
        return;
    }
    sm::StateManager& manager = *manager_result;
    NX_CHECK(manager.begin_startup());
    NX_CHECK(manager.advance_startup());
    NX_CHECK(manager.confirm_startup_step());

    const auto em_name = com::ServiceName::create("Nexigen/Test/UcmEm");
    NX_CHECK(em_name.has_value());
    auto em_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    auto em_client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    NX_CHECK(em_server.has_value() && em_client.has_value());
    std::atomic<bool> stop{false};
    std::atomic<int> mode{0}; // 0 = Success, 1 = OperationFailed
    std::thread serve([&] {
        while (!stop.load(std::memory_order_acquire)) {
            auto request = em_server->receive();
            if (request && request->has_value()) {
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

    sm::UpdateCoordinator coordinator(manager, *em_client, "sm");
    auto request = [](sm::UpdateAction action, const char* id, const char* target) {
        sm::UpdateRequest value{};
        std::snprintf(value.function_group, sizeof(value.function_group), "%s", "ucm_group");
        std::snprintf(value.update_id, sizeof(value.update_id), "%s", id);
        std::snprintf(value.target_state, sizeof(value.target_state), "%s", target);
        value.action = action;
        return value;
    };

    const std::size_t ucm_index = manager.find_group_index("ucm_group");
    const std::size_t adas_index = manager.find_group_index("adas");
    NX_CHECK(manager.request_transition(ucm_index, "Run", "sm") ==
             nexigen::contracts::TransitionResult::Success);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u1", "")).result ==
             sm::UpdateResult::Accepted);
    NX_CHECK(manager.state(ucm_index) == "Update");
    NX_CHECK(coordinator.locked(ucm_index));
    NX_CHECK(sm::request_with_update_lock(manager, &coordinator, ucm_index, "Run", "sm") ==
             nexigen::contracts::TransitionResult::RejectedByUpdate);
    NX_CHECK(sm::request_with_update_lock(manager, &coordinator, adas_index, "Active", "app") ==
             nexigen::contracts::TransitionResult::Success);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u2", "")).result ==
             sm::UpdateResult::Busy);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Complete, "wrong", "Run")).result ==
             sm::UpdateResult::Rejected);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Complete, "u1", "Run")).result ==
             sm::UpdateResult::Accepted);
    NX_CHECK(manager.state(ucm_index) == "Run");
    NX_CHECK(!coordinator.locked(ucm_index));

    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u3", "")).result ==
             sm::UpdateResult::Accepted);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Cancel, "u3", "")).result ==
             sm::UpdateResult::Accepted);
    NX_CHECK(manager.state(ucm_index) == "Run");

    sm::UpdateRequest machine_request{};
    std::snprintf(machine_request.function_group, sizeof(machine_request.function_group), "%s",
                  "RootFG");
    std::snprintf(machine_request.update_id, sizeof(machine_request.update_id), "%s", "u4");
    machine_request.action = sm::UpdateAction::Start;
    NX_CHECK(coordinator.handle(machine_request).result == sm::UpdateResult::Rejected);

    NX_CHECK(coordinator.to_string().find("UpdateCoordinator") != std::string::npos);
    // Unknown group and a group without an Update state are rejected.
    sm::UpdateRequest ghost = request(sm::UpdateAction::Start, "ug", "");
    std::snprintf(ghost.function_group, sizeof(ghost.function_group), "%s", "ghost");
    NX_CHECK(coordinator.handle(ghost).result == sm::UpdateResult::InvalidGroup);
    sm::UpdateRequest no_update = request(sm::UpdateAction::Start, "uh", "");
    std::snprintf(no_update.function_group, sizeof(no_update.function_group), "%s", "adas");
    NX_CHECK(coordinator.handle(no_update).result == sm::UpdateResult::InvalidState);
    // Finish without an active update.
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Complete, "u1", "Run")).result ==
             sm::UpdateResult::InvalidState);

    // An unknown completion target is rejected while active; a failing EM keeps
    // the update active and is reported as EmFailure.
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u7", "")).result ==
             sm::UpdateResult::Accepted);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Complete, "u7", "Nope")).result ==
             sm::UpdateResult::InvalidState);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Cancel, "u7", "")).result ==
             sm::UpdateResult::Accepted);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u8", "")).result ==
             sm::UpdateResult::Accepted);
    mode.store(1, std::memory_order_relaxed);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Complete, "u8", "Run")).result ==
             sm::UpdateResult::EmFailure);
    mode.store(0, std::memory_order_relaxed);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Cancel, "u8", "")).result ==
             sm::UpdateResult::Accepted);

    // A pending EM acknowledgement exhausts the transition deadline.
    mode.store(2, std::memory_order_relaxed);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u9", "")).result ==
             sm::UpdateResult::EmFailure);
    NX_CHECK(!coordinator.locked(ucm_index));

    mode.store(1, std::memory_order_relaxed);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u5", "")).result ==
             sm::UpdateResult::EmFailure);
    NX_CHECK(!coordinator.locked(ucm_index));

    mode.store(0, std::memory_order_relaxed);
    const auto ucm_name = com::ServiceName::create("Nexigen/Test/Ucm");
    NX_CHECK(ucm_name.has_value());
    auto ucm_server = com::Server<sm::UpdateRequest, sm::UpdateResponse>::create(*node, *ucm_name);
    auto ucm_client = com::Client<sm::UpdateRequest, sm::UpdateResponse>::create(*node, *ucm_name);
    NX_CHECK(ucm_server.has_value() && ucm_client.has_value());
    std::thread ucm_loop([&] {
        for (int i = 0; i < 200; ++i) {
            (void)coordinator.serve_once(*ucm_server);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    const auto start_response = ucm_client->call(request(sm::UpdateAction::Start, "u6", ""),
                                                 std::chrono::milliseconds(500));
    NX_CHECK(start_response.has_value() && start_response->result == sm::UpdateResult::Accepted);
    const auto cancel_response = ucm_client->call(request(sm::UpdateAction::Cancel, "u6", ""),
                                                  std::chrono::milliseconds(500));
    NX_CHECK(cancel_response.has_value() && cancel_response->result == sm::UpdateResult::Accepted);
    ucm_loop.join();

    stop.store(true, std::memory_order_release);
    serve.join();
}
