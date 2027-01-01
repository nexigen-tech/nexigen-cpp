// nexigen-phmd — identity claims, security events and WaitSet dispatch.
#include "phmd_state.hpp"

namespace nexigen::tools::phmd {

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
        const auto& sample = *received;
        if (!sample.has_value()) {
            return;
        }
        const phm::CheckpointClaim& claim = sample->payload();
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

} // namespace nexigen::tools::phmd
