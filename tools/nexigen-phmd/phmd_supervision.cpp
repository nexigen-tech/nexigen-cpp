// nexigen-phmd — status publication, supervision drains and fault recovery.
#include "phmd_state.hpp"

namespace nexigen::tools::phmd {

void configure_status_snapshot(Session& session, const phm::PhmManifest& manifest,
                               const phm::Supervisor& supervisor,
                               const phm::ClaimRegistry& registry, const Options& options) {
    phm::PhmStatusSnapshot snapshot{};
    snapshot.version = phm::kPhmStatusVersion;
    snapshot.owner = options.app_id_value;
    const std::size_t count = std::min(manifest.processes.size(), phm::kPhmStatusMaxProcesses);
    snapshot.process_count = static_cast<std::uint16_t>(count);
    snapshot.set_truncated(manifest.processes.size() > phm::kPhmStatusMaxProcesses);
    snapshot.mono_ns = monotonic_raw_now_ns();
    snapshot.heartbeat_seq = 1U;
    snapshot.watchdog_state =
        session.watchdog ? session.watchdog->state() : phm::WatchdogState::Disabled;
    for (std::size_t i = 0; i < count; ++i) {
        phm::PhmProcessStatus row{};
        row.set_name(manifest.processes[i].name);
        row.supervision = supervisor.status(i);
        const bool required = registry.requires_claim(i);
        row.claim_required = required ? 1U : 0U;
        row.claim_verified = required && registry.accepts(i) ? 1U : 0U;
        snapshot.processes[i] = row;
    }
    session.status_snapshot = snapshot;
    session.status_lifecycle.assign(manifest.processes.size(), phm::EmLifecycleState::Unknown);
    session.status_dirty = false;
}

void mark_row_fault(Session& session, std::size_t index, phm::FaultKind kind) noexcept {
    if (index >= session.status_snapshot.process_count) {
        return;
    }
    phm::PhmProcessStatus& row = session.status_snapshot.processes[index];
    row.flags |= phm::kPhmProcessFlagHasFault;
    row.last_fault = kind;
    row.last_fault_mono_ns = monotonic_raw_now_ns();
    session.status_dirty = true;
}

void mark_row_recovery(Session& session, std::size_t index,
                       nexigen::contracts::RecoveryAction action) noexcept {
    if (index >= session.status_snapshot.process_count) {
        return;
    }
    phm::PhmProcessStatus& row = session.status_snapshot.processes[index];
    row.flags |= phm::kPhmProcessFlagHasRecovery;
    row.last_recovery = action;
    row.last_recovery_mono_ns = monotonic_raw_now_ns();
    session.status_dirty = true;
}

void update_row_checkpoint(Session& session, std::size_t index, std::uint32_t checkpoint_id,
                           std::uint64_t now_raw) noexcept {
    if (index >= session.status_snapshot.process_count) {
        return;
    }
    phm::PhmProcessStatus& row = session.status_snapshot.processes[index];
    row.has_checkpoint = 1U;
    row.last_checkpoint_id = checkpoint_id;
    row.last_checkpoint_mono_ns = now_raw;
    row.checkpoints_accepted_total += 1U;
}

void log_status_degraded(Session& session, TelemetryRuntime& tel, std::string_view detail) {
    ++session.status_publish_failures;
    if (tel.metrics.has_value() && tel.metrics->status_publish_failures_total != nullptr) {
        tel.metrics->status_publish_failures_total->inc();
    }
    if (tel.logger.has_value()) {
        tel.logger->warning("event=phm_status_degraded detail={}", detail);
    } else {
        std::fprintf(stderr, "OBS-BOOT nexigen-phmd: event=phm_status_degraded detail=%.*s\n",
                     static_cast<int>(detail.size()), detail.data());
    }
}

void initialize_status_publication(Session& session, const phm::PhmManifest& manifest,
                                   const phm::Supervisor& supervisor,
                                   const phm::ClaimRegistry& registry, const Options& options,
                                   TelemetryRuntime& tel) {
    configure_status_snapshot(session, manifest, supervisor, registry, options);
    const std::string service = channel_name(session, "PHM/Status");
    const auto name = com::ServiceName::create(service.c_str());
    if (!name.has_value() || !session.node.has_value()) {
        session.status_field_failed = true;
        log_status_degraded(session, tel, "field_service_name_invalid");
        session.last_status_publish = std::chrono::steady_clock::now();
        return;
    }
    auto field =
        com::Field<phm::PhmStatusSnapshot>::create(*session.node, *name, session.status_snapshot);
    if (!field.has_value()) {
        session.status_field_failed = true;
        log_status_degraded(session, tel, "field_create_failed");
        session.last_status_publish = std::chrono::steady_clock::now();
        return;
    }
    session.status_field.emplace(std::move(*field));
    session.last_status_publish = std::chrono::steady_clock::now();
}

void refresh_row_supervision(Session& session, phm::PhmProcessStatus& row,
                             const phm::Supervisor& supervisor, std::size_t i) noexcept {
    const phm::SupervisionStatus new_status = supervisor.status(i);
    if (row.supervision == new_status) {
        return;
    }
    row.supervision = new_status;
    session.status_dirty = true;
    if (new_status == phm::SupervisionStatus::Failed ||
        new_status == phm::SupervisionStatus::Expired) {
        row.flags |= phm::kPhmProcessFlagHasFault;
        row.last_fault = supervisor.last_fault(i);
        row.last_fault_mono_ns = monotonic_raw_now_ns();
    }
}

void refresh_row_claim(Session& session, phm::PhmProcessStatus& row,
                       const phm::ClaimRegistry& registry, std::size_t i) noexcept {
    const bool required = registry.requires_claim(i);
    const bool verified = required && registry.accepts(i);
    if (row.claim_required == (required ? 1U : 0U) && row.claim_verified == (verified ? 1U : 0U)) {
        return;
    }
    row.claim_required = required ? 1U : 0U;
    row.claim_verified = verified ? 1U : 0U;
    session.status_dirty = true;
}

void refresh_row_lifecycle(Session& session, phm::PhmProcessStatus& row,
                           const phm::Supervisor& supervisor, std::size_t i) noexcept {
    const phm::EmLifecycleState lifecycle = supervisor.em_lifecycle(i);
    const bool suspended = lifecycle == phm::EmLifecycleState::Terminating ||
                           lifecycle == phm::EmLifecycleState::Terminated;
    if (row.suspended != (suspended ? 1U : 0U)) {
        row.suspended = suspended ? 1U : 0U;
        session.status_dirty = true;
    }
    const phm::EmLifecycleState previous = session.status_lifecycle[i];
    if (lifecycle == previous) {
        return;
    }
    if (lifecycle == phm::EmLifecycleState::Running && previous != phm::EmLifecycleState::Running) {
        row.has_checkpoint = 0U;
        row.last_checkpoint_id = 0U;
        row.last_checkpoint_mono_ns = 0U;
        row.suspended = 0U;
        session.status_dirty = true;
    }
    session.status_lifecycle[i] = lifecycle;
}

void refresh_watchdog_status(Session& session) noexcept {
    auto& snapshot = session.status_snapshot;
    if (!session.watchdog) {
        if (snapshot.watchdog_state != phm::WatchdogState::Disabled) {
            snapshot.watchdog_state = phm::WatchdogState::Disabled;
            session.status_dirty = true;
        }
        return;
    }
    const phm::WatchdogState state = session.watchdog->state();
    if (snapshot.watchdog_state != state) {
        snapshot.watchdog_state = state;
        session.status_dirty = true;
    }
    const std::uint64_t feeds = session.watchdog->feeds();
    if (snapshot.watchdog_feeds_total != feeds) {
        snapshot.watchdog_feeds_total = feeds;
        snapshot.last_watchdog_mono_ns = monotonic_raw_now_ns();
        session.status_dirty = true;
    }
}

void refresh_status_transitions(Session& session, const phm::PhmManifest& manifest,
                                const phm::Supervisor& supervisor,
                                const phm::ClaimRegistry& registry, TelemetryRuntime& tel) {
    (void)tel;
    if (session.status_lifecycle.size() < manifest.processes.size()) {
        session.status_lifecycle.resize(manifest.processes.size(), phm::EmLifecycleState::Unknown);
    }
    const std::size_t count = session.status_snapshot.process_count;
    for (std::size_t i = 0; i < count; ++i) {
        phm::PhmProcessStatus& row = session.status_snapshot.processes[i];
        refresh_row_supervision(session, row, supervisor, i);
        refresh_row_claim(session, row, registry, i);
        refresh_row_lifecycle(session, row, supervisor, i);
    }
    refresh_watchdog_status(session);
}

void publish_status_snapshot(Session& session, bool heartbeat_due, TelemetryRuntime& tel) {
    if (!session.status_dirty && !heartbeat_due) {
        return;
    }
    if (!session.status_field.has_value()) {
        const std::string service = channel_name(session, "PHM/Status");
        const auto name = com::ServiceName::create(service.c_str());
        if (name.has_value() && session.node.has_value()) {
            auto field = com::Field<phm::PhmStatusSnapshot>::create(*session.node, *name,
                                                                    session.status_snapshot);
            if (field.has_value()) {
                session.status_field.emplace(std::move(*field));
                session.status_field_failed = false;
            }
        }
        if (!session.status_field.has_value()) {
            log_status_degraded(session, tel, "field_unavailable");
            session.status_dirty = false;
            session.last_status_publish = std::chrono::steady_clock::now();
            return;
        }
    }
    ++session.status_snapshot.heartbeat_seq;
    session.status_snapshot.mono_ns = monotonic_raw_now_ns();
    const com::Status published = session.status_field->set(session.status_snapshot);
    session.status_dirty = false;
    session.last_status_publish = std::chrono::steady_clock::now();
    if (!published.has_value()) {
        log_status_degraded(session, tel, "field_set_failed");
    }
}

namespace {

void apply_health_update(Session& session, std::size_t process_index, phm::HealthState latest,
                         TelemetryRuntime& tel) {
    phm::PhmProcessStatus& row = session.status_snapshot.processes[process_index];
    const phm::HealthState previous = row.health;
    const bool was_reported = row.health_reported != 0U;
    row.health = latest;
    row.health_reported = 1U;
    if (!was_reported || previous != latest) {
        session.status_dirty = true;
        if (tel.logger.has_value()) {
            const core::LogLevel level =
                latest >= phm::HealthState::Error ? core::LogLevel::Warning : core::LogLevel::Info;
            tel.logger->log(level, "event=health_state_changed process={} previous={} health={}",
                            session.status_snapshot.processes[process_index].name_text(),
                            phm::to_string(previous), phm::to_string(latest));
        }
    }
}

} // namespace

void drain_health_one(Session& session, std::size_t process_index, TelemetryRuntime& tel) {
    for (MonitoredProcess& process : session.monitored) {
        if (process.index != process_index || !process.health_listener.has_value()) {
            continue;
        }
        bool received = false;
        phm::HealthState latest = phm::HealthState::Ok;
        if (process_index < session.status_snapshot.process_count) {
            latest = session.status_snapshot.processes[process_index].health;
        }
        const auto drained = process.health_listener->try_wait([&](com::EventId id) {
            const std::uint64_t value = id.as_value();
            if (value <= static_cast<std::uint64_t>(phm::HealthState::Critical)) {
                latest = static_cast<phm::HealthState>(value);
                received = true;
            }
        });
        if (!drained.has_value() || !received ||
            process_index >= session.status_snapshot.process_count) {
            continue;
        }
        apply_health_update(session, process_index, latest, tel);
        return;
    }
}

void drain_health(Session& session, TelemetryRuntime& tel) {
    for (MonitoredProcess& process : session.monitored) {
        if (process.health_listener.has_value()) {
            drain_health_one(session, process.index, tel);
        }
    }
}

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

/// Open the identity-claim channel (the security event producer lives in the
/// telemetry runtime on the run-scoped Events service).
void open_claims(Session& session) {
    if (!session.node.has_value()) {
        return;
    }
    if (!session.waitset.has_value()) {
        return;
    }
    const std::string claim_service = channel_name(session, "PHM/Claim");
    const std::string claim_event_service = channel_name(session, "PHM/ClaimEvent");
    const auto claim_name = com::ServiceName::create(claim_service.c_str());
    const auto claim_event_name = com::ServiceName::create(claim_event_service.c_str());
    if (!claim_name || !claim_event_name) {
        return;
    }
    // The publisher keeps the transport default service maximum (2), so the
    // subscriber must not request a larger buffer: the transport rejects a
    // service whose settings disagree. Claims are rare, so the default depth
    // is enough.
    auto subscriber = com::Subscriber<phm::CheckpointClaim>::create(*session.node, *claim_name);
    auto listener = com::EventListener::create(*session.node, *claim_event_name);
    if (!subscriber || !listener) {
        std::fprintf(stderr, "nexigen-phmd: identity claim channel unavailable\n");
        return;
    }
    auto guard = session.waitset->attach_notification(*listener);
    if (!guard) {
        std::fprintf(stderr, "nexigen-phmd: cannot attach the identity claim event\n");
        return;
    }
    session.claim_subscriber.emplace(std::move(*subscriber));
    session.claim_listener.emplace(std::move(*listener));
    session.claim_guard.emplace(std::move(*guard));
}

/// Publish one security finding on the typed event channel, mirror it to the
/// logging contour and count the outcome.
void publish_security_event(TelemetryRuntime& tel, phm::SecurityEventKind kind,
                            std::string_view name, std::uint32_t pid, std::uint32_t uid) {
    if (tel.metrics.has_value()) {
        tel.metrics->security_events_total->inc();
    }
    phm::SecurityEvent sample{};
    sample.kind = kind;
    std::snprintf(sample.process, sizeof(sample.process), "%.*s", static_cast<int>(name.size()),
                  name.data());
    sample.pid = pid;
    sample.uid = uid;
    if (tel.logger.has_value()) {
        tel.logger->warning("event=security_event kind={} process={} pid={} uid={}",
                            phm::to_string(kind), name, pid, uid);
    }
    bool failed = !tel.security_producer.has_value();
    if (!failed) {
        // The error arm is reserved for send failure; NotifyFailed means the
        // sample was published but the wake notification was not delivered.
        const auto published = tel.security_producer->publish_now(sample, phm::security_event_code);
        failed = !published.has_value();
    }
    if (failed) {
        if (tel.metrics.has_value()) {
            tel.metrics->security_event_publish_failures_total->inc();
        }
        if (tel.logger.has_value()) {
            tel.logger->warning("event=security_event_publish_failed kind={} process={}",
                                phm::to_string(kind), name);
        }
    }
}

/// Drain pending claims and verify them against the manifest expectations.
void drain_claims(Session& session, phm::ClaimRegistry& registry, TelemetryRuntime& tel) {
    if (!session.claim_subscriber) {
        return;
    }
    for (;;) {
        auto received = session.claim_subscriber->receive();
        if (!received) {
            return;
        }
        if (!received->has_value()) {
            return;
        }
        const phm::CheckpointClaim& claim = (*received)->payload();
        if (const auto rejection = registry.apply(claim); rejection.has_value()) {
            publish_security_event(tel, *rejection,
                                   phm::bounded_name(claim.name, sizeof(claim.name)), claim.pid,
                                   claim.uid);
        }
    }
}

/// Dispatch one WaitSet notification: lifecycle, alive tick, or per-process
/// checkpoints.
void handle_checkpoint_attachments(Session& session, phm::Supervisor& supervisor,
                                   phm::ClaimRegistry& registry, TelemetryRuntime& tel,
                                   const com::WaitSetAttachmentId& attachment,
                                   phm::Supervisor::Clock::time_point now) {
    for (MonitoredProcess& process : session.monitored) {
        if (!attachment.has_event_from(process.guard)) {
            continue;
        }
        if (!registry.accepts(process.index)) {
            // Identity is not proven yet: drain and drop, without feeding the
            // supervisor (spec phm/identity, "Checkpoint gating").
            static_cast<void>(process.listener.try_wait([&](com::EventId) {
                if (tel.metrics.has_value()) {
                    tel.metrics->checkpoint_rejections_total->inc();
                }
            }));
            continue;
        }
        const std::uint64_t now_raw = monotonic_raw_now_ns();
        const auto drained = process.listener.try_wait([&](com::EventId id) {
            const auto checkpoint_id = static_cast<std::uint32_t>(id.as_value());
            supervisor.on_checkpoint(process.index, checkpoint_id, now);
            update_row_checkpoint(session, process.index, checkpoint_id, now_raw);
            if (tel.metrics.has_value()) {
                tel.metrics->checkpoints_accepted_total->inc();
            }
        });
        (void)drained;
    }
}

void handle_tick_attachment(Session& session, phm::Supervisor& supervisor, TelemetryRuntime& tel,
                            phm::Supervisor::Clock::time_point now, bool& alive_ticked) {
    alive_ticked = true;
    if (tel.metrics.has_value()) {
        tel.metrics->supervision_ticks_total->inc();
    }
    for (std::size_t i = 0; i < session.monitored.size(); ++i) {
        supervisor.on_alive_tick(i, now);
    }
}

/// Dispatch one WaitSet notification: lifecycle, alive tick, or per-process
/// checkpoints.
void handle_attachment(Session& session, phm::Supervisor& supervisor,
                       const phm::PhmManifest& manifest, const com::WaitSetAttachmentId& attachment,
                       phm::ClaimRegistry& registry, phm::FaultStorage& faults,
                       phm::RecoveryAckTracker& pending, bool& watchdog_reaction,
                       TelemetryRuntime& tel, bool& alive_ticked) {
    const auto now = phm::Supervisor::Clock::now();
    if (session.ack_guard && attachment.has_event_from(*session.ack_guard)) {
        drain_acks(session, pending, watchdog_reaction, tel);
    }
    if (session.claim_guard && attachment.has_event_from(*session.claim_guard)) {
        drain_claims(session, registry, tel);
    }
    if (session.lifecycle_guard && attachment.has_event_from(*session.lifecycle_guard)) {
        drain_lifecycle(session, supervisor, manifest, registry, faults, pending, watchdog_reaction,
                        tel);
    }
    if (session.tick_guard && attachment.has_event_from(*session.tick_guard)) {
        handle_tick_attachment(session, supervisor, tel, now, alive_ticked);
    }
    for (const MonitoredProcess& process : session.monitored) {
        if (process.health_guard.has_value() && attachment.has_event_from(*process.health_guard)) {
            drain_health_one(session, process.index, tel);
        }
    }
    handle_checkpoint_attachments(session, supervisor, registry, tel, attachment, now);
}

/// React to a fresh transition into Expired: journal the fault and apply the
/// configured recovery rule.
namespace {

void recover_unknown_group(TelemetryRuntime& tel, phm::FaultStorage& faults,
                           const phm::PhmManifest& manifest, std::size_t i, std::uint64_t timestamp,
                           bool& watchdog_reaction) {
    // Escalating to a process name would be dropped silently by the
    // State Manager, so the fault is journaled and the watchdog path
    // takes over instead.
    record_fault(tel, faults,
                 phm::FaultRecord{phm::FaultKind::UnknownGroup, static_cast<std::uint32_t>(i), 0U,
                                  timestamp});
    std::fprintf(stderr,
                 "nexigen-phmd: '%s' expired with unknown function group -> "
                 "watchdog\n",
                 manifest.processes[i].name.c_str());
    mark_watchdog(watchdog_reaction, tel, "unknown_group");
}

void dispatch_recovery_rule(Session& session, const phm::PhmManifest& manifest, std::size_t i,
                            std::string_view group, phm::Supervisor::Clock::time_point now,
                            phm::RecoveryAckTracker& pending, bool& watchdog_reaction,
                            TelemetryRuntime& tel) {
    if (!session.recovery.has_value()) {
        return;
    }
    const auto stop_feeding = [&session] {
        if (session.watchdog) {
            session.watchdog->stop_feeding();
        }
    };
    if (tel.metrics.has_value()) {
        tel.metrics->recovery_dispatches_total->inc();
    }
    const auto dispatched = session.recovery->apply_rule(
        manifest.processes[i], group, std::chrono::milliseconds(500), stop_feeding);
    std::fprintf(stderr, "nexigen-phmd: '%s' expired -> recovery dispatched\n",
                 manifest.processes[i].name.c_str());
    if (dispatched) {
        const auto action = session.recovery->last_action();
        mark_row_recovery(session, i, action);
        if (tel.logger.has_value()) {
            tel.logger->info("event=recovery_dispatched process={} process_index={} "
                             "action={}",
                             std::string_view(manifest.processes[i].name), i,
                             nexigen::contracts::to_string(action));
        }
        if (action == nexigen::contracts::RecoveryAction::SwitchFunctionGroupState) {
            const auto deadline = now + std::chrono::milliseconds(manifest.recovery_timeout_ms);
            static_cast<void>(pending.expect(session.recovery->last_request_id(), group, deadline));
        } else if (action == nexigen::contracts::RecoveryAction::TriggerWatchdogReset) {
            mark_watchdog(watchdog_reaction, tel, "trigger_watchdog_reset");
        }
    } else {
        if (tel.metrics.has_value()) {
            tel.metrics->recovery_failures_total->inc();
        }
        if (tel.logger.has_value()) {
            tel.logger->warning("event=recovery_failed process={} process_index={}",
                                std::string_view(manifest.processes[i].name), i);
        }
    }
}

} // namespace

void apply_recovery(Session& session, phm::Supervisor& supervisor, phm::FaultStorage& faults,
                    const phm::PhmManifest& manifest, std::vector<phm::SupervisionStatus>& seen,
                    phm::RecoveryAckTracker& pending, bool& watchdog_reaction,
                    TelemetryRuntime& tel) {
    for (std::size_t i = 0; i < manifest.processes.size(); ++i) {
        const phm::SupervisionStatus status = supervisor.status(i);
        if (status == phm::SupervisionStatus::Expired && seen[i] != status) {
            const auto now = phm::Supervisor::Clock::now();
            const auto timestamp = static_cast<std::uint64_t>(now.time_since_epoch().count());
            if (tel.logger.has_value()) {
                tel.logger->warning("event=process_expired process={} process_index={} fault={}",
                                    std::string_view(manifest.processes[i].name), i,
                                    phm::to_string(supervisor.last_fault(i)));
            }
            mark_row_fault(session, i, supervisor.last_fault(i));
            record_fault(tel, faults,
                         phm::FaultRecord{supervisor.last_fault(i), static_cast<std::uint32_t>(i),
                                          0U, timestamp});
            const std::string_view group = supervisor.function_group(i);
            if (group.empty()) {
                recover_unknown_group(tel, faults, manifest, i, timestamp, watchdog_reaction);
            } else if (session.recovery) {
                dispatch_recovery_rule(session, manifest, i, group, now, pending, watchdog_reaction,
                                       tel);
            } else {
                mark_watchdog(watchdog_reaction, tel, "recovery_unavailable");
            }
        }
        seen[i] = status;
    }
}

void check_fault_open(phm::FaultStorage& faults, TelemetryRuntime& tel, FaultWatch& watch,
                      std::string_view path) {
    if (watch.open_reported || !faults.open_failed()) {
        return;
    }
    watch.open_reported = true;
    if (tel.metrics.has_value()) {
        tel.metrics->fault_log_write_failures_total->inc();
    }
    if (tel.logger.has_value()) {
        tel.logger->warning("event=fault_log_open_failed path={}", path);
    }
    std::fprintf(stderr, "nexigen-phmd: warning: event=fault_log_open_failed path=%.*s\n",
                 static_cast<int>(path.size()), path.data());
}

void poll_fault_storage(phm::FaultStorage& faults, TelemetryRuntime& tel, FaultWatch& watch) {
    const std::uint64_t dropped = faults.dropped();
    if (dropped > watch.dropped) {
        const std::uint64_t delta = dropped - watch.dropped;
        watch.dropped = dropped;
        if (tel.metrics.has_value()) {
            tel.metrics->faults_dropped_total->add(delta);
        }
        if (tel.logger.has_value()) {
            tel.logger->warning("event=faults_dropped count={}", delta);
        }
    }
    const std::uint64_t failures = faults.write_failures();
    if (failures > watch.write_failures) {
        const std::uint64_t delta = failures - watch.write_failures;
        watch.write_failures = failures;
        if (tel.metrics.has_value()) {
            tel.metrics->fault_log_write_failures_total->add(delta);
        }
        if (tel.logger.has_value()) {
            tel.logger->warning("event=fault_log_write_failed count={}", delta);
        }
    }
}

[[nodiscard]] bool any_expired_status(const phm::Supervisor& supervisor,
                                      const phm::PhmManifest& manifest) noexcept {
    for (std::size_t i = 0; i < manifest.processes.size(); ++i) {
        if (supervisor.status(i) == phm::SupervisionStatus::Expired) {
            return true;
        }
    }
    return false;
}

void feed_watchdog(Session& session, TelemetryRuntime& tel, const phm::Supervisor& supervisor,
                   const phm::PhmManifest& manifest) {
    const bool any_expired = any_expired_status(supervisor, manifest);
    if (!session.watchdog) {
        return;
    }
    const std::uint64_t feeds_before = session.watchdog->feeds();
    session.watchdog->tick(phm::Watchdog::Clock::now(), any_expired);
    const std::uint64_t feeds_after = session.watchdog->feeds();
    if (feeds_after > feeds_before && tel.metrics.has_value()) {
        tel.metrics->watchdog_feeds_total->add(feeds_after - feeds_before);
    }
}

} // namespace nexigen::tools::phmd
