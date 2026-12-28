#include "sm_test_support.hpp"

void test_vocabulary() {
    for (const nexigen::contracts::TransitionResult value :
         {nexigen::contracts::TransitionResult::Success,
          nexigen::contracts::TransitionResult::RejectedByPriority,
          nexigen::contracts::TransitionResult::RejectedByUpdate,
          nexigen::contracts::TransitionResult::InvalidGraph,
          nexigen::contracts::TransitionResult::Timeout,
          nexigen::contracts::TransitionResult::ActionFailed}) {
        // @scenario sm/state-machine#TransitionResult round-trips
        const std::string_view name = to_string(value);
        NX_CHECK(!name.empty());
        nexigen::contracts::TransitionResult back{};
        NX_CHECK(from_string(name, back));
        NX_CHECK(back == value);
        nlohmann::json j;
        to_json(j, value);
        NX_CHECK(j == std::string(name));
        nexigen::contracts::TransitionResult parsed{};
        from_json(j, parsed);
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == std::string(name));
    }
    for (const sm::RootFG value : {sm::RootFG::Off, sm::RootFG::Startup, sm::RootFG::Verify,
                                   sm::RootFG::Run, sm::RootFG::Shutdown, sm::RootFG::Restart}) {
        const std::string_view name = to_string(value);
        NX_CHECK(!name.empty());
        sm::RootFG back{};
        NX_CHECK(from_string(name, back));
        NX_CHECK(back == value);
        nlohmann::json j;
        to_json(j, value);
        NX_CHECK(j == std::string(name));
        sm::RootFG parsed{};
        from_json(j, parsed);
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == std::string(name));
    }
    sm::RootFG legacy_state = sm::RootFG::Off;
    NX_CHECK(!sm::from_string("NormalRunning", legacy_state));
    NX_CHECK(legacy_state == sm::RootFG::Off);
    NX_CHECK(to_string(std::bit_cast<sm::RootFG>(
                 static_cast<std::underlying_type_t<sm::RootFG>>(0x7f))) == "Unknown");
    for (const sm::LsmActionType value :
         {sm::LsmActionType::None, sm::LsmActionType::RequestFunctionGroupState,
          sm::LsmActionType::PublishState}) {
        // @scenario sm/lightweight-state-machine#Action type round-trips
        const std::string_view name = to_string(value);
        NX_CHECK(!name.empty());
        sm::LsmActionType from_name = sm::LsmActionType::None;
        NX_CHECK(sm::from_string(name, from_name));
        NX_CHECK(from_name == value);
        NX_CHECK(std::format("{}", value) == std::string(name));
        nlohmann::json j;
        to_json(j, value);
        NX_CHECK(j == std::string(name));
        sm::LsmActionType parsed = sm::LsmActionType::None;
        from_json(j, parsed);
        NX_CHECK(parsed == value);
        from_json(nlohmann::json(7), parsed);
        NX_CHECK(parsed == value);
    }
    static_assert(com::concepts::Message<nexigen::contracts::TriggerRequest>);
    static_assert(com::concepts::Message<nexigen::contracts::TriggerResponse>);
    static_assert(com::concepts::Message<nexigen::contracts::RecoveryNotification>);
    static_assert(com::concepts::Message<nexigen::contracts::GroupStatePayload>);
    static_assert(com::concepts::Message<sm::TransitionPreparationPayload>);
    NX_CHECK(to_string(std::bit_cast<nexigen::contracts::TransitionResult>(
                 static_cast<std::underlying_type_t<nexigen::contracts::TransitionResult>>(
                     0x7f))) == "Unknown");
}

void test_state_machine() {
    // @scenario sm/manifest#Manifest configures the arbitration
    // Invalid transition is rejected and the state stays.
    {
        sm::StateManager manager = make_manager();
        // @scenario sm/state-machine#Invalid transition is rejected
        const nexigen::contracts::TransitionResult result =
            manager.request_transition(0, "Off", "app");
        NX_CHECK(result == nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(manager.state(0) == "Active");
    }

    // Valid transition is applied.
    {
        sm::StateManager manager = make_manager();
        // @scenario sm/state-machine#Valid transition is applied
        const nexigen::contracts::TransitionResult result =
            manager.request_transition(0, "Parking", "app");
        NX_CHECK(result == nexigen::contracts::TransitionResult::Success);
        NX_CHECK(manager.state(0) == "Parking");
    }

    // @scenario sm/state-machine#RootFG has the mandatory state vocabulary
    {
        sm::StateManager manager = make_manager();
        NX_CHECK(to_string(manager.root_fg()) == "Off");
        NX_CHECK(to_string(sm::RootFG::Startup) == "Startup");
        NX_CHECK(to_string(sm::RootFG::Verify) == "Verify");
        NX_CHECK(to_string(sm::RootFG::Run) == "Run");
        NX_CHECK(to_string(sm::RootFG::Shutdown) == "Shutdown");
        NX_CHECK(to_string(sm::RootFG::Restart) == "Restart");
    }

    // Arbitration: a higher-priority requester wins over the lower holder.
    {
        sm::StateManager manager = make_manager();
        NX_CHECK(manager.request_transition(0, "Parking", "app") ==
                 nexigen::contracts::TransitionResult::Success);
        // diagnostics (50) can move it further; app (10) cannot reverse it.
        // @scenario sm/state-machine#Higher priority wins
        NX_CHECK(manager.request_transition(0, "Off", "diagnostics") ==
                 nexigen::contracts::TransitionResult::Success);
        NX_CHECK(manager.request_transition(0, "Parking", "app") ==
                 nexigen::contracts::TransitionResult::RejectedByPriority);
        NX_CHECK(manager.state(0) == "Off");
        // phm (90) always wins.
        NX_CHECK(manager.request_transition(0, "Parking", "phm") ==
                 nexigen::contracts::TransitionResult::Success);
    }

    // Startup/shutdown sequencing: Off -> Startup -> Verify -> Run for
    // wake-up, Run -> Shutdown -> Off for shutdown, Restart -> Startup for a
    // fast reboot that does not pass through Off.
    {
        sm::StateManager manager = make_manager();
        NX_CHECK(manager.root_fg() == sm::RootFG::Off);
        NX_CHECK(!manager.advance_startup()); // out of order from Off
        NX_CHECK(manager.begin_startup());
        NX_CHECK(manager.root_fg() == sm::RootFG::Startup);
        NX_CHECK(manager.advance_startup());
        NX_CHECK(manager.root_fg() == sm::RootFG::Verify);
        NX_CHECK(manager.confirm_startup_step());
        NX_CHECK(manager.root_fg() == sm::RootFG::Run);

        // @scenario sm/state-machine#Restart re-enters startup without power-off
        NX_CHECK(manager.begin_restart());
        NX_CHECK(manager.root_fg() == sm::RootFG::Restart);
        NX_CHECK(manager.advance_restart());
        NX_CHECK(manager.root_fg() == sm::RootFG::Startup);
        NX_CHECK(manager.advance_startup());
        NX_CHECK(manager.confirm_startup_step());

        NX_CHECK(manager.request_transition(1, "Active", "app") ==
                 nexigen::contracts::TransitionResult::Success);
        // @scenario sm/state-machine#Shutdown sequences the groups
        manager.begin_shutdown();
        NX_CHECK(manager.root_fg() == sm::RootFG::Shutdown);
        NX_CHECK(manager.state(1) == "Off");
        NX_CHECK(manager.complete_shutdown());
        NX_CHECK(manager.root_fg() == sm::RootFG::Off);
        NX_CHECK(!manager.complete_shutdown());
        NX_CHECK(!manager.advance_restart());
        NX_CHECK(!manager.begin_restart());
    }

    // Application groups wait for RootFG::Run: no application group
    // starts while the root foundation is in Startup/Verify.
    {
        sm::StateManager manager = make_manager();
        // @scenario sm/state-machine#Application groups wait for RootFG Run
        NX_CHECK(manager.request_transition(1, "Active", "app") ==
                 nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(manager.state(1) == "Off");
        NX_CHECK(manager.begin_startup());
        NX_CHECK(!manager.application_groups_may_start());
        NX_CHECK(manager.request_transition(1, "Active", "app") ==
                 nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(manager.advance_startup());
        NX_CHECK(manager.request_transition(1, "Active", "app") ==
                 nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(manager.state(1) == "Off");
        NX_CHECK(manager.confirm_startup_step());
        NX_CHECK(manager.application_groups_may_start());
        NX_CHECK(manager.request_transition(1, "Active", "app") ==
                 nexigen::contracts::TransitionResult::Success);
        NX_CHECK(manager.state(1) == "Active");
    }

    // Diagnostics render RootFG + group states.
    {
        sm::StateManager manager = make_manager();
        const std::string text = manager.to_string();
        NX_CHECK(text.find("root_fg=Off") != std::string::npos);
        NX_CHECK(text.find("motion_control=Active") != std::string::npos);
        NX_CHECK(to_string(manager) == text);
        NX_CHECK(std::format("{}", manager) == text);
    }
}

void test_startup_gates() {
    sm::SmManifest manifest = make_manifest();
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result) {
        return;
    }
    sm::StateManager& manager = *manager_result;
    NX_CHECK(manager.begin_startup());
    NX_CHECK(!manager.begin_startup());
    NX_CHECK(manager.advance_startup());
    NX_CHECK(!manager.advance_startup());
    NX_CHECK(manager.confirm_startup_step());
    NX_CHECK(!manager.confirm_startup_step());
    NX_CHECK(manager.begin_restart());
    NX_CHECK(manager.advance_restart());
    NX_CHECK(!manager.advance_restart());
    NX_CHECK(!manager.begin_restart());
    NX_CHECK(!manager.complete_shutdown());
    // An application group update before RootFG::Run is rejected.
    {
        auto node = com::Node::create();
        NX_CHECK(node.has_value());
        const auto em_name = com::ServiceName::create("Nexigen/Test/StartupGateEm");
        NX_CHECK(em_name.has_value());
        auto em_client =
            com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                *node, *em_name);
        NX_CHECK(em_client.has_value());
        sm::SmManifest gate_manifest;
        sm::FunctionGroup gate_group;
        gate_group.name = "gate_group";
        gate_group.states = {"Off", "Run", "Update"};
        gate_group.allowed_transitions = {{"Run", "Update"}, {"Update", "Run"}};
        gate_group.application_group = true;
        gate_manifest.function_groups.push_back(gate_group);
        auto gate_manager = sm::StateManager::create(gate_manifest);
        NX_CHECK(gate_manager.has_value());
        if (em_client && gate_manager) {
            sm::UpdateCoordinator coordinator(*gate_manager, *em_client, "sm");
            sm::UpdateRequest request{};
            std::snprintf(request.function_group, sizeof(request.function_group), "%s",
                          "gate_group");
            std::snprintf(request.update_id, sizeof(request.update_id), "%s", "u1");
            request.action = sm::UpdateAction::Start;
            NX_CHECK(coordinator.handle(request).result == sm::UpdateResult::Rejected);
        }
    }

    // An over-long group name makes the publication service name unusable.
    {
        auto node = com::Node::create();
        NX_CHECK(node.has_value());
        sm::SmManifest long_manifest;
        sm::FunctionGroup long_group;
        long_group.name = std::string(300, 'G');
        long_group.states = {"Off"};
        long_manifest.function_groups.push_back(long_group);
        if (node) {
            NX_CHECK(!sm::StatePublication::create(*node, long_manifest).has_value());
        }
        sm::SmManifest pub_manifest = make_manifest();
        auto first = sm::StatePublication::create(*node, pub_manifest);
        NX_CHECK(first.has_value());
        if (first) {
            // A second publication on the same group services cannot open.
            NX_CHECK(!sm::StatePublication::create(*node, pub_manifest).has_value());
        }
    }

    // A transition to the current state is an invalid graph edge.
    const std::size_t index = manager.find_group_index("motion_control");
    NX_CHECK(manager.request_transition(index, manager.state(index), "sm") ==
             nexigen::contracts::TransitionResult::InvalidGraph);
}

void test_ipc() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());

    // Current-state publication: a late reader reads the latest value.
    {
        sm::StateManager manager = make_manager();
        auto publication = sm::StatePublication::create(*node, make_manifest());
        NX_CHECK(publication.has_value());
        NX_CHECK(publication->publish(0, "Parking").has_value());
        const auto field_name = com::ServiceName::create("Nexigen/SM/Status");
        NX_CHECK(field_name.has_value());
        auto listener =
            com::FieldListener<nexigen::contracts::SmStatusSnapshot>::open(*node, *field_name);
        NX_CHECK(listener.has_value());
        const auto snapshot = listener->get();
        NX_CHECK(snapshot.group_count == 2U && snapshot.groups[0].name_text() == "motion_control" &&
                 snapshot.groups[0].state_text() == "Parking");
        NX_CHECK(publication->to_string().find("groups=2") != std::string::npos);
    }

    // Prepare-for-transition: the pre-notification reaches a subscriber.
    {
        const auto prep_name = com::ServiceName::create("Nexigen/Test/Preparation");
        NX_CHECK(prep_name.has_value());
        auto preparation = sm::TransitionPreparation::create(*node, *prep_name);
        NX_CHECK(preparation.has_value());
        auto subscriber =
            com::Subscriber<sm::TransitionPreparationPayload>::create(*node, *prep_name);
        NX_CHECK(subscriber.has_value());

        NX_CHECK(preparation->notify("SafeState").has_value());
        bool observed = false;
        for (int i = 0; i < 200 && !observed; ++i) {
            auto received = subscriber->receive();
            NX_CHECK(received.has_value());
            if (received->has_value()) {
                observed = std::string((*received)->payload().target_state) == "SafeState";
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
        NX_CHECK(observed);
    }
}

void test_recovery_handler() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto channel = com::ServiceName::create("Nexigen/Test/SmRecovery");
    const auto event = com::ServiceName::create("Nexigen/Test/SmRecoveryEvent");
    NX_CHECK(channel.has_value());
    NX_CHECK(event.has_value());

    const auto ack_channel = com::ServiceName::create("Nexigen/Test/SmRecoveryAck");
    const auto ack_event = com::ServiceName::create("Nexigen/Test/SmRecoveryAckEvent");
    NX_CHECK(ack_channel.has_value() && ack_event.has_value());

    sm::StateManager manager = make_manager();
    auto handler =
        sm::RecoveryHandler::create(*node, *channel, *event, *ack_channel, *ack_event, manager);
    NX_CHECK(handler.has_value());

    // Mock PHM: publish a fault notification and raise the wake event.
    auto notifier =
        com::Publisher<nexigen::contracts::RecoveryNotification>::create(*node, *channel);
    auto event_notifier = com::EventNotifier::create(*node, *event);
    auto ack_subscriber =
        com::Subscriber<nexigen::contracts::RecoveryAck>::create(*node, *ack_channel);
    NX_CHECK(notifier.has_value());
    NX_CHECK(event_notifier.has_value());
    NX_CHECK(ack_subscriber.has_value());

    const auto publish_fault = [&](std::uint64_t request_id, std::string_view group) {
        nexigen::contracts::RecoveryNotification fault{};
        fault.request_id = request_id;
        std::snprintf(fault.function_group, sizeof(fault.function_group), "%.*s",
                      static_cast<int>(group.size()), group.data());
        auto loaned = notifier->loan_uninit();
        NX_CHECK(loaned.has_value());
        auto sample = loaned->write_payload(fault);
        NX_CHECK(notifier->send(std::move(sample)).has_value());
        NX_CHECK(event_notifier->notify().has_value());
    };
    const auto read_ack = [&]() -> std::optional<nexigen::contracts::RecoveryAck> {
        auto received = ack_subscriber->receive();
        if (!received || !received->has_value()) {
            return std::nullopt;
        }
        return (*received)->payload();
    };

    // Without an actuation callback the SM cannot take the group over.
    publish_fault(41, "motion_control");
    handler->handle_pending();
    const auto unavailable = read_ack();
    NX_CHECK(unavailable.has_value());
    NX_CHECK(unavailable->request_id == 41U);
    // @scenario sm/recovery-handler#No Execution Manager rejects
    NX_CHECK(unavailable->outcome == nexigen::contracts::RecoveryOutcome::Rejected);
    NX_CHECK(unavailable->reason == nexigen::contracts::RecoveryReason::EmUnavailable);
    // @scenario sm/recovery-handler#Fault event drives SafeState
    NX_CHECK(manager.state(0) == "SafeState");

    // An installed actuator receives the committed state and its answer is
    // forwarded verbatim.
    std::string acted_target;
    handler->set_actuation(
        [&acted_target](std::size_t, std::uint64_t request_id, std::string_view target) {
            acted_target.assign(target);
            return nexigen::contracts::RecoveryAck{request_id,
                                                   nexigen::contracts::RecoveryOutcome::Accepted,
                                                   nexigen::contracts::RecoveryReason::None};
        });
    publish_fault(42, "motion_control");
    handler->handle_pending();
    const auto accepted = read_ack();
    // @scenario sm/recovery-handler#Accepted is sent after actuation
    NX_CHECK(accepted.has_value());
    NX_CHECK(accepted->request_id == 42U);
    NX_CHECK(accepted->outcome == nexigen::contracts::RecoveryOutcome::Accepted);
    NX_CHECK(accepted->reason == nexigen::contracts::RecoveryReason::None);
    NX_CHECK(acted_target == "SafeState");

    // An unknown group is acknowledged, never dropped.
    publish_fault(43, "ghost_group");
    handler->handle_pending();
    const auto unknown = read_ack();
    // @scenario sm/recovery-handler#Unknown group is acknowledged as rejected
    NX_CHECK(unknown.has_value());
    NX_CHECK(unknown->request_id == 43U);
    NX_CHECK(unknown->outcome == nexigen::contracts::RecoveryOutcome::Rejected);
    NX_CHECK(unknown->reason == nexigen::contracts::RecoveryReason::UnknownGroup);

    // @scenario sm/recovery-handler#Recovery renders its last fault
    NX_CHECK(handler->to_string().find("motion_control") != std::string::npos);
    NX_CHECK(handler->to_string().find("UnknownGroup") != std::string::npos);
    NX_CHECK(std::format("{}", *handler) == handler->to_string());
}

std::optional<nexigen::contracts::RecoveryAck>
wait_for_recovery_ack(std::optional<com::Subscriber<nexigen::contracts::RecoveryAck>>& subscriber) {
    for (int attempt = 0; attempt < 200; ++attempt) {
        auto received = subscriber->receive();
        NX_CHECK(received.has_value());
        if (received && received->has_value()) {
            return (*received)->payload();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return std::nullopt;
}

struct RecoveryPublicationHarness {
    std::optional<sm::StatePublication> publication;
    std::optional<com::FieldListener<nexigen::contracts::SmStatusSnapshot>> listener;
    std::optional<com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>>
        em_server;
    std::optional<com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>>
        em_client;
    std::optional<com::ServiceName> channel_name;
    std::optional<com::ServiceName> event_name;
    std::optional<com::ServiceName> ack_name;
    std::optional<com::ServiceName> ack_event_name;
    std::optional<sm::RecoveryHandler> handler;
    std::optional<com::Publisher<nexigen::contracts::RecoveryNotification>> notifier;
    std::optional<com::EventNotifier> event_notifier;
    std::optional<com::Subscriber<nexigen::contracts::RecoveryAck>> ack_subscriber;
    bool actuated{false};
    sm::StateManager* manager{nullptr};
    std::atomic<bool> stop{false};
    std::mutex em_mutex;
    std::vector<std::string> em_commands;
    std::thread em_thread;

    ~RecoveryPublicationHarness() { close(); }

    bool open_publication(com::Node& node, const sm::SmManifest& manifest,
                          const std::string& run_id) {
        auto created = sm::StatePublication::create(node, manifest, run_id);
        NX_CHECK(created.has_value());
        if (!created.has_value()) {
            return false;
        }
        publication.emplace(std::move(*created));
        const auto status_name =
            com::ServiceName::create(("Nexigen/" + run_id + "/SM/Status").c_str());
        NX_CHECK(status_name.has_value());
        if (!status_name.has_value()) {
            return false;
        }
        auto opened =
            com::FieldListener<nexigen::contracts::SmStatusSnapshot>::open(node, *status_name);
        NX_CHECK(opened.has_value());
        if (!opened.has_value()) {
            return false;
        }
        listener.emplace(std::move(*opened));
        return true;
    }

    bool open_em(com::Node& node, const std::string& suffix) {
        const auto em_name =
            com::ServiceName::create(("Nexigen/Test/SmRecoveryEm/" + suffix).c_str());
        NX_CHECK(em_name.has_value());
        if (!em_name.has_value()) {
            return false;
        }
        auto server =
            com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                node, *em_name);
        auto client =
            com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                node, *em_name);
        NX_CHECK(server.has_value() && client.has_value());
        if (!server.has_value() || !client.has_value()) {
            return false;
        }
        em_server.emplace(std::move(*server));
        em_client.emplace(std::move(*client));
        return true;
    }

    nexigen::contracts::RecoveryAck actuate(std::size_t index, std::uint64_t request_id,
                                            std::string_view target) {
        actuated = true;
        static_cast<void>(publication->publish(index, target));
        nexigen::contracts::StateCommand command{};
        std::snprintf(command.function_group, sizeof(command.function_group), "%s",
                      std::string(manager->group_name(index)).c_str());
        std::snprintf(command.target_state, sizeof(command.target_state), "%.*s",
                      static_cast<int>(target.size()), target.data());
        std::snprintf(command.requester_id, sizeof(command.requester_id), "%s", "phm-recovery");
        command.request_id = request_id;
        const auto answer = em_client->call(command, std::chrono::milliseconds(200));
        if (!answer || answer->result != nexigen::contracts::StateResult::Success) {
            return nexigen::contracts::RecoveryAck{request_id,
                                                   nexigen::contracts::RecoveryOutcome::Rejected,
                                                   nexigen::contracts::RecoveryReason::EmRejected};
        }
        return nexigen::contracts::RecoveryAck{request_id,
                                               nexigen::contracts::RecoveryOutcome::Accepted,
                                               nexigen::contracts::RecoveryReason::None};
    }

    bool open_handler(com::Node& node, sm::StateManager& state_manager, const std::string& suffix) {
        const auto channel = com::ServiceName::create(("Nexigen/Test/SmRecPub/" + suffix).c_str());
        const auto event =
            com::ServiceName::create(("Nexigen/Test/SmRecPubEvent/" + suffix).c_str());
        const auto ack_channel =
            com::ServiceName::create(("Nexigen/Test/SmRecPubAck/" + suffix).c_str());
        const auto ack_event =
            com::ServiceName::create(("Nexigen/Test/SmRecPubAckEvent/" + suffix).c_str());
        NX_CHECK(channel.has_value() && event.has_value() && ack_channel.has_value() &&
                 ack_event.has_value());
        if (!channel.has_value() || !event.has_value() || !ack_channel.has_value() ||
            !ack_event.has_value()) {
            return false;
        }
        channel_name.emplace(std::move(*channel));
        event_name.emplace(std::move(*event));
        ack_name.emplace(std::move(*ack_channel));
        ack_event_name.emplace(std::move(*ack_event));
        auto handler_result = sm::RecoveryHandler::create(
            node, *channel_name, *event_name, *ack_name, *ack_event_name, state_manager);
        NX_CHECK(handler_result.has_value());
        if (!handler_result.has_value()) {
            return false;
        }
        manager = &state_manager;
        handler.emplace(std::move(*handler_result));
        handler->set_actuation(
            [this](std::size_t index, std::uint64_t request_id, std::string_view target) {
                return actuate(index, request_id, target);
            });
        return true;
    }

    bool open_endpoints(com::Node& node) {
        auto notifier_result =
            com::Publisher<nexigen::contracts::RecoveryNotification>::create(node, *channel_name);
        auto event_notifier_result = com::EventNotifier::create(node, *event_name);
        auto subscriber_result =
            com::Subscriber<nexigen::contracts::RecoveryAck>::create(node, *ack_name);
        NX_CHECK(notifier_result.has_value() && event_notifier_result.has_value() &&
                 subscriber_result.has_value());
        if (!notifier_result.has_value() || !event_notifier_result.has_value() ||
            !subscriber_result.has_value()) {
            return false;
        }
        notifier.emplace(std::move(*notifier_result));
        event_notifier.emplace(std::move(*event_notifier_result));
        ack_subscriber.emplace(std::move(*subscriber_result));
        return true;
    }

    void serve() {
        while (!stop.load(std::memory_order_acquire)) {
            auto request = em_server->receive();
            if (request && request->has_value()) {
                const auto& payload = (*request)->payload();
                {
                    const std::lock_guard<std::mutex> lock(em_mutex);
                    em_commands.push_back(std::string(payload.function_group) + ":" +
                                          std::string(payload.target_state) + ":" +
                                          std::to_string(payload.request_id));
                }
                static_cast<void>((*request)->send_copy(
                    nexigen::contracts::StateAck{1U, nexigen::contracts::StateResult::Success}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    void start_em_thread() {
        em_thread = std::thread([this] { serve(); });
    }

    void close() {
        stop.store(true, std::memory_order_release);
        if (em_thread.joinable()) {
            em_thread.join();
        }
    }
};

void test_recovery_handler_publication() {
    using nexigen::contracts::RecoveryAck;
    using nexigen::contracts::RecoveryOutcome;
    using nexigen::contracts::RecoveryReason;
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    sm::SmManifest manifest = make_manifest();
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result) {
        return;
    }
    sm::StateManager& manager = *manager_result;
    RecoveryPublicationHarness harness;
    if (!harness.open_publication(*node, manifest, "sm-recovery-pub-" + suffix)) {
        return;
    }
    if (!harness.open_em(*node, suffix)) {
        return;
    }
    if (!harness.open_handler(*node, manager, suffix)) {
        return;
    }
    if (!harness.open_endpoints(*node)) {
        return;
    }
    harness.start_em_thread();

    nexigen::contracts::RecoveryNotification fault{};
    fault.request_id = 61U;
    std::snprintf(fault.function_group, sizeof(fault.function_group), "%s", "motion_control");
    NX_CHECK(harness.notifier->send_copy(fault).has_value());
    NX_CHECK(harness.event_notifier->notify().has_value());
    harness.handler->handle_pending();

    const auto ack_value = wait_for_recovery_ack(harness.ack_subscriber);
    NX_CHECK(ack_value.has_value());
    if (ack_value.has_value()) {
        NX_CHECK(ack_value->request_id == 61U);
        NX_CHECK(ack_value->outcome == RecoveryOutcome::Accepted);
        NX_CHECK(ack_value->reason == RecoveryReason::None);
    }
    NX_CHECK(harness.actuated);
    NX_CHECK(manager.state(0) == "SafeState");

    // @scenario sm/recovery-handler#The new state is published
    const auto snapshot = harness.listener->get();
    NX_CHECK(snapshot.group_count >= 1U);
    NX_CHECK(snapshot.groups[0].name_text() == "motion_control");
    NX_CHECK(snapshot.groups[0].state_text() == "SafeState");

    harness.close();
    {
        const std::lock_guard<std::mutex> lock(harness.em_mutex);
        // @scenario sm/recovery-handler#The Emergency Manager is commanded
        NX_CHECK(harness.em_commands.size() == 1U);
        if (harness.em_commands.size() == 1U) {
            NX_CHECK(harness.em_commands[0] == "motion_control:SafeState:61");
        }
    }
}

struct RecoveryAnswersHarness {
    std::optional<com::ServiceName> channel_name;
    std::optional<com::ServiceName> event_name;
    std::optional<com::ServiceName> ack_name;
    std::optional<com::ServiceName> ack_event_name;
    std::optional<sm::RecoveryHandler> handler;
    std::optional<com::Publisher<nexigen::contracts::RecoveryNotification>> notifier;
    std::optional<com::EventNotifier> event_notifier;
    std::optional<com::Subscriber<nexigen::contracts::RecoveryAck>> ack_subscriber;

    bool open_metadata(com::Node& node, sm::StateManager& manager, const std::string& suffix) {
        const auto channel = com::ServiceName::create(("Nexigen/Test/SmRecAns/" + suffix).c_str());
        const auto event =
            com::ServiceName::create(("Nexigen/Test/SmRecAnsEvent/" + suffix).c_str());
        const auto ack_channel =
            com::ServiceName::create(("Nexigen/Test/SmRecAnsAck/" + suffix).c_str());
        const auto ack_event =
            com::ServiceName::create(("Nexigen/Test/SmRecAnsAckEvent/" + suffix).c_str());
        NX_CHECK(channel.has_value() && event.has_value() && ack_channel.has_value() &&
                 ack_event.has_value());
        if (!channel.has_value() || !event.has_value() || !ack_channel.has_value() ||
            !ack_event.has_value()) {
            return false;
        }
        channel_name.emplace(std::move(*channel));
        event_name.emplace(std::move(*event));
        ack_name.emplace(std::move(*ack_channel));
        ack_event_name.emplace(std::move(*ack_event));
        auto handler_result = sm::RecoveryHandler::create(node, *channel_name, *event_name,
                                                          *ack_name, *ack_event_name, manager);
        NX_CHECK(handler_result.has_value());
        if (!handler_result.has_value()) {
            return false;
        }
        handler.emplace(std::move(*handler_result));
        return true;
    }

    bool open_endpoints(com::Node& node) {
        auto notifier_result =
            com::Publisher<nexigen::contracts::RecoveryNotification>::create(node, *channel_name);
        auto event_notifier_result = com::EventNotifier::create(node, *event_name);
        auto subscriber_result =
            com::Subscriber<nexigen::contracts::RecoveryAck>::create(node, *ack_name);
        NX_CHECK(notifier_result.has_value() && event_notifier_result.has_value() &&
                 subscriber_result.has_value());
        if (!notifier_result.has_value() || !event_notifier_result.has_value() ||
            !subscriber_result.has_value()) {
            return false;
        }
        notifier.emplace(std::move(*notifier_result));
        event_notifier.emplace(std::move(*event_notifier_result));
        ack_subscriber.emplace(std::move(*subscriber_result));
        return true;
    }

    bool open(com::Node& node, sm::StateManager& manager, const std::string& suffix) {
        if (!open_metadata(node, manager, suffix)) {
            return false;
        }
        return open_endpoints(node);
    }

    void publish_fault(std::uint64_t request_id, std::string_view group) {
        nexigen::contracts::RecoveryNotification fault{};
        fault.request_id = request_id;
        std::snprintf(fault.function_group, sizeof(fault.function_group), "%.*s",
                      static_cast<int>(group.size()), group.data());
        NX_CHECK(notifier->send_copy(fault).has_value());
        NX_CHECK(event_notifier->notify().has_value());
    }

    std::optional<nexigen::contracts::RecoveryAck> read_ack() {
        return wait_for_recovery_ack(ack_subscriber);
    }
};

void test_recovery_handler_answers() {
    using nexigen::contracts::RecoveryAck;
    using nexigen::contracts::RecoveryOutcome;
    using nexigen::contracts::RecoveryReason;
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    sm::SmManifest manifest = make_manifest();
    sm::FunctionGroup no_safe;
    no_safe.name = "no_safe_group";
    no_safe.states = {"Off", "Run"};
    no_safe.application_group = false;
    manifest.function_groups.push_back(no_safe);
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result) {
        return;
    }
    RecoveryAnswersHarness harness;
    if (!harness.open(*node, *manager_result, suffix)) {
        return;
    }

    // A group without SafeState or DegradedMode is rejected with NoSafeState.
    harness.publish_fault(70U, "no_safe_group");
    harness.handler->handle_pending();
    const auto missing = harness.read_ack();
    // @scenario sm/recovery-handler#Missing SafeState rejects
    NX_CHECK(missing.has_value());
    if (missing.has_value()) {
        NX_CHECK(missing->request_id == 70U);
        NX_CHECK(missing->outcome == RecoveryOutcome::Rejected);
        NX_CHECK(missing->reason == RecoveryReason::NoSafeState);
    }
    NX_CHECK(manager_result->state(0) == "Active");
    const std::size_t no_safe_index = manager_result->find_group_index("no_safe_group");
    NX_CHECK(no_safe_index != static_cast<std::size_t>(-1));
    if (no_safe_index != static_cast<std::size_t>(-1)) {
        NX_CHECK(manager_result->state(no_safe_index) == "Off");
    }

    // Every drained notification receives exactly one acknowledgement.
    harness.publish_fault(71U, "motion_control");
    harness.handler->handle_pending();
    const auto first = harness.read_ack();
    // @scenario sm/recovery-handler#Every notification is answered
    NX_CHECK(first.has_value());
    if (first.has_value()) {
        NX_CHECK(first->request_id == 71U);
        NX_CHECK(first->outcome == RecoveryOutcome::Rejected);
    }
    auto extra = harness.ack_subscriber->receive();
    NX_CHECK(extra.has_value());
    if (extra.has_value()) {
        NX_CHECK(!extra->has_value());
    }
    harness.publish_fault(72U, "ghost_group");
    harness.handler->handle_pending();
    const auto second = harness.read_ack();
    NX_CHECK(second.has_value());
    if (second.has_value()) {
        NX_CHECK(second->request_id == 72U);
        NX_CHECK(second->outcome == RecoveryOutcome::Rejected);
        NX_CHECK(second->reason == RecoveryReason::UnknownGroup);
    }
    auto extra_second = harness.ack_subscriber->receive();
    NX_CHECK(extra_second.has_value());
    if (extra_second.has_value()) {
        NX_CHECK(!extra_second->has_value());
    }
}

void test_telemetry() {
    // Audit: records land in the log asynchronously without blocking.
    {
        sm::TransitionAudit audit("/tmp/opencode/sm_audit_test.log");
        for (std::uint32_t i = 0; i < 3; ++i) {
            sm::TransitionRecord record;
            record.timestamp_ns = 1000 + i;
            std::snprintf(record.function_group, sizeof(record.function_group), "motion_control");
            std::snprintf(record.old_state, sizeof(record.old_state), "Active");
            std::snprintf(record.new_state, sizeof(record.new_state), "Parking");
            std::snprintf(record.requester_id, sizeof(record.requester_id), "app");
            record.result = nexigen::contracts::TransitionResult::Success;
            audit.record(record);
        }
        // @scenario sm/telemetry#Transitions are journaled without blocking
        for (int i = 0; i < 200 && audit.recorded() < 3U; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        NX_CHECK(audit.recorded() == 3U);
        NX_CHECK(audit.dropped() == 0U);
        NX_CHECK(audit.to_string().find("recorded=3") != std::string::npos);
    }

    // Metrics: counters reflect events and render through to_string/formatter.
    {
        sm::SmMetrics metrics;
        metrics.rejected_requests_total.fetch_add(2, std::memory_order_relaxed);
        metrics.emergency_transitions_total.fetch_add(1, std::memory_order_relaxed);
        metrics.transition_timeouts_total.fetch_add(1, std::memory_order_relaxed);
        // @scenario sm/telemetry#Telemetry renders its counters
        const std::string text = metrics.to_string();
        NX_CHECK(text.find("rejected_requests_total=2") != std::string::npos);
        NX_CHECK(text.find("emergency_transitions_total=1") != std::string::npos);
        NX_CHECK(to_string(metrics) == text);
        NX_CHECK(std::format("{}", metrics) == text);
    }

    // Transition record renders all fields.
    {
        sm::TransitionRecord record;
        std::snprintf(record.function_group, sizeof(record.function_group), "motion_control");
        std::snprintf(record.old_state, sizeof(record.old_state), "Active");
        std::snprintf(record.new_state, sizeof(record.new_state), "SafeState");
        std::snprintf(record.requester_id, sizeof(record.requester_id), "phm");
        record.result = nexigen::contracts::TransitionResult::Success;
        NX_CHECK(record.to_string().find("SafeState") != std::string::npos);
        NX_CHECK(std::format("{}", record) == record.to_string());
    }
}

void test_manifest() {
    sm::SmManifest manifest = make_manifest();
    manifest.bg_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0b10ULL));
    NX_CHECK(manifest.bg_thread.set_name("sm-bg").has_value());
    manifest.audit_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL));
    NX_CHECK(manifest.audit_thread.set_name("sm-audit").has_value());
    // @scenario sm/manifest#Manifest round-trips
    nlohmann::json j;
    to_json(j, manifest);
    sm::SmManifest back;
    from_json(j, back);
    NX_CHECK(back.function_groups.size() == 2U);
    NX_CHECK(back.function_groups[0].name == "motion_control");
    NX_CHECK(back.function_groups[0].states.size() == 4U);
    NX_CHECK(back.function_groups[0].allowed_transitions.size() == 6U);
    NX_CHECK(back.function_groups[0].transition_max_time_ms == 500U);
    NX_CHECK(back.function_groups[0].preparation_timeout_ms == 100U);
    NX_CHECK(!back.function_groups[0].application_group);
    NX_CHECK(back.function_groups[1].name == "adas");
    NX_CHECK(back.function_groups[1].application_group);
    NX_CHECK(back.requester_priorities.size() == 3U);
    NX_CHECK(back.requester_priorities[0].requester_id == "phm");
    NX_CHECK(back.requester_priorities[0].priority == 90);
    NX_CHECK(back.priority_of("phm") == 90);
    NX_CHECK(back.priority_of("unknown") == 0);
    // @scenario sm/manifest#Thread specs round-trip through JSON
    NX_CHECK(back.bg_thread == manifest.bg_thread);
    NX_CHECK(back.audit_thread == manifest.audit_thread);

    sm::SmManifest legacy;
    from_json(nlohmann::json{{"function_groups", nlohmann::json::array()}}, legacy);
    NX_CHECK(!legacy.bg_thread.has_requests());
    NX_CHECK(!legacy.audit_thread.has_requests());

    // @scenario sm/manifest#Manifest renders its groups
    const std::string text = manifest.to_string();
    NX_CHECK(text.find("motion_control") != std::string::npos);
    NX_CHECK(text.find("adas") != std::string::npos);
    NX_CHECK(text.find("audit_thread") != std::string::npos);
    NX_CHECK(to_string(manifest) == text);
    NX_CHECK(std::format("{}", manifest) == text);

    // Hostile input leaves the target unchanged.
    from_json(nlohmann::json::array(), manifest);
    NX_CHECK(manifest.function_groups.size() == 2U);
    from_json(nlohmann::json{{"function_groups", nlohmann::json::array({42})}}, manifest);
    NX_CHECK(manifest.function_groups.size() == 1U);

    // Application groups must declare Off and start Off/SafeState
    // (spec sm/state-machine "Startup and shutdown sequencing").
    sm::SmManifest valid = make_manifest();
    // @scenario sm/manifest#Manifest without state machines passes LSM validation
    NX_CHECK(sm::validate(valid));
    sm::SmManifest bypass = make_manifest();
    bypass.function_groups[1].states = {"Active", "Off"};
    NX_CHECK(!sm::validate(bypass));
    sm::SmManifest no_off = make_manifest();
    no_off.function_groups[1].states = {"SafeState", "Active"};
    NX_CHECK(!sm::validate(no_off));

    nlohmann::json invalid = j;
    invalid["function_groups"][1]["states"] = {"Active", "Off"};
    sm::SmManifest parsed_invalid;
    from_json(invalid, parsed_invalid);
    NX_CHECK(parsed_invalid.function_groups.size() == 2U);
    NX_CHECK(!sm::validate(parsed_invalid));

    // The production factory rejects an invalid manifest before constructing
    // a manager that could initialize an application group in the wrong state.
    // @scenario sm/manifest#Existing manifest remains valid
    NX_CHECK(sm::StateManager::create(make_manifest()).has_value());
    NX_CHECK(!sm::StateManager::create(parsed_invalid).has_value());
}

bool wait_thread_ready(const sm::TransitionAudit& audit) {
    for (int i = 0; i < 2000 && !audit.thread_ready(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return audit.thread_ready();
}

void test_thread_spec() {
    std::uint64_t available = 0U;
    if (!nexigen::runtime::affinity::self_affinity(available) || available == 0U) {
        return;
    }
    const std::uint64_t first = available & (~available + 1ULL);
    const std::uint64_t rest = available & ~first;
    const std::uint64_t second = rest == 0U ? first : (rest & (~rest + 1ULL));

    nexigen::runtime::ThreadSpec bg{};
    NX_CHECK(bg.set_name("sm-bg").has_value());
    bg.set_cpus(nexigen::runtime::CpuSet::from_core_mask(first));

    nexigen::runtime::ThreadSpec audit_spec{};
    NX_CHECK(audit_spec.set_name("sm-audit").has_value());
    audit_spec.set_cpus(nexigen::runtime::CpuSet::from_core_mask(second));

    const std::string path_a =
        "/tmp/opencode/sm_thread_spec_a_" + std::to_string(static_cast<unsigned long>(::getpid()));
    const std::string path_b =
        "/tmp/opencode/sm_thread_spec_b_" + std::to_string(static_cast<unsigned long>(::getpid()));
    const std::string path_c =
        "/tmp/opencode/sm_thread_spec_c_" + std::to_string(static_cast<unsigned long>(::getpid()));
    {
        sm::TransitionAudit primary(path_a,
                                    nexigen::runtime::effective_thread_spec(audit_spec, bg));
        NX_CHECK(wait_thread_ready(primary));
        NX_CHECK((primary.thread_report().applied() &
                  nexigen::runtime::ThreadApplyReport::name_mask) != 0U);
        NX_CHECK((primary.thread_mask() & second) != 0U);
    }
    {
        sm::TransitionAudit fallback(
            path_b, nexigen::runtime::effective_thread_spec(nexigen::runtime::ThreadSpec{}, bg));
        NX_CHECK(wait_thread_ready(fallback));
        NX_CHECK((fallback.thread_report().applied() &
                  nexigen::runtime::ThreadApplyReport::name_mask) != 0U);
        NX_CHECK((fallback.thread_mask() & first) != 0U);
    }
    std::uint64_t inherited = 0U;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(inherited).has_value());
    // @scenario sm/manifest#Empty specs preserve inherited attributes
    { // @scenario tools/rootfg-daemon-runtime#Empty specs preserve inherited placement
        sm::TransitionAudit neutral(
            path_c, nexigen::runtime::effective_thread_spec(nexigen::runtime::ThreadSpec{},
                                                            nexigen::runtime::ThreadSpec{}));
        NX_CHECK(wait_thread_ready(neutral));
        NX_CHECK(neutral.thread_report().requested() == 0U);
        NX_CHECK(neutral.thread_mask() == inherited);
    }
    static_cast<void>(std::remove(path_a.c_str()));
    static_cast<void>(std::remove(path_b.c_str()));
    static_cast<void>(std::remove(path_c.c_str()));
}

int main() {
    run_suite("vocabulary", test_vocabulary);
    run_suite("state_machine", test_state_machine);
    run_suite("startup_gates", test_startup_gates);
    run_suite("ipc", test_ipc);
    run_suite("recovery_handler", test_recovery_handler);
    run_suite("telemetry", test_telemetry);
    run_suite("manifest", test_manifest);
    run_suite("thread_spec", test_thread_spec);
    run_suite("root_lifecycle", test_root_lifecycle_client);
    run_suite("root_lifecycle_requester_names", test_root_lifecycle_requester_names);
    run_suite("root_lifecycle_timeouts", test_root_lifecycle_timeouts);
    run_suite("ucm_vocabulary", test_ucm_vocabulary);
    run_suite("ucm_coordination", test_ucm_coordination);
    run_suite("lightweight_state_machine", test_lightweight_state_machine);
    run_suite("lsm_sink_failures", test_lsm_sink_failures);
    run_suite("lsm_multi_binding", test_lsm_multi_binding);
    run_suite("lsm_runtime", test_lsm_runtime);
    run_suite("lsm_confirmation_ordering", test_lsm_confirmation_ordering);
    run_suite("start_requires_and_on_state", test_start_requires_and_on_state);
    run_suite("json_validation_wave4", test_json_validation_wave4);
    run_suite("recovery_handler_publication", test_recovery_handler_publication);
    run_suite("recovery_handler_answers", test_recovery_handler_answers);
    run_suite("lsm_application_gate", test_lsm_application_gate);
    run_suite("state_machine_lifecycle_wiring", test_state_machine_lifecycle_wiring);
    run_suite("trigger_requester_reaches_em", test_trigger_requester_reaches_em);
    std::printf("TOTAL %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
