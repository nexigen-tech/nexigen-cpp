// nexigen::exec — COM-free metric-sink factory slot
// (change execution-time-budgets).
#include <nexigen/exec/control/execution_manager_metric_sink.hpp>

#include <atomic>

namespace nexigen::exec {

namespace {

ExecutionManagerMetricSinkFactory g_metric_sink_factory{nullptr};
ExecutionManagerMetricSpoolOptions g_spool_options{};
std::atomic<std::uint64_t> g_spool_dropped{0};

} // namespace

void set_execution_manager_metric_sink_factory(ExecutionManagerMetricSinkFactory factory) noexcept {
    g_metric_sink_factory = factory;
}

ExecutionManagerMetricSinkFactory execution_manager_metric_sink_factory() noexcept {
    return g_metric_sink_factory;
}

void set_execution_manager_metric_spool_options(
    const ExecutionManagerMetricSpoolOptions& options) noexcept {
    g_spool_options = options;
}

const ExecutionManagerMetricSpoolOptions& execution_manager_metric_spool_options() noexcept {
    return g_spool_options;
}

std::uint64_t take_execution_manager_metric_spool_dropped() noexcept {
    return g_spool_dropped.exchange(0U, std::memory_order_acq_rel);
}

void record_execution_manager_metric_spool_dropped(std::uint64_t count) noexcept {
    g_spool_dropped.fetch_add(count, std::memory_order_relaxed);
}

} // namespace nexigen::exec
