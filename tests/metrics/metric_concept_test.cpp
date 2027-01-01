// Split from metrics_test.cpp: nexigen::metrics concepts.

#include "metrics_test_support.hpp"
#include "../support/metrics_config_drafts.hpp"

namespace {

namespace probes {

struct MissingKind {
    [[maybe_unused]] static constexpr metrics::ConcurrencyPolicy concurrency =
        metrics::ConcurrencyPolicy::SingleThreaded;
    [[maybe_unused]] static constexpr metrics::AccessPolicy access =
        metrics::AccessPolicy::Readable;
    [[maybe_unused]] static constexpr metrics::ResetPolicy reset = metrics::ResetPolicy::Cumulative;
    [[nodiscard]] std::string to_string() const { return "probe"; }
};

struct WrongKindType {
    static constexpr int kind = 0;
    [[maybe_unused]] static constexpr metrics::ConcurrencyPolicy concurrency =
        metrics::ConcurrencyPolicy::SingleThreaded;
    [[maybe_unused]] static constexpr metrics::AccessPolicy access =
        metrics::AccessPolicy::Readable;
    [[maybe_unused]] static constexpr metrics::ResetPolicy reset = metrics::ResetPolicy::Cumulative;
    [[nodiscard]] std::string to_string() const { return "probe"; }
};

struct Conforming {
    static constexpr metrics::MetricKind kind = metrics::MetricKind::Counter;
    static constexpr metrics::ConcurrencyPolicy concurrency =
        metrics::ConcurrencyPolicy::SingleThreaded;
    static constexpr metrics::AccessPolicy access = metrics::AccessPolicy::Readable;
    static constexpr metrics::ResetPolicy reset = metrics::ResetPolicy::Cumulative;
    [[nodiscard]] std::string to_string() const { return "probe"; }
    [[nodiscard]] std::uint64_t read() const { return 0; }
    [[nodiscard]] metrics::MetricRecord snapshot() const { return {}; }
};

struct MissingConcurrency {
    [[maybe_unused]] static constexpr metrics::MetricKind kind = metrics::MetricKind::Counter;
    [[maybe_unused]] static constexpr metrics::AccessPolicy access =
        metrics::AccessPolicy::Readable;
    [[maybe_unused]] static constexpr metrics::ResetPolicy reset = metrics::ResetPolicy::Cumulative;
    [[nodiscard]] std::string to_string() const { return "probe"; }
};

struct MissingAccess {
    [[maybe_unused]] static constexpr metrics::MetricKind kind = metrics::MetricKind::Counter;
    [[maybe_unused]] static constexpr metrics::ConcurrencyPolicy concurrency =
        metrics::ConcurrencyPolicy::SingleThreaded;
    [[maybe_unused]] static constexpr metrics::ResetPolicy reset = metrics::ResetPolicy::Cumulative;
    [[nodiscard]] std::string to_string() const { return "probe"; }
};

struct MissingReset {
    [[maybe_unused]] static constexpr metrics::MetricKind kind = metrics::MetricKind::Counter;
    [[maybe_unused]] static constexpr metrics::ConcurrencyPolicy concurrency =
        metrics::ConcurrencyPolicy::SingleThreaded;
    [[maybe_unused]] static constexpr metrics::AccessPolicy access =
        metrics::AccessPolicy::Readable;
    [[nodiscard]] std::string to_string() const { return "probe"; }
};

struct MissingToString {
    [[maybe_unused]] static constexpr metrics::MetricKind kind = metrics::MetricKind::Counter;
    [[maybe_unused]] static constexpr metrics::ConcurrencyPolicy concurrency =
        metrics::ConcurrencyPolicy::SingleThreaded;
    [[maybe_unused]] static constexpr metrics::AccessPolicy access =
        metrics::AccessPolicy::Readable;
    [[maybe_unused]] static constexpr metrics::ResetPolicy reset = metrics::ResetPolicy::Cumulative;
};

struct NotASink {};

struct MissingOnEventSink {
    [[nodiscard]] core::Status flush() noexcept { return {}; }
};

struct MissingFlushSink {
    [[nodiscard]] core::Status on_event(const metrics::MetricBatchSnapshot&) noexcept { return {}; }
};

struct WrongOnEventReturnSink {
    [[nodiscard]] bool on_event(const metrics::MetricBatchSnapshot&) noexcept { return true; }
    [[nodiscard]] core::Status flush() noexcept { return {}; }
};

struct WrongFlushReturnSink {
    [[nodiscard]] core::Status on_event(const metrics::MetricBatchSnapshot&) noexcept { return {}; }
    [[nodiscard]] int flush() noexcept { return 0; }
};

struct LegacyOnBatchSink {
    [[nodiscard]] core::Status on_batch(const metrics::MetricBatchSnapshot&) noexcept { return {}; }
    [[nodiscard]] core::Status flush() noexcept { return {}; }
};

} // namespace probes

static_assert(metrics::concepts::Metric<probes::Conforming>);
// @scenario metrics/metric-concepts#Missing policy metadata rejects the concept
static_assert(!metrics::concepts::Metric<probes::MissingKind>);
static_assert(!metrics::concepts::Metric<probes::MissingConcurrency>);
static_assert(!metrics::concepts::Metric<probes::MissingAccess>);
static_assert(!metrics::concepts::Metric<probes::MissingReset>);
static_assert(!metrics::concepts::Metric<probes::MissingToString>);
// @scenario metrics/metric-concepts#Wrong policy type rejects the concept
static_assert(!metrics::concepts::Metric<probes::WrongKindType>);
static_assert(metrics::concepts::ReadableMetric<probes::Conforming>);
// @scenario metrics/metric-sinks#Missing or wrong member rejects the concept
static_assert(!metrics::concepts::MetricSink<probes::NotASink>);
static_assert(!metrics::concepts::MetricSink<probes::MissingOnEventSink>);
static_assert(!metrics::concepts::MetricSink<probes::MissingFlushSink>);
static_assert(!metrics::concepts::MetricSink<probes::WrongOnEventReturnSink>);
static_assert(!metrics::concepts::MetricSink<probes::WrongFlushReturnSink>);
// @scenario metrics/metric-sinks#Conforming sinks satisfy the concept
static_assert(metrics::concepts::MetricSink<metrics::NullMetricSink>);
static_assert(metrics::concepts::MetricSink<metrics::ConsoleMetricSink>);
static_assert(metrics::concepts::MetricSink<metrics::JsonFileMetricSink>);
static_assert(
    metrics::concepts::MetricSink<metrics::CompositeMetricSink<
        metrics::NullMetricSink, metrics::ConsoleMetricSink, metrics::JsonFileMetricSink>>);
// @scenario metrics/metric-sinks#Old delivery name is rejected
static_assert(!metrics::concepts::MetricSink<probes::LegacyOnBatchSink>);

// @scenario metrics/metric-provider#Concept conformance is pinned
static_assert(nexigen::core::concepts::InstrumentMeterLike<metrics::Meter>);
static_assert(nexigen::core::concepts::CounterLike<metrics::Counter<ST, Readable, Cumulative>>);
static_assert(nexigen::core::concepts::GaugeLike<
              metrics::Gauge<std::int64_t, ST, Readable, Cumulative>, std::int64_t>);
static_assert(
    nexigen::core::concepts::StateGaugeLike<metrics::StateGauge<ST, Readable, Cumulative>>);
static_assert(nexigen::core::concepts::DescriptiveStatisticsLike<
              metrics::DescriptiveStatistics<ST, Readable, Cumulative>>);
static_assert(nexigen::core::concepts::HistogramLike<
              metrics::ExplicitBucketHistogram<ST, Readable, Cumulative>>);
static_assert(nexigen::core::concepts::HistogramLike<
              metrics::ExponentialHistogram<ST, Readable, Cumulative>>);

// @scenario metrics/metric-concepts#Conforming instrument satisfies the concept
// @scenario metrics/metric-concepts#Conformance assertions compile
// @scenario metrics/metric-concepts#Removing a required member breaks the build
static_assert(metrics::concepts::Metric<metrics::Counter<ST, Readable, Cumulative>>);
static_assert(metrics::concepts::Metric<metrics::Counter<MT, Readable, Cumulative>>);
static_assert(
    metrics::concepts::Metric<metrics::Counter<ST, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(
    metrics::concepts::Metric<metrics::Counter<MT, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(metrics::concepts::Metric<metrics::Gauge<std::int64_t, ST, Readable, Cumulative>>);
static_assert(metrics::concepts::Metric<metrics::Gauge<std::int64_t, MT, Readable, Cumulative>>);
static_assert(metrics::concepts::Metric<
              metrics::Gauge<std::int64_t, ST, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(metrics::concepts::Metric<
              metrics::Gauge<std::int64_t, MT, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(metrics::concepts::Metric<metrics::DescriptiveStatistics<ST, Readable, Cumulative>>);
static_assert(metrics::concepts::Metric<metrics::DescriptiveStatistics<MT, Readable, Cumulative>>);
static_assert(metrics::concepts::Metric<
              metrics::DescriptiveStatistics<ST, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(metrics::concepts::Metric<
              metrics::DescriptiveStatistics<MT, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(
    metrics::concepts::Metric<metrics::ExplicitBucketHistogram<ST, Readable, Cumulative>>);
static_assert(
    metrics::concepts::Metric<metrics::ExplicitBucketHistogram<MT, Readable, Cumulative>>);
static_assert(metrics::concepts::Metric<
              metrics::ExplicitBucketHistogram<ST, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(metrics::concepts::Metric<
              metrics::ExplicitBucketHistogram<MT, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(metrics::concepts::Metric<metrics::ExponentialHistogram<ST, Readable, Cumulative>>);
static_assert(metrics::concepts::Metric<metrics::ExponentialHistogram<MT, Readable, Cumulative>>);
static_assert(metrics::concepts::Metric<
              metrics::ExponentialHistogram<ST, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(metrics::concepts::Metric<
              metrics::ExponentialHistogram<MT, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(metrics::concepts::Metric<metrics::StateGauge<ST, Readable, Cumulative>>);
static_assert(metrics::concepts::Metric<metrics::StateGauge<MT, Readable, Cumulative>>);
static_assert(metrics::concepts::Metric<
              metrics::StateGauge<ST, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(metrics::concepts::Metric<metrics::ObservableCounter<std::uint64_t, ST, Readable>>);
static_assert(metrics::concepts::Metric<metrics::ObservableCounter<std::uint64_t, MT, Readable>>);
static_assert(metrics::concepts::Metric<
              metrics::ObservableCounter<std::uint64_t, ST, metrics::AccessPolicy::WriteOnly>>);

// @scenario metrics/metric-concepts#Readable instruments satisfy the refined concept
static_assert(metrics::concepts::ReadableMetric<metrics::Counter<ST, Readable, Cumulative>>);
static_assert(metrics::concepts::ReadableMetric<metrics::Counter<MT, Readable, Cumulative>>);
static_assert(
    metrics::concepts::ReadableMetric<metrics::Gauge<std::int64_t, ST, Readable, Cumulative>>);
static_assert(
    metrics::concepts::ReadableMetric<metrics::Gauge<std::int64_t, MT, Readable, Cumulative>>);
static_assert(
    metrics::concepts::ReadableMetric<metrics::DescriptiveStatistics<ST, Readable, Cumulative>>);
static_assert(
    metrics::concepts::ReadableMetric<metrics::DescriptiveStatistics<MT, Readable, Cumulative>>);
static_assert(
    metrics::concepts::ReadableMetric<metrics::ExplicitBucketHistogram<ST, Readable, Cumulative>>);
static_assert(
    metrics::concepts::ReadableMetric<metrics::ExplicitBucketHistogram<MT, Readable, Cumulative>>);
static_assert(
    metrics::concepts::ReadableMetric<metrics::ExponentialHistogram<ST, Readable, Cumulative>>);
static_assert(
    metrics::concepts::ReadableMetric<metrics::ExponentialHistogram<MT, Readable, Cumulative>>);
static_assert(metrics::concepts::ReadableMetric<metrics::StateGauge<ST, Readable, Cumulative>>);
static_assert(metrics::concepts::ReadableMetric<metrics::StateGauge<MT, Readable, Cumulative>>);
static_assert(
    metrics::concepts::ReadableMetric<metrics::ObservableCounter<std::uint64_t, ST, Readable>>);
static_assert(
    metrics::concepts::ReadableMetric<metrics::ObservableCounter<std::uint64_t, MT, Readable>>);

// @scenario metrics/metric-concepts#Write-only instruments fail the refined concept
static_assert(!metrics::concepts::ReadableMetric<
              metrics::Counter<ST, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(!metrics::concepts::ReadableMetric<
              metrics::Counter<MT, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(!metrics::concepts::ReadableMetric<
              metrics::Gauge<std::int64_t, ST, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(!metrics::concepts::ReadableMetric<
              metrics::Gauge<std::int64_t, MT, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(!metrics::concepts::ReadableMetric<
              metrics::DescriptiveStatistics<ST, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(!metrics::concepts::ReadableMetric<
              metrics::DescriptiveStatistics<MT, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(!metrics::concepts::ReadableMetric<
              metrics::ExplicitBucketHistogram<ST, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(!metrics::concepts::ReadableMetric<
              metrics::ExplicitBucketHistogram<MT, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(!metrics::concepts::ReadableMetric<
              metrics::ExponentialHistogram<ST, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(!metrics::concepts::ReadableMetric<
              metrics::ExponentialHistogram<MT, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(!metrics::concepts::ReadableMetric<
              metrics::StateGauge<ST, metrics::AccessPolicy::WriteOnly, Cumulative>>);
static_assert(!metrics::concepts::ReadableMetric<
              metrics::ObservableCounter<std::uint64_t, ST, metrics::AccessPolicy::WriteOnly>>);

// @scenario metrics/metric-concepts#Write-only read is rejected at compile time
using WriteOnlyCounterProbe = metrics::Counter<ST, metrics::AccessPolicy::WriteOnly, Cumulative>;
static_assert(!metrics::detail::HasRead<WriteOnlyCounterProbe>);
static_assert(!metrics::detail::HasSnapshot<WriteOnlyCounterProbe>);

void test_concepts() {
    // The instruments satisfy the concept in both concurrency modes, and the
    // Readable refinement holds only for Readable instantiations.
    NX_CHECK(
        (metrics::concepts::Metric<
            metrics::Counter<metrics::ConcurrencyPolicy::SingleThreaded,
                             metrics::AccessPolicy::Readable, metrics::ResetPolicy::Cumulative>>));
    NX_CHECK((metrics::concepts::Metric<metrics::Counter<metrics::ConcurrencyPolicy::MultiThreaded,
                                                         metrics::AccessPolicy::WriteOnly,
                                                         metrics::ResetPolicy::ResetOnRead>>));
    NX_CHECK((metrics::concepts::ReadableMetric<
              metrics::Gauge<std::int64_t, metrics::ConcurrencyPolicy::SingleThreaded,
                             metrics::AccessPolicy::Readable, metrics::ResetPolicy::Cumulative>>));
    NX_CHECK(
        !(metrics::concepts::ReadableMetric<
            metrics::Gauge<std::int64_t, metrics::ConcurrencyPolicy::SingleThreaded,
                           metrics::AccessPolicy::WriteOnly, metrics::ResetPolicy::Cumulative>>));
    NX_CHECK((metrics::concepts::ReadableMetric<metrics::DescriptiveStatistics<
                  metrics::ConcurrencyPolicy::MultiThreaded, metrics::AccessPolicy::Readable,
                  metrics::ResetPolicy::ResetOnRead>>));
    NX_CHECK((metrics::concepts::ReadableMetric<metrics::ExplicitBucketHistogram<
                  metrics::ConcurrencyPolicy::MultiThreaded, metrics::AccessPolicy::Readable,
                  metrics::ResetPolicy::Cumulative>>));
    NX_CHECK((metrics::concepts::ReadableMetric<metrics::ExponentialHistogram<
                  metrics::ConcurrencyPolicy::MultiThreaded, metrics::AccessPolicy::Readable,
                  metrics::ResetPolicy::Cumulative>>));

    // The WriteOnly instantiation exposes no read side at all.
    NX_CHECK(
        !(metrics::detail::HasRead<
            metrics::Counter<metrics::ConcurrencyPolicy::SingleThreaded,
                             metrics::AccessPolicy::WriteOnly, metrics::ResetPolicy::Cumulative>>));
    NX_CHECK(!(metrics::detail::HasSnapshot<metrics::ExponentialHistogram<
                   metrics::ConcurrencyPolicy::SingleThreaded, metrics::AccessPolicy::WriteOnly,
                   metrics::ResetPolicy::Cumulative>>));
}

void test_metric_concept_runtime_contract() {
    RecordingSink sink;
    metrics::MetricProvider provider{metrics::MetricProviderDraft{}, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("concept", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("cumulative");
    NX_CHECK(counter.has_value());
    if (!counter) {
        return;
    }
    (*counter)->add(3);
    // @scenario metrics/metric-concepts#Read does not mutate observable totals
    NX_CHECK((*counter)->read() == 3U);
    NX_CHECK((*counter)->read() == 3U);
    const auto& const_counter = **counter;
    NX_CHECK(const_counter.read() == 3U);
    NX_CHECK(const_counter.snapshot().scalar.counter == 3U);
    (*counter)->add(2);
    NX_CHECK((*counter)->read() == 5U);
}

// --- registry and factory hierarchy (spec metrics/metric-provider).

} // namespace

void suite_concepts() {
    run_suite("concepts", test_concepts);
    run_suite("concept_runtime_contract", test_metric_concept_runtime_contract);
}
