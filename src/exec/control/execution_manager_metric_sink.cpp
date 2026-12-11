// nexigen::exec — COM-free metric-sink factory slot
// (change execution-time-budgets).
#include <nexigen/exec/control/execution_manager_metric_sink.hpp>

namespace nexigen::exec {

namespace {

ExecutionManagerMetricSinkFactory g_metric_sink_factory{nullptr};

} // namespace

void set_execution_manager_metric_sink_factory(ExecutionManagerMetricSinkFactory factory) noexcept {
    g_metric_sink_factory = factory;
}

ExecutionManagerMetricSinkFactory execution_manager_metric_sink_factory() noexcept {
    return g_metric_sink_factory;
}

} // namespace nexigen::exec
