// nexigen::exec — execution-manager metric surface
// (change execution-time-budgets; spec exec/execution-time-supervision).
//
// COLD PATH REGISTRATION, WAIT-FREE RECORDING. The suite supervisor owns one
// provider and one meter for its process. Every budgeted resource group gets a
// monotonic `exec.cpu.throttled_usec.<group>` counter before the control
// transport opens; the supervisor tick only adds the detected difference.
#pragma once

#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/core/result.hpp>
#include <nexigen/exec/control/execution_manager_metric_sink.hpp>
#include <nexigen/metrics/counter.hpp>
#include <nexigen/metrics/meter.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>

namespace nexigen::exec {

/// @brief Metric-name prefix of the per-group throttled-time counter.
///
/// The full name is `<prefix><group>`, for example
/// `exec.cpu.throttled_usec.motion`.
inline constexpr std::string_view throttled_usec_metric_prefix = "exec.cpu.throttled_usec.";

/// @brief Meter that exposes cumulative throttled time per resource group.
///
/// Owns the provider, the meter, and one monotonic counter per registered
/// group. Registration is cold path and happens once at suite startup;
/// recording is a single wait-free add on the supervisor tick. The provider
/// runs no background harvester (the collection interval is zero), so the
/// suite supervisor stays single-threaded across its `fork` calls.
///
/// @note Spec `exec/execution-time-supervision`, requirement "A violation is
///       reported as a metric and a log".
/// @note `docs/observability-embedding.md` — the runtime layer owns the meter
///       and registers instruments before the transport opens.
/// @warning Instruments are provider-owned; this object must outlive every
///          counter pointer it hands out.
class ExecutionManagerMetrics {
public:
    /// @brief First group whose counter could not be registered.
    ///
    /// Carries the provider error and the offending resource-group name so
    /// startup can fail with the instrument named instead of running partially
    /// instrumented.
    struct RegistrationFailure {
        core::ErrorCode code{core::ErrorCode::Ok}; ///< Provider error.
        std::string_view group{};                  ///< Offending group name.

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
    ///        iceoryx2 service; empty selects the unscoped fallback service.
    explicit ExecutionManagerMetrics(std::uint32_t max_groups = 1U, std::string_view run_id = {});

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

    /// @brief Start the transport sink after every counter is registered.
    ///
    /// The sink factory returns the sink unstarted, so this call is the first
    /// point at which a metrics transport can open. It is safe to call again:
    /// an already-started sink returns success, and a failed start leaves the
    /// sink inactive so the counter and edge log keep working. It does nothing
    /// when no counter is registered, so a suite without budgeted groups never
    /// opens a metrics transport.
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
    /// @brief Counter instrument owned by this meter.
    ///
    /// Multi-threaded sharding keeps a future harvester or diagnostic reader
    /// safe while the supervisor records; the counter remains cumulative.
    using Counter =
        metrics::Counter<metrics::ConcurrencyPolicy::MultiThreaded, metrics::AccessPolicy::Readable,
                         metrics::ResetPolicy::Cumulative>;

    /// @brief One registered group and its counter.
    struct GroupCounter {
        std::string group{};       ///< Resource-group name.
        Counter* counter{nullptr}; ///< Registry-owned `exec.cpu.throttled_usec.<group>`.
    };

    /// @brief Build the zero-interval provider configuration.
    ///
    /// @param max_groups Counter capacity to reserve.
    /// @return Configuration with one meter slot and no background harvester.
    [[nodiscard]] static metrics::MetricProviderConfig
    provider_config(std::uint32_t max_groups) noexcept;

    /// @brief Find a registered group's counter.
    ///
    /// @param group Resource-group name.
    /// @return Counter pointer, or `nullptr` when the group is not registered.
    [[nodiscard]] Counter* find(std::string_view group) noexcept;
    /// @brief Find a registered group's counter (const overload).
    ///
    /// @param group Resource-group name.
    /// @return Counter pointer, or `nullptr` when the group is not registered.
    [[nodiscard]] const Counter* find(std::string_view group) const noexcept;

    std::unique_ptr<ExecutionManagerMetricSink> sink_{}; ///< Transport sink, or null fallback.
    metrics::MetricProvider provider_;                   ///< Instrument registry and factory.
    metrics::Meter* meter_{nullptr};       ///< Execution-manager meter, or null on startup failure.
    std::vector<GroupCounter> counters_{}; ///< One counter per budgeted group.
    bool sink_started_{false};             ///< The transport sink was started successfully.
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
