// Negative probe: a custom TelemetryCore policy without the definitions-support
// header must fail the build (undefined reference at link under -Werror).
#include <cstddef>
#include <optional>

#include <nexigen/app/telemetry_core.hpp>
#include <nexigen/app/telemetry_identity.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/null_logger.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/tracing/null_trace_sink.hpp>

namespace {

namespace app = nexigen::app;
namespace core = nexigen::core;

struct CustomTelemetryPolicy {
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
    auto created = app::make_telemetry_core<CustomTelemetryPolicy, 256, 8>();
    return created.has_value() ? 0 : 1;
}
