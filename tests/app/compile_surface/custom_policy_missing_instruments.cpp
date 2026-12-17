// Negative probe: using counter/gauge/histogram without including
// application_instruments_definitions.hpp must fail to build.
#include <optional>

#include <nexigen/app/application.hpp>
#include <nexigen/app/detail/application_impl_definitions.hpp>
#include <nexigen/app/telemetry_identity.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/null_logger.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/tracing/null_trace_sink.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

namespace {

namespace app = nexigen::app;
namespace core = nexigen::core;

struct MissingInstrumentsPolicy {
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
    const char* argv[] = {"missing-instruments", "--app-id", "MISS1"};
    auto created = app::Application<MissingInstrumentsPolicy>::create(
        3, argv, "missing-instruments", app::TimeBaseMode::Embedded);
    if (!created.has_value() || !*created) {
        return 1;
    }
    return (*created)->counter("must_fail") == nullptr ? 0 : 1;
}
