#include "sm_test_support.hpp"

void test_vocabulary() {
    for (const nexigen::contracts::TransitionResult value :
         {nexigen::contracts::TransitionResult::Success,
          nexigen::contracts::TransitionResult::RejectedByPriority,
          nexigen::contracts::TransitionResult::RejectedByUpdate,
          nexigen::contracts::TransitionResult::InvalidGraph,
          nexigen::contracts::TransitionResult::Timeout,
          nexigen::contracts::TransitionResult::ActionFailed}) {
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
        const std::string_view name = to_string(value);
        NX_CHECK(!name.empty());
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
    // Invalid transition is rejected and the state stays.
    {
        sm::StateManager manager = make_manager();
        const nexigen::contracts::TransitionResult result =
            manager.request_transition(0, "Off", "app");
        NX_CHECK(result == nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(manager.state(0) == "Active");
    }

    // Valid transition is applied.
    {
        sm::StateManager manager = make_manager();
        const nexigen::contracts::TransitionResult result =
            manager.request_transition(0, "Parking", "app");
        NX_CHECK(result == nexigen::contracts::TransitionResult::Success);
        NX_CHECK(manager.state(0) == "Parking");
    }

    // Arbitration: a higher-priority requester wins over the lower holder.
    {
        sm::StateManager manager = make_manager();
        NX_CHECK(manager.request_transition(0, "Parking", "app") ==
                 nexigen::contracts::TransitionResult::Success);
        // diagnostics (50) can move it further; app (10) cannot reverse it.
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

        NX_CHECK(manager.begin_restart());
        NX_CHECK(manager.root_fg() == sm::RootFG::Restart);
        NX_CHECK(manager.advance_restart());
        NX_CHECK(manager.root_fg() == sm::RootFG::Startup);
        NX_CHECK(manager.advance_startup());
        NX_CHECK(manager.confirm_startup_step());

        NX_CHECK(manager.request_transition(1, "Active", "app") ==
                 nexigen::contracts::TransitionResult::Success);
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
    NX_CHECK(unavailable->outcome == nexigen::contracts::RecoveryOutcome::Rejected);
    NX_CHECK(unavailable->reason == nexigen::contracts::RecoveryReason::EmUnavailable);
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
    NX_CHECK(accepted.has_value());
    NX_CHECK(accepted->request_id == 42U);
    NX_CHECK(accepted->outcome == nexigen::contracts::RecoveryOutcome::Accepted);
    NX_CHECK(acted_target == "SafeState");

    // An unknown group is acknowledged, never dropped.
    publish_fault(43, "ghost_group");
    handler->handle_pending();
    const auto unknown = read_ack();
    NX_CHECK(unknown.has_value());
    NX_CHECK(unknown->request_id == 43U);
    NX_CHECK(unknown->outcome == nexigen::contracts::RecoveryOutcome::Rejected);
    NX_CHECK(unknown->reason == nexigen::contracts::RecoveryReason::UnknownGroup);

    NX_CHECK(handler->to_string().find("motion_control") != std::string::npos);
    NX_CHECK(handler->to_string().find("UnknownGroup") != std::string::npos);
    NX_CHECK(std::format("{}", *handler) == handler->to_string());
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
    NX_CHECK(back.bg_thread == manifest.bg_thread);
    NX_CHECK(back.audit_thread == manifest.audit_thread);

    sm::SmManifest legacy;
    from_json(nlohmann::json{{"function_groups", nlohmann::json::array()}}, legacy);
    NX_CHECK(!legacy.bg_thread.has_requests());
    NX_CHECK(!legacy.audit_thread.has_requests());

    const std::string text = manifest.to_string();
    NX_CHECK(text.find("motion_control") != std::string::npos);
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
    std::printf("TOTAL %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
