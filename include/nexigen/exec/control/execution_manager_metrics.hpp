// nexigen::exec — execution-manager metric surface
// (change execution-time-budgets; spec exec/execution-time-supervision).
//
// COLD PATH REGISTRATION, WAIT-FREE RECORDING. The suite supervisor owns one
// provider and one meter for its process. Every budgeted resource group gets a
// monotonic `exec.cpu.throttled_usec.<group>` counter before the control
// transport opens; the supervisor tick only adds the detected difference.
#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <nexigen/core/result.hpp>
#include <nexigen/metrics/metric_record.hpp>

namespace nexigen::exec {
class ExecutionManagerMetricSink;
} // namespace nexigen::exec

namespace nexigen::exec {

/// @brief Fixed aggregate counter names published by the execution manager.
inline constexpr std::array<std::string_view, 13> execution_manager_aggregate_counters{{
    "exec.app_launch_total",
    "exec.app_exit_total",
    "exec.app_failure_total",
    "exec.app_restart_scheduled_total",
    "exec.state_transition_total",
    "exec.state_transition_failure_total",
    "exec.suite_restart_total",
    "exec.suite_fail_total",
    "exec.telemetry_mirror_failures_total",
    "exec.telemetry_spool_dropped_total",
    "exec.cgroup_accounting_failures_total",
    "exec.cgroup_cleanup_failures_total",
    "exec.suite_status_failures_total",
}};

/// @brief Metric-name prefix of the per-group throttled-time counter.
///
/// The full name is `<prefix><group>`, for example
/// `exec.cpu.throttled_usec.motion`.
inline constexpr std::string_view throttled_usec_metric_prefix = "exec.cpu.throttled_usec.";

/// @brief Single p99.9 latency instrument owned by the `exec` supervisor.
///
/// `nexigen_exec_supervision` registers this cumulative readable histogram on
/// meter `exec`/`1.0.0` before the control transport opens. No counter with
/// this name is created by `com` or `logging`.
///
/// @note Spec `exec/execution-time-supervision`, requirement "Supervisor tick
///       latency is reported as a p99.9 histogram".
inline constexpr std::string_view tick_jitter_metric_name = "exec.supervisor.tick_jitter_us";

/// @brief Fixed microsecond bucket upper bounds of the tick-jitter histogram.
///
/// Covers sub-microsecond ticks, the common microsecond range, and overflow
/// above 10 ms. The bounds are installed once at startup and never change.
inline constexpr std::array<double, 15> tick_jitter_bounds{0.25,  0.5,    1.0,    2.0,    5.0,
                                                           10.0,  25.0,   50.0,   100.0,  250.0,
                                                           500.0, 1000.0, 2500.0, 5000.0, 10000.0};

/// @brief Meter that exposes throttled time per group and supervisor-tick jitter.
///
/// Owns the provider, the meter, one monotonic counter per registered group,
/// and the single `exec.supervisor.tick_jitter_us` histogram. Registration is
/// cold path and happens once at suite startup; recording is wait-free, without
/// allocation, formatting, locks or virtual dispatch. The provider runs no
/// background harvester (the collection interval is zero), so the suite
/// supervisor stays single-threaded across its `fork` calls.
///
/// @note Spec `exec/execution-time-supervision`, requirement "A violation is
///       reported as a metric and a log".
/// @note Spec `exec/execution-time-supervision`, requirement "Supervisor tick
///       latency is reported as a p99.9 histogram".
/// @note `docs/observability-embedding.md` — the runtime layer owns the meter
///       and registers instruments before the transport opens.
/// @warning Instruments are provider-owned; this object must outlive every
///          counter and histogram pointer it hands out.
class ExecutionManagerMetrics {
public:
    /// @brief First instrument that could not be registered.
    ///
    /// Carries the provider error and the offending resource-group or metric
    /// name so startup can fail with the instrument named instead of running
    /// partially instrumented.
    struct RegistrationFailure {
        core::ErrorCode code{core::ErrorCode::Ok}; ///< Provider error.
        std::string_view group{};                  ///< Offending group or instrument name.

        /// @brief Cold-path diagnostic rendering (project mandate 9).
        ///
        /// @return `RegistrationFailure(code=<name>, group=<name>)`.
        [[nodiscard]] std::string to_string() const {
            return std::format("RegistrationFailure(code={}, group={})", core::to_string(code),
                               group);
        }
    };

    /// @brief Create the provider, meter, and transport sink.
    ///
    /// Uses the installed `ExecutionManagerMetricSinkFactory` when present and
    /// otherwise a discarding fallback, so a COM-free build keeps working.
    ///
    /// @param max_groups Counter capacity reserved for budgeted groups; zero
    ///        reserves one slot. Pre-allocation keeps registration allocation
    ///        free beyond the counter table itself.
    /// @param run_id Suite run id passed to the sink factory for a run-scoped
    ///        iceoryx2 service; empty opens no transport (the sink factory
    ///        receives an empty service name).
    /// @param max_explicit_histograms Explicit-histogram capacity reserved for
    ///        the tick-jitter instrument; one is required for successful
    ///        registration and zero exercises the fail-fast startup path.
    explicit ExecutionManagerMetrics(std::uint32_t max_groups = 1U, std::string_view run_id = {},
                                     std::uint32_t max_explicit_histograms = 1U);

    ~ExecutionManagerMetrics();

    ExecutionManagerMetrics(const ExecutionManagerMetrics&) = delete;
    ExecutionManagerMetrics& operator=(const ExecutionManagerMetrics&) = delete;
    ExecutionManagerMetrics(ExecutionManagerMetrics&&) = delete;
    ExecutionManagerMetrics& operator=(ExecutionManagerMetrics&&) = delete;

    /// @brief Register the monotonic throttled-time counter of one group.
    ///
    /// Creates `exec.cpu.throttled_usec.<group>` with unit `us` under the
    /// execution-manager meter. A duplicate group, an empty name, a name that
    /// would exceed the metric-name limit, a full counter pool, or a provider
    /// that failed to start yields a `RegistrationFailure`.
    ///
    /// @param group Resource-group name.
    /// @return Empty result on success, or the first failure naming the group.
    /// @note Spec `exec/execution-time-supervision`, requirement "A violation
    ///       is reported as a metric and a log".
    [[nodiscard]] core::Result<void, RegistrationFailure> register_group(std::string_view group);

    /// @brief Register the single supervisor-tick jitter histogram.
    ///
    /// Creates `exec.supervisor.tick_jitter_us` with unit `us` as a
    /// `MultiThreaded`/`Readable`/`Cumulative` `ExplicitBucketHistogram` on
    /// meter `exec`/`1.0.0`, using `tick_jitter_bounds`. A duplicate
    /// registration, an exhausted provider histogram pool, or a provider that
    /// failed to start returns a `RegistrationFailure` naming the instrument.
    ///
    /// @return Empty result on success, or the failure naming the instrument.
    /// @note Spec `exec/execution-time-supervision`, requirement "Supervisor
    ///       tick latency is reported as a p99.9 histogram".
    [[nodiscard]] core::Result<void, RegistrationFailure> register_tick_jitter();

    /// @brief Register the fixed aggregate counters on meter `exec`/`1.0.0`.
    [[nodiscard]] core::Result<void, RegistrationFailure> register_aggregate_counters();
    /// @brief Increment one aggregate counter by name (no-op when unknown).
    void add_aggregate(std::string_view name, std::uint64_t delta = 1U) noexcept;
    /// @brief Current value of one aggregate counter, or zero when unknown.
    [[nodiscard]] std::uint64_t aggregate_value(std::string_view name) const noexcept;

    /// @brief Start the transport sink after every instrument is registered.
    ///
    /// The sink factory returns the sink unstarted, so this call is the first
    /// point at which a metrics transport can open. It is safe to call again:
    /// an already-started sink returns success, and a failed start leaves the
    /// sink inactive so the counter and edge log keep working. It does nothing
    /// when no instrument is registered.
    ///
    /// @return Success, or the sink's startup failure.
    /// @note Spec `exec/execution-time-supervision`, requirement "A violation
    ///       is reported as a metric and a log".
    /// @note `docs/adr/0005-observability-embedding.md` — instruments register
    ///       before the transport opens.
    [[nodiscard]] core::Status start() noexcept;

    /// @brief Add a detected throttled-time difference for one group.
    ///
    /// Recording is a plain increment on the supervisor thread; it allocates,
    /// locks, and formats nothing. A group without a registered counter is
    /// ignored.
    ///
    /// @param group Resource-group name.
    /// @param throttled_usec Microseconds of throttling detected this tick.
    void add_throttled_usec(std::string_view group, std::uint64_t throttled_usec) noexcept;

    /// @brief Record one supervisor tick service duration in microseconds.
    ///
    /// Wait-free and allocation-free: a single histogram `record()` call on the
    /// registered instrument, or a no-op when no histogram is registered (the
    /// benchmark harness never registers one). No formatting, lock, or virtual
    /// dispatch occurs on this path.
    ///
    /// @param tick_us Service duration in microseconds.
    /// @note Spec `exec/execution-time-supervision`, scenario "Recording is
    ///       wait-free and allocation-free".
    void record_tick_jitter_us(double tick_us) noexcept;

    /// @brief Whether the tick-jitter histogram is registered.
    ///
    /// @return `true` when `record_tick_jitter_us` reaches an instrument.
    [[nodiscard]] bool has_tick_jitter() const noexcept;

    /// @brief Snapshot of the cumulative tick-jitter histogram.
    ///
    /// @return Histogram snapshot with count, bounds and p50/p90/p99/p99.9;
    ///         an empty snapshot when the instrument is not registered.
    /// @note Spec `exec/execution-time-supervision`, scenario "Tick snapshots
    ///       expose p99.9".
    [[nodiscard]] metrics::HistogramSnapshot tick_jitter_snapshot() const noexcept;

    /// @brief Full metric record of the tick-jitter histogram (cold path).
    ///
    /// @return Record carrying meter/name/unit `us`, policies and histogram
    ///         snapshot; empty when the instrument is not registered.
    /// @note Spec `exec/execution-time-supervision`, scenario "Tick snapshots
    ///       expose p99.9".
    [[nodiscard]] std::optional<metrics::MetricRecord> tick_jitter_record() const noexcept;

    /// @brief Current cumulative throttled time of one group.
    ///
    /// @param group Resource-group name.
    /// @return Counter value, or zero for an unregistered group.
    [[nodiscard]] std::uint64_t throttled_usec(std::string_view group) const noexcept;

    /// @brief Whether a counter is registered for the group.
    ///
    /// @param group Resource-group name.
    /// @return `true` when recording would reach a counter.
    [[nodiscard]] bool has_group(std::string_view group) const noexcept;

    /// @brief Full metric name of one group's counter.
    ///
    /// @param group Resource-group name.
    /// @return `exec.cpu.throttled_usec.<group>`.
    [[nodiscard]] static std::string metric_name(std::string_view group);

    /// @brief Publish one harvested batch through the transport sink.
    ///
    /// Harvests the registered counters synchronously on the calling supervisor
    /// thread and delivers exactly one batch. No background harvester runs, so
    /// the suite supervisor stays single-threaded across its `fork` calls. Does
    /// nothing when no transport sink is active or no counter is registered.
    ///
    /// @return Success, or the sink's delivery failure.
    /// @note Spec `exec/execution-time-supervision`, requirement "A violation
    ///       is reported as a metric and a log".
    /// @note Spec `exec/execution-time-supervision`, requirement "Detection is
    ///       cold path only" (the publish runs on the supervisor tick).
    [[nodiscard]] core::Status publish() noexcept;

    /// @brief Cold-path diagnostic rendering of every registered counter.
    ///
    /// @return Text naming the registration count, each group with its current
    ///         value, and whether a transport sink is active.
    /// @note Project mandate 9.
    [[nodiscard]] std::string to_string() const;

private:
    /// @brief Compiled metric-surface state (sink, provider, counters).
    class Impl;
    std::unique_ptr<Impl> impl_{}; ///< Opaque compiled state.
};

/// @brief Free `to_string` overload mirroring the member (project mandate 9).
///
/// @param metrics Metric surface to render.
/// @return The same text as `ExecutionManagerMetrics::to_string`.
[[nodiscard]] inline std::string to_string(const ExecutionManagerMetrics& metrics) {
    return metrics.to_string();
}

} // namespace nexigen::exec

/// @brief `std::formatter` for `ExecutionManagerMetrics` (project mandate 11).
template <>
struct std::formatter<nexigen::exec::ExecutionManagerMetrics> : std::formatter<std::string_view> {
    /// @brief Format the metric surface through its diagnostic text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param value Metric surface to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::exec::ExecutionManagerMetrics& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

/// @brief `std::formatter` for a metric registration failure (project mandate 11).
template <>
struct std::formatter<nexigen::exec::ExecutionManagerMetrics::RegistrationFailure>
    : std::formatter<std::string_view> {
    /// @brief Format the failure through its diagnostic text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param value Failure to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::exec::ExecutionManagerMetrics::RegistrationFailure& value,
                Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
