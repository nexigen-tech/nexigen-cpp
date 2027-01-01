// nexigen-phmd — recovery, acknowledgements and lifecycle supervision.
#include "phmd_state.hpp"

namespace nexigen::tools::phmd {

/// Optional recovery channel toward the SM; a failed creation leaves it absent.
void open_recovery(Session& session) {
    if (!session.node.has_value()) {
        return;
    }
    const std::string recovery_service = channel_name(session, "PHM/Recovery");
    const std::string sm_service = channel_name(session, "SM/Recovery");
    const std::string sm_event_service = channel_name(session, "SM/RecoveryEvent");
    const auto recovery_name = com::ServiceName::create(recovery_service.c_str());
    const auto sm_notification_name = com::ServiceName::create(sm_service.c_str());
    const auto sm_event_name = com::ServiceName::create(sm_event_service.c_str());
    if (!recovery_name || !sm_notification_name || !sm_event_name) {
        return;
    }
    auto recovery = phm::RecoveryClient::create(*session.node, *recovery_name,
                                                *sm_notification_name, *sm_event_name);
    if (recovery) {
        session.recovery.emplace(std::move(*recovery));
    }
}

/// Open the State Manager acknowledgement channel; absence disables ack
/// matching, so every escalation times out into the watchdog path.
void open_ack(Session& session) {
    if (!session.node.has_value()) {
        return;
    }
    if (!session.waitset.has_value()) {
        return;
    }
    const std::string sample_service = channel_name(session, "SM/RecoveryAck");
    const std::string event_service = channel_name(session, "SM/RecoveryAckEvent");
    const auto sample_name = com::ServiceName::create(sample_service.c_str());
    const auto event_name = com::ServiceName::create(event_service.c_str());
    if (!sample_name || !event_name) {
        return;
    }
    auto subscriber = com::Subscriber<nexigen::contracts::RecoveryAck>::create(
        *session.node, *sample_name, 64, 64);
    auto listener = com::EventListener::create(*session.node, *event_name);
    if (!subscriber || !listener) {
        return;
    }
    auto guard = session.waitset->attach_notification(*listener);
    if (!guard) {
        return;
    }
    session.ack_subscriber.emplace(std::move(*subscriber));
    session.ack_listener.emplace(std::move(*listener));
    session.ack_guard.emplace(std::move(*guard));
}

/// Open the recorder status subscription used to drive spool readiness.
void open_recorder_status(Session& session) {
    if (!session.node.has_value()) {
        return;
    }
    const std::string name_text = channel_name(session, "RecorderStatus");
    const auto name = com::ServiceName::create(name_text.c_str());
    if (!name) {
        std::fprintf(stderr, "nexigen-phmd: invalid RecorderStatus service name\n");
        return;
    }
    com::PublishSubscribeOptions options{};
    options.max_subscribers = 16U;
    options.history_size = 1U;
    options.subscriber_history_request = 1U;
    auto subscriber =
        com::Subscriber<nexigen::recorder::RecorderStatus>::create(*session.node, *name, options);
    if (!subscriber) {
        std::fprintf(stderr, "nexigen-phmd: RecorderStatus channel unavailable\n");
        return;
    }
    session.recorder_status_subscriber.emplace(std::move(*subscriber));
}

/// Drain recorder status heartbeats and drive the spool readiness gate (2 s TTL).
void drain_recorder_status(Session& session, TelemetryRuntime& tel, RecorderWatch& watch,
                           std::chrono::steady_clock::time_point now) noexcept {
    if (session.recorder_status_subscriber.has_value()) {
        for (;;) {
            auto received = session.recorder_status_subscriber->receive();
            if (!received) {
                break;
            }
            if (!received->has_value()) {
                break;
            }
            const nexigen::recorder::RecorderStatus& status = (*received)->payload();
            watch.seen = true;
            watch.last_seen = now;
            watch.ready = status.state == nexigen::recorder::RecorderState::Recording ||
                          status.state == nexigen::recorder::RecorderState::Degraded;
        }
    }
    if (!watch.seen || now - watch.last_seen > std::chrono::seconds(2)) {
        watch.ready = false;
    }
    tel.spool.set_recorder_ready(watch.ready);
}

/// Drain acknowledgements and stop feeding when one reports a refusal.
void drain_acks(Session& session, phm::RecoveryAckTracker& pending, bool& watchdog_reaction,
                TelemetryRuntime& tel) {
    if (!session.ack_subscriber) {
        return;
    }
    for (;;) {
        auto received = session.ack_subscriber->receive();
        if (!received) {
            return;
        }
        if (!received->has_value()) {
            return;
        }
        const nexigen::contracts::RecoveryAck& ack = (*received)->payload();
        const auto decision = pending.on_ack(ack);
        if (!decision.matched) {
            continue; // Stale acknowledgement for a recovery we no longer track.
        }
        if (decision.watchdog_reaction) {
            if (tel.metrics.has_value()) {
                tel.metrics->recovery_rejected_total->inc();
            }
            if (tel.logger.has_value()) {
                tel.logger->warning("event=recovery_rejected request_id={} reason={}",
                                    ack.request_id, nexigen::contracts::to_string(ack.reason));
            }
            std::fprintf(stderr, "nexigen-phmd: recovery rejected (%s) -> watchdog\n",
                         std::string(nexigen::contracts::to_string(ack.reason)).c_str());
            mark_watchdog(watchdog_reaction, tel, "recovery_rejected");
        }
    }
}

/// Expire every acknowledgement whose budget elapsed.
void expire_recoveries(phm::RecoveryAckTracker& pending, phm::Supervisor::Clock::time_point now,
                       bool& watchdog_reaction, TelemetryRuntime& tel) {
    const std::size_t expired = pending.expire_count(now);
    if (expired == 0U) {
        return;
    }
    if (tel.metrics.has_value()) {
        tel.metrics->recovery_ack_timeouts_total->add(expired);
    }
    if (tel.logger.has_value()) {
        tel.logger->warning("event=recovery_ack_timeout count={}", expired);
    }
    std::fprintf(stderr, "nexigen-phmd: recovery not acknowledged -> watchdog\n");
    mark_watchdog(watchdog_reaction, tel, "recovery_ack_timeout", expired);
}

/// Optional EM lifecycle channel; absent when the transport cannot open it.
void open_lifecycle(Session& session) {
    if (!session.node.has_value()) {
        return;
    }
    if (!session.waitset.has_value()) {
        return;
    }
    const std::string sample_service = channel_name(session, "PHM/ExecutionState");
    const std::string event_service = channel_name(session, "PHM/ExecutionStateEvent");
    const auto sample_name = com::ServiceName::create(sample_service.c_str());
    const auto event_name = com::ServiceName::create(event_service.c_str());
    if (!sample_name || !event_name) {
        return;
    }
    auto subscriber = com::Subscriber<nexigen::exec::ProcessLifecycleEvent>::create(
        *session.node, *sample_name, 64, 64);
    auto listener = com::EventListener::create(*session.node, *event_name);
    if (!subscriber || !listener) {
        return;
    }
    auto guard = session.waitset->attach_notification(*listener);
    if (!guard) {
        return;
    }
    session.lifecycle_subscriber.emplace(std::move(*subscriber));
    session.lifecycle_listener.emplace(std::move(*listener));
    session.lifecycle_guard.emplace(std::move(*guard));
}

/// Map the EM vocabulary onto the supervisor vocabulary.
[[nodiscard]] phm::EmLifecycleState
to_phm_lifecycle(nexigen::exec::ProcessLifecycleState state) noexcept {
    using nexigen::exec::ProcessLifecycleState;
    switch (state) {
        case ProcessLifecycleState::Running:     return phm::EmLifecycleState::Running;
        case ProcessLifecycleState::Terminating: return phm::EmLifecycleState::Terminating;
        case ProcessLifecycleState::Terminated:  return phm::EmLifecycleState::Terminated;
        case ProcessLifecycleState::Failed:      return phm::EmLifecycleState::Failed;
    }
    return phm::EmLifecycleState::Unknown;
}

/// Drain every pending lifecycle sample and apply it by process name.
///
/// A `Failed` sample means the Execution Manager spent the restart budget: the
/// process becomes `Exhausted` and is escalated once, so no further restart is
/// requested for it.
void handle_exhausted_process(Session& session, phm::Supervisor& supervisor,
                              const phm::PhmManifest& manifest, std::size_t i,
                              phm::FaultStorage& faults, phm::RecoveryAckTracker& pending,
                              bool& watchdog_reaction, TelemetryRuntime& tel) {
    const auto now = phm::Supervisor::Clock::now();
    const auto timestamp = static_cast<std::uint64_t>(now.time_since_epoch().count());
    mark_row_fault(session, i, supervisor.last_fault(i));
    record_fault(
        tel, faults,
        phm::FaultRecord{supervisor.last_fault(i), static_cast<std::uint32_t>(i), 0U, timestamp});
    if (supervisor.function_group(i).empty()) {
        record_fault(tel, faults,
                     phm::FaultRecord{phm::FaultKind::UnknownGroup, static_cast<std::uint32_t>(i),
                                      0U, timestamp});
        std::fprintf(stderr,
                     "nexigen-phmd: '%s' exhausted with unknown function group -> watchdog\n",
                     manifest.processes[i].name.c_str());
        mark_watchdog(watchdog_reaction, tel, "unknown_group");
        return;
    }
    if (!session.recovery) {
        mark_watchdog(watchdog_reaction, tel, "recovery_unavailable");
        return;
    }
    if (tel.metrics.has_value()) {
        tel.metrics->recovery_dispatches_total->inc();
    }
    const com::Status escalated =
        session.recovery->notify_sm_recovery(supervisor.function_group(i));
    std::fprintf(stderr, "nexigen-phmd: '%s' exhausted -> escalation\n",
                 manifest.processes[i].name.c_str());
    if (!escalated.has_value()) {
        if (tel.metrics.has_value()) {
            tel.metrics->recovery_failures_total->inc();
        }
        if (tel.logger.has_value()) {
            tel.logger->warning("event=recovery_failed process={} process_index={}",
                                std::string_view(manifest.processes[i].name), i);
        }
        mark_watchdog(watchdog_reaction, tel, "escalation_failed");
        return;
    }
    if (tel.logger.has_value()) {
        tel.logger->info("event=recovery_dispatched process={} process_index={}",
                         std::string_view(manifest.processes[i].name), i);
    }
    const auto deadline = now + std::chrono::milliseconds(manifest.recovery_timeout_ms);
    static_cast<void>(pending.expect(session.recovery->last_request_id(),
                                     supervisor.function_group(i), deadline));
}

namespace {

void update_lifecycle_status_row(Session& session, std::size_t i,
                                 const nexigen::exec::ProcessLifecycleEvent& event,
                                 phm::EmLifecycleState previous_lifecycle) {
    if (i >= session.status_snapshot.process_count) {
        return;
    }
    phm::PhmProcessStatus& row = session.status_snapshot.processes[i];
    if (event.state == nexigen::exec::ProcessLifecycleState::Terminating ||
        event.state == nexigen::exec::ProcessLifecycleState::Terminated) {
        row.suspended = 1U;
        session.status_dirty = true;
    } else if (event.state == nexigen::exec::ProcessLifecycleState::Running &&
               previous_lifecycle != phm::EmLifecycleState::Running) {
        row.suspended = 0U;
        row.has_checkpoint = 0U;
        row.last_checkpoint_id = 0U;
        row.last_checkpoint_mono_ns = 0U;
        session.status_dirty = true;
    }
}

} // namespace

void drain_lifecycle(Session& session, phm::Supervisor& supervisor,
                     const phm::PhmManifest& manifest, phm::ClaimRegistry& registry,
                     phm::FaultStorage& faults, phm::RecoveryAckTracker& pending,
                     bool& watchdog_reaction, TelemetryRuntime& tel) {
    if (!session.lifecycle_subscriber) {
        return;
    }
    for (;;) {
        auto received = session.lifecycle_subscriber->receive();
        if (!received) {
            return;
        }
        if (!received->has_value()) {
            return;
        }
        const nexigen::exec::ProcessLifecycleEvent& event = (*received)->payload();
        const std::string_view app = phm::bounded_name(event.app, sizeof(event.app));
        const std::string_view group =
            phm::bounded_name(event.function_group, sizeof(event.function_group));
        for (std::size_t i = 0; i < manifest.processes.size(); ++i) {
            if (manifest.processes[i].name != app) {
                continue;
            }
            const phm::EmLifecycleState previous_lifecycle = supervisor.em_lifecycle(i);
            supervisor.on_execution_state(i, to_phm_lifecycle(event.state), group);
            update_lifecycle_status_row(session, i, event, previous_lifecycle);
            if (event.state != nexigen::exec::ProcessLifecycleState::Running) {
                // A stopping process ends its incarnation: the next one must
                // present a fresh claim before its checkpoints are trusted.
                registry.reset(i);
            }
            if (event.state == nexigen::exec::ProcessLifecycleState::Failed) {
                handle_exhausted_process(session, supervisor, manifest, i, faults, pending,
                                         watchdog_reaction, tel);
            }
            break;
        }
    }
}

} // namespace nexigen::tools::phmd
