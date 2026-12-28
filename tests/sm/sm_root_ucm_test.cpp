#include "sm_test_support.hpp"
#include <nexigen/contracts/application_lifecycle_event.hpp>

namespace {

bool lifecycle_state_result_success(const com::Result<nexigen::contracts::StateResult>& result) {
    return result.has_value() && *result == nexigen::contracts::StateResult::Success;
}

struct LifecycleMockServer {
    std::optional<
        com::Server<std::monostate, nexigen::contracts::InitialRootStateTransitionResultResponse>>
        query_server;
    std::optional<com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>>
        command_server;
    std::atomic<bool> stop{false};
    std::atomic<int> command_calls{0};
    std::string last_requester;
    std::vector<std::uint64_t> request_ids;
    std::vector<std::string> requesters;
    bool first_in_progress{false};
    std::thread serve_thread;

    ~LifecycleMockServer() { close(); }

    bool open(com::Node& node, bool in_progress_first) {
        const auto query_name =
            com::ServiceName::create("Nexigen/EM/InitialRootStateTransitionResult");
        const auto command_name = com::ServiceName::create("Nexigen/EM/StateCommand");
        NX_CHECK(query_name.has_value() && command_name.has_value());
        if (!query_name.has_value() || !command_name.has_value()) {
            return false;
        }
        auto query_server_result = com::Server<
            std::monostate,
            nexigen::contracts::InitialRootStateTransitionResultResponse>::create(node,
                                                                                  *query_name);
        auto command_server_result =
            com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                node, *command_name);
        NX_CHECK(query_server_result.has_value() && command_server_result.has_value());
        if (!query_server_result.has_value() || !command_server_result.has_value()) {
            return false;
        }
        query_server.emplace(std::move(*query_server_result));
        command_server.emplace(std::move(*command_server_result));
        first_in_progress = in_progress_first;
        serve_thread = std::thread([this] { serve(); });
        return true;
    }

    void serve() {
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
                requesters.emplace_back((*command)->payload().requester_id);
                const int call = command_calls.fetch_add(1, std::memory_order_relaxed);
                const nexigen::contracts::StateResult result =
                    first_in_progress && call == 0 ? nexigen::contracts::StateResult::InProgress
                                                   : nexigen::contracts::StateResult::Success;
                static_cast<void>((*command)->send_copy(nexigen::contracts::StateAck{1U, result}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    void close() {
        stop.store(true, std::memory_order_release);
        if (serve_thread.joinable()) {
            serve_thread.join();
        }
    }
};

std::optional<com::Subscriber<nexigen::contracts::ApplicationLifecycleEvent>>
open_readiness_subscriber(com::Node& node, const char* channel) {
    const auto state_channel = com::ServiceName::create(channel);
    NX_CHECK(state_channel.has_value());
    if (!state_channel.has_value()) {
        return std::nullopt;
    }
    auto created = com::Subscriber<nexigen::contracts::ApplicationLifecycleEvent>::create(
        node, *state_channel);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return std::nullopt;
    }
    return std::move(*created);
}

bool wait_for_readiness(
    std::optional<com::Subscriber<nexigen::contracts::ApplicationLifecycleEvent>>& subscriber) {
    bool readiness_seen = false;
    if (subscriber.has_value()) {
        for (int attempt = 0; attempt < 200 && !readiness_seen; ++attempt) {
            auto received = subscriber->receive();
            NX_CHECK(received.has_value());
            if (received && received->has_value()) {
                const auto& event = (*received)->payload();
                NX_CHECK(event.phase == nexigen::contracts::ApplicationPhase::Running);
                NX_CHECK(event.app_text() == "sm_app");
                readiness_seen = event.phase == nexigen::contracts::ApplicationPhase::Running;
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
    }
    return readiness_seen;
}

} // namespace

void test_root_lifecycle_client() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    LifecycleMockServer server;
    if (!server.open(*node, true)) {
        return;
    }
    auto state_subscriber = open_readiness_subscriber(*node, "Nexigen/EM/State/sm_app");

    auto client = sm::RootLifecycleClient::create(*node, "sm_app");
    NX_CHECK(client.has_value());
    if (client) {
        NX_CHECK(client->available());
        NX_CHECK(client->report_ready().has_value());
        // @scenario sm/lifecycle#SM reports readiness
        NX_CHECK(wait_for_readiness(state_subscriber));
        // @scenario sm/state-machine#Startup advances through the states
        const auto initial = client->initial_transition_result(std::chrono::milliseconds(500));
        NX_CHECK(lifecycle_state_result_success(initial));
        const auto verify = client->request_state("Verify", std::chrono::milliseconds(500));
        NX_CHECK(lifecycle_state_result_success(verify));
        NX_CHECK(server.command_calls.load(std::memory_order_relaxed) >= 2);
        const auto run = client->request_state("Run", std::chrono::milliseconds(500));
        NX_CHECK(lifecycle_state_result_success(run));
        NX_CHECK(server.command_calls.load(std::memory_order_relaxed) >= 3);
    }

    server.close();
    NX_CHECK(server.last_requester == "sm_app");
    NX_CHECK(server.request_ids.size() >= 2U);
    NX_CHECK(server.request_ids.size() >= 3U);
    if (server.request_ids.size() >= 2U) {
        // @scenario sm/state-machine#RootFG requests use their own ids
        NX_CHECK(server.request_ids[0] != 0U);
        // @scenario sm/state-machine#InProgress retries reuse the id
        NX_CHECK(server.request_ids[0] == server.request_ids[1]);
    }
    if (server.request_ids.size() >= 3U) {
        NX_CHECK(server.request_ids[2] != server.request_ids[1]);
    }
}

void test_root_lifecycle_requester_names() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    LifecycleMockServer server;
    if (!server.open(*node, false)) {
        return;
    }
    auto configured = sm::RootLifecycleClient::create(*node, "sm_custom");
    NX_CHECK(configured.has_value());
    if (configured.has_value()) {
        const auto result = configured->request_state("Verify", std::chrono::milliseconds(500));
        NX_CHECK(lifecycle_state_result_success(result));
    }
    auto defaulted = sm::RootLifecycleClient::create(*node, "");
    NX_CHECK(defaulted.has_value());
    if (defaulted.has_value()) {
        const auto result = defaulted->request_state("Run", std::chrono::milliseconds(500));
        NX_CHECK(lifecycle_state_result_success(result));
    }
    server.close();
    NX_CHECK(server.requesters.size() == 2U);
    if (server.requesters.size() == 2U) {
        // @scenario exec/state-client-access-control#Internal RootFG request names the SM
        NX_CHECK(server.requesters[0] == "sm_custom");
        NX_CHECK(server.requesters[1] == "sm");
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

    // @scenario sm/ucm-coordination#Update request round-trips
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
    // @scenario sm/ucm-coordination#Update action round-trips
    for (const sm::UpdateAction value :
         {sm::UpdateAction::Start, sm::UpdateAction::Complete, sm::UpdateAction::Cancel}) {
        const std::string_view name = sm::to_string(value);
        sm::UpdateAction parsed_value = sm::UpdateAction::Start;
        NX_CHECK(sm::from_string(name, parsed_value));
        NX_CHECK(parsed_value == value);
        nlohmann::json encoded = value;
        NX_CHECK(encoded == std::string(name));
        sm::UpdateAction decoded_value = sm::UpdateAction::Start;
        sm::from_json(encoded, decoded_value);
        NX_CHECK(decoded_value == value);
        NX_CHECK(std::format("{}", value) == std::string(name));
    }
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
    // @scenario sm/ucm-coordination#Safe group enters Update
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u1", "")).result ==
             sm::UpdateResult::Accepted);
    NX_CHECK(manager.state(ucm_index) == "Update");
    NX_CHECK(coordinator.locked(ucm_index));
    // @scenario sm/ucm-coordination#Locked group rejects a trigger
    NX_CHECK(sm::request_with_update_lock(manager, &coordinator, ucm_index, "Run", "sm") ==
             nexigen::contracts::TransitionResult::RejectedByUpdate);
    // @scenario sm/ucm-coordination#Other groups still switch
    NX_CHECK(sm::request_with_update_lock(manager, &coordinator, adas_index, "Active", "app") ==
             nexigen::contracts::TransitionResult::Success);
    // @scenario sm/ucm-coordination#Concurrent update is busy
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u2", "")).result ==
             sm::UpdateResult::Busy);
    // @scenario sm/ucm-coordination#Wrong update id is rejected
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Complete, "wrong", "Run")).result ==
             sm::UpdateResult::Rejected);
    // @scenario sm/ucm-coordination#Complete restores the target
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Complete, "u1", "Run")).result ==
             sm::UpdateResult::Accepted);
    NX_CHECK(manager.state(ucm_index) == "Run");
    NX_CHECK(!coordinator.locked(ucm_index));

    // @scenario sm/ucm-coordination#Cancel restores the previous state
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
    // @scenario sm/ucm-coordination#RootFG cannot be updated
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
    // @scenario sm/ipc#UCM does not block idle arbitration
    const auto idle_started = std::chrono::steady_clock::now();
    const auto idle_served = coordinator.serve_once(*ucm_server);
    const auto idle_elapsed = std::chrono::steady_clock::now() - idle_started;
    NX_CHECK(idle_served.has_value());
    if (idle_served.has_value()) {
        NX_CHECK(!*idle_served);
    }
    NX_CHECK(idle_elapsed < std::chrono::milliseconds(100));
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
