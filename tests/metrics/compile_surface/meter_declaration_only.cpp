// Positive declaration-only compile/link probe (change
// metrics-meter-compile-surface): including only meter.hpp and
// metric_provider.hpp compiles, links and runs without the definitions-support
// header; Meter creation is not instantiated here.
#include <chrono>
#include <format>
#include <type_traits>

#include <nexigen/metrics/meter.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>

namespace {

template <class T>
concept Complete = requires { sizeof(T); };

static_assert(!std::is_constructible_v<nexigen::metrics::MeterPasskey>,
              "the passkey must stay private to Meter");
static_assert(std::is_class_v<nexigen::metrics::MetricProvider>);
static_assert(std::formattable<nexigen::metrics::MeterPasskey, char>);
// @scenario metrics/metric-provider#Meter creation goes through the provider
static_assert(!std::is_constructible_v<nexigen::metrics::Meter>,
              "a Meter must only be obtainable from MetricProvider::get_meter");
// @scenario metrics/metric-provider#Declaration headers stay lightweight
static_assert(
    !Complete<nexigen::metrics::Counter<nexigen::metrics::ConcurrencyPolicy::SingleThreaded,
                                        nexigen::metrics::AccessPolicy::Readable,
                                        nexigen::metrics::ResetPolicy::Cumulative>>);
static_assert(
    !Complete<nexigen::metrics::Gauge<
        std::int64_t, nexigen::metrics::ConcurrencyPolicy::SingleThreaded,
        nexigen::metrics::AccessPolicy::Readable, nexigen::metrics::ResetPolicy::Cumulative>>);
static_assert(
    !Complete<nexigen::metrics::StateGauge<nexigen::metrics::ConcurrencyPolicy::SingleThreaded,
                                           nexigen::metrics::AccessPolicy::Readable,
                                           nexigen::metrics::ResetPolicy::Cumulative>>);
static_assert(
    !Complete<nexigen::metrics::DescriptiveStatistics<
        nexigen::metrics::ConcurrencyPolicy::SingleThreaded,
        nexigen::metrics::AccessPolicy::Readable, nexigen::metrics::ResetPolicy::Cumulative>>);
static_assert(
    !Complete<nexigen::metrics::ExplicitBucketHistogram<
        nexigen::metrics::ConcurrencyPolicy::SingleThreaded,
        nexigen::metrics::AccessPolicy::Readable, nexigen::metrics::ResetPolicy::Cumulative>>);
static_assert(
    !Complete<nexigen::metrics::ExponentialHistogram<
        nexigen::metrics::ConcurrencyPolicy::SingleThreaded,
        nexigen::metrics::AccessPolicy::Readable, nexigen::metrics::ResetPolicy::Cumulative>>);
#if defined(INCLUDE_NLOHMANN_JSON_HPP_)
#error "meter.hpp and metric_provider.hpp must not include the JSON parser"
#endif

} // namespace

int main() {
    namespace metrics = nexigen::metrics;

    metrics::NullMetricSink sink{};
    metrics::ValidatedMetricProviderConfig::Builder config;
    config.set_collect_interval(std::chrono::nanoseconds{0});
    const auto validated = config.build();
    if (!validated.has_value()) {
        return 1;
    }
    metrics::MetricProvider provider{*validated, sink};

    const auto meter = provider.get_meter("declaration-only", "1.0");
    if (!meter.has_value()) {
        return 1;
    }
    if ((*meter)->to_string().empty() || (*meter)->identity().meter_name[0] == '\0') {
        return 1;
    }
    return 0;
}
