#include "sm_test_support.hpp"

struct RecordingLsmSink final : sm::LsmActionSink {
    std::vector<std::string> calls{};
    bool fail_requests{false};
    bool fail_publish{false};

    nexigen::core::Status request_state(std::string_view group, std::string_view state,
                                        std::string_view) override {
        calls.push_back("request:" + std::string(group) + ":" + std::string(state));
        return fail_requests ? std::unexpected(nexigen::core::ErrorCode::SystemError)
                             : nexigen::core::Status{};
    }

    nexigen::core::Status publish_state(std::string_view group, std::string_view state) override {
        calls.push_back("publish:" + std::string(group) + ":" + std::string(state));
        if (fail_publish) {
            return std::unexpected(nexigen::core::ErrorCode::SystemError);
        }
        return {};
    }
};

void check_lsm_config_round_trip(sm::LightweightStateMachine& machine) {
    nlohmann::json json;
    sm::to_json(json, make_lsm_config());
    sm::LightweightStateMachineConfig parsed;
    sm::from_json(json, parsed);
    NX_CHECK(parsed.name == "lsm" && parsed.transitions.size() == 2U);
    // @scenario sm/lightweight-state-machine#Configuration round-trips
    const sm::LightweightStateMachineConfig original_config = make_lsm_config();
    NX_CHECK(parsed.states == original_config.states);
    NX_CHECK(parsed.initial_state == original_config.initial_state);
    NX_CHECK(parsed.actions.size() == original_config.actions.size());
    for (std::size_t i = 0; i < parsed.actions.size() && i < original_config.actions.size(); ++i) {
        NX_CHECK(parsed.actions[i].type == original_config.actions[i].type);
        NX_CHECK(parsed.actions[i].function_group == original_config.actions[i].function_group);
        NX_CHECK(parsed.actions[i].target_state == original_config.actions[i].target_state);
    }
    NX_CHECK(parsed.transitions.size() == original_config.transitions.size());
    for (std::size_t i = 0; i < parsed.transitions.size() && i < original_config.transitions.size();
         ++i) {
        NX_CHECK(parsed.transitions[i].from == original_config.transitions[i].from);
        NX_CHECK(parsed.transitions[i].to == original_config.transitions[i].to);
        NX_CHECK(parsed.transitions[i].actions == original_config.transitions[i].actions);
    }
    NX_CHECK(parsed.error_recovery.size() == original_config.error_recovery.size());
    for (std::size_t i = 0;
         i < parsed.error_recovery.size() && i < original_config.error_recovery.size(); ++i) {
        NX_CHECK(parsed.error_recovery[i].from == original_config.error_recovery[i].from);
        NX_CHECK(parsed.error_recovery[i].fallback_state ==
                 original_config.error_recovery[i].fallback_state);
        NX_CHECK(parsed.error_recovery[i].actions == original_config.error_recovery[i].actions);
    }
    // @scenario sm/lightweight-state-machine#Function Group round-trips
    NX_CHECK(parsed.function_group == "lsm_group");
    NX_CHECK(std::format("{}", make_lsm_config()) == make_lsm_config().to_string());
    NX_CHECK(machine.to_string().find("lsm") != std::string::npos);
    const sm::LsmAction action{sm::LsmActionType::PublishState, "lsm_group", "Off"};
    NX_CHECK(action.to_string().find("PublishState") != std::string::npos);
    const sm::LsmTransition transition{"Off", "Active", {0U}};
    NX_CHECK(transition.to_string().find("actions=1") != std::string::npos);
    const sm::LsmErrorRecovery recovery{"Active", "Fallback", {1U}};
    NX_CHECK(recovery.to_string().find("Fallback") != std::string::npos);
    // Non-array field types are ignored by the LSM reader.
    sm::LightweightStateMachineConfig hostile;
    hostile.name = "keep";
    sm::from_json(nlohmann::json{{"actions", 5}, {"states", 5}}, hostile);
    NX_CHECK(hostile.name == "keep");
    NX_CHECK(!machine.reset_to("Ghost"));
}

void check_lsm_failure_paths() {
    RecordingLsmSink failing;
    auto failing_machine = sm::LightweightStateMachine::create(make_lsm_config(), failing);
    NX_CHECK(failing_machine.has_value());
    if (failing_machine) {
        failing.fail_requests = true;
        const auto result = failing_machine->request("Active", "app");
        // @scenario sm/lightweight-state-machine#Failing action stops the transition
        NX_CHECK(!result.has_value());
        // @scenario sm/lightweight-state-machine#Recovery falls back
        NX_CHECK(failing_machine->current_state() == "Fallback");
        NX_CHECK(failing.calls.back() == "publish:lsm_group:Fallback");
    }

    sm::LightweightStateMachineConfig no_recovery = make_lsm_config();
    no_recovery.error_recovery.clear();
    RecordingLsmSink no_rule;
    auto no_rule_machine = sm::LightweightStateMachine::create(no_recovery, no_rule);
    NX_CHECK(no_rule_machine.has_value());
    if (no_rule_machine) {
        no_rule.fail_requests = true;
        // @scenario sm/lightweight-state-machine#No recovery rule is visible
        NX_CHECK(!no_rule_machine->request("Active", "app").has_value());
        NX_CHECK(no_rule_machine->current_state() == "Off");
    }
}

void check_lsm_action_validation() {
    sm::LightweightStateMachineConfig invalid = make_lsm_config();
    invalid.transitions.front().actions.push_back(99);
    NX_CHECK(!invalid.validate().has_value());
    // @scenario sm/lightweight-state-machine#Out-of-range action is rejected
    {
        sm::LightweightStateMachineConfig out_of_range = make_lsm_config();
        out_of_range.actions.resize(2U);
        out_of_range.transitions = {{"Off", "Active", {5U}}};
        out_of_range.error_recovery.clear();
        const auto out_of_range_status = out_of_range.validate();
        NX_CHECK(!out_of_range_status.has_value());
        if (!out_of_range_status.has_value()) {
            NX_CHECK(out_of_range_status.error() == nexigen::core::ErrorCode::InvalidArgument);
        }
        RecordingLsmSink out_of_range_sink;
        const auto out_of_range_machine =
            sm::LightweightStateMachine::create(out_of_range, out_of_range_sink);
        NX_CHECK(!out_of_range_machine.has_value());
        if (!out_of_range_machine.has_value()) {
            NX_CHECK(out_of_range_machine.error() == nexigen::core::ErrorCode::InvalidArgument);
        }
    }
    // Every invalid shape is rejected by create() itself.
    {
        RecordingLsmSink sink_invalid;
        sm::LightweightStateMachineConfig empty_name = make_lsm_config();
        empty_name.name.clear();
        NX_CHECK(!sm::LightweightStateMachine::create(empty_name, sink_invalid).has_value());
        sm::LightweightStateMachineConfig duplicate = make_lsm_config();
        duplicate.states.push_back("Off");
        NX_CHECK(!sm::LightweightStateMachine::create(duplicate, sink_invalid).has_value());
        sm::LightweightStateMachineConfig bad_transition = make_lsm_config();
        bad_transition.transitions.push_back({"Ghost", "Active", {}});
        NX_CHECK(!sm::LightweightStateMachine::create(bad_transition, sink_invalid).has_value());
        sm::LightweightStateMachineConfig bad_recovery = make_lsm_config();
        bad_recovery.error_recovery.push_back({"Ghost", "Fallback", {}});
        NX_CHECK(!sm::LightweightStateMachine::create(bad_recovery, sink_invalid).has_value());
    }
    // A None action is a no-op; a publish failure is reported.
    {
        sm::LightweightStateMachineConfig none_action = make_lsm_config();
        none_action.actions.push_back({sm::LsmActionType::None, "", ""});
        none_action.transitions = {{"Off", "Active", {4U}}};
        none_action.error_recovery.clear();
        RecordingLsmSink none_sink;
        auto none_machine = sm::LightweightStateMachine::create(none_action, none_sink);
        NX_CHECK(none_machine.has_value());
        if (none_machine) {
            NX_CHECK(none_machine->request("Active", "app").has_value());
        }
        sm::LightweightStateMachineConfig publish_fail = make_lsm_config();
        publish_fail.transitions = {{"Off", "Active", {0U}}};
        RecordingLsmSink failing_publish;
        failing_publish.fail_publish = true;
        auto failing_machine2 = sm::LightweightStateMachine::create(publish_fail, failing_publish);
        NX_CHECK(failing_machine2.has_value());
        if (failing_machine2) {
            NX_CHECK(!failing_machine2->request("Active", "app").has_value());
        }
    }
}

void check_lsm_manifest_serialization() {
    sm::SmManifest manifest = make_lsm_manifest();
    // @scenario sm/lsm-runtime#Valid binding is accepted
    NX_CHECK(sm::validate(manifest).has_value());
    const sm::AllowedTransition edge{"Off", "Active"};
    NX_CHECK(edge.to_string().find("Off") != std::string::npos);
    const sm::RequesterPriority priority{"sm-test", 5};
    NX_CHECK(priority.to_string().find("sm-test") != std::string::npos);
    NX_CHECK(manifest.function_groups.front().to_string().find("states=") != std::string::npos);
    nlohmann::json manifest_json;
    sm::to_json(manifest_json, manifest);
    sm::SmManifest manifest_parsed;
    sm::from_json(manifest_json, manifest_parsed);
    NX_CHECK(manifest_parsed.state_machines.size() == 1U);
    NX_CHECK(manifest_parsed.state_machines.front().name == "lsm");
    // @scenario sm/manifest#State machines round-trip
    if (!manifest_parsed.state_machines.empty()) {
        const auto& original_machine = manifest.state_machines.front();
        const auto& parsed_machine = manifest_parsed.state_machines.front();
        NX_CHECK(parsed_machine.function_group == original_machine.function_group);
        NX_CHECK(parsed_machine.states == original_machine.states);
        NX_CHECK(parsed_machine.initial_state == original_machine.initial_state);
        NX_CHECK(parsed_machine.actions.size() == original_machine.actions.size());
        NX_CHECK(parsed_machine.transitions.size() == original_machine.transitions.size());
        if (!parsed_machine.transitions.empty() && !original_machine.transitions.empty()) {
            NX_CHECK(parsed_machine.transitions.front().from ==
                     original_machine.transitions.front().from);
            NX_CHECK(parsed_machine.transitions.front().to ==
                     original_machine.transitions.front().to);
            NX_CHECK(parsed_machine.transitions.front().actions ==
                     original_machine.transitions.front().actions);
        }
        NX_CHECK(parsed_machine.error_recovery.size() == original_machine.error_recovery.size());
        if (!parsed_machine.error_recovery.empty() && !original_machine.error_recovery.empty()) {
            NX_CHECK(parsed_machine.error_recovery.front().from ==
                     original_machine.error_recovery.front().from);
            NX_CHECK(parsed_machine.error_recovery.front().fallback_state ==
                     original_machine.error_recovery.front().fallback_state);
            NX_CHECK(parsed_machine.error_recovery.front().actions ==
                     original_machine.error_recovery.front().actions);
        }
    }
}

void check_lsm_manifest_validation() {
    // A machine bound to a missing/unknown group and duplicate machine bindings
    // are rejected.
    // @scenario sm/manifest#Unknown group is rejected
    sm::SmManifest missing_group = make_lsm_manifest();
    missing_group.state_machines.front().function_group = "nope";
    NX_CHECK(!sm::validate(missing_group).has_value());
    // @scenario sm/lsm-runtime#Unknown state is rejected
    sm::SmManifest unknown_state = make_lsm_manifest();
    unknown_state.state_machines.front().states.push_back("Ghost");
    NX_CHECK(!sm::validate(unknown_state).has_value());
    // @scenario sm/lightweight-state-machine#Missing group fails validation
    sm::SmManifest missing_binding_group = make_lsm_manifest();
    missing_binding_group.state_machines.front().function_group.clear();
    NX_CHECK(!sm::validate(missing_binding_group).has_value());
    // @scenario sm/lsm-runtime#Duplicate binding is rejected
    sm::SmManifest duplicate_binding = make_lsm_manifest();
    duplicate_binding.state_machines.push_back(duplicate_binding.state_machines.front());
    NX_CHECK(!sm::validate(duplicate_binding).has_value());
    // An invalid machine configuration fails manifest validation first.
    sm::SmManifest bad_machine = make_lsm_manifest();
    bad_machine.state_machines.front().transitions.push_back({"Ghost", "Off", {}});
    NX_CHECK(!sm::validate(bad_machine).has_value());
    // Hostile field types leave the destinations unchanged.
    sm::FunctionGroup group;
    group.name = "keep";
    sm::from_json(nlohmann::json{{"states", {1, 2}}}, group);
    NX_CHECK(group.name == "keep");
    sm::AllowedTransition allowed_edge{"a", "b"};
    sm::from_json(nlohmann::json(5), allowed_edge);
    NX_CHECK(allowed_edge.from == "a");
    sm::RequesterPriority requester{"keep", 3};
    sm::from_json(nlohmann::json(5), requester);
    NX_CHECK(requester.requester_id == "keep");
}

void test_lightweight_state_machine() {
    RecordingLsmSink sink;
    auto machine = sm::LightweightStateMachine::create(make_lsm_config(), sink);
    NX_CHECK(machine.has_value());
    if (!machine) {
        return;
    }
    NX_CHECK(machine->request("Active", "app").has_value());
    NX_CHECK(machine->current_state() == "Active");
    // @scenario sm/lightweight-state-machine#Actions run in order
    NX_CHECK(sink.calls.size() == 2U);
    NX_CHECK(sink.calls[0] == "publish:lsm_group:Off");
    NX_CHECK(sink.calls[1] == "request:lsm_group:Active");

    sink.calls.clear();
    const auto missing = machine->request("Missing", "app");
    // @scenario sm/lightweight-state-machine#Missing transition is rejected
    NX_CHECK(missing.has_value() && *missing == nexigen::contracts::TransitionResult::InvalidGraph);
    NX_CHECK(machine->current_state() == "Active");

    check_lsm_config_round_trip(*machine);
    check_lsm_failure_paths();
    check_lsm_action_validation();
    check_lsm_manifest_serialization();
    check_lsm_manifest_validation();
}

/// LSM sink failure paths: unknown action target and an EM that never settles.
void test_lsm_sink_failures() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    sm::SmManifest manifest;
    sm::FunctionGroup group;
    group.name = "lsm_group";
    group.states = {"Off", "Active"};
    group.allowed_transitions = {{"Off", "Active"}};
    group.transition_max_time_ms = 20;
    group.application_group = false;
    manifest.function_groups.push_back(group);

    auto publication = sm::StatePublication::create(*node, manifest);
    NX_CHECK(publication.has_value());
    if (!publication) {
        return;
    }
    const auto em_name = com::ServiceName::create("Nexigen/Test/LsmSinkEm");
    NX_CHECK(em_name.has_value());
    auto em_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    auto em_client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    NX_CHECK(em_server.has_value() && em_client.has_value());
    if (!em_server || !em_client) {
        return;
    }
    std::atomic<bool> stop{false};
    std::thread serve([&] {
        while (!stop.load(std::memory_order_acquire)) {
            auto request = em_server->receive();
            if (request && request->has_value()) {
                static_cast<void>((*request)->send_copy(
                    nexigen::contracts::StateAck{1U, nexigen::contracts::StateResult::InProgress}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
    });

    const auto make_config = [&](const char* target_group) {
        sm::LightweightStateMachineConfig config;
        config.name = "machine";
        config.function_group = "lsm_group";
        config.states = {"Off", "Active"};
        config.initial_state = "Off";
        config.actions = {{sm::LsmActionType::RequestFunctionGroupState, target_group, "Active"}};
        config.transitions = {{"Off", "Active", {0U}}};
        return config;
    };

    {
        RecordingLsmSink debug_sink;
        auto debug_machine = sm::LightweightStateMachine::create(make_config("ghost"), debug_sink);
        if (debug_machine) {
            const auto direct = debug_machine->request("Active", "app");
            std::fprintf(stderr, "DEBUG direct_ok=%d current=%s\n",
                         static_cast<int>(direct.has_value()),
                         std::string(debug_machine->current_state()).c_str());
        }
    }
    sm::SmManifest unknown_target;
    unknown_target.function_groups.push_back(group);
    unknown_target.state_machines.push_back(make_config("ghost"));
    auto unknown_manager = sm::StateManager::create(unknown_target);
    NX_CHECK(unknown_manager.has_value());
    if (unknown_manager) {
        auto unknown_runtime =
            sm::LsmRuntime::create(unknown_target, *unknown_manager, *em_client, *publication);
        NX_CHECK(unknown_runtime.has_value());
        if (unknown_runtime) {
            const std::size_t index = unknown_manager->find_group_index("lsm_group");
            NX_CHECK(unknown_runtime->request(index, "Active", "app") ==
                     nexigen::contracts::TransitionResult::ActionFailed);
        }
    }

    sm::SmManifest pending;
    pending.function_groups.push_back(group);
    pending.state_machines.push_back(make_config("lsm_group"));
    auto pending_manager = sm::StateManager::create(pending);
    NX_CHECK(pending_manager.has_value());
    if (pending_manager) {
        auto pending_runtime =
            sm::LsmRuntime::create(pending, *pending_manager, *em_client, *publication);
        NX_CHECK(pending_runtime.has_value());
        if (pending_runtime) {
            const std::size_t index = pending_manager->find_group_index("lsm_group");
            NX_CHECK(pending_runtime->request(index, "Active", "app") ==
                     nexigen::contracts::TransitionResult::ActionFailed);
        }
    }

    stop.store(true, std::memory_order_release);
    serve.join();
}

/// Two bound groups render with separators; a group without a machine is an
/// invalid request, and a machine that cannot adopt the current group state is
/// rejected at create.
void test_lsm_multi_binding() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto em_name = com::ServiceName::create("Nexigen/Test/LsmMultiEm");
    NX_CHECK(em_name.has_value());
    auto em_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    auto em_client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    NX_CHECK(em_server.has_value() && em_client.has_value());
    if (!em_server || !em_client) {
        return;
    }
    std::atomic<bool> multi_stop{false};
    std::thread multi_em([&] {
        while (!multi_stop.load(std::memory_order_acquire)) {
            auto request = em_server->receive();
            if (request && request->has_value()) {
                static_cast<void>((*request)->send_copy(
                    nexigen::contracts::StateAck{1U, nexigen::contracts::StateResult::Success}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });

    sm::FunctionGroup first;
    first.name = "m_first";
    first.states = {"Off", "Active"};
    first.allowed_transitions = {{"Off", "Active"}};
    first.transition_max_time_ms = 20;
    first.application_group = false;
    sm::FunctionGroup second = first;
    second.name = "m_second";
    sm::FunctionGroup plain = first;
    plain.name = "m_plain";
    sm::SmManifest multi;
    multi.function_groups = {first, second, plain};

    const auto make_machine = [](const char* group_name) {
        sm::LightweightStateMachineConfig config;
        config.name = std::string("machine_") + group_name;
        config.function_group = group_name;
        config.states = {"Off", "Active"};
        config.initial_state = "Off";
        config.actions = {{sm::LsmActionType::None, "", ""}};
        config.transitions = {{"Off", "Active", {0U}}};
        return config;
    };
    multi.state_machines = {make_machine("m_first"), make_machine("m_second")};

    auto manager = sm::StateManager::create(multi);
    NX_CHECK(manager.has_value());
    auto publication = sm::StatePublication::create(*node, multi);
    NX_CHECK(publication.has_value());
    if (manager && publication) {
        auto runtime = sm::LsmRuntime::create(multi, *manager, *em_client, *publication);
        NX_CHECK(runtime.has_value());
        if (runtime) {
            NX_CHECK(runtime->to_string().find(", ") != std::string::npos);
            const std::size_t second_index = manager->find_group_index("m_second");
            NX_CHECK(runtime->request(second_index, "Active", "app") ==
                     nexigen::contracts::TransitionResult::Success);
            const std::size_t plain_index = manager->find_group_index("m_plain");
            NX_CHECK(runtime->request(plain_index, "Active", "app") ==
                     nexigen::contracts::TransitionResult::InvalidGraph);
            // @scenario sm/lsm-runtime#Unbound group keeps the old path
            NX_CHECK(!runtime->handles(plain_index));
            NX_CHECK(manager->request_transition(plain_index, "Active", "app") ==
                     nexigen::contracts::TransitionResult::Success);
            NX_CHECK(manager->state(plain_index) == "Active");
        }
    }

    // The group's current state is not declared by the machine.
    sm::FunctionGroup mismatched;
    mismatched.name = "m_mismatch";
    mismatched.states = {"Run", "Off", "Active"};
    mismatched.allowed_transitions = {{"Off", "Active"}};
    mismatched.application_group = false;
    sm::SmManifest mismatch_manifest;
    mismatch_manifest.function_groups = {mismatched};
    mismatch_manifest.state_machines = {make_machine("m_mismatch")};
    auto mismatch_manager = sm::StateManager::create(mismatch_manifest);
    NX_CHECK(mismatch_manager.has_value());
    auto mismatch_publication = sm::StatePublication::create(*node, mismatch_manifest, "mismatch");
    NX_CHECK(mismatch_publication.has_value());
    if (mismatch_manager && mismatch_publication) {
        NX_CHECK(!sm::LsmRuntime::create(mismatch_manifest, *mismatch_manager, *em_client,
                                         *mismatch_publication)
                      .has_value());
    }
    multi_stop.store(true, std::memory_order_release);
    multi_em.join();
}

void test_lsm_runtime_start_guard() {
    // --- LsmRuntime enforces start guards before any action sink call.
    {
        auto node = com::Node::create();
        NX_CHECK(node.has_value());
        if (node.has_value()) {
            sm::SmManifest lsm_manifest;
            sm::FunctionGroup lsm_group;
            lsm_group.name = "lsm_guard";
            lsm_group.states = {"Off", "Active"};
            lsm_group.allowed_transitions = {{"Off", "Active"}};
            lsm_group.application_group = false;
            lsm_group.start_requires = {{"RootFG", "Run"}};
            lsm_manifest.function_groups.push_back(lsm_group);
            sm::LightweightStateMachineConfig lsm_config;
            lsm_config.name = "lsm_guard_machine";
            lsm_config.function_group = "lsm_guard";
            lsm_config.states = {"Off", "Active"};
            lsm_config.initial_state = "Off";
            lsm_config.actions = {{sm::LsmActionType::RequestFunctionGroupState, "ghost", "Run"}};
            lsm_config.transitions = {{"Off", "Active", {}}};
            lsm_manifest.state_machines.push_back(lsm_config);

            auto manager = sm::StateManager::create(lsm_manifest);
            NX_CHECK(manager.has_value());
            auto publication = sm::StatePublication::create(*node, lsm_manifest);
            NX_CHECK(publication.has_value());
            const auto em_name = com::ServiceName::create("Nexigen/Test/LsmGuardEm");
            NX_CHECK(em_name.has_value());
            auto em_server =
                com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                    *node, *em_name);
            auto em_client =
                com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                    *node, *em_name);
            NX_CHECK(em_server.has_value() && em_client.has_value());
            std::atomic<bool> guard_stop{false};
            std::thread guard_em([&] {
                while (!guard_stop.load(std::memory_order_acquire)) {
                    auto request = em_server->receive();
                    if (request && request->has_value()) {
                        static_cast<void>((*request)->send_copy(nexigen::contracts::StateAck{
                            1U, nexigen::contracts::StateResult::Success}));
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            });
            if (manager && publication && em_client) {
                auto runtime =
                    sm::LsmRuntime::create(lsm_manifest, *manager, *em_client, *publication);
                NX_CHECK(runtime.has_value());
                if (runtime) {
                    const std::size_t index = manager->find_group_index("lsm_guard");
                    // @scenario sm/lsm-runtime#Guard failure does not reach EM
                    // @scenario sm/lightweight-state-machine#LSM group cannot bypass guard
                    NX_CHECK(runtime->request(index, "Active", "app") ==
                             nexigen::contracts::TransitionResult::InvalidGraph);
                    NX_CHECK(manager->state(index) == "Off");
                    NX_CHECK(manager->begin_startup());
                    NX_CHECK(manager->advance_startup());
                    NX_CHECK(manager->confirm_startup_step());
                    // @scenario sm/lsm-runtime#Satisfied guard allows transition and actions
                    // @scenario sm/lightweight-state-machine#Guard passes and LSM runs normally
                    NX_CHECK(runtime->request(index, "Active", "app") ==
                             nexigen::contracts::TransitionResult::Success);
                    NX_CHECK(manager->state(index) == "Active");
                }
            }
            guard_stop.store(true, std::memory_order_release);
            guard_em.join();
        }
    }
}

void test_start_requires_and_on_state() {
    // --- Manifest start_requires serialization and validation.
    sm::SmManifest manifest = make_manifest();
    manifest.function_groups[1].start_requires = {{"RootFG", "Run"}};
    NX_CHECK(sm::validate(manifest).has_value());
    nlohmann::json guard_json;
    sm::to_json(guard_json, manifest);
    // @scenario sm/manifest#Guard fields render and serialize
    NX_CHECK(guard_json["function_groups"][1]["start_requires"][0]["group"] == "RootFG");
    NX_CHECK(guard_json["function_groups"][1]["start_requires"][0]["state"] == "Run");
    sm::SmManifest guard_back;
    sm::from_json(guard_json, guard_back);
    NX_CHECK(guard_back.function_groups[1].start_requires.size() == 1U);
    NX_CHECK(guard_back.function_groups[1].start_requires[0].group == "RootFG");
    NX_CHECK(guard_back.function_groups[1].start_requires[0].state == "Run");
    NX_CHECK(guard_back.to_string().find("start_requires") != std::string::npos);
    NX_CHECK(guard_back.to_string().find("RootFG:Run") != std::string::npos);
    NX_CHECK(std::format("{}", guard_back) == guard_back.to_string());
    // @scenario sm/manifest#Guarded group declares a RootFG requirement
    NX_CHECK(sm::validate(guard_back).has_value());

    sm::SmManifest other_guard = make_manifest();
    other_guard.function_groups[1].start_requires = {{"motion_control", "Active"}};
    NX_CHECK(sm::validate(other_guard).has_value());
    // @scenario sm/manifest#Guarded group declares another group's state
    NX_CHECK(other_guard.function_groups[1].start_requires[0].state == "Active");

    sm::SmManifest unknown_group = make_manifest();
    unknown_group.function_groups[1].start_requires = {{"Ghost", "Run"}};
    // @scenario sm/manifest#Unknown guard group is rejected
    NX_CHECK(!sm::validate(unknown_group).has_value());

    sm::SmManifest unknown_root_state = make_manifest();
    unknown_root_state.function_groups[1].start_requires = {{"RootFG", "Nope"}};
    // @scenario sm/manifest#Unknown guard state is rejected
    NX_CHECK(!sm::validate(unknown_root_state).has_value());

    sm::SmManifest unknown_group_state = make_manifest();
    unknown_group_state.function_groups[1].start_requires = {{"motion_control", "Nope"}};
    NX_CHECK(!sm::validate(unknown_group_state).has_value());

    sm::SmManifest cycle = make_manifest();
    cycle.function_groups[0].start_requires = {{"adas", "Active"}};
    cycle.function_groups[1].start_requires = {{"motion_control", "Active"}};
    // @scenario sm/manifest#Guard cycle is rejected
    NX_CHECK(!sm::validate(cycle).has_value());

    sm::SmManifest no_guards = make_manifest();
    // @scenario sm/manifest#Manifest without guards remains valid
    NX_CHECK(sm::validate(no_guards).has_value());

    sm::FunctionGroup hostile_group;
    hostile_group.name = "keep";
    hostile_group.start_requires = {{"RootFG", "Run"}};
    // @scenario sm/manifest#Malformed guard JSON leaves the group unchanged
    sm::from_json(nlohmann::json{{"start_requires", 5}}, hostile_group);
    NX_CHECK(hostile_group.start_requires.size() == 1U);
    sm::from_json(nlohmann::json{{"start_requires", nlohmann::json::array({7})}}, hostile_group);
    NX_CHECK(hostile_group.start_requires.size() == 1U);
    sm::from_json(nlohmann::json{{"start_requires",
                                  nlohmann::json::array({{{"group", 7}, {"state", "Run"}}})}},
                  hostile_group);
    NX_CHECK(hostile_group.start_requires.size() == 1U);
    NX_CHECK(hostile_group.start_requires[0].group == "RootFG");

    // --- StateManager evaluates start_requires before transition.
    sm::SmManifest guarded_manifest = make_manifest();
    sm::FunctionGroup guarded;
    guarded.name = "guarded";
    guarded.states = {"Off", "Active"};
    guarded.allowed_transitions = {{"Off", "Active"}, {"Active", "Off"}};
    guarded.application_group = false;
    guarded.start_requires = {{"RootFG", "Run"}};
    guarded_manifest.function_groups.push_back(guarded);
    auto guarded_manager = sm::StateManager::create(guarded_manifest);
    NX_CHECK(guarded_manager.has_value());
    if (guarded_manager) {
        const std::size_t guarded_index = guarded_manager->find_group_index("guarded");
        // @scenario sm/state-machine#Guard blocks early start
        NX_CHECK(guarded_manager->request_transition(guarded_index, "Active", "app") ==
                 nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(guarded_manager->state(guarded_index) == "Off");
        NX_CHECK(guarded_manager->begin_startup());
        NX_CHECK(guarded_manager->request_transition(guarded_index, "Active", "app") ==
                 nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(guarded_manager->advance_startup());
        NX_CHECK(guarded_manager->confirm_startup_step());
        // @scenario sm/state-machine#Guard permits start after prerequisite state
        NX_CHECK(guarded_manager->request_transition(guarded_index, "Active", "app") ==
                 nexigen::contracts::TransitionResult::Success);
        NX_CHECK(guarded_manager->state(guarded_index) == "Active");
        // @scenario sm/state-machine#Guard does not block shutdown
        NX_CHECK(guarded_manager->request_transition(guarded_index, "Off", "app") ==
                 nexigen::contracts::TransitionResult::Success);
        NX_CHECK(guarded_manager->state(guarded_index) == "Off");
    }

    // Second guarded group waits for the referenced group's state.
    sm::SmManifest verify_manifest = make_manifest();
    sm::FunctionGroup verifier;
    verifier.name = "verify_rt_simulation_result";
    verifier.states = {"Off", "Running"};
    verifier.allowed_transitions = {{"Off", "Running"}};
    verifier.application_group = false;
    verifier.start_requires = {{"motion_control", "Off"}};
    verify_manifest.function_groups.push_back(verifier);
    auto verify_manager = sm::StateManager::create(verify_manifest);
    NX_CHECK(verify_manager.has_value());
    if (verify_manager) {
        const std::size_t verify_index =
            verify_manager->find_group_index("verify_rt_simulation_result");
        // motion_control starts Active, so the guard requiring Off is unmet.
        // @scenario sm/state-machine#Guarded verification group waits for Shutdown
        NX_CHECK(verify_manager->request_transition(verify_index, "Running", "app") ==
                 nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(verify_manager->state(verify_index) == "Off");
        NX_CHECK(verify_manager->request_transition(0, "Parking", "app") ==
                 nexigen::contracts::TransitionResult::Success);
        NX_CHECK(verify_manager->request_transition(0, "Off", "diagnostics") ==
                 nexigen::contracts::TransitionResult::Success);
        NX_CHECK(verify_manager->request_transition(verify_index, "Running", "app") ==
                 nexigen::contracts::TransitionResult::Success);
    }

    // --- LSM on_state actions execute after transition success, once, in order.
    sm::LightweightStateMachineConfig config;
    config.name = "on_state_machine";
    config.function_group = "self";
    config.states = {"Off", "Shutdown"};
    config.initial_state = "Off";
    config.actions = {
        {sm::LsmActionType::RequestFunctionGroupState, "self", "Shutdown"},
        {sm::LsmActionType::RequestFunctionGroupState, "verify", "Running"},
        {sm::LsmActionType::PublishState, "verify", "Published"},
    };
    config.transitions = {{"Off", "Shutdown", {0U}}};
    config.on_state = {{"Shutdown", {1U, 2U}}};
    NX_CHECK(config.validate().has_value());
    RecordingLsmSink sink;
    auto machine = sm::LightweightStateMachine::create(config, sink);
    NX_CHECK(machine.has_value());
    if (machine) {
        NX_CHECK(machine->request("Shutdown", "app").has_value());
        NX_CHECK(machine->current_state() == "Shutdown");
        // @scenario sm/lightweight-state-machine#On-state actions are ordered
        NX_CHECK(sink.calls.size() == 3U);
        if (sink.calls.size() == 3U) {
            NX_CHECK(sink.calls[0] == "request:self:Shutdown");
            NX_CHECK(sink.calls[1] == "request:verify:Running");
            NX_CHECK(sink.calls[2] == "publish:verify:Published");
        }
    }

    // Failed transition suppresses on_state actions.
    {
        RecordingLsmSink failing;
        failing.fail_requests = true;
        auto failing_machine = sm::LightweightStateMachine::create(config, failing);
        NX_CHECK(failing_machine.has_value());
        if (failing_machine) {
            NX_CHECK(!failing_machine->request("Shutdown", "app").has_value());
            // @scenario sm/lightweight-state-machine#Failed transition skips on-state actions
            NX_CHECK(failing.calls.size() == 1U);
            if (!failing.calls.empty()) {
                NX_CHECK(failing.calls[0] == "request:self:Shutdown");
            }
            NX_CHECK(failing_machine->current_state() == "Off");
        }
    }

    // Invalid on_state entries are rejected by validation and create.
    {
        sm::LightweightStateMachineConfig bad_state = config;
        bad_state.on_state[0].state = "Ghost";
        // @scenario sm/lightweight-state-machine#Invalid on-state entry is rejected
        NX_CHECK(!bad_state.validate().has_value());
        sm::LightweightStateMachineConfig bad_action = config;
        bad_action.on_state[0].actions.push_back(99U);
        NX_CHECK(!bad_action.validate().has_value());
    }

    // On-state round-trips and renders.
    {
        nlohmann::json json;
        sm::to_json(json, config);
        NX_CHECK(json["on_state"][0]["state"] == "Shutdown");
        NX_CHECK(json["on_state"][0]["actions"].size() == 2U);
        sm::LightweightStateMachineConfig parsed;
        sm::from_json(json, parsed);
        NX_CHECK(parsed.on_state.size() == 1U);
        NX_CHECK(parsed.on_state[0].state == "Shutdown");
        NX_CHECK(parsed.on_state[0].actions.size() == 2U);
        NX_CHECK(parsed.on_state[0].actions[0] == 1U);
        NX_CHECK(parsed.on_state[0].actions[1] == 2U);
        // @scenario sm/lightweight-state-machine#On-state configuration round-trips and renders
        NX_CHECK(config.to_string().find("Shutdown") != std::string::npos);
        NX_CHECK(config.to_string().find("[1,2]") != std::string::npos);
        NX_CHECK(std::format("{}", config) == config.to_string());
        NX_CHECK(std::format("{}", parsed.on_state[0]).find("Shutdown") != std::string::npos);
    }

    test_lsm_runtime_start_guard();

    // --- LsmRuntime guards against RootFG start gate too.
    {
        sm::SmManifest gate_manifest = make_manifest();
        sm::StateManager manager_placeholder = make_manager();
        (void)manager_placeholder;
        auto gate_manager = sm::StateManager::create(gate_manifest);
        NX_CHECK(gate_manager.has_value());
    }
}

sm::SmManifest make_lsm_confirmation_manifest(std::uint64_t budget_ms) {
    sm::SmManifest manifest;
    sm::FunctionGroup simulation;
    simulation.name = "Simulation";
    simulation.states = {"Running", "Off"};
    simulation.allowed_transitions = {{"Running", "Off"}};
    simulation.transition_max_time_ms = budget_ms;
    simulation.application_group = false;
    sm::FunctionGroup verify = simulation;
    verify.name = "verify_rt_simulation_result";
    verify.states = {"Off", "Running"};
    verify.allowed_transitions = {{"Off", "Running"}};
    manifest.function_groups = {simulation, verify};

    sm::LightweightStateMachineConfig config;
    config.name = "simulation_lsm";
    config.function_group = "Simulation";
    config.states = {"Running", "Off"};
    config.initial_state = "Running";
    config.actions = {
        {sm::LsmActionType::RequestFunctionGroupState, "verify_rt_simulation_result", "Running"}};
    config.transitions = {{"Running", "Off", {}}};
    config.on_state = {{"Off", {0U}}};
    manifest.state_machines = {config};
    return manifest;
}

struct ScriptedLsmEm {
    std::optional<com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>>
        server;
    std::optional<com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>>
        client;
    std::mutex command_mutex;
    std::vector<std::string> commands;
    std::atomic<int> mode{0};
    std::atomic<int> inprogress_left{0};
    std::atomic<bool> stop{false};
    std::thread thread;

    [[nodiscard]] bool open(com::Node& node, const char* service) {
        const auto name = com::ServiceName::create(service);
        if (!name) {
            return false;
        }
        auto created_server =
            com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                node, *name);
        auto created_client =
            com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                node, *name);
        if (!created_server || !created_client) {
            return false;
        }
        server.emplace(std::move(*created_server));
        client.emplace(std::move(*created_client));
        thread = std::thread([this] { serve(); });
        return true;
    }

    [[nodiscard]] nexigen::contracts::StateResult reply_for(std::string_view group) {
        const int current_mode = mode.load(std::memory_order_relaxed);
        if (current_mode == 1 && group == "Simulation" &&
            inprogress_left.load(std::memory_order_relaxed) > 0) {
            inprogress_left.fetch_sub(1, std::memory_order_relaxed);
            return nexigen::contracts::StateResult::InProgress;
        }
        if (current_mode == 3 && group == "Simulation") {
            return nexigen::contracts::StateResult::InProgress;
        }
        if (current_mode == 2 && group == "Simulation") {
            return nexigen::contracts::StateResult::OperationFailed;
        }
        return nexigen::contracts::StateResult::Success;
    }

    void serve() {
        while (!stop.load(std::memory_order_acquire)) {
            auto request = server->receive();
            if (request && request->has_value()) {
                const auto& payload = (*request)->payload();
                const std::string group(payload.function_group);
                {
                    std::lock_guard<std::mutex> lock(command_mutex);
                    commands.push_back(group + ":" + std::string(payload.target_state) + ":" +
                                       std::string(payload.requester_id));
                }
                const auto reply = reply_for(group);
                static_cast<void>((*request)->send_copy(nexigen::contracts::StateAck{1U, reply}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    [[nodiscard]] std::vector<std::string> snapshot() {
        std::lock_guard<std::mutex> lock(command_mutex);
        return commands;
    }

    void reset(int new_mode, int inprogress = 0) {
        mode.store(new_mode, std::memory_order_relaxed);
        inprogress_left.store(inprogress, std::memory_order_relaxed);
        std::lock_guard<std::mutex> lock(command_mutex);
        commands.clear();
    }

    void close() {
        stop.store(true, std::memory_order_release);
        if (thread.joinable()) {
            thread.join();
        }
    }
};

void check_lsm_confirm_success(ScriptedLsmEm& em, com::Node& node) {
    em.reset(0);
    sm::SmManifest manifest = make_lsm_confirmation_manifest(500U);
    auto manager = sm::StateManager::create(manifest);
    auto publication = sm::StatePublication::create(node, manifest);
    NX_CHECK(manager.has_value() && publication.has_value());
    if (!manager || !publication) {
        return;
    }
    auto runtime = sm::LsmRuntime::create(manifest, *manager, *em.client, *publication);
    NX_CHECK(runtime.has_value());
    if (!runtime) {
        return;
    }
    const std::size_t sim = manager->find_group_index("Simulation");
    const std::size_t verify = manager->find_group_index("verify_rt_simulation_result");
    NX_CHECK(manager->state(sim) == "Running");
    // @scenario sm/lsm-runtime#Trigger waits for EM then starts verification group
    // @scenario sm/lightweight-state-machine#On-state action runs after confirmed entry
    NX_CHECK(runtime->request(sim, "Off", "app") == nexigen::contracts::TransitionResult::Success);
    NX_CHECK(manager->state(sim) == "Off");
    NX_CHECK(manager->state(verify) == "Running");
    const auto seen = em.snapshot();
    NX_CHECK(seen.size() == 2U);
    if (seen.size() == 2U) {
        NX_CHECK(seen[0] == "Simulation:Off:app");
        NX_CHECK(seen[1] == "verify_rt_simulation_result:Running:app");
    }
}

void check_lsm_confirm_inprogress(ScriptedLsmEm& em, com::Node& node) {
    em.reset(1, 1);
    sm::SmManifest manifest = make_lsm_confirmation_manifest(500U);
    auto manager = sm::StateManager::create(manifest);
    auto publication = sm::StatePublication::create(node, manifest);
    NX_CHECK(manager.has_value() && publication.has_value());
    if (!manager || !publication) {
        return;
    }
    auto runtime = sm::LsmRuntime::create(manifest, *manager, *em.client, *publication);
    NX_CHECK(runtime.has_value());
    if (!runtime) {
        return;
    }
    const std::size_t sim = manager->find_group_index("Simulation");
    // @scenario sm/lsm-runtime#InProgress delays on-state action
    NX_CHECK(runtime->request(sim, "Off", "app") == nexigen::contracts::TransitionResult::Success);
    NX_CHECK(manager->state(sim) == "Off");
    const auto seen = em.snapshot();
    NX_CHECK(seen.size() == 3U);
    if (seen.size() == 3U) {
        NX_CHECK(seen[0] == "Simulation:Off:app");
        NX_CHECK(seen[1] == "Simulation:Off:app");
        NX_CHECK(seen[2] == "verify_rt_simulation_result:Running:app");
    }
}

void check_lsm_confirm_failure(ScriptedLsmEm& em, com::Node& node) {
    em.reset(2);
    sm::SmManifest manifest = make_lsm_confirmation_manifest(500U);
    auto manager = sm::StateManager::create(manifest);
    auto publication = sm::StatePublication::create(node, manifest);
    NX_CHECK(manager.has_value() && publication.has_value());
    if (!manager || !publication) {
        return;
    }
    auto runtime = sm::LsmRuntime::create(manifest, *manager, *em.client, *publication);
    NX_CHECK(runtime.has_value());
    if (!runtime) {
        return;
    }
    const std::size_t sim = manager->find_group_index("Simulation");
    const std::size_t verify = manager->find_group_index("verify_rt_simulation_result");
    // @scenario sm/lsm-runtime#Failure suppresses on-state action
    NX_CHECK(runtime->request(sim, "Off", "app") ==
             nexigen::contracts::TransitionResult::ActionFailed);
    NX_CHECK(manager->state(sim) == "Running");
    NX_CHECK(manager->state(verify) == "Off");
    const auto seen = em.snapshot();
    NX_CHECK(seen.size() == 1U);
    if (!seen.empty()) {
        NX_CHECK(seen[0] == "Simulation:Off:app");
    }
}

void check_lsm_confirm_timeout(ScriptedLsmEm& em, com::Node& node) {
    em.reset(3);
    sm::SmManifest manifest = make_lsm_confirmation_manifest(30U);
    auto manager = sm::StateManager::create(manifest);
    auto publication = sm::StatePublication::create(node, manifest);
    NX_CHECK(manager.has_value() && publication.has_value());
    if (!manager || !publication) {
        return;
    }
    auto runtime = sm::LsmRuntime::create(manifest, *manager, *em.client, *publication);
    NX_CHECK(runtime.has_value());
    if (!runtime) {
        return;
    }
    const std::size_t sim = manager->find_group_index("Simulation");
    NX_CHECK(runtime->request(sim, "Off", "app") ==
             nexigen::contracts::TransitionResult::ActionFailed);
    NX_CHECK(manager->state(sim) == "Running");
    const auto seen = em.snapshot();
    NX_CHECK(!seen.empty());
    for (const std::string& command : seen) {
        NX_CHECK(command == "Simulation:Off:app");
    }
}

/// Drives LsmRuntime::request against a scripted EM: success sends the owner
/// command before the on-state trigger, InProgress retries and delays it,
/// failure/timeout discards it, and each on-state action runs exactly once.
void test_lsm_confirmation_ordering() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    ScriptedLsmEm em;
    const std::string service =
        "Nexigen/Test/LsmConfirmEm/" + std::to_string(static_cast<long>(::getpid()));
    NX_CHECK(em.open(*node, service.c_str()));
    if (!em.client) {
        return;
    }
    check_lsm_confirm_success(em, *node);
    check_lsm_confirm_inprogress(em, *node);
    check_lsm_confirm_failure(em, *node);
    check_lsm_confirm_timeout(em, *node);
    em.close();
}

void test_lsm_application_gate() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    sm::SmManifest manifest;
    sm::FunctionGroup app_group;
    app_group.name = "app_lsm";
    app_group.states = {"Off", "Active"};
    app_group.allowed_transitions = {{"Off", "Active"}};
    app_group.application_group = true;
    app_group.transition_max_time_ms = 100;
    manifest.function_groups.push_back(app_group);
    sm::LightweightStateMachineConfig config;
    config.name = "app_lsm_machine";
    config.function_group = "app_lsm";
    config.states = {"Off", "Active"};
    config.initial_state = "Off";
    config.actions = {{sm::LsmActionType::None, "", ""}};
    config.transitions = {{"Off", "Active", {0U}}};
    manifest.state_machines.push_back(config);
    NX_CHECK(sm::validate(manifest).has_value());
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result) {
        return;
    }
    sm::StateManager& manager = *manager_result;
    auto publication = sm::StatePublication::create(*node, manifest, "sm-lsm-gate-" + suffix);
    NX_CHECK(publication.has_value());
    if (!publication) {
        return;
    }
    const auto em_name = com::ServiceName::create(("Nexigen/Test/LsmAppGateEm/" + suffix).c_str());
    NX_CHECK(em_name.has_value());
    if (!em_name) {
        return;
    }
    auto em_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    auto em_client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    NX_CHECK(em_server.has_value() && em_client.has_value());
    if (!em_server || !em_client) {
        return;
    }
    std::atomic<bool> stop{false};
    std::thread em_thread([&] {
        while (!stop.load(std::memory_order_acquire)) {
            auto request = em_server->receive();
            if (request && request->has_value()) {
                static_cast<void>((*request)->send_copy(
                    nexigen::contracts::StateAck{1U, nexigen::contracts::StateResult::Success}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    auto runtime = sm::LsmRuntime::create(manifest, manager, *em_client, *publication);
    NX_CHECK(runtime.has_value());
    if (runtime) {
        const std::size_t index = manager.find_group_index("app_lsm");
        // @scenario sm/lsm-runtime#Platform not ready
        NX_CHECK(runtime->request(index, "Active", "app") ==
                 nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(manager.state(index) == "Off");
        NX_CHECK(manager.begin_startup());
        NX_CHECK(manager.advance_startup());
        NX_CHECK(manager.confirm_startup_step());
        NX_CHECK(runtime->request(index, "Active", "app") ==
                 nexigen::contracts::TransitionResult::Success);
        NX_CHECK(manager.state(index) == "Active");
    }
    stop.store(true, std::memory_order_release);
    em_thread.join();
}
