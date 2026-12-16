// nexigen::exec — execution-time budget supervision on the supervisor tick
// (change execution-time-budgets; spec exec/execution-time-supervision).
//
// COLD PATH ONLY. One `sample` call runs per suite-supervisor tick: it reads
// `cpu.stat` for every budgeted group, records the throttled-time difference in
// the execution-manager meter, and emits one edge-triggered log record when a
// group enters throttling. No application hot path is touched.
#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/core/result.hpp>
#include <nexigen/exec/resource/detail/throttle_tracker.hpp>
#include <nexigen/exec/control/execution_manager_metrics.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>

namespace nexigen::exec::detail {

/// @brief Detect and report execution-time budget violations for one suite.
///
/// At startup it registers one monotonic counter per budgeted group and fixes
/// the probe set (group name plus its cgroup directory). Each tick it reads the
/// group's `cpu.stat`, diffs the throttled counters, adds the difference to the
/// meter, and logs exactly one record on the not-throttled → throttled edge.
///
/// @note Spec `exec/execution-time-supervision`, requirement "Throttling is
///       detected from the group cgroup".
/// @note Spec `exec/execution-time-supervision`, requirement "A violation is
///       reported as a metric and a log".
/// @note Spec `exec/execution-time-supervision`, requirement "Detection is cold
///       path only".
class ExecutionTimeMonitor {
public:
    /// @brief Register the tick-jitter histogram and per-group counters.
    ///
    /// Registers `exec.supervisor.tick_jitter_us` and one monotonic counter per
    /// budgeted group before the metrics transport starts. Only groups with a
    /// non-zero `cpu_quota_us` are probed. Registration failure is returned
    /// with the offending group or instrument name so startup can fail instead
    /// of running partially instrumented.
    ///
    /// @param manifest Suite manifest owning the resource groups.
    /// @param max_explicit_histograms Explicit-histogram capacity reserved for
    ///        the tick-jitter instrument; zero exercises the startup failure
    ///        path.
    /// @return Empty result on success, or the first registration failure.
    /// @note Spec `exec/execution-time-supervision`, scenario "A non-budgeted
    ///       group is not read".
    /// @note Spec `exec/execution-time-supervision`, requirement "Supervisor
    ///       tick latency is reported as a p99.9 histogram".
    [[nodiscard]] core::Result<void, ExecutionManagerMetrics::RegistrationFailure>
    initialize(const SuiteManifest& manifest, std::uint32_t max_explicit_histograms = 1U);

    /// @brief Sample every budgeted group once.
    ///
    /// A group whose `cpu.stat` cannot be read is skipped for this tick; it
    /// keeps its previous sample so the next successful read still diffs
    /// against it. A detected advance is recorded in the meter first and then,
    /// only on the entering edge, logged at warning level. After the counters
    /// update, the transport sink receives one harvested batch.
    ///
    /// @note Spec `exec/execution-time-supervision`, requirement "A violation
    ///       is reported as a metric and a log".
    void sample() noexcept;

    /// @brief Whether the group is probed (has a CPU budget).
    ///
    /// @param group Resource-group name.
    /// @return `true` only for a budgeted group.
    [[nodiscard]] bool tracks(std::string_view group) const noexcept;

    /// @brief Whether the group is throttled on its last successful sample.
    ///
    /// @param group Resource-group name.
    /// @return `true` between an advancing sample and the next non-advancing
    ///         one; `false` for an untracked group.
    [[nodiscard]] bool throttled(std::string_view group) const noexcept;

    /// @brief Current cumulative throttled time recorded for one group.
    ///
    /// @param group Resource-group name.
    /// @return Counter value, or zero for an untracked group.
    [[nodiscard]] std::uint64_t throttled_usec(std::string_view group) const noexcept;

    /// @brief Number of probed (budgeted) groups.
    ///
    /// @return Probe count fixed by `initialize`.
    [[nodiscard]] std::size_t group_count() const noexcept { return probes_.size(); }

    /// @brief Whether the supervisor-tick jitter histogram is registered.
    ///
    /// @return `true` after `initialize` registered the histogram.
    [[nodiscard]] bool has_tick_jitter() const noexcept;

    /// @brief Record one supervisor tick duration in microseconds.
    ///
    /// Wait-free and allocation-free on the tick path; a no-op when `initialize`
    /// has not registered the histogram (the benchmark harness path).
    ///
    /// @param tick_us Tick service duration in microseconds.
    /// @note Spec `exec/execution-time-supervision`, scenario "Recording is
    ///       wait-free and allocation-free".
    void record_tick_duration_us(double tick_us) noexcept;

    /// @brief Snapshot of the cumulative supervisor-tick jitter histogram.
    ///
    /// @return Histogram snapshot with count, bounds and percentiles, or an
    ///         empty snapshot when unregistered.
    [[nodiscard]] metrics::HistogramSnapshot tick_jitter_snapshot() const noexcept;

    /// @brief Full metric record of the supervisor-tick jitter histogram.
    ///
    /// @return Record with identity/unit and histogram payload, or empty when
    ///         unregistered.
    [[nodiscard]] std::optional<metrics::MetricRecord> tick_jitter_record() const noexcept;

    /// @brief Cold-path diagnostic rendering (project mandate 9).
    ///
    /// @return `ExecutionTimeMonitor(groups=<n>)`.
    [[nodiscard]] std::string to_string() const {
        return std::format("ExecutionTimeMonitor(groups={})", probes_.size());
    }

private:
    /// @brief One budgeted group and the cgroup directory to read.
    struct GroupProbe {
        std::string group{};       ///< Resource-group name.
        std::string cgroup_path{}; ///< `<cgroup_root>/nexigen/<suite>/<group>`.
    };

    /// @brief Prime every group's previous counters at initialization.
    ///
    /// Reads `cpu.stat` once per budgeted group and stores the sample without
    /// reporting a violation or publishing a batch, so the first supervisor tick
    /// counts throttling since application launch. No transport is open yet.
    void prime_baseline() noexcept;

    std::vector<GroupProbe> probes_{};                 ///< Budgeted groups only.
    ThrottleTracker tracker_{};                        ///< Previous samples and edge flags.
    std::optional<ExecutionManagerMetrics> metrics_{}; ///< Lazily sized meter.
};

/// @brief Free `to_string` overload mirroring the member (project mandate 9).
///
/// @param monitor Monitor to render.
/// @return The same text as `ExecutionTimeMonitor::to_string`.
[[nodiscard]] inline std::string to_string(const ExecutionTimeMonitor& monitor) {
    return monitor.to_string();
}

} // namespace nexigen::exec::detail

/// @brief `std::formatter` for `ExecutionTimeMonitor` (project mandate 11).
template <>
struct std::formatter<nexigen::exec::detail::ExecutionTimeMonitor>
    : std::formatter<std::string_view> {
    /// @brief Format the monitor through its diagnostic text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param value Monitor to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::exec::detail::ExecutionTimeMonitor& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
