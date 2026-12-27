// nexigen::app — application-side supervision example (change
// add-supervised-application-runtime): one Application owns telemetry, the
// embedded time base, and the optional PHM/EM/SM supervision handles. The
// example reports checkpoints each tick, reports one health fault, reports EM
// readiness, and reacts to a Function Group SafeState read from the SM Field.
#include <array>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/app/application.hpp>
#include <nexigen/app/detail/application_impl_definitions.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/chrono/null_sink.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/logging/console_logger.hpp>
#include <nexigen/metrics/console_metric_sink.hpp>
#include <nexigen/phm/health_state.hpp>
#include <nexigen/contracts/sm_status_snapshot.hpp>
#include <nexigen/tracing/console_trace_sink.hpp>

namespace {

namespace app = nexigen::app;
namespace com = nexigen::com;
namespace core = nexigen::core;
namespace chrono = nexigen::chrono;
namespace logging = nexigen::logging;
namespace metrics = nexigen::metrics;
namespace phm = nexigen::phm;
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

using Application = app::Application<SimplePolicy>;

int fail(std::string_view message) {
    std::fprintf(stderr, "ex_app_phm_heartbeat: %s\n", std::string(message).c_str());
    return 1;
}

std::uint64_t raw_mono_now_ns() {
    ::timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
        return 0U;
    }
    return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

/// Open the SM-published Function Group status field the application reads.
///
/// A real deployment runs `nexigen-sm`, which publishes the run-scoped or
/// standalone `SM/Status` snapshot; the example owns the writer so it can run
/// standalone and drive a SafeState transition.
std::optional<com::Field<nexigen::contracts::SmStatusSnapshot>>
make_group_state_field(std::string_view group) {
    auto node = com::Node::create();
    if (!node) {
        return std::nullopt;
    }
    auto name = com::ServiceName::create("Nexigen/SM/Status");
    if (!name) {
        return std::nullopt;
    }
    nexigen::contracts::SmStatusSnapshot initial{};
    initial.version = nexigen::contracts::kSmStatusVersion;
    initial.group_count = 1U;
    initial.mono_ns = raw_mono_now_ns();
    initial.groups[0].set_name(group);
    initial.groups[0].set_state("Off");
    initial.groups[0].last_change_mono_ns = initial.mono_ns;
    auto field = com::Field<nexigen::contracts::SmStatusSnapshot>::create(*node, *name, initial);
    if (!field) {
        return std::nullopt;
    }
    return std::optional<com::Field<nexigen::contracts::SmStatusSnapshot>>{std::move(*field)};
}

void set_group_state(com::Field<nexigen::contracts::SmStatusSnapshot>& field,
                     std::string_view state) {
    auto snapshot = field.get();
    snapshot.mono_ns = raw_mono_now_ns();
    snapshot.heartbeat_seq += 1U;
    snapshot.groups[0].set_state(state);
    snapshot.groups[0].last_change_mono_ns = snapshot.mono_ns;
    static_cast<void>(field.set(snapshot));
}

} // namespace

auto main() -> int {
    // The Execution Manager sets this for every suite-launched application; the
    // standalone example chooses a group so supervision is enabled.
    const char* const environment_group = std::getenv("NEXIGEN_FUNCTION_GROUP");
    const std::string group = environment_group == nullptr || *environment_group == '\0'
                                  ? "Simulation"
                                  : environment_group;
    if (environment_group == nullptr || *environment_group == '\0') {
        static_cast<void>(::setenv("NEXIGEN_FUNCTION_GROUP", group.c_str(), 1));
    }

    auto field = make_group_state_field(group);
    if (!field.has_value()) {
        return fail("SM group-state field could not be created");
    }

    std::array<const char*, 6> argv{"ex_app_phm_heartbeat", "--app-id",      "PHMAPP",
                                    "--app-name",           "phm_heartbeat", nullptr};
    auto created = Application::create(static_cast<int>(argv.size() - 1), argv.data(),
                                       "phm_heartbeat", app::TimeBaseMode::Embedded);
    if (!created.has_value()) {
        return fail("Application::create failed");
    }
    auto application = std::move(*created);
    if (!application) {
        return fail("Application::create returned no application");
    }
    if (!application->supervised()) {
        return fail("supervision was not enabled");
    }
    if (const auto ready = application->report_ready(); !ready) {
        return fail(std::string("report_ready failed: ") +
                    std::string(com::to_string(ready.error())));
    }

    std::uint32_t tick_count = 0;
    bool health_reported = false;
    bool safe_state_seen = false;
    const app::StopReason reason = [&] {
        const auto result = application->run([&] {
            ++tick_count;
            // Heartbeat: alive progress for the PHM daemon every tick.
            static_cast<void>(application->report_checkpoint(tick_count));
            if (!health_reported) {
                static_cast<void>(application->report_health(phm::HealthState::Warning));
                health_reported = true;
            }
            // The writer stands in for the SM daemon: request SafeState, then
            // read it through the supervision handle.
            if (tick_count == 2U) {
                set_group_state(*field, "SafeState");
            }
            const auto state = application->group_state();
            if (state.has_value() && std::string_view(state->state) == "SafeState") {
                safe_state_seen = true;
            }
            return tick_count < 4U;
        });
        return result.has_value() ? *result : app::StopReason::None;
    }();

    std::printf("ex_app_phm_heartbeat: ticks=%u supervised=%s safe_state=%s\n", tick_count,
                application->supervised() ? "yes" : "no", safe_state_seen ? "yes" : "no");
    static_cast<void>(application->shutdown());
    return reason == app::StopReason::Requested && safe_state_seen ? 0 : 1;
}
