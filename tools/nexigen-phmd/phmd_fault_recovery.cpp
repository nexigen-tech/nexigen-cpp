// nexigen-phmd — fault-storage polling, expiry recovery rules and watchdog feed.
#include "phmd_state.hpp"

namespace nexigen::tools::phmd {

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
