// nexigen::exec — execution-time budget supervision on the supervisor tick
// (change execution-time-budgets; spec exec/execution-time-supervision).
#include <nexigen/exec/control/detail/execution_time_monitor.hpp>

#include <utility>

#include <nexigen/exec/resource/cgroup_budget.hpp>
#include <nexigen/exec/resource/detail/cpu_stat.hpp>
#include <nexigen/exec/control/execution_manager_logging.hpp>

namespace nexigen::exec::detail {

core::Result<void, ExecutionManagerMetrics::RegistrationFailure>
ExecutionTimeMonitor::initialize(const SuiteManifest& manifest) {
    std::uint32_t budgeted_groups = 0;
    for (const ResourceGroupConfig& group : manifest.resource_groups) {
        if (group.cpu_quota_us > 0U) {
            ++budgeted_groups;
        }
    }

    probes_.clear();
    probes_.reserve(budgeted_groups);
    tracker_ = ThrottleTracker::from_manifest(manifest);
    metrics_.emplace(budgeted_groups, manifest.run_id);

    for (const ResourceGroupConfig& group : manifest.resource_groups) {
        if (group.cpu_quota_us == 0U) {
            continue;
        }
        if (core::Result<void, ExecutionManagerMetrics::RegistrationFailure> registered =
                metrics_->register_group(group.name);
            !registered.has_value()) {
            return std::unexpected(std::move(registered.error()));
        }
        probes_.push_back(GroupProbe{group.name, resource_group_cgroup_path(manifest, group)});
    }

    // Prime the baselines before any application starts: a fresh cgroup's
    // counters are zero, so the first tick diffs against launch time and does
    // not discard throttling that happened during startup. The transport stays
    // unstarted until every counter is registered.
    prime_baseline();
    static_cast<void>(metrics_->start());
    return {};
}

void ExecutionTimeMonitor::prime_baseline() noexcept {
    for (const GroupProbe& probe : probes_) {
        CpuStat current{};
        if (read_cpu_stat(probe.cgroup_path, current).has_value()) {
            static_cast<void>(tracker_.observe(probe.group, current));
        }
    }
}

void ExecutionTimeMonitor::sample() noexcept {
    for (const GroupProbe& probe : probes_) {
        CpuStat current{};
        if (!read_cpu_stat(probe.cgroup_path, current).has_value()) {
            continue;
        }
        const ThrottleTracker::Delta delta = tracker_.observe(probe.group, current);
        if (!delta.advanced) {
            continue;
        }
        if (metrics_.has_value()) {
            metrics_->add_throttled_usec(probe.group, delta.advance_usec);
        }
        if (delta.entered) {
            log_execution_manager(
                core::LogLevel::Warning,
                std::format("event=execution_time_budget_violation group={} nr_throttled={} "
                            "throttled_usec={} advance_usec={}",
                            probe.group, current.nr_throttled, current.throttled_usec,
                            delta.advance_usec));
        }
    }
    if (metrics_.has_value()) {
        static_cast<void>(metrics_->publish());
    }
}

bool ExecutionTimeMonitor::tracks(std::string_view group) const noexcept {
    return tracker_.tracks(group);
}

bool ExecutionTimeMonitor::throttled(std::string_view group) const noexcept {
    return tracker_.throttled(group);
}

std::uint64_t ExecutionTimeMonitor::throttled_usec(std::string_view group) const noexcept {
    if (!metrics_.has_value()) {
        return 0U;
    }
    return metrics_->throttled_usec(group);
}

} // namespace nexigen::exec::detail
