// Packaging smoke test (change metrics-meter-compile-surface): an out-of-tree
// consumer includes the installed definitions-support header and creates a
// counter, gauge and histogram through a Meter; the declaration-only headers
// stay lightweight while Meter creation resolves from the installed package.
#include <chrono>
#include "../../support/metrics_config_drafts.hpp"
#include <cstdint>
#include <cstdio>
#include <span>

#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>

int main() {
    namespace metrics = nexigen::metrics;

    metrics::NullMetricSink sink{};
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};

    const auto meter = provider.get_meter("installed-meter", "1.0.0");
    if (!meter.has_value()) {
        std::fputs("get_meter failed\n", stderr);
        return 1;
    }

    const auto counter = (*meter)->create_counter<>("ticks");
    if (!counter.has_value()) {
        std::fputs("create_counter failed\n", stderr);
        return 1;
    }
    (*counter)->add(4U);
    if ((*counter)->read() != 4U) {
        std::fputs("counter read mismatch\n", stderr);
        return 1;
    }

    const auto gauge = (*meter)->create_gauge<double>("load");
    if (!gauge.has_value()) {
        std::fputs("create_gauge failed\n", stderr);
        return 1;
    }
    (*gauge)->set(1.5);
    if ((*gauge)->read() != 1.5) {
        std::fputs("gauge read mismatch\n", stderr);
        return 1;
    }

    const double bounds[] = {1.0, 10.0};
    const auto histogram =
        (*meter)->create_explicit_histogram<>("latency", std::span<const double>{bounds}, "ms");
    if (!histogram.has_value()) {
        std::fputs("create_explicit_histogram failed\n", stderr);
        return 1;
    }
    (*histogram)->record(2.0);
    if ((*histogram)->read().count != 1U) {
        std::fputs("histogram read mismatch\n", stderr);
        return 1;
    }

    std::printf("installed metrics meter consumer: ok\n");
    return 0;
}
