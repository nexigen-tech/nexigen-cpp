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

static_assert(!std::is_constructible_v<nexigen::metrics::MeterPasskey>,
              "the passkey must stay private to Meter");
static_assert(std::is_class_v<nexigen::metrics::MetricProvider>);
static_assert(std::formattable<nexigen::metrics::MeterPasskey, char>);

} // namespace

int main() {
    namespace metrics = nexigen::metrics;

    metrics::NullMetricSink sink{};
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};

    const auto meter = provider.get_meter("declaration-only", "1.0");
    if (!meter.has_value()) {
        return 1;
    }
    if ((*meter)->to_string().empty() || (*meter)->identity().meter_name[0] == '\0') {
        return 1;
    }
    return 0;
}
