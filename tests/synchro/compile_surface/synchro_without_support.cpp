// Negative missing-support link probe (change
// synchro-header-compile-surface, ADR 0053): a translation unit that includes
// only the public declaration surfaces and calls a declared factory must fail
// to link, proving the installed definitions-support header is required.
#include <chrono>
#include "../../support/metrics_config_drafts.hpp"
#include <string>
#include <string_view>

#include <unistd.h>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/logging/null_logger.hpp>
#include <nexigen/metrics/meter.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>
#include <nexigen/synchro/sync_consumer.hpp>
#include <nexigen/synchro/sync_consumer_config.hpp>
#include <nexigen/synchro/sync_generator.hpp>
#include <nexigen/synchro/sync_runner.hpp>

namespace {

using namespace nexigen;

metrics::MetricProviderDraft zero_interval_config() {
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    return config;
}

struct MeterHolder {
    metrics::NullMetricSink sink{};
    metrics::MetricProviderDraft config{zero_interval_config()};
    metrics::MetricProvider provider{config, sink};
    metrics::Meter* meter{nullptr};

    explicit MeterHolder(std::string_view name) {
        auto created = provider.get_meter(name, "1.0");
        if (created.has_value()) {
            meter = *created;
        }
    }
};

} // namespace

int main() {
    auto node = com::Node::create();
    if (!node.has_value()) {
        return 1;
    }
    logging::NullLogger logger{};
    MeterHolder meter{"sync_missing_support_probe"};
    if (meter.meter == nullptr) {
        return 1;
    }
    synchro::SyncConfig config{};
    config.channel.service_name =
        std::string{"Nexigen/SynchroSurface/missing/"} + std::to_string(::getpid());
    config.channel.cycle_period_ns = 10'000'000U;
    config.channel.phases_per_cycle = 10U;
    config.spin_threshold_ns = 100'000U;
    auto generator =
        synchro::SyncGenerator<logging::NullLogger>::create(*node, config, logger, *meter.meter);
    return generator.has_value() ? 0 : 1;
}
