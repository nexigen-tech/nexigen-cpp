// nexigen::integration simulation_suite — well-behaved receiver
// (change add-simulation-suite-example; spec examples/simulation-suite).
//
// Subscribes to the generator's VectorSample stream over nexigen::com, inherits
// the incoming TraceHeader into its own spans, prints the vector index, its ten
// values and the measured latency, and meters the result. Readiness reaches the
// Execution Manager, checkpoints reach PlatformHealthManagement, and the
// published Function Group state controls whether output is produced.
//
// Execution flow:
//   1. read workload/spin/RT environment overrides;
//   2. parse the standard app command line and load settings;
//   3. create the shared node and initialize TelemetryCore;
//   4. create the receive counter, latency gauge and tracer;
//   5. open the vector subscription and its wake-up event;
//   6. connect the platform link and report readiness;
//   7. run the shared receiver loop until the deadline or a stop request;
//   8. shut down and drain telemetry.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/metrics/policy_enums.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/tracing/scoped_span.hpp>

#include "receiver_app.hpp"
#include "sim_common.hpp"
#include "vector_sample.hpp"

namespace {

using namespace simulation_suite;

/// @brief Executable tag used in every diagnostic.
constexpr std::string_view k_tag = "ex_sim_receiver";

/// @brief Application name; must match the suite and health manifests.
constexpr std::string_view k_app_name = "vector_receiver";

/// @brief Checkpoint service the daemon listens on.
constexpr std::string_view k_checkpoint_service = "Nexigen/PHM/Simulation/vector_receiver";

/// @brief Health service owned by this application.
constexpr std::string_view k_health_service = "Nexigen/PHM/Simulation/vector_receiver/health";

/// @brief Standalone fallback tag; the suite manifest uses `SIM_RECV`.
using Policy = SimTelemetryPolicy<'R', 'E', 'C', 'V'>;

/// @brief TelemetryCore instantiation used by the receiver.
using TelemetryCore = app::TelemetryCore<Policy, 256, 8>;

using metrics::AccessPolicy;
using metrics::ConcurrencyPolicy;
using metrics::ResetPolicy;
constexpr ConcurrencyPolicy k_multi_threaded = ConcurrencyPolicy::MultiThreaded;
constexpr AccessPolicy k_readable = AccessPolicy::Readable;
constexpr ResetPolicy k_reset_on_read = ResetPolicy::ResetOnRead;

} // namespace

int main(int argc, char* argv[]) {
    // The CTest smoke run is bounded; the suite driver sets RUN_FOREVER and may
    // enable spin mode or a best-effort SCHED_FIFO policy.
    const bool run_forever = env("NEXIGEN_SIM_RUN_FOREVER").value_or("") == "1";
    const std::uint64_t worker_seconds =
        env_u64("NEXIGEN_SIM_WORKER_SECONDS", k_default_worker_seconds);
    const bool spin = env("NEXIGEN_SIM_SPIN").value_or("") == "1";
    const std::int32_t rt_priority =
        static_cast<std::int32_t>(env_u64("NEXIGEN_SIM_RT_PRIORITY", 0));

    std::vector<std::string_view> args;
    app::CommandLineOptions options;
    const std::optional<int> early_exit = prepare_command_line(argc, argv, args, k_tag, options);
    if (early_exit.has_value()) {
        return *early_exit;
    }

    // One node serves the telemetry policy and this receiver's subscriber.
    auto node = com::Node::create();
    if (!node.has_value()) {
        print_error(k_tag, "com::Node::create failed");
        return 1;
    }
    install_shared_node(*node);

    // Heap-only TelemetryCore: create it first, initialize it after settings.
    auto created = app::make_telemetry_core<Policy, 256, 8>();
    if (!created.has_value()) {
        print_error(k_tag, "make_telemetry_core failed");
        return 1;
    }
    auto infra = std::move(*created);

    app::Settings loaded{};
    const core::Status initialized = initialize_infrastructure(*infra, options, loaded, k_tag);
    if (!initialized) {
        return fail_status(k_tag, "TelemetryCore::initialize", initialized);
    }

    (*infra->logger())->info("receiver ready");

    if (rt_priority > 0) {
        const core::Status applied = apply_realtime_priority(rt_priority);
        if (applied) {
            (*infra->logger())->info("SCHED_FIFO priority {}", rt_priority);
        } else {
            (*infra->logger())
                ->warning("SCHED_FIFO unavailable ({}); staying on the default policy",
                          core::to_string(applied.error()));
        }
    }

    // The receiver records from the run-loop thread and the metrics harvester
    // reads from its own thread, hence MultiThreaded/Readable/ResetOnRead.
    const auto meter = infra->meter("receiver", "1.0");
    if (!meter.has_value()) {
        static_cast<void>(infra->shutdown());
        return fail_status(k_tag, "TelemetryCore::meter", meter);
    }
    const auto counter =
        (*meter)->create_counter<k_multi_threaded, k_readable, k_reset_on_read>("vectors_received");
    const auto latency =
        (*meter)->create_gauge<std::int64_t, k_multi_threaded, k_readable, k_reset_on_read>(
            "last_latency_us");
    if (!counter.has_value() || !latency.has_value()) {
        static_cast<void>(infra->shutdown());
        print_error(k_tag, "one or more instruments could not be created");
        return 1;
    }

    const auto tracer = infra->tracer_for("receiver.loop");
    if (!tracer.has_value()) {
        static_cast<void>(infra->shutdown());
        return fail_status(k_tag, "TelemetryCore::tracer_for", tracer);
    }

    // The user header carries the producer's trace context; the shared receive
    // loop copies it into the current context before starting its consumer span.
    const auto service = com::ServiceName::create(std::string(k_vector_service).c_str());
    if (!service.has_value()) {
        static_cast<void>(infra->shutdown());
        return fail_status(k_tag, "com::ServiceName::create", service);
    }
    auto subscriber = com::Subscriber<VectorSample, tracing::TraceHeader>::create(*node, *service);
    if (!subscriber.has_value()) {
        static_cast<void>(infra->shutdown());
        return fail_status(k_tag, "com::Subscriber::create", subscriber);
    }
    const auto event_service =
        com::ServiceName::create(std::string(k_vector_event_service).c_str());
    if (!event_service.has_value()) {
        static_cast<void>(infra->shutdown());
        return fail_status(k_tag, "com::ServiceName::create", event_service);
    }
    auto vector_event = com::EventListener::create(*node, *event_service);
    if (!vector_event.has_value()) {
        static_cast<void>(infra->shutdown());
        return fail_status(k_tag, "com::EventListener::create", vector_event);
    }

    // Readiness, checkpoints and Function Group state all travel over this one
    // link; report_ready() releases the EM's dependency-ordered launch gate.
    const std::string checkpoint_service =
        scoped_phm_service("PHM/Simulation/vector_receiver", k_checkpoint_service);
    const std::string health_service =
        scoped_phm_service("PHM/Simulation/vector_receiver/health", k_health_service);
    if (checkpoint_service.empty() || health_service.empty()) {
        static_cast<void>(infra->shutdown());
        print_error(k_tag, "invalid NEXIGEN_RUN_ID");
        return 1;
    }
    auto link_result = PlatformLink::create(*node, k_app_name, checkpoint_service, health_service);
    if (!link_result.has_value()) {
        static_cast<void>(infra->shutdown());
        return fail_status(k_tag, "PlatformLink::create", link_result);
    }
    PlatformLink& link = *link_result;
    static_cast<void>(link.report_ready());

    const auto start = std::chrono::steady_clock::now();
    const auto deadline = run_forever ? std::chrono::steady_clock::time_point::max()
                                      : start + std::chrono::seconds{worker_seconds};

    // crash_at = time_point::max() and crash_due = nullptr: this receiver never
    // self-terminates, unlike the flaky variant.
    const app::StopReason reason = run_receiver_loop(
        *infra, *subscriber, link, *tracer, *counter, *latency, deadline,
        std::chrono::steady_clock::time_point::max(), nullptr, &*vector_event, spin);

    // Normal drain path: tracing -> metrics -> logger, then detach the time base.
    const core::Status shutdown_status = infra->shutdown();
    if (!shutdown_status) {
        return fail_status(k_tag, "TelemetryCore::shutdown", shutdown_status);
    }
    std::printf("%.*s: done (reason=%s)\n", static_cast<int>(k_tag.size()), k_tag.data(),
                std::string(app::to_string(reason)).c_str());
    return 0;
}
