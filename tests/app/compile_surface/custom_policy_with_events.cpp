// Positive probe: a custom policy includes the core definitions plus the
// public event definitions and uses subscribe/publish.
#include <cstdint>
#include <optional>

#include <nexigen/app/application.hpp>
#include <nexigen/app/application_events.hpp>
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

struct EventedPolicy {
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

struct EventPayload {
    std::uint64_t sequence{};
    double value{};
};

} // namespace

int main() {
    const char* argv[] = {"with-events", "--app-id", "EVNT1"};
    auto created = app::Application<EventedPolicy>::create(3, argv, "with-events",
                                                           app::TimeBaseMode::Embedded);
    if (!created.has_value() || !*created) {
        return 1;
    }
    auto application = std::move(*created);
    auto* producer = application->publish<EventPayload>("Nexigen/Test/CompileSurface/Out");
    const bool subscribed = application->subscribe<EventPayload>("Nexigen/Test/CompileSurface/In",
                                                                 [](const EventPayload&) {});
    const bool shutdown_ok = application->shutdown().has_value();
    return producer != nullptr && subscribed && shutdown_ok ? 0 : 1;
}
