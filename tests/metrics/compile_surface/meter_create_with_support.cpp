// Positive Meter creation probe (change metrics-meter-compile-surface):
// including the installed definitions-support header compiles, links and runs
// all six creation templates with the declared behavior.
#include <array>
#include "../../support/metrics_config_drafts.hpp"
#include <chrono>
#include <cstdint>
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

    const auto meter = provider.get_meter("support-probe", "1.0");
    if (!meter.has_value()) {
        return 1;
    }
    // @scenario metrics/metric-provider#Meter is the only instrument factory
    const auto counter = (*meter)->create_counter<>("counter");
    const auto gauge = (*meter)->create_gauge<std::int64_t>("gauge");
    const auto state = (*meter)->create_state<>("state");
    const auto statistics = (*meter)->create_statistics<>("statistics");
    const std::array<double, 2> bounds{1.0, 4.0};
    const auto explicit_histogram =
        (*meter)->create_explicit_histogram<>("explicit", std::span<const double>{bounds});
    const auto exponential_histogram = (*meter)->create_exponential_histogram<>("exponential", 4);
    if (!counter || !gauge || !state || !statistics || !explicit_histogram ||
        !exponential_histogram) {
        return 1;
    }
    // @scenario metrics/metric-provider#Meter creation uses installed support
    (*counter)->inc();
    (*gauge)->set(2);
    if (!(*state)->set("ready")) {
        return 1;
    }
    (*statistics)->record(1.0);
    (*explicit_histogram)->record(2.288);
    (*exponential_histogram)->record(2.3241);
    if ((*counter)->read() != 1U || (*gauge)->read() != 2) {
        return 1;
    }
    if ((*statistics)->read().count != 1U || (*explicit_histogram)->read().count != 1U ||
        (*exponential_histogram)->read().count != 1U) {
        return 1;
    }
    return 0;
}
