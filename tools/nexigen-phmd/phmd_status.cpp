// nexigen-phmd — status snapshot publication and health draining.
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

} // namespace nexigen::tools::phmd
