// nexigen::exec — execution-time budget supervision on the supervisor tick
// (change execution-time-budgets; spec exec/execution-time-supervision).
#include <nexigen/exec/control/detail/execution_time_monitor.hpp>

#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nexigen/exec/control/execution_manager_logging.hpp>
#include <nexigen/exec/control/execution_manager_metric_sink.hpp>
#include <nexigen/exec/resource/cgroup_budget.hpp>
#include <nexigen/exec/resource/detail/cpu_stat.hpp>
#include <nexigen/exec/resource/detail/throttle_tracker.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/metrics/histogram_snapshot.hpp>
#include <nexigen/metrics/metric_record.hpp>

namespace nexigen::exec::detail {

/// @brief One budgeted group and the cgroup directory to read.
struct GroupProbe {
    std::string group{};       ///< Resource-group name.
    std::string cgroup_path{}; ///< `<cgroup_root>/nexigen/<suite>/<group>`.
};

/// @brief Compiled monitor state behind `ExecutionTimeMonitor`.
class ExecutionTimeMonitor::Impl {
public:
    /// @brief Prime every group's previous counters at initialization.
    void prime_baseline() noexcept {
        for (const GroupProbe& probe : probes_) {
            CpuStat current{};
            if (read_cpu_stat(probe.cgroup_path, current).has_value()) {
                static_cast<void>(tracker_.observe(probe.group, current));
            }
        }
    }

    std::vector<GroupProbe> probes_{};                 ///< Budgeted groups only.
    ThrottleTracker tracker_{};                        ///< Previous samples and edge flags.
    std::optional<ExecutionManagerMetrics> metrics_{}; ///< Lazily sized meter.
};

ExecutionTimeMonitor::ExecutionTimeMonitor() noexcept = default;
ExecutionTimeMonitor::~ExecutionTimeMonitor() = default;

core::Result<void, ExecutionManagerMetrics::RegistrationFailure>
ExecutionTimeMonitor::initialize(const SuiteManifest& manifest,
                                 std::uint32_t max_explicit_histograms) {
    if (!impl_) {
        // Cold active path only: the default-constructed monitor allocates nothing.
        impl_.reset(new (std::nothrow) Impl{});
        if (!impl_) {
            return std::unexpected(ExecutionManagerMetrics::RegistrationFailure{
                core::ErrorCode::ResourceExhausted, std::string_view{}});
        }
    }

    std::uint32_t budgeted_groups = 0;
    for (const ResourceGroupConfig& group : manifest.resource_groups) {
        if (group.cpu_quota_us > 0U) {
            ++budgeted_groups;
        }
    }

    impl_->probes_.clear();
    impl_->probes_.reserve(budgeted_groups);
    impl_->tracker_ = ThrottleTracker::from_manifest(manifest);
    {
        ExecutionManagerMetricSpoolOptions spool_options{};
        if (!manifest.artifacts_path.empty() && !manifest.suite_id.empty()) {
            spool_options.configured = true;
            spool_options.path =
                manifest.artifacts_path + "/" + manifest.suite_id + "/exec_manager-metrics.spool";
            spool_options.app_id =
                manifest.exec_manager.empty() ? std::string("exec_manager") : manifest.exec_manager;
        }
        set_execution_manager_metric_spool_options(spool_options);
    }
    auto& metrics =
        impl_->metrics_.emplace(budgeted_groups, manifest.run_id, max_explicit_histograms);

    for (const ResourceGroupConfig& group : manifest.resource_groups) {
        if (group.cpu_quota_us == 0U) {
            continue;
        }
        if (core::Result<void, ExecutionManagerMetrics::RegistrationFailure> registered =
                metrics.register_group(group.name);
            !registered.has_value()) {
            return std::unexpected(registered.error());
        }
        impl_->probes_.push_back(
            GroupProbe{group.name, resource_group_cgroup_path(manifest, group)});
    }

    if (core::Result<void, ExecutionManagerMetrics::RegistrationFailure> registered =
            metrics.register_tick_jitter();
        !registered.has_value()) {
        return std::unexpected(registered.error());
    }
    if (core::Result<void, ExecutionManagerMetrics::RegistrationFailure> registered =
            metrics.register_aggregate_counters();
        !registered.has_value()) {
        return std::unexpected(registered.error());
    }

    // Prime the baselines before any application starts: a fresh cgroup's
    // counters are zero, so the first tick diffs against launch time and does
    // not discard throttling that happened during startup. The transport stays
    // unstarted until every counter is registered.
    impl_->prime_baseline();
    static_cast<void>(metrics.start());
    return {};
}

void ExecutionTimeMonitor::sample() noexcept {
    if (!impl_) {
        return;
    }
    for (const GroupProbe& probe : impl_->probes_) {
        CpuStat current{};
        if (!read_cpu_stat(probe.cgroup_path, current).has_value()) {
            continue;
        }
        const ThrottleTracker::Delta delta = impl_->tracker_.observe(probe.group, current);
        if (!delta.advanced) {
            continue;
        }
        auto& metrics = impl_->metrics_;
        if (metrics.has_value()) {
            metrics->add_throttled_usec(probe.group, delta.advance_usec);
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
    auto& metrics = impl_->metrics_;
    if (metrics.has_value()) {
        static_cast<void>(metrics->publish());
    }
}

bool ExecutionTimeMonitor::tracks(std::string_view group) const noexcept {
    return impl_ && impl_->tracker_.tracks(group);
}

bool ExecutionTimeMonitor::throttled(std::string_view group) const noexcept {
    return impl_ && impl_->tracker_.throttled(group);
}

std::uint64_t ExecutionTimeMonitor::throttled_usec(std::string_view group) const noexcept {
    if (!impl_) {
        return 0U;
    }
    const auto& metrics = impl_->metrics_;
    if (!metrics.has_value()) {
        return 0U;
    }
    return metrics->throttled_usec(group);
}

std::size_t ExecutionTimeMonitor::group_count() const noexcept {
    return impl_ ? impl_->probes_.size() : 0U;
}

bool ExecutionTimeMonitor::has_tick_jitter() const noexcept {
    if (!impl_) {
        return false;
    }
    const auto& metrics = impl_->metrics_;
    return metrics.has_value() && metrics->has_tick_jitter();
}

void ExecutionTimeMonitor::record_tick_duration_us(double tick_us) noexcept {
    if (!impl_) {
        return;
    }
    auto& metrics = impl_->metrics_;
    if (metrics.has_value()) {
        metrics->record_tick_jitter_us(tick_us);
    }
}

metrics::HistogramSnapshot ExecutionTimeMonitor::tick_jitter_snapshot() const noexcept {
    if (!impl_) {
        return {};
    }
    const auto& metrics = impl_->metrics_;
    if (!metrics.has_value()) {
        return {};
    }
    return metrics->tick_jitter_snapshot();
}

std::optional<metrics::MetricRecord> ExecutionTimeMonitor::tick_jitter_record() const noexcept {
    if (!impl_) {
        return std::nullopt;
    }
    const auto& metrics = impl_->metrics_;
    if (!metrics.has_value()) {
        return std::nullopt;
    }
    return metrics->tick_jitter_record();
}

core::Result<void, ExecutionManagerMetrics::RegistrationFailure>
ExecutionTimeMonitor::register_aggregate_counters() {
    if (!impl_ || !impl_->metrics_.has_value()) {
        return std::unexpected(ExecutionManagerMetrics::RegistrationFailure{
            core::ErrorCode::NotInitialized, std::string_view{}});
    }
    return impl_->metrics_->register_aggregate_counters();
}

void ExecutionTimeMonitor::add_aggregate(std::string_view name, std::uint64_t delta) noexcept {
    if (impl_ && impl_->metrics_.has_value()) {
        impl_->metrics_->add_aggregate(name, delta);
    }
}

std::uint64_t ExecutionTimeMonitor::aggregate_value(std::string_view name) const noexcept {
    if (impl_ && impl_->metrics_.has_value()) {
        return impl_->metrics_->aggregate_value(name);
    }
    return 0U;
}

std::string ExecutionTimeMonitor::to_string() const {
    return std::format("ExecutionTimeMonitor(groups={})", group_count());
}

} // namespace nexigen::exec::detail
