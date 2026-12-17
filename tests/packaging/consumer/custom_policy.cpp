// Out-of-tree consumer of a user-defined application policy: includes the
// documented definitions header and instantiates the facade in this TU.
#include <cstddef>
#include <optional>

#include <nexigen/app/application.hpp>
#include <nexigen/app/application_events.hpp>
#include <nexigen/app/detail/application_impl_definitions.hpp>
#include <nexigen/app/detail/application_instruments_definitions.hpp>
#include <nexigen/app/telemetry_identity.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/null_logger.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>
#include <nexigen/tracing/null_trace_sink.hpp>

namespace {

namespace app = nexigen::app;
namespace core = nexigen::core;

struct CustomPolicy {
    using Logger = nexigen::logging::NullLogger;
    using MetricsSink = nexigen::metrics::NullMetricSink;
    using TraceSink = nexigen::tracing::NullTraceSink;

    static core::Status emplace_logger(std::optional<Logger>& out,
                                       const nexigen::logging::Settings&,
                                       const app::TelemetryIdentity&,
                                       const nexigen::runtime::CpuSet& = {}) noexcept {
        out.emplace();
        return {};
    }

    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const nexigen::metrics::Settings&,
                                             const app::TelemetryIdentity&) noexcept {
        out.emplace();
        return {};
    }

    static core::Status emplace_trace_sink(std::optional<TraceSink>& out,
                                           const nexigen::tracing::Settings&,
                                           const app::TelemetryIdentity&) noexcept {
        out.emplace();
        return {};
    }
};

} // namespace

int main() {
    using Runtime = app::Application<CustomPolicy>;
    static_assert(Runtime::max_subscriptions == 16U);
    const char* argv[] = {"custom-consumer", "--help"};
    auto created = Runtime::create(2, argv, "custom-consumer");
    return created.has_value() ? 0 : 1;
}
