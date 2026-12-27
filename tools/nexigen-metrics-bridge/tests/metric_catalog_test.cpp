// nexigen::tools::bridge — direct metric catalog edge and capacity tests.
#include <cmath>
#include "../../../tests/support/tracing_config_drafts.hpp"
#include "../../../tests/support/com_config_drafts.hpp"
#include "../../../tests/support/logging_config_drafts.hpp"
#include "../../../tests/support/metrics_config_drafts.hpp"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>

#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>

#include "nexigen/tools/bridge/metric_catalog.hpp"

namespace bridge = nexigen::tools::bridge;
namespace metrics = nexigen::metrics;
namespace proto = nexigen::tools::probe::protocol;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

struct ProviderFixture {
    metrics::NullMetricSink sink{};
    metrics::MetricProvider provider;
    metrics::Meter* host{nullptr};
    metrics::Meter* self{nullptr};

    explicit ProviderFixture(metrics::MetricProviderDraft config = {})
        : provider(*config.build(), sink) {
        auto host_meter = provider.get_meter("host", "1");
        auto self_meter = provider.get_meter("bridge", "1");
        if (host_meter.has_value() && self_meter.has_value()) {
            host = *host_meter;
            self = *self_meter;
        }
    }
};

proto::ProbeSeriesEnvelope make_probe_series(std::string_view metric, std::string_view entity) {
    proto::ProbeSeriesEnvelope envelope{};
    envelope.schema_version = 1;
    envelope.point_count = 1;
    envelope.labels.source = proto::ProbeSourceKind::Pmu;
    const std::size_t entity_fit = entity.size() < sizeof(envelope.labels.entity) - 1U
                                       ? entity.size()
                                       : sizeof(envelope.labels.entity) - 1U;
    std::memcpy(envelope.labels.entity, entity.data(), entity_fit);
    const std::size_t metric_fit = metric.size() < sizeof(envelope.labels.metric) - 1U
                                       ? metric.size()
                                       : sizeof(envelope.labels.metric) - 1U;
    std::memcpy(envelope.labels.metric, metric.data(), metric_fit);
    envelope.values[0] = 1.5;
    return envelope;
}

void test_catalog_helpers_and_capacity() {
    NX_CHECK(bridge::l1_catalog().size() == 37U);
    bridge::SeriesKey key{};
    NX_CHECK(bridge::SeriesKey::make("cpu", "host", {}, {}, "cpu.usage_percent", "percent",
                                     bridge::BridgeMetricKind::Statistics, key));
    NX_CHECK(key.to_string().find("source=cpu") != std::string::npos);
    NX_CHECK(key.to_string().find("metric=cpu.usage_percent") != std::string::npos);
    bridge::SeriesKey bad_key{};
    NX_CHECK(!bridge::SeriesKey::make("", "host", {}, {}, "m", "u",
                                      bridge::BridgeMetricKind::Statistics, bad_key));
    NX_CHECK(!bridge::SeriesKey::make("cpu", "host", {}, {}, "", "u",
                                      bridge::BridgeMetricKind::Statistics, bad_key));
    NX_CHECK(!bridge::SeriesKey::make(std::string(16, 's'), "host", {}, {}, "m", "u",
                                      bridge::BridgeMetricKind::Statistics, bad_key));
    NX_CHECK(!bridge::SeriesKey::make("cpu", std::string(64, 'e'), {}, {}, "m", "u",
                                      bridge::BridgeMetricKind::Statistics, bad_key));

    bridge::BridgeSeries empty_series{};
    NX_CHECK(!empty_series.valid(bridge::BridgeMetricKind::Statistics));
    NX_CHECK(!empty_series.valid(bridge::BridgeMetricKind::ObservableCounterU64));
    NX_CHECK(!empty_series.valid(bridge::BridgeMetricKind::ObservableCounterDouble));
    NX_CHECK(!empty_series.valid(bridge::BridgeMetricKind::State));
    NX_CHECK(!empty_series.valid(static_cast<bridge::BridgeMetricKind>(99)));

    NX_CHECK(bridge::self_counter_name(bridge::SelfCounterId::Up) == "bridge.up");
    NX_CHECK(bridge::self_counter_name(static_cast<bridge::SelfCounterId>(255)).empty());
    NX_CHECK(bridge::probe_source_lowercase(proto::ProbeSourceKind::Pmu) == "pmu");
    NX_CHECK(bridge::probe_source_lowercase(proto::ProbeSourceKind::Resctrl) == "resctrl");
    NX_CHECK(bridge::probe_source_lowercase(proto::ProbeSourceKind::Ebpf) == "ebpf");
    NX_CHECK(bridge::probe_source_lowercase(proto::ProbeSourceKind::Nvme) == "nvme");
    NX_CHECK(bridge::probe_source_lowercase(proto::ProbeSourceKind::Gpu) == "gpu");
    NX_CHECK(bridge::probe_source_lowercase(static_cast<proto::ProbeSourceKind>(99)) == "pmu");
    NX_CHECK(bridge::map_probe_gap_reason(proto::ProbeGapReason::BufferOverflow) ==
             metrics::MetricGapReason::BufferOverflow);
    NX_CHECK(bridge::map_probe_gap_reason(proto::ProbeGapReason::SourceUnavailable) ==
             metrics::MetricGapReason::SourceUnavailable);
    NX_CHECK(bridge::map_probe_gap_reason(proto::ProbeGapReason::CounterReset) ==
             metrics::MetricGapReason::CounterReset);
    NX_CHECK(bridge::map_probe_gap_reason(proto::ProbeGapReason::Backpressure) ==
             metrics::MetricGapReason::Backpressure);
    NX_CHECK(bridge::map_probe_gap_reason(proto::ProbeGapReason::Resync) ==
             metrics::MetricGapReason::Resync);
    NX_CHECK(bridge::map_probe_gap_reason(static_cast<proto::ProbeGapReason>(99)) ==
             metrics::MetricGapReason::SourceUnavailable);

    {
        ProviderFixture fixture;
        NX_CHECK(fixture.host != nullptr && fixture.self != nullptr);
        if (fixture.host == nullptr || fixture.self == nullptr) {
            return;
        }
        bridge::MetricCatalog catalog(fixture.host, fixture.self, 4U, true, true);
        NX_CHECK(catalog.self_value(bridge::SelfCounterId::Up) == 0U);
        NX_CHECK(catalog.to_string().find("MetricCatalog") != std::string::npos);
        NX_CHECK(catalog.register_self_instruments().has_value());
        catalog.add_self(static_cast<bridge::SelfCounterId>(255), 1U);
        catalog.set_self(static_cast<bridge::SelfCounterId>(255), 1U);
        catalog.set_phm_health_state("");
        catalog.set_phm_health_state(std::string(32, 'x'));
        NX_CHECK(catalog.phm_health_state() == "Ok");
        catalog.set_phm_health_state("Warning");
        NX_CHECK(catalog.phm_health_state() == "Warning");
        catalog.set_phm_health_state("Ok");

        NX_CHECK(catalog.record_l1("cpu", "host", {}, "cpu.usage_percent", 12.5));
        NX_CHECK(catalog.entry_count() == 1U);
        NX_CHECK(catalog.series_count() == 2U);
        NX_CHECK(!catalog.record_l1("cpu", "host", {}, "cpu.usage_percent",
                                    std::numeric_limits<double>::quiet_NaN()));
        NX_CHECK(!catalog.record_l1("disk", "host", {}, "disk.read_bytes", -1.0));
        NX_CHECK(!catalog.record_l1("disk", "host", {}, "disk.read_bytes", 1e300));

        const bridge::MetricCatalog& const_catalog = catalog;
        NX_CHECK(const_catalog.find_series(key) != nullptr);
        const auto* series = const_catalog.find_series(key);
        if (series != nullptr) {
            NX_CHECK(series->valid(bridge::BridgeMetricKind::Statistics));
            NX_CHECK(!series->valid(bridge::BridgeMetricKind::State));
        }
        bridge::SeriesKey missing{};
        NX_CHECK(bridge::SeriesKey::make("cpu", "host", {}, {}, "cpu.load1", "1",
                                         bridge::BridgeMetricKind::Statistics, missing));
        NX_CHECK(const_catalog.find_series(missing) == nullptr);

        // Queue gap saturation.
        for (std::size_t i = 0; i < bridge::MetricCatalog::kMaxPendingGaps; ++i) {
            catalog.queue_gap(key, metrics::MetricValidity::Gap,
                              metrics::MetricGapReason::SourceUnavailable, 1U, 2U, 1U);
        }
        NX_CHECK(catalog.pending_gaps().size() == bridge::MetricCatalog::kMaxPendingGaps);
        catalog.add_self(bridge::SelfCounterId::PublishDropped, 0U);
        const auto dropped_before = catalog.self_value(bridge::SelfCounterId::PublishDropped);
        catalog.queue_gap(key, metrics::MetricValidity::Gap,
                          metrics::MetricGapReason::SourceUnavailable, 1U, 2U, 1U);
        NX_CHECK(catalog.self_value(bridge::SelfCounterId::PublishDropped) > dropped_before);
        catalog.clear_pending_gaps();

        // Build gap frames for every kind and malformed key variants.
        for (const bridge::BridgeMetricKind kind :
             {bridge::BridgeMetricKind::Statistics, bridge::BridgeMetricKind::ObservableCounterU64,
              bridge::BridgeMetricKind::ObservableCounterDouble, bridge::BridgeMetricKind::State}) {
            bridge::SeriesKey gap_key{
                .source = {'c', 'p', 'u'},
                .entity = {'h', 'o', 's', 't'},
                .metric = {'m', 'e', 't', 'r', 'i', 'c'},
                .unit = {'u'},
                .kind = kind,
            };
            bridge::PendingGap gap{};
            gap.key = gap_key;
            gap.validity = metrics::MetricValidity::Gap;
            gap.reason = metrics::MetricGapReason::SourceUnavailable;
            metrics::MetricFrame frame{};
            NX_CHECK(catalog.build_gap_frame(gap, 10U, 20U, frame));
        }
        bridge::PendingGap bad_gap{};
        metrics::MetricFrame frame{};
        NX_CHECK(!catalog.build_gap_frame(bad_gap, 1U, 2U, frame));
        bridge::SeriesKey long_metric{};
        NX_CHECK(bridge::SeriesKey::make("cpu", "host", {}, {}, "cpu.usage_percent", "percent",
                                         bridge::BridgeMetricKind::Statistics, long_metric));
        std::memset(long_metric.metric.data(), 'm', long_metric.metric.size());
        bad_gap.key = long_metric;
        NX_CHECK(!catalog.build_gap_frame(bad_gap, 1U, 2U, frame));

        // Probe conversion: statistics (with lifetime), double counter, non-finite points,
        // unknown series and over-long entity key.
        proto::ProbeBatch batch{};
        batch.series_count = 4U;
        batch.series[0] = make_probe_series("gpu.utilization_percent", "gpu0");
        batch.series[0].point_count = 2U;
        batch.series[0].values[0] = 1.0;
        batch.series[0].values[1] = 2.0;
        batch.series[1] = make_probe_series("pmu.cycles", "cpu0");
        batch.series[2] = make_probe_series("pmu.cycles", "cpu0");
        batch.series[2].values[0] = std::numeric_limits<double>::quiet_NaN();
        batch.series[3] = make_probe_series("pmu.cycles", "cpu1");
        std::memset(batch.series[3].labels.entity, 'e', sizeof(batch.series[3].labels.entity));
        catalog.record_probe_batch(batch);
        NX_CHECK(catalog.find_series(key) != nullptr);

        proto::ProbeHealthStatus health{};
        health.lifecycle = proto::ProbeLifecycleState::Running;
        catalog.record_probe_health(health);
        const auto source_state = catalog.self_value(bridge::SelfCounterId::L2Gaps);
        NX_CHECK(source_state == 0U);
    }

    // null self meter registration
    {
        bridge::MetricCatalog no_self(nullptr, nullptr, 4U, false, false);
        const auto status = no_self.register_self_instruments();
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == nexigen::core::ErrorCode::NotInitialized);
    }

    // Self-counter and instrument capacity exhaustion per kind.
    {
        metrics::MetricProviderDraft zero_counters{};
        zero_counters.capacity.max_observable_counters = 0U;
        ProviderFixture fixture(zero_counters);
        if (fixture.host != nullptr) {
            bridge::MetricCatalog catalog(fixture.host, fixture.self, 4U, false, false);
            NX_CHECK(!catalog.register_self_instruments().has_value());
            NX_CHECK(!catalog.record_l1("disk", "host", {}, "disk.read_bytes", 1.0));
            proto::ProbeBatch batch{};
            batch.series_count = 1U;
            batch.series[0] = make_probe_series("pmu.cycles", "cpu0");
            catalog.record_probe_batch(batch);
        }
    }
    {
        metrics::MetricProviderDraft zero_stats{};
        zero_stats.capacity.max_statistics = 0U;
        ProviderFixture fixture(zero_stats);
        if (fixture.host != nullptr) {
            bridge::MetricCatalog catalog(fixture.host, fixture.self, 4U, false, false);
            NX_CHECK(!catalog.record_l1("cpu", "host", {}, "cpu.usage_percent", 1.0));
        }
    }
    {
        metrics::MetricProviderDraft zero_states{};
        zero_states.capacity.max_states = 0U;
        ProviderFixture fixture(zero_states);
        if (fixture.host != nullptr) {
            bridge::MetricCatalog catalog(fixture.host, fixture.self, 4U, false, false);
            proto::ProbeHealthStatus health{};
            catalog.record_probe_health(health);
        }
    }
    {
        metrics::MetricProviderDraft one_stat{};
        one_stat.capacity.max_statistics = 1U;
        ProviderFixture fixture(one_stat);
        if (fixture.host != nullptr) {
            bridge::MetricCatalog catalog(fixture.host, fixture.self, 4U, true, false);
            NX_CHECK(!catalog.record_l1("cpu", "host", {}, "cpu.usage_percent", 1.0));
        }
    }
    {
        bridge::MetricCatalog no_host(nullptr, nullptr, 4U, false, false);
        NX_CHECK(!no_host.record_l1("cpu", "host", {}, "cpu.usage_percent", 1.0));
        proto::ProbeBatch batch{};
        batch.series_count = 1U;
        batch.series[0] = make_probe_series("pmu.cycles", "cpu0");
        no_host.record_probe_batch(batch);
        proto::ProbeHealthStatus health{};
        no_host.record_probe_health(health);
    }
}

} // namespace

int main() {
    test_catalog_helpers_and_capacity();
    std::printf("metric_catalog_test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
