#include "phm_test_support.hpp"

namespace {
// Allocation detector: the C++ free store is re-backed by a fixed static bump
// arena, so any operator new in the process moves g_alloc_used. The supervision
// hot path must leave it flat. 32 MiB covers every manifest, diagnostic string,
// and transport wrapper the suite constructs.
alignas(16) unsigned char g_arena[32U << 20U]{};
} // namespace

void* operator new(std::size_t size) {
    const std::size_t rounded = (size + 15U) & ~static_cast<std::size_t>(15U);
    if (g_alloc_used + rounded > sizeof(g_arena)) {
        std::abort();
    }
    void* p = g_arena + g_alloc_used;
    g_alloc_used += rounded;
    return p;
}

void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void operator delete(void* ptr) noexcept {
    static_cast<void>(ptr);
}
void operator delete(void* ptr, std::size_t) noexcept {
    static_cast<void>(ptr);
}
void operator delete[](void* ptr) noexcept {
    static_cast<void>(ptr);
}
void operator delete[](void* ptr, std::size_t) noexcept {
    static_cast<void>(ptr);
}

void test_vocabulary() {
    // @scenario phm/health-channel#HealthState round-trips
    check_enum_round_trip({phm::HealthState::Ok, phm::HealthState::Warning, phm::HealthState::Error,
                           phm::HealthState::Critical});
    // @scenario phm/supervision#Renamed value round-trips
    check_enum_round_trip({phm::SupervisionStatus::Ok, phm::SupervisionStatus::Failed,
                           phm::SupervisionStatus::Expired, phm::SupervisionStatus::Exhausted});
    NX_CHECK(to_string(phm::SupervisionStatus::Exhausted) == "Exhausted");
    phm::SupervisionStatus renamed_status = phm::SupervisionStatus::Exhausted;
    NX_CHECK(!from_string("Stopped", renamed_status));
    NX_CHECK(renamed_status == phm::SupervisionStatus::Exhausted);
    // @scenario phm/recovery#RecoveryAction round-trips
    check_enum_round_trip({nexigen::contracts::RecoveryAction::RestartProcess,
                           nexigen::contracts::RecoveryAction::SwitchFunctionGroupState,
                           nexigen::contracts::RecoveryAction::TriggerWatchdogReset});
    check_enum_round_trip({phm::FaultKind::AliveFailure, phm::FaultKind::LogicalFailure,
                           phm::FaultKind::DeadlineFailure, phm::FaultKind::UnknownGroup});
    // @scenario phm/recovery#Outcome and reason round-trip
    check_enum_round_trip({nexigen::contracts::RecoveryOutcome::Accepted,
                           nexigen::contracts::RecoveryOutcome::InProgress,
                           nexigen::contracts::RecoveryOutcome::Rejected});
    check_enum_round_trip({nexigen::contracts::RecoveryReason::None,
                           nexigen::contracts::RecoveryReason::UnknownProcess,
                           nexigen::contracts::RecoveryReason::UnknownGroup,
                           nexigen::contracts::RecoveryReason::NotOperational,
                           nexigen::contracts::RecoveryReason::AlreadyRestarting,
                           nexigen::contracts::RecoveryReason::InvalidAction,
                           nexigen::contracts::RecoveryReason::NoSafeState,
                           nexigen::contracts::RecoveryReason::EmUnavailable,
                           nexigen::contracts::RecoveryReason::EmRejected,
                           nexigen::contracts::RecoveryReason::SystemError});
    check_enum_round_trip({phm::EmLifecycleState::Unknown, phm::EmLifecycleState::Running,
                           phm::EmLifecycleState::Terminating, phm::EmLifecycleState::Terminated});
    check_enum_round_trip(
        {phm::WatchdogState::Disabled, phm::WatchdogState::Armed, phm::WatchdogState::Stopped});
    check_enum_round_trip({phm::SecurityEventKind::ClaimRejected});
    NX_CHECK(to_string(std::bit_cast<phm::HealthState>(
                 static_cast<std::underlying_type_t<phm::HealthState>>(0x7f))) == "Unknown");
}

void test_health_channel() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());

    // Health channel: a state transition reaches the daemon-side listener.
    {
        // @scenario phm/health-channel#Channel transition reaches the daemon
        const auto name = com::ServiceName::create("Nexigen/Test/Health");
        NX_CHECK(name.has_value());
        auto channel = phm::HealthChannel::create(*node, *name);
        NX_CHECK(channel.has_value());
        auto listener = com::EventListener::create(*node, *name);
        NX_CHECK(listener.has_value());

        NX_CHECK(channel->set_state(phm::HealthState::Error).has_value());
        NX_CHECK(channel->state() == phm::HealthState::Error);

        bool observed = false;
        const auto collected = listener->try_wait([&](com::EventId id) {
            observed = id.as_value() == static_cast<std::uint64_t>(phm::HealthState::Error);
        });
        NX_CHECK(collected.has_value());
        NX_CHECK(observed);

        // @scenario phm/health-channel#Channel renders its state
        const std::string text = channel->to_string();
        NX_CHECK(text.find("Error") != std::string::npos);
        NX_CHECK(std::format("{}", *channel) == text);
    }

    // Checkpoint emission: the emitted id reaches the listener.
    {
        // @scenario phm/health-channel#Checkpoint is emitted with an id
        const auto name = com::ServiceName::create("Nexigen/Test/Checkpoint");
        NX_CHECK(name.has_value());
        auto emitter = phm::CheckpointEmitter::create(*node, *name);
        NX_CHECK(emitter.has_value());
        auto listener = com::EventListener::create(*node, *name);
        NX_CHECK(listener.has_value());

        NX_CHECK(emitter->emit(7).has_value());
        bool observed = false;
        const auto collected =
            listener->try_wait([&](com::EventId id) { observed = id.as_value() == 7U; });
        NX_CHECK(collected.has_value());
        NX_CHECK(observed);
        NX_CHECK(emitter->to_string().find("Nexigen/Test/Checkpoint") != std::string::npos);
    }
}

void test_supervision() {
    // @scenario phm/supervision#Legacy PHM keeps working
    // @scenario phm/supervision#Legacy manifest keeps at-least-one semantics
    // @scenario phm/manifest#Counts default to legacy behaviour
    // Healthy cycle: checkpoints 1->2 within limits, then an alive tick.
    {
        phm::PhmManifest manifest;
        manifest.processes.push_back(make_process("healthy"));
        phm::Supervisor supervisor(manifest);
        const auto t0 = phm::Supervisor::Clock::now();
        supervisor.on_checkpoint(0, 1, t0);
        supervisor.on_checkpoint(0, 2, t0 + std::chrono::milliseconds(50));
        supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(100));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);
    }

    // Alive failure: silence across a tick yields Failed, then Expired.
    {
        phm::PhmManifest manifest;
        manifest.processes.push_back(make_process("silent"));
        phm::Supervisor supervisor(manifest);
        const auto t0 = phm::Supervisor::Clock::now();
        // @scenario phm/supervision#Missing checkpoints fail aliveness
        supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(100));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Failed);
        // @scenario phm/supervision#Repeated failures expire the process
        supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(200));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Expired);
        NX_CHECK(supervisor.last_fault(0) == phm::FaultKind::AliveFailure);
    }

    // A healthy cycle resets a single failure (tolerance semantics).
    {
        phm::PhmManifest manifest;
        manifest.processes.push_back(make_process("recovering"));
        phm::Supervisor supervisor(manifest);
        auto t0 = phm::Supervisor::Clock::now();
        supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(100));
        // @scenario phm/supervision#Tolerance defers expiration
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Failed);
        supervisor.on_checkpoint(0, 1, t0 + std::chrono::milliseconds(150));
        supervisor.on_checkpoint(0, 2, t0 + std::chrono::milliseconds(200));
        supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(200));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);
    }

    // Logical failure: 2->1 is not an allowed transition.
    {
        // @scenario phm/supervision#Process without fork declarations is unaffected
        phm::PhmManifest manifest;
        manifest.processes.push_back(make_process("logic"));
        NX_CHECK(manifest.processes[0].logical_forks.empty());
        phm::Supervisor supervisor(manifest);
        const auto t0 = phm::Supervisor::Clock::now();
        supervisor.on_checkpoint(0, 2, t0);
        // @scenario phm/supervision#Out-of-order checkpoint fails logic
        supervisor.on_checkpoint(0, 1, t0 + std::chrono::milliseconds(5));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Failed);
        NX_CHECK(supervisor.last_fault(0) == phm::FaultKind::LogicalFailure);
    }

    // Deadline failure: target arrives faster than min (early violation).
    {
        // @scenario phm/supervision#Early deadline is reported
        phm::PhmManifest manifest;
        manifest.processes.push_back(make_process("early"));
        phm::Supervisor supervisor(manifest);
        const auto t0 = phm::Supervisor::Clock::now();
        supervisor.on_checkpoint(0, 1, t0);
        supervisor.on_checkpoint(0, 2, t0 + std::chrono::milliseconds(2));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Failed);
        NX_CHECK(supervisor.last_fault(0) == phm::FaultKind::DeadlineFailure);
    }

    // Deadline failure: target arrives after max (late violation).
    {
        // @scenario phm/supervision#Late deadline is reported
        phm::PhmManifest manifest;
        manifest.processes.push_back(make_process("late"));
        phm::Supervisor supervisor(manifest);
        const auto t0 = phm::Supervisor::Clock::now();
        supervisor.on_checkpoint(0, 1, t0);
        supervisor.on_checkpoint(0, 2, t0 + std::chrono::milliseconds(200));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Failed);
        NX_CHECK(supervisor.last_fault(0) == phm::FaultKind::DeadlineFailure);
    }

    // Diagnostics render per-process status.
    {
        // @scenario phm/supervision#Supervision renders status
        phm::PhmManifest manifest;
        manifest.processes.push_back(make_process("diag"));
        phm::Supervisor supervisor(manifest);
        const std::string text = supervisor.to_string();
        NX_CHECK(text.find("diag=Ok") != std::string::npos);
        NX_CHECK(to_string(supervisor) == text);
        NX_CHECK(std::format("{}", supervisor) == text);
    }

    // EM lifecycle: Running arms, Terminating/Terminated suspend.
    {
        phm::PhmManifest manifest;
        manifest.processes.push_back(make_process("lifecycle"));
        phm::Supervisor supervisor(manifest);
        const auto t0 = phm::Supervisor::Clock::now();
        // @scenario phm/supervision#Running arms supervision
        supervisor.on_execution_state(0, phm::EmLifecycleState::Running);
        NX_CHECK(supervisor.em_lifecycle(0) == phm::EmLifecycleState::Running);
        supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(100));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Failed);

        // @scenario phm/supervision#Terminating suspends supervision
        supervisor.on_execution_state(0, phm::EmLifecycleState::Terminating);
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);
        supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(200));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);
        supervisor.on_checkpoint(0, 2, t0 + std::chrono::milliseconds(250));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);

        // @scenario phm/supervision#Terminated does not trigger recovery
        supervisor.on_execution_state(0, phm::EmLifecycleState::Terminated);
        supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(300));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);
        NX_CHECK(supervisor.lifecycle_notifications() == 3U);
        NX_CHECK(supervisor.to_string().find("lifecycle=3") != std::string::npos);
    }

    // Alive counts: expected indications with inclusive count margins.
    {
        phm::PhmManifest manifest;
        phm::SupervisedProcess process;
        process.name = "counted";
        process.alive_min_margin_ms = 0;
        process.alive_expected_indications = 3;
        process.failed_supervision_cycles_tolerance = 1;
        process.transitions = {{5, 5}};
        manifest.processes.push_back(process);
        phm::Supervisor supervisor(manifest);
        const auto t0 = phm::Supervisor::Clock::now();

        // Too few: two checkpoints where three are expected.
        supervisor.on_checkpoint(0, 5, t0);
        supervisor.on_checkpoint(0, 5, t0 + std::chrono::milliseconds(10));
        supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(100));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Failed);

        // Exactly the expected count passes and clears the failure.
        for (int i = 0; i < 3; ++i) {
            supervisor.on_checkpoint(0, 5, t0 + std::chrono::milliseconds(110 + i * 10));
        }
        supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(200));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);

        // Too many: four checkpoints exceed expected + max margin (3).
        // @scenario phm/supervision#Too many checkpoints fail aliveness
        for (int i = 0; i < 4; ++i) {
            supervisor.on_checkpoint(0, 5, t0 + std::chrono::milliseconds(210 + i * 10));
        }
        supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(300));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Failed);

        // Inclusive margins: [2, 4] accepts both ends.
        // @scenario phm/supervision#Legitimate faster execution passes
        manifest.processes[0].alive_min_margin_cycles = 1;
        manifest.processes[0].alive_max_margin_cycles = 1;
        phm::Supervisor wide(manifest);
        wide.on_checkpoint(0, 5, t0);
        wide.on_checkpoint(0, 5, t0 + std::chrono::milliseconds(10));
        wide.on_alive_tick(0, t0 + std::chrono::milliseconds(100));
        NX_CHECK(wide.status(0) == phm::SupervisionStatus::Ok);
        for (int i = 0; i < 4; ++i) {
            wide.on_checkpoint(0, 5, t0 + std::chrono::milliseconds(110 + i * 10));
        }
        wide.on_alive_tick(0, t0 + std::chrono::milliseconds(200));
        NX_CHECK(wide.status(0) == phm::SupervisionStatus::Ok);
    }

    // Fork/join: every declared branch must be entered before the join.
    {
        phm::SupervisedProcess process;
        process.name = "forked";
        process.alive_min_margin_ms = 0;
        process.failed_supervision_cycles_tolerance = 0;
        process.checkpoints = {10, 11, 12, 13};
        process.transitions = {{10, 11}, {11, 12}, {12, 13}};
        process.logical_forks = {{10, {11, 12}, 13}};
        phm::PhmManifest manifest;
        manifest.processes.push_back(process);

        // Complete fork: both branches entered, join accepted.
        {
            // @scenario phm/supervision#All branches entered before the join pass
            phm::Supervisor supervisor(manifest);
            const auto t0 = phm::Supervisor::Clock::now();
            supervisor.on_checkpoint(0, 10, t0);
            supervisor.on_checkpoint(0, 11, t0 + std::chrono::milliseconds(10));
            supervisor.on_checkpoint(0, 12, t0 + std::chrono::milliseconds(20));
            supervisor.on_checkpoint(0, 13, t0 + std::chrono::milliseconds(30));
            NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);
        }

        // Missing branch: join reached with one branch unentered.
        {
            // @scenario phm/supervision#Join without every branch fails logic
            phm::PhmManifest sparse = manifest;
            sparse.processes[0].transitions = {{10, 11}, {11, 13}};
            phm::Supervisor supervisor(sparse);
            const auto t0 = phm::Supervisor::Clock::now();
            supervisor.on_checkpoint(0, 10, t0);
            supervisor.on_checkpoint(0, 11, t0 + std::chrono::milliseconds(10));
            supervisor.on_checkpoint(0, 13, t0 + std::chrono::milliseconds(20));
            NX_CHECK(supervisor.status(0) != phm::SupervisionStatus::Ok);
            NX_CHECK(supervisor.last_fault(0) == phm::FaultKind::LogicalFailure);
        }

        // Out-of-order join: the inner join never opened its frame.
        {
            phm::PhmManifest nested = manifest;
            nested.processes[0].checkpoints = {10, 11, 12, 13, 20, 21, 22};
            nested.processes[0].logical_forks = {{10, {11}, 12}, {20, {21}, 22}};
            nested.processes[0].transitions = {{10, 20}, {20, 21}, {21, 12}};
            phm::Supervisor supervisor(nested);
            const auto t0 = phm::Supervisor::Clock::now();
            supervisor.on_checkpoint(0, 10, t0);
            supervisor.on_checkpoint(0, 20, t0 + std::chrono::milliseconds(10));
            supervisor.on_checkpoint(0, 21, t0 + std::chrono::milliseconds(20));
            supervisor.on_checkpoint(0, 12, t0 + std::chrono::milliseconds(30));
            NX_CHECK(supervisor.status(0) != phm::SupervisionStatus::Ok);
        }

        // Nested forks unwind in order.
        {
            phm::PhmManifest nested = manifest;
            nested.processes[0].checkpoints = {10, 11, 12, 20, 21, 22};
            nested.processes[0].logical_forks = {{10, {11}, 12}, {20, {21}, 22}};
            nested.processes[0].transitions = {{10, 20}, {20, 21}, {21, 22}, {22, 11}, {11, 12}};
            phm::Supervisor supervisor(nested);
            const auto t0 = phm::Supervisor::Clock::now();
            supervisor.on_checkpoint(0, 10, t0);
            supervisor.on_checkpoint(0, 20, t0 + std::chrono::milliseconds(10));
            supervisor.on_checkpoint(0, 21, t0 + std::chrono::milliseconds(20));
            supervisor.on_checkpoint(0, 22, t0 + std::chrono::milliseconds(30));
            supervisor.on_checkpoint(0, 11, t0 + std::chrono::milliseconds(40));
            supervisor.on_checkpoint(0, 12, t0 + std::chrono::milliseconds(50));
            NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);
        }

        // A process without forks is unaffected.
        {
            phm::Supervisor supervisor(manifest);
            const auto t0 = phm::Supervisor::Clock::now();
            supervisor.on_checkpoint(0, 10, t0);
            supervisor.on_checkpoint(0, 11, t0 + std::chrono::milliseconds(10));
            NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);
        }
    }

    // Hot path with eight declared forks: allocation-free and bounded.
    {
        phm::SupervisedProcess process;
        process.name = "bounded";
        process.alive_min_margin_ms = 0;
        process.failed_supervision_cycles_tolerance = 1;
        for (std::uint32_t i = 0; i < phm::k_max_logical_forks; ++i) {
            const std::uint32_t fork = 4U * i + 1U;
            process.logical_forks.push_back({fork, {fork + 1U, fork + 2U}, fork + 3U});
            process.checkpoints.push_back(fork);
            process.checkpoints.push_back(fork + 1U);
            process.checkpoints.push_back(fork + 2U);
            process.checkpoints.push_back(fork + 3U);
            process.transitions.push_back({fork, fork + 1U});
            process.transitions.push_back({fork + 1U, fork + 2U});
            process.transitions.push_back({fork + 2U, fork + 3U});
            if (i + 1U < phm::k_max_logical_forks) {
                process.transitions.push_back({fork + 3U, fork + 4U});
            }
        }
        process.transitions.push_back({4U * phm::k_max_logical_forks, 1U});
        phm::PhmManifest manifest;
        manifest.processes.push_back(process);
        phm::Supervisor supervisor(manifest);
        const auto t0 = phm::Supervisor::Clock::now();
        const std::size_t before = g_alloc_used;
        for (int cycle = 0; cycle < 1000; ++cycle) {
            for (std::uint32_t id = 1; id <= 4U * phm::k_max_logical_forks; ++id) {
                supervisor.on_checkpoint(
                    0, id, t0 + std::chrono::microseconds(cycle * 32 + static_cast<int>(id)));
            }
        }
        NX_CHECK(g_alloc_used == before);
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);
    }

    // @scenario phm/supervision#A flood does not starve the daemon
    // Spam faster than the configured minimum margin is ignored and bounded.
    {
        phm::SupervisedProcess process;
        process.name = "spam";
        process.alive_min_margin_ms = 10;
        process.failed_supervision_cycles_tolerance = 0;
        process.alive_expected_indications = 1;
        process.alive_min_margin_cycles = 0;
        process.alive_max_margin_cycles = 0;
        process.checkpoints = {1};
        phm::PhmManifest manifest;
        manifest.processes.push_back(process);
        phm::Supervisor supervisor(manifest);
        const auto t0 = phm::Supervisor::Clock::now();
        const std::size_t before = g_alloc_used;
        supervisor.on_checkpoint(0, 1, t0);
        for (int i = 0; i < 100000; ++i) {
            supervisor.on_checkpoint(0, 1, t0 + std::chrono::microseconds(1));
        }
        NX_CHECK(g_alloc_used == before);
        supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(100));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);
    }
}

// @scenario contracts/shared-contracts#Recovery round trip
void test_recovery_restart() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto em_name = com::ServiceName::create("Nexigen/Test/Recovery");
    const auto sm_notif_name = com::ServiceName::create("Nexigen/Test/SmRecovery");
    const auto sm_event_name = com::ServiceName::create("Nexigen/Test/SmRecoveryEvent");
    NX_CHECK(em_name.has_value() && sm_notif_name.has_value() && sm_event_name.has_value());

    // Mock EM responder: accepts every request and answers accepted=1.
    auto client = phm::RecoveryClient::create(*node, *em_name, *sm_notif_name, *sm_event_name);
    NX_CHECK(client.has_value());
    auto server = com::Server<nexigen::contracts::RecoveryRequest,
                              nexigen::contracts::RecoveryResponse>::create(*node, *em_name);
    NX_CHECK(server.has_value());
    // Asserting from the mock thread would race on the harness counters; the
    // thread only reports whether the answer was delivered.
    std::atomic<bool> answered{false};
    std::atomic<bool> request_matched{false};
    std::thread mock_em([&server, &answered, &request_matched] {
        for (int i = 0; i < 200; ++i) {
            auto request = server->receive();
            if (request.has_value() && request->has_value()) {
                const auto& payload = (*request)->payload();
                request_matched.store(
                    payload.action == nexigen::contracts::RecoveryAction::RestartProcess &&
                        payload.pid == 42U && std::string_view(payload.name) == "camera" &&
                        payload.request_id != 0U,
                    std::memory_order_release);
                answered.store(
                    (*request)
                        ->send_copy(nexigen::contracts::RecoveryResponse{
                            payload.request_id, nexigen::contracts::RecoveryOutcome::Accepted,
                            nexigen::contracts::RecoveryReason::None})
                        .has_value(),
                    std::memory_order_release);
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });

    // @scenario phm/recovery#Expired process is restarted
    const auto restart = client->restart_process(42, "camera", std::chrono::milliseconds(2000));
    mock_em.join();
    NX_CHECK(answered.load(std::memory_order_acquire));
    NX_CHECK(request_matched.load(std::memory_order_acquire));
    NX_CHECK(restart.has_value());
    NX_CHECK(restart->outcome == nexigen::contracts::RecoveryOutcome::Accepted);
    NX_CHECK(restart->reason == nexigen::contracts::RecoveryReason::None);
    NX_CHECK(restart->request_id != 0U);
    NX_CHECK(client->last_action() == nexigen::contracts::RecoveryAction::RestartProcess);
    // @scenario phm/recovery#Recovery renders its last action
    const std::string text = client->to_string();
    NX_CHECK(text.find("RestartProcess") != std::string::npos);
    NX_CHECK(std::format("{}", *client) == text);

    // SafeState escalation publishes to the SM channel, not to the EM.
    // @scenario phm/recovery#Critical failure escalates to SafeState
    phm::SupervisedProcess process;
    process.name = "steering";
    process.safety_critical = true;
    process.recovery_rules.push_back(
        {nexigen::contracts::RecoveryAction::SwitchFunctionGroupState, "motion_control"});
    auto sm_subscriber =
        com::Subscriber<nexigen::contracts::RecoveryNotification>::create(*node, *sm_notif_name);
    auto sm_listener = com::EventListener::create(*node, *sm_event_name);
    NX_CHECK(sm_subscriber.has_value() && sm_listener.has_value());

    NX_CHECK(
        client->apply_rule(process, "motion_control", std::chrono::milliseconds(2000)).has_value());
    NX_CHECK(client->last_action() == nexigen::contracts::RecoveryAction::SwitchFunctionGroupState);

    bool observed = false;
    for (int i = 0; i < 200 && !observed; ++i) {
        auto received = sm_subscriber->receive();
        NX_CHECK(received.has_value());
        if (received->has_value()) {
            observed = std::string((*received)->payload().function_group) == "motion_control";
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    NX_CHECK(observed);
    bool woken = false;
    const auto collected = sm_listener->try_wait([&](com::EventId) { woken = true; });
    NX_CHECK(collected.has_value());
    NX_CHECK(woken);
}

void test_recovery_watchdog() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto em_name = com::ServiceName::create("Nexigen/Test/RecoveryWatchdog");
    const auto sm_notif_name = com::ServiceName::create("Nexigen/Test/SmWatchdog");
    const auto sm_event_name = com::ServiceName::create("Nexigen/Test/SmWatchdogEvent");
    NX_CHECK(em_name.has_value() && sm_notif_name.has_value() && sm_event_name.has_value());
    auto client = phm::RecoveryClient::create(*node, *em_name, *sm_notif_name, *sm_event_name);
    NX_CHECK(client.has_value());

    // No EM server exists on this channel: a watchdog action that tried the
    // transport would time out instead of firing the callback.
    // @scenario phm/recovery#Watchdog reset is local actuation
    phm::SupervisedProcess process;
    process.name = "brake";
    process.recovery_rules.push_back(
        {nexigen::contracts::RecoveryAction::TriggerWatchdogReset, ""});
    bool stopped = false;
    const auto status = client->apply_rule(process, "motion_control", std::chrono::milliseconds(50),
                                           [&stopped] { stopped = true; });
    NX_CHECK(status.has_value());
    NX_CHECK(stopped);
    NX_CHECK(client->last_action() == nexigen::contracts::RecoveryAction::TriggerWatchdogReset);
}

void test_recovery_rejected() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto em_name = com::ServiceName::create("Nexigen/Test/RecoveryReject");
    const auto sm_notif_name = com::ServiceName::create("Nexigen/Test/SmReject");
    const auto sm_event_name = com::ServiceName::create("Nexigen/Test/SmRejectEvent");
    NX_CHECK(em_name.has_value() && sm_notif_name.has_value() && sm_event_name.has_value());
    auto client = phm::RecoveryClient::create(*node, *em_name, *sm_notif_name, *sm_event_name);
    NX_CHECK(client.has_value());
    auto server = com::Server<nexigen::contracts::RecoveryRequest,
                              nexigen::contracts::RecoveryResponse>::create(*node, *em_name);
    NX_CHECK(server.has_value());
    auto subscriber =
        com::Subscriber<nexigen::contracts::RecoveryNotification>::create(*node, *sm_notif_name);
    NX_CHECK(subscriber.has_value());

    std::atomic<bool> rejected_answered{false};
    std::thread reject_em([&server, &rejected_answered] {
        for (int i = 0; i < 200; ++i) {
            auto request = server->receive();
            if (request.has_value() && request->has_value()) {
                rejected_answered.store(
                    (*request)
                        ->send_copy(nexigen::contracts::RecoveryResponse{
                            (*request)->payload().request_id,
                            nexigen::contracts::RecoveryOutcome::Rejected,
                            nexigen::contracts::RecoveryReason::AlreadyRestarting})
                        .has_value(),
                    std::memory_order_release);
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });

    phm::SupervisedProcess process;
    process.name = "steering";
    process.recovery_rules = {
        {nexigen::contracts::RecoveryAction::RestartProcess, ""},
        {nexigen::contracts::RecoveryAction::SwitchFunctionGroupState, "motion_control"}};
    // @scenario phm/recovery#Rejected restart escalates
    NX_CHECK(
        client->apply_rule(process, "motion_control", std::chrono::milliseconds(2000)).has_value());
    reject_em.join();
    NX_CHECK(rejected_answered.load(std::memory_order_acquire));
    NX_CHECK(client->last_action() == nexigen::contracts::RecoveryAction::SwitchFunctionGroupState);

    int notifications = 0;
    for (int i = 0; i < 200; ++i) {
        auto received = subscriber->receive();
        NX_CHECK(received.has_value());
        if (received->has_value()) {
            ++notifications;
            continue;
        }
        if (notifications > 0) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    NX_CHECK(notifications == 1);
}

void test_recovery_timeout() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto em_name = com::ServiceName::create("Nexigen/Test/RecoveryDead");
    const auto sm_notif_name = com::ServiceName::create("Nexigen/Test/SmDead");
    const auto sm_event_name = com::ServiceName::create("Nexigen/Test/SmDeadEvent");
    NX_CHECK(em_name.has_value() && sm_notif_name.has_value() && sm_event_name.has_value());
    auto client = phm::RecoveryClient::create(*node, *em_name, *sm_notif_name, *sm_event_name);
    NX_CHECK(client.has_value());
    auto subscriber =
        com::Subscriber<nexigen::contracts::RecoveryNotification>::create(*node, *sm_notif_name);
    NX_CHECK(subscriber.has_value());

    phm::SupervisedProcess process;
    process.name = "throttle";
    process.recovery_rules = {
        {nexigen::contracts::RecoveryAction::RestartProcess, ""},
        {nexigen::contracts::RecoveryAction::SwitchFunctionGroupState, "powertrain"}};
    // @scenario phm/recovery#Missing Execution Manager escalates
    NX_CHECK(client->apply_rule(process, "powertrain", std::chrono::milliseconds(50)).has_value());
    NX_CHECK(client->last_action() == nexigen::contracts::RecoveryAction::SwitchFunctionGroupState);

    bool observed = false;
    for (int i = 0; i < 200 && !observed; ++i) {
        auto received = subscriber->receive();
        NX_CHECK(received.has_value());
        if (received->has_value()) {
            observed = std::string((*received)->payload().function_group) == "powertrain";
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(observed);

    // Every rule fails: a watchdog reset without a feeding hook is rejected and
    // the client escalates the process once to SM.
    phm::SupervisedProcess fallback;
    fallback.name = "fallback";
    fallback.recovery_rules = {{nexigen::contracts::RecoveryAction::RestartProcess, ""},
                               {nexigen::contracts::RecoveryAction::TriggerWatchdogReset, ""}};
    // @scenario phm/recovery#Escalation never uses a process name as a group
    NX_CHECK(client->apply_rule(fallback, "powertrain", std::chrono::milliseconds{20}).has_value());
    std::string fallback_group;
    for (int i = 0; i < 200 && fallback_group.empty(); ++i) {
        auto received = subscriber->receive();
        NX_CHECK(received.has_value());
        if (received->has_value()) {
            fallback_group = std::string((*received)->payload().function_group);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(fallback_group == "powertrain");
    NX_CHECK(fallback_group != "fallback");

    // A single watchdog rule with a feeding hook succeeds without SM traffic.
    bool fed = false;
    phm::SupervisedProcess fed_process;
    fed_process.name = "fed";
    fed_process.recovery_rules = {{nexigen::contracts::RecoveryAction::TriggerWatchdogReset, ""}};
    NX_CHECK(client
                 ->apply_rule(fed_process, "powertrain", std::chrono::milliseconds{20},
                              [&fed] { fed = true; })
                 .has_value());
    NX_CHECK(fed);
    NX_CHECK(client->last_action() == nexigen::contracts::RecoveryAction::TriggerWatchdogReset);
}

/// Malformed recovery documents leave the target untouched (non-object,
/// missing field, unknown enum name).
void test_recovery_json_guards() {
    nexigen::contracts::RecoveryRequest request{};
    request.action = nexigen::contracts::RecoveryAction::RestartProcess;
    std::snprintf(request.name, sizeof request.name, "keep");
    std::snprintf(request.function_group, sizeof request.function_group, "group");
    nexigen::contracts::from_json(nlohmann::json(7), request);
    NX_CHECK(std::string_view(request.name) == "keep");
    nexigen::contracts::from_json(nlohmann::json{{"action", "Bogus"}}, request);
    NX_CHECK(std::string_view(request.name) == "keep");
    nexigen::contracts::from_json(nlohmann::json{{"action", "RestartProcess"}}, request);
    NX_CHECK(std::string_view(request.name) == "keep");
    nexigen::contracts::from_json(nlohmann::json{{"action", "RestartProcess"}, {"name", "app"}},
                                  request);
    NX_CHECK(std::string_view(request.name) == "keep");
    nexigen::contracts::from_json(
        nlohmann::json{{"action", "RestartProcess"}, {"name", "app"}, {"function_group", "fg"}},
        request);
    NX_CHECK(std::string_view(request.name) == "app");
    NX_CHECK(request.action == nexigen::contracts::RecoveryAction::RestartProcess);

    nexigen::contracts::RecoveryResponse response{};
    response.outcome = nexigen::contracts::RecoveryOutcome::Accepted;
    response.reason = nexigen::contracts::RecoveryReason::None;
    nexigen::contracts::from_json(nlohmann::json(7), response);
    NX_CHECK(response.outcome == nexigen::contracts::RecoveryOutcome::Accepted);
    nexigen::contracts::from_json(nlohmann::json{{"outcome", "Bogus"}}, response);
    NX_CHECK(response.outcome == nexigen::contracts::RecoveryOutcome::Accepted);
    nexigen::contracts::from_json(nlohmann::json{{"outcome", "Rejected"}}, response);
    NX_CHECK(response.outcome == nexigen::contracts::RecoveryOutcome::Accepted);
    nexigen::contracts::from_json(nlohmann::json{{"outcome", "Rejected"}, {"reason", "Nope"}},
                                  response);
    NX_CHECK(response.outcome == nexigen::contracts::RecoveryOutcome::Accepted);
    // @scenario phm/recovery#Rejection always carries a reason
    nexigen::contracts::from_json(
        nlohmann::json{{"outcome", "Rejected"}, {"reason", "NotOperational"}}, response);
    NX_CHECK(response.outcome == nexigen::contracts::RecoveryOutcome::Rejected);
    NX_CHECK(response.reason == nexigen::contracts::RecoveryReason::NotOperational);

    nexigen::contracts::RecoveryAck ack{};
    ack.outcome = nexigen::contracts::RecoveryOutcome::InProgress;
    nexigen::contracts::from_json(nlohmann::json(7), ack);
    NX_CHECK(ack.outcome == nexigen::contracts::RecoveryOutcome::InProgress);
    nexigen::contracts::from_json(nlohmann::json{{"outcome", "Bogus"}}, ack);
    NX_CHECK(ack.outcome == nexigen::contracts::RecoveryOutcome::InProgress);
    nexigen::contracts::from_json(nlohmann::json{{"outcome", "Accepted"}}, ack);
    NX_CHECK(ack.outcome == nexigen::contracts::RecoveryOutcome::InProgress);
    nexigen::contracts::from_json(nlohmann::json{{"outcome", "Accepted"}, {"reason", "Bogus"}},
                                  ack);
    NX_CHECK(ack.outcome == nexigen::contracts::RecoveryOutcome::InProgress);
    nexigen::contracts::from_json(nlohmann::json{{"outcome", "Accepted"}, {"reason", "None"}}, ack);
    NX_CHECK(ack.outcome == nexigen::contracts::RecoveryOutcome::Accepted);
}

void test_recovery_ack_budget() {
    using Clock = phm::RecoveryAckTracker::Clock;
    const auto start = Clock::now();
    const auto budget = std::chrono::milliseconds(100);

    // Accepted clears the entry and demands nothing.
    {
        // @scenario phm/recovery#Accepted acknowledgement keeps the platform alive
        phm::RecoveryAckTracker tracker;
        NX_CHECK(tracker.expect(7, "motion", start + budget));
        NX_CHECK(tracker.pending() == 1U);
        const auto decision = tracker.on_ack(
            nexigen::contracts::RecoveryAck{7, nexigen::contracts::RecoveryOutcome::Accepted,
                                            nexigen::contracts::RecoveryReason::None});
        NX_CHECK(decision.matched);
        NX_CHECK(!decision.watchdog_reaction);
        NX_CHECK(tracker.pending() == 0U);
        NX_CHECK(!tracker.expire(start + budget * 2));
    }

    // Rejected demands the watchdog immediately.
    {
        // @scenario phm/recovery#Rejected acknowledgement fires the watchdog
        phm::RecoveryAckTracker tracker;
        NX_CHECK(tracker.expect(8, "motion", start + budget));
        const auto decision = tracker.on_ack(
            nexigen::contracts::RecoveryAck{8, nexigen::contracts::RecoveryOutcome::Rejected,
                                            nexigen::contracts::RecoveryReason::NoSafeState});
        NX_CHECK(decision.matched);
        NX_CHECK(decision.watchdog_reaction);
        NX_CHECK(tracker.pending() == 0U);
    }

    // InProgress buys no extra time: the deadline still fires.
    {
        // @scenario phm/recovery#InProgress buys no extra time
        phm::RecoveryAckTracker tracker;
        NX_CHECK(tracker.expect(9, "motion", start + budget));
        const auto decision = tracker.on_ack(
            nexigen::contracts::RecoveryAck{9, nexigen::contracts::RecoveryOutcome::InProgress,
                                            nexigen::contracts::RecoveryReason::None});
        NX_CHECK(decision.matched);
        NX_CHECK(!decision.watchdog_reaction);
        NX_CHECK(tracker.pending() == 1U);
        NX_CHECK(!tracker.expire(start + budget / 2));
        NX_CHECK(tracker.expire(start + budget));
        NX_CHECK(tracker.pending() == 0U);
    }

    // An absent acknowledgement expires into the watchdog.
    {
        // @scenario phm/recovery#Absent acknowledgement fires the watchdog
        phm::RecoveryAckTracker tracker;
        NX_CHECK(tracker.expect(10, "motion", start + budget));
        NX_CHECK(!tracker.expire(start));
        NX_CHECK(tracker.expire(start + budget + std::chrono::milliseconds(1)));
        NX_CHECK(tracker.pending() == 0U);
    }

    // Stale ids do not match and do not clear a live entry.
    {
        // @scenario phm/recovery#Stale acknowledgement is ignored
        phm::RecoveryAckTracker tracker;
        NX_CHECK(tracker.expect(11, "motion", start + budget));
        const auto stale = tracker.on_ack(
            nexigen::contracts::RecoveryAck{12, nexigen::contracts::RecoveryOutcome::Accepted,
                                            nexigen::contracts::RecoveryReason::None});
        NX_CHECK(!stale.matched);
        NX_CHECK(tracker.pending() == 1U);
    }

    // Concurrent escalations are distinguished by id.
    {
        // @scenario phm/recovery#Concurrent recoveries are distinguished
        phm::RecoveryAckTracker tracker;
        NX_CHECK(tracker.expect(13, "motion", start + budget));
        NX_CHECK(tracker.expect(14, "powertrain", start + budget));
        NX_CHECK(tracker.pending() == 2U);
        const auto first = tracker.on_ack(
            nexigen::contracts::RecoveryAck{13, nexigen::contracts::RecoveryOutcome::Accepted,
                                            nexigen::contracts::RecoveryReason::None});
        NX_CHECK(first.matched);
        NX_CHECK(tracker.pending() == 1U);
        NX_CHECK(tracker
                     .on_ack(nexigen::contracts::RecoveryAck{
                         14, nexigen::contracts::RecoveryOutcome::Accepted,
                         nexigen::contracts::RecoveryReason::None})
                     .matched);
    }
}

void test_recovery_storage() {
    phm::FaultStorage storage("/tmp/opencode/phm_fault_test.log");
    // @scenario phm/recovery#Fault is recorded without blocking
    const auto started = std::chrono::steady_clock::now();
    for (std::uint32_t i = 0; i < 3; ++i) {
        storage.record(phm::FaultRecord{phm::FaultKind::AliveFailure, 0, i, 1000 + i});
    }
    const auto enqueue_elapsed = std::chrono::steady_clock::now() - started;
    NX_CHECK(enqueue_elapsed < std::chrono::milliseconds(200));
    for (int i = 0; i < 200 && storage.recorded() < 3U; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    NX_CHECK(storage.recorded() == 3U);
    NX_CHECK(storage.dropped() == 0U);
    NX_CHECK(storage.to_string().find("recorded=3") != std::string::npos);
}

void test_recovery() {
    test_recovery_restart();
    test_recovery_watchdog();
    test_recovery_rejected();
    test_recovery_timeout();
    test_recovery_storage();
}

void test_supervision_exhaustion() {
    phm::PhmManifest manifest;
    phm::SupervisedProcess process = make_process("brake");
    manifest.processes.push_back(process);
    phm::Supervisor supervisor(std::move(manifest));
    const auto now = phm::Supervisor::Clock::now();

    // No lifecycle event yet: the group is unknown.
    NX_CHECK(supervisor.function_group(0).empty());

    supervisor.on_execution_state(0, phm::EmLifecycleState::Running, "motion_control");
    NX_CHECK(supervisor.function_group(0) == "motion_control");
    NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);

    // A logical violation is journaled as a logical fault, not as aliveness.
    NX_CHECK(process.transitions.size() == 1U);
    supervisor.on_checkpoint(0, 2U, now);
    NX_CHECK(supervisor.last_fault(0) == phm::FaultKind::AliveFailure);
    supervisor.on_checkpoint(0, 1U, now + std::chrono::milliseconds(200));
    NX_CHECK(supervisor.last_fault(0) == phm::FaultKind::LogicalFailure);

    // A spent budget is terminal: the process is Exhausted and ignores
    // further checkpoints and ticks.
    supervisor.on_execution_state(0, phm::EmLifecycleState::Failed, "motion_control");
    NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Exhausted);
    NX_CHECK(supervisor.exhausted(0));
    supervisor.on_checkpoint(0, 1U, now + std::chrono::milliseconds(400));
    supervisor.on_alive_tick(0, now + std::chrono::milliseconds(500));
    NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Exhausted);

    // A later Running re-arms supervision.
    // @scenario phm/supervision#Recovery returns the process to Ok
    supervisor.on_execution_state(0, phm::EmLifecycleState::Running, "motion_control");
    NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);
    NX_CHECK(!supervisor.exhausted(0));

    // Accessors expose the manifest-backed process list.
    NX_CHECK(supervisor.process_count() == 1U);
    NX_CHECK(supervisor.process(0).name == "brake");

    // A deliberate EM stop is never recorded as a supervision fault.
    // @scenario phm/supervision#Deliberate stop is not exhaustion
    supervisor.on_execution_state(0, phm::EmLifecycleState::Terminating, "motion_control");
    supervisor.on_checkpoint(0, 1U, now + std::chrono::milliseconds(900));
    supervisor.on_alive_tick(0, now + std::chrono::milliseconds(950));
    NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);
}

void test_recovery_accepted_apply_rule() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto em_name = com::ServiceName::create("Nexigen/Test/RecoveryAcceptedApply");
    const auto sm_notif_name = com::ServiceName::create("Nexigen/Test/SmAcceptedApply");
    const auto sm_event_name = com::ServiceName::create("Nexigen/Test/SmAcceptedApplyEvent");
    NX_CHECK(em_name.has_value() && sm_notif_name.has_value() && sm_event_name.has_value());
    auto client = phm::RecoveryClient::create(*node, *em_name, *sm_notif_name, *sm_event_name);
    NX_CHECK(client.has_value());
    auto server = com::Server<nexigen::contracts::RecoveryRequest,
                              nexigen::contracts::RecoveryResponse>::create(*node, *em_name);
    NX_CHECK(server.has_value());
    auto subscriber =
        com::Subscriber<nexigen::contracts::RecoveryNotification>::create(*node, *sm_notif_name);
    NX_CHECK(subscriber.has_value());

    std::atomic<bool> answered{false};
    std::atomic<bool> request_matched{false};
    std::thread mock_em([&server, &answered, &request_matched] {
        for (int i = 0; i < 200; ++i) {
            auto request = server->receive();
            if (request.has_value() && request->has_value()) {
                const auto& payload = (*request)->payload();
                request_matched.store(
                    payload.action == nexigen::contracts::RecoveryAction::RestartProcess &&
                        std::string_view(payload.name) == "camera" && payload.request_id != 0U,
                    std::memory_order_release);
                answered.store(
                    (*request)
                        ->send_copy(nexigen::contracts::RecoveryResponse{
                            payload.request_id, nexigen::contracts::RecoveryOutcome::Accepted,
                            nexigen::contracts::RecoveryReason::None})
                        .has_value(),
                    std::memory_order_release);
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });

    phm::SupervisedProcess process;
    process.name = "camera";
    process.recovery_rules = {{nexigen::contracts::RecoveryAction::RestartProcess, ""}};
    // @scenario phm/recovery#Accepted restart is not treated as completed
    const auto status =
        client->apply_rule(process, "motion_control", std::chrono::milliseconds(2000));
    mock_em.join();
    NX_CHECK(answered.load(std::memory_order_acquire));
    NX_CHECK(request_matched.load(std::memory_order_acquire));
    NX_CHECK(status.has_value());
    NX_CHECK(client->last_action() == nexigen::contracts::RecoveryAction::RestartProcess);
    NX_CHECK(client->last_request_id() != 0U);
    auto notification = subscriber->receive();
    NX_CHECK(notification.has_value());
    NX_CHECK(!notification->has_value());
}

int main() {
    run_suite("vocabulary", test_vocabulary);
    run_suite("health_channel", test_health_channel);
    run_suite("supervision", test_supervision);
    run_suite("recovery", test_recovery);
    run_suite("recovery_payloads", test_recovery_payloads);
    run_suite("recovery_json_guards", test_recovery_json_guards);
    run_suite("recovery_ack_budget", test_recovery_ack_budget);
    run_suite("manifest", test_manifest);
    run_suite("supervision_exhaustion", test_supervision_exhaustion);
    run_suite("watchdog", test_watchdog);
    run_suite("fault_log", test_fault_log);
    run_suite("logical_fork_serialization", test_logical_fork_serialization);
    run_suite("identity", test_identity);
    run_suite("thread_spec", test_thread_spec);
    run_suite("supervised_entity", test_supervised_entity);
    run_suite("recovery_accepted_apply", test_recovery_accepted_apply_rule);
    std::printf("TOTAL %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
