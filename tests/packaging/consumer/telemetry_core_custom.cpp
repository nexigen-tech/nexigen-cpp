// Out-of-tree consumer of a user-defined TelemetryCore policy: includes the
// installed definitions-support header and instantiates the infrastructure in
// this translation unit.
#include <cstddef>
#include <optional>

#include <nexigen/app/detail/telemetry_core_impl.hpp>
#include <nexigen/app/telemetry_core.hpp>
#include <nexigen/app/telemetry_identity.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/null_logger.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>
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
    if (!created.has_value()) {
        return 1;
    }
    return (*created)->shutdown().has_value() ? 0 : 1;
}
