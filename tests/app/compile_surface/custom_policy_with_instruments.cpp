// Positive probe: a custom policy includes the core definitions plus the
// optional instrument definitions and uses counter/gauge/histogram.
#include <array>
#include <optional>

#include <nexigen/app/application.hpp>
#include <nexigen/app/detail/application_impl_definitions.hpp>
#include <nexigen/app/detail/application_instruments_definitions.hpp>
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

struct InstrumentedPolicy {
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
    const char* argv[] = {"with-instruments", "--app-id", "INST1"};
    auto created = app::Application<InstrumentedPolicy>::create(3, argv, "with-instruments",
                                                                app::TimeBaseMode::Embedded);
    if (!created.has_value()) {
        return 1;
    }
    if (!*created) {
        return 1;
    }
    auto application = std::move(*created);
    const double bounds[] = {1.0, 10.0};
    const bool instruments_ok = application->counter("counter") != nullptr &&
                                application->gauge("gauge") != nullptr &&
                                application->histogram("histogram", bounds) != nullptr;
    const bool shutdown_ok = application->shutdown().has_value();
    return instruments_ok && shutdown_ok ? 0 : 1;
}
