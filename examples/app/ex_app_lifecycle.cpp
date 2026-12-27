// nexigen::app — minimal TelemetryCore example.
//
// No application class, no settings files, no signal helper: one main()
// creates the heap-only infrastructure with a stateless policy, initializes
// it with defaults, demonstrates logging, a metric and a span, runs three
// ticks, requests a stop and shuts everything down.
#include <nexigen/chrono/time_base_client.hpp>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include <nexigen/app/telemetry_core.hpp>
#include <nexigen/app/detail/telemetry_core_impl.hpp>
#include <nexigen/chrono/null_sink.hpp>
#include <nexigen/logging/console_logger.hpp>
#include <nexigen/metrics/console_metric_sink.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/tracing/console_trace_sink.hpp>

#include "time_base_fixture.hpp"

namespace {

namespace app = nexigen::app;
namespace core = nexigen::core;
namespace chrono = nexigen::chrono;
namespace logging = nexigen::logging;
namespace metrics = nexigen::metrics;
namespace tracing = nexigen::tracing;

struct SimplePolicy {
    using Logger = logging::ConsoleLogger<>;
    using MetricsSink = metrics::ConsoleMetricSink;
    using TraceSink = tracing::ConsoleTraceSink;
    using Sink = chrono::NullSink;

    static core::Status emplace_logger(std::optional<Logger>& out, const logging::Settings&,
                                       const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace();
        return out->initialize(*logging::ValidatedConsoleLoggerConfig::Builder{}.build());
    }

    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const metrics::Settings&,
                                             const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace();
        return {};
    }

    static core::Status emplace_trace_sink(std::optional<TraceSink>& out, const tracing::Settings&,
                                           const nexigen::app::TelemetryIdentity&) noexcept {
        out.emplace(1);
        return {};
    }
};

int fail(std::string_view message) {
    std::fprintf(stderr, "ex_app_lifecycle: %s\n", std::string(message).c_str());
    return 1;
}

} // namespace

int main() {
    nexigen::examples::LocalTimeBase time_base{"lifecycle"};
    if (!time_base.is_open()) {
        return fail("local time base could not be created");
    }

    auto created = app::make_telemetry_core<SimplePolicy, 256, 8>();
    if (!created.has_value()) {
        return fail("make_telemetry_core failed");
    }
    auto infra = std::move(*created);

    app::Settings settings{};
    {
        auto chrono_settings = nexigen::chrono::Settings::Builder(settings.chrono())
                                   .set_segment_name(time_base.name())
                                   .build();
        if (chrono_settings) {
            auto updated =
                app::Settings::Builder(settings).set_chrono(std::move(*chrono_settings)).build();
            if (updated) {
                settings = std::move(*updated);
            }
        }
    }
    if (!infra->initialize(settings).has_value()) {
        return fail("TelemetryCore::initialize failed");
    }

    (*infra->logger())->info("infrastructure ready");

    const auto base_now = chrono::Timestamp::now();
    if (!base_now ||
        infra->chrono().on_tick(base_now->nanoseconds()) == chrono::ClientState::Lost) {
        return fail("time base is not usable");
    }

    const auto meter = infra->meter("demo", "1.0");
    if (!meter.has_value()) {
        return fail("infra->meter failed");
    }
    const auto ticks = (*meter)
                           ->create_counter<metrics::ConcurrencyPolicy::SingleThreaded,
                                            metrics::AccessPolicy::Readable>("ticks");
    if (!ticks.has_value()) {
        return fail("create_counter failed");
    }

    const auto tracer = infra->tracer_for("demo.loop");
    if (!tracer.has_value()) {
        return fail("infra->tracer_for failed");
    }

    auto span = (*tracer)->start_span("loop", tracing::SpanKind::Internal);
    int count = 0;
    const app::StopReason reason = infra->run([&] {
        (*ticks)->inc();
        ++count;
        if (count == 3) {
            infra->request_stop(app::StopReason::Requested);
        }
    });
    static_cast<void>(span.set_attribute("ticks", static_cast<std::int64_t>(count)));
    static_cast<void>(span.end());

    if (reason != app::StopReason::Requested) {
        return fail("run() did not return Requested");
    }
    if (!infra->shutdown().has_value()) {
        return fail("shutdown reported a flush failure");
    }

    std::printf("ex_app_lifecycle: OK (ticks=%d, reason=requested)\n", count);
    return 0;
}
