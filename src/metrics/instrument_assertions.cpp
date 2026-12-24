// nexigen::metrics — compile-time size and access-gating assertions.
//
// The arena size bounds live in `detail/layout.hpp` and the read/snapshot probes
// in `detail/probes.hpp`. Keeping the assertions here lets those headers stay
// private without putting a detail include in a public instrument header.
#include <nexigen/metrics/counter.hpp>
#include <nexigen/metrics/descriptive_statistics.hpp>
#include <nexigen/metrics/explicit_histogram.hpp>
#include <nexigen/metrics/exponential_histogram.hpp>
#include <nexigen/metrics/gauge.hpp>
#include <nexigen/metrics/meter.hpp>
#include <nexigen/metrics/observable_counter.hpp>
#include <nexigen/metrics/state_gauge.hpp>
#include <nexigen/metrics/detail/layout.hpp>
#include <nexigen/metrics/detail/probes.hpp>

namespace nexigen::metrics {

static_assert(core::concepts::MeterLike<Meter>, "Meter must satisfy core::concepts::MeterLike");
static_assert(core::concepts::InstrumentMeterLike<Meter>,
              "Meter must create every instrument kind");
static_assert(core::concepts::CounterLike<Counter<>>,
              "Counter must satisfy core::concepts::CounterLike");
static_assert(core::concepts::GaugeLike<Gauge<>, std::int64_t>,
              "Gauge must satisfy core::concepts::GaugeLike");
static_assert(core::concepts::StateGaugeLike<StateGauge<>>,
              "StateGauge must satisfy core::concepts::StateGaugeLike");
static_assert(core::concepts::DescriptiveStatisticsLike<DescriptiveStatistics<>>,
              "DescriptiveStatistics must satisfy the statistics concept");
static_assert(core::concepts::HistogramLike<ExplicitBucketHistogram<>>,
              "ExplicitBucketHistogram must satisfy core::concepts::HistogramLike");
static_assert(core::concepts::HistogramLike<ExponentialHistogram<>>,
              "ExponentialHistogram must satisfy core::concepts::HistogramLike");

static_assert(sizeof(Counter<ConcurrencyPolicy::MultiThreaded, AccessPolicy::Readable,
                             ResetPolicy::ResetOnRead>) <= detail::max_counter_size,
              "counter must fit the registry budget");

static_assert(!detail::HasRead<Counter<ConcurrencyPolicy::SingleThreaded, AccessPolicy::WriteOnly,
                                       ResetPolicy::Cumulative>>,
              "a WriteOnly counter must not expose read()");

static_assert(!detail::HasSnapshot<Counter<ConcurrencyPolicy::SingleThreaded,
                                           AccessPolicy::WriteOnly, ResetPolicy::Cumulative>>,
              "a WriteOnly counter must not expose snapshot()");

static_assert(sizeof(Gauge<double, ConcurrencyPolicy::MultiThreaded, AccessPolicy::Readable,
                           ResetPolicy::ResetOnRead>) <= detail::max_gauge_size,
              "gauge must fit the registry budget");

static_assert(!detail::HasRead<Gauge<double, ConcurrencyPolicy::SingleThreaded,
                                     AccessPolicy::WriteOnly, ResetPolicy::Cumulative>>,
              "a WriteOnly gauge must not expose read()");

static_assert(!detail::HasSnapshot<Gauge<double, ConcurrencyPolicy::SingleThreaded,
                                         AccessPolicy::WriteOnly, ResetPolicy::Cumulative>>,
              "a WriteOnly gauge must not expose snapshot()");

static_assert(sizeof(StateGauge<ConcurrencyPolicy::MultiThreaded, AccessPolicy::Readable,
                                ResetPolicy::ResetOnRead>) <= detail::max_state_size,
              "state gauge must fit the registry budget");

static_assert(!detail::HasRead<StateGauge<ConcurrencyPolicy::SingleThreaded,
                                          AccessPolicy::WriteOnly, ResetPolicy::Cumulative>>,
              "a WriteOnly state gauge must not expose read()");

static_assert(!detail::HasSnapshot<StateGauge<ConcurrencyPolicy::SingleThreaded,
                                              AccessPolicy::WriteOnly, ResetPolicy::Cumulative>>,
              "a WriteOnly state gauge must not expose snapshot()");

static_assert(sizeof(DescriptiveStatistics<ConcurrencyPolicy::MultiThreaded, AccessPolicy::Readable,
                                           ResetPolicy::ResetOnRead>) <=
                  detail::max_statistics_size,
              "statistics must fit the registry budget");

static_assert(
    !detail::HasRead<DescriptiveStatistics<ConcurrencyPolicy::SingleThreaded,
                                           AccessPolicy::WriteOnly, ResetPolicy::Cumulative>>,
    "a WriteOnly statistics instrument must not expose read()");

static_assert(
    !detail::HasSnapshot<DescriptiveStatistics<ConcurrencyPolicy::SingleThreaded,
                                               AccessPolicy::WriteOnly, ResetPolicy::Cumulative>>,
    "a WriteOnly statistics instrument must not expose snapshot()");

static_assert(sizeof(ExplicitBucketHistogram<ConcurrencyPolicy::MultiThreaded,
                                             AccessPolicy::Readable, ResetPolicy::ResetOnRead>) <=
                  detail::max_explicit_histogram_size,
              "explicit histogram must fit the registry budget");

static_assert(
    !detail::HasRead<ExplicitBucketHistogram<ConcurrencyPolicy::SingleThreaded,
                                             AccessPolicy::WriteOnly, ResetPolicy::Cumulative>>,
    "a WriteOnly histogram must not expose read()");

static_assert(
    !detail::HasSnapshot<ExplicitBucketHistogram<ConcurrencyPolicy::SingleThreaded,
                                                 AccessPolicy::WriteOnly, ResetPolicy::Cumulative>>,
    "a WriteOnly histogram must not expose snapshot()");

static_assert(sizeof(ExponentialHistogram<ConcurrencyPolicy::MultiThreaded, AccessPolicy::Readable,
                                          ResetPolicy::ResetOnRead>) <=
                  detail::max_exponential_histogram_size,
              "exponential histogram must fit the registry budget");

static_assert(
    !detail::HasRead<ExponentialHistogram<ConcurrencyPolicy::SingleThreaded,
                                          AccessPolicy::WriteOnly, ResetPolicy::Cumulative>>,
    "a WriteOnly exponential histogram must not expose read()");

static_assert(
    !detail::HasSnapshot<ExponentialHistogram<ConcurrencyPolicy::SingleThreaded,
                                              AccessPolicy::WriteOnly, ResetPolicy::Cumulative>>,
    "a WriteOnly exponential histogram must not expose snapshot()");

static_assert(
    sizeof(ObservableCounter<double, ConcurrencyPolicy::MultiThreaded, AccessPolicy::Readable>) <=
        detail::max_observable_counter_size,
    "observable counter must fit the registry budget");

static_assert(!detail::HasRead<ObservableCounter<std::uint64_t, ConcurrencyPolicy::SingleThreaded,
                                                 AccessPolicy::WriteOnly>>,
              "a WriteOnly observable counter must not expose read()");

static_assert(!detail::HasSnapshot<ObservableCounter<
                  std::uint64_t, ConcurrencyPolicy::SingleThreaded, AccessPolicy::WriteOnly>>,
              "a WriteOnly observable counter must not expose snapshot()");

static_assert(sizeof(Meter) <= detail::max_meter_size, "Meter must fit the meter arena budget");

} // namespace nexigen::metrics
