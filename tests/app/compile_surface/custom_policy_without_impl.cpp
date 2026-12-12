// Negative probe: a custom policy without the definitions header.
//
// This TU must fail: the facade members are declared in application.hpp and
// defined in the definitions-support header, which this probe omits. Under the
// project's -Werror the compiler reports "used but never defined"; without it
// the link fails with undefined references. CTest builds the excluded target
// and asserts the failure (spec app/compile-surface, "Omitting the definitions
// header is a diagnosable error").
#include <cstdint>
#include <optional>

#include <nexigen/app/application.hpp>
#include <nexigen/app/telemetry_identity.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/logging/null_logger.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>
#include <nexigen/tracing/null_trace_sink.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

namespace {

namespace app = nexigen::app;
namespace core = nexigen::core;

struct MissingDefinitionsPolicy {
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
    const char* argv[] = {"missing-definitions", "--help"};
    auto created =
        app::Application<MissingDefinitionsPolicy>::create(2, argv, "missing-definitions");
    return created.has_value() ? 0 : 1;
}
