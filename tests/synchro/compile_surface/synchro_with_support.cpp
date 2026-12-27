// Positive definitions-support compile/link/run probe (change
// synchro-header-compile-surface, ADR 0053): including the installed support
// headers instantiates and runs all three templates with the default
// NullLogger, including their diagnostics and formatters.
#include <atomic>
#include "../../support/metrics_config_drafts.hpp"
#include <chrono>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <unistd.h>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/logging/null_logger.hpp>
#include <nexigen/metrics/meter.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>
#include <nexigen/synchro/detail/sync_consumer_impl.hpp>
#include <nexigen/synchro/detail/sync_generator_impl.hpp>
#include <nexigen/synchro/detail/sync_runner_impl.hpp>
#include <nexigen/synchro/sync_channel_config.hpp>
#include <nexigen/synchro/sync_consumer.hpp>
#include <nexigen/synchro/sync_consumer_config.hpp>
#include <nexigen/synchro/sync_consumer_state.hpp>
#include <nexigen/synchro/sync_context.hpp>
#include <nexigen/synchro/sync_generator.hpp>
#include <nexigen/synchro/sync_runner.hpp>
#include <nexigen/synchro/sync_state.hpp>

namespace {

using namespace nexigen;

/// @brief Zero collection interval so no harvester thread starts.
metrics::MetricProviderDraft zero_interval_config() {
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    return config;
}

/// @brief One provider, sink and dedicated meter owning the fixed metric names.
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

/// @brief Process-unique service name for each probe channel.
std::string unique_service(const char* tag) {
    static std::atomic<std::uint64_t> counter{0U};
    return std::format("Nexigen/SynchroSurface/{}/{}/{}", tag, ::getpid(),
                       counter.fetch_add(1U, std::memory_order_relaxed));
}

/// @brief Exercise the declared std::formatter specialisation.
template <class T> bool formatter_roundtrip(const T& value) {
    return !std::format("{}", value).empty();
}

/// @brief Fill the shared grid fields of one probe configuration.
void configure_grid(synchro::SyncChannelConfig& channel, const char* tag) {
    channel.service_name = unique_service(tag);
    channel.cycle_period_ns = 10'000'000U;
    channel.phases_per_cycle = 10U;
}

bool check_generator(com::Node& node, logging::NullLogger& logger) {
    synchro::SyncConfig config{};
    configure_grid(config.channel, "gen");
    config.spin_threshold_ns = 100'000U;
    MeterHolder meter{"sync_generator_probe"};
    if (meter.meter == nullptr) {
        return false;
    }
    auto generator =
        synchro::SyncGenerator<logging::NullLogger>::create(node, config, logger, *meter.meter);
    if (!generator.has_value()) {
        return false;
    }
    auto& value = **generator;
    if (value.state() != synchro::SyncState::Stopped) {
        return false;
    }
    if (value.stats().phases_published != 0U || value.proc_stats().empty()) {
        return false;
    }
    if (value.to_string().empty() || !formatter_roundtrip(value)) {
        return false;
    }
    value.stop();
    return true;
}

bool check_consumer(com::Node& node, logging::NullLogger& logger) {
    synchro::SyncConsumerConfig config{};
    configure_grid(config.channel, "consumer");
    MeterHolder meter{"sync_consumer_probe"};
    if (meter.meter == nullptr) {
        return false;
    }
    auto consumer =
        synchro::SyncConsumer<logging::NullLogger>::create(node, config, logger, *meter.meter);
    if (!consumer.has_value()) {
        return false;
    }
    auto& value = **consumer;
    if (value.state() != synchro::SyncConsumerState::Unsynced) {
        return false;
    }
    if (value.received() != 0U || value.stats().received != 0U) {
        return false;
    }
    if (value.to_string().empty() || !formatter_roundtrip(value)) {
        return false;
    }
    return value.on_any_phase([](const synchro::SyncContext&) {}).has_value() &&
           value.on_cycle_start([](const synchro::SyncContext&) {}).has_value();
}

bool check_runner(com::Node& node, logging::NullLogger& logger) {
    synchro::SyncConsumerConfig config{};
    configure_grid(config.channel, "runner");
    MeterHolder meter{"sync_runner_probe"};
    if (meter.meter == nullptr) {
        return false;
    }
    auto runner =
        synchro::SyncRunner<logging::NullLogger>::create(node, config, logger, *meter.meter);
    if (!runner.has_value()) {
        return false;
    }
    auto& value = **runner;
    if (value.stats().received != 0U ||
        value.consumer().state() != synchro::SyncConsumerState::Unsynced) {
        return false;
    }
    if (value.wait_set().size() != 1U) {
        return false;
    }
    if (value.to_string().empty() || !formatter_roundtrip(value)) {
        return false;
    }
    value.wake_up();
    return true;
}

} // namespace

int main() {
    auto node = com::Node::create();
    if (!node.has_value()) {
        return 1;
    }
    logging::NullLogger logger{};
    // @scenario synchro/generator#Generator creation uses installed support
    if (!check_generator(*node, logger)) {
        return 1;
    }
    // @scenario synchro/consumer#Consumer and runner use installed support
    if (!check_consumer(*node, logger)) {
        return 1;
    }
    if (!check_runner(*node, logger)) {
        return 1;
    }
    return 0;
}
