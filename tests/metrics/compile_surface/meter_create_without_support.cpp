// Negative missing-support link probe (change metrics-meter-compile-surface):
// a translation unit that includes only the declaration headers and calls a
// Meter creation method must fail to link, proving the installed support header
// is required.
#include <chrono>
#include "../../support/metrics_config_drafts.hpp"

#include <nexigen/metrics/meter.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>

int main() {
    namespace metrics = nexigen::metrics;

    metrics::NullMetricSink sink{};
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};

    const auto meter = provider.get_meter("missing-support", "1.0");
    if (!meter.has_value()) {
        return 1;
    }
    const auto counter = (*meter)->create_counter<>("ticks");
    return counter.has_value() ? 0 : 1;
}
