// nexigen::exec — COM-free metric-sink boundary for the execution manager
// (change execution-time-budgets).
//
// `nexigen_exec` defines only this interface and the factory slot. The concrete
// iceoryx2 sink lives in `nexigen_exec_control`; the executables install its
// factory before forking a suite supervisor, so the child inherits it. Without
// an installed factory the EM falls back to a discarding sink and stays
// COM-free.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include <nexigen/core/result.hpp>
#include <nexigen/metrics/metric_snapshot.hpp>

namespace nexigen::exec {

/// @brief Metric-batch consumer owned by the execution manager.
///
/// The suite supervisor creates one through the installed factory and keeps it
/// unstarted while it registers every counter. `ExecutionTimeMonitor` then calls
/// `start()` once, after registration, so the metrics transport opens only when
/// the instrument registry is complete.
///
/// Implementations must keep `on_event` and `flush` noexcept and
/// allocation-free: publishing runs on the cold supervisor tick, but a sink may
/// own transport handles and must not grow or block while delivering a batch.
///
/// @note Spec `exec/execution-time-supervision`, requirement "A violation is
///       reported as a metric and a log".
/// @note `docs/observability-embedding.md` — the runtime layer owns the meter
///       and binds its transport sink.
class ExecutionManagerMetricSink {
public:
    virtual ~ExecutionManagerMetricSink() = default;

    /// @brief Open the transport, if any, after all counters are registered.
    ///
    /// A factory returns the sink in its unstarted state. The suite supervisor
    /// calls `start()` exactly once after registration; a failed start leaves
    /// the sink inactive so the counter and edge log still work.
    ///
    /// @return Success, or the transport's startup failure.
    [[nodiscard]] virtual core::Status start() noexcept = 0;

    /// @brief Deliver one harvested batch.
    ///
    /// @param batch Snapshot produced by the execution-manager provider.
    /// @return Success, or the transport's failure status.
    [[nodiscard]] virtual core::Status
    on_event(const metrics::MetricBatchSnapshot& batch) noexcept = 0;

    /// @brief Flush buffered records, if the transport buffers any.
    ///
    /// @return Success, or the transport's failure status.
    [[nodiscard]] virtual core::Status flush() noexcept = 0;

    /// @brief Whether the sink can deliver batches.
    ///
    /// A discarding fallback reports `false`, so the supervisor can skip the
    /// harvest entirely when no transport is installed. A transport sink
    /// reports `false` until `start()` succeeds.
    ///
    /// @return `true` when `on_event` reaches a started transport.
    [[nodiscard]] virtual bool active() const noexcept { return true; }

    /// @brief Cold-path diagnostic rendering (project mandate 9).
    ///
    /// @return A sink-specific description; the base returns the type name.
    [[nodiscard]] virtual std::string to_string() const { return "ExecutionManagerMetricSink"; }
};

/// @brief Free `to_string` overload mirroring the member (project mandate 9).
///
/// @param sink Sink to render.
/// @return The same text as `sink.to_string()`.
[[nodiscard]] inline std::string to_string(const ExecutionManagerMetricSink& sink) {
    return sink.to_string();
}

/// @brief Cold-path options for the execution-manager early metrics spool.
struct ExecutionManagerMetricSpoolOptions {
    bool configured{false};
    std::string path{};
    std::string app_id{};
    std::uint64_t max_bytes{16ULL * 1024ULL * 1024ULL};
};

/// @brief Configure/clear the process-wide early metrics spool options.
void set_execution_manager_metric_spool_options(
    const ExecutionManagerMetricSpoolOptions& options) noexcept;
/// @brief Current process-wide early metrics spool options.
[[nodiscard]] const ExecutionManagerMetricSpoolOptions&
execution_manager_metric_spool_options() noexcept;

/// @brief Drain the delta of dropped/write-failed spool records.
[[nodiscard]] std::uint64_t take_execution_manager_metric_spool_dropped() noexcept;
/// @brief Record dropped/write-failed spool records for the next tick drain.
void record_execution_manager_metric_spool_dropped(std::uint64_t count) noexcept;

/// @brief Factory installed by the COM-enabled executable.
///
/// @param run_id Suite run id used to derive the run-scoped transport service.
/// @return A started sink, or `nullptr` when the transport cannot be opened.
using ExecutionManagerMetricSinkFactory =
    std::unique_ptr<ExecutionManagerMetricSink> (*)(std::string_view run_id);

/// @brief Install or clear the process-wide factory.
///
/// @param factory Factory function, or `nullptr` for the gate-OFF fallback.
void set_execution_manager_metric_sink_factory(ExecutionManagerMetricSinkFactory factory) noexcept;

/// @brief Current process-wide factory, or `nullptr`.
///
/// @return The installed factory, or `nullptr` when the COM sink is absent.
[[nodiscard]] ExecutionManagerMetricSinkFactory execution_manager_metric_sink_factory() noexcept;

/// @brief Install the COM iceoryx2 sink factory (defined only in
///        `nexigen_exec_control`).
void install_execution_manager_metric_sink_factory() noexcept;

} // namespace nexigen::exec
