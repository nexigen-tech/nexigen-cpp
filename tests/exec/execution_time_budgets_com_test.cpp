// nexigen::exec — COM integration test for the execution-manager metric sink
// (change execution-time-budgets).
//
// Starts the iceoryx2 sink through the installed factory, publishes one
// execution-time counter batch, and reads the frame back from the run-scoped
// metrics service the daemon consumes.
#include <chrono>
#include <cstdio>
#include <string>
#include <string_view>
#include <thread>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/exec/control/execution_manager_metric_sink.hpp>
#include <nexigen/exec/control/execution_manager_metrics.hpp>
#include <nexigen/metrics/metric_frame.hpp>

namespace core = nexigen::core;
namespace com = nexigen::com;
namespace exec = nexigen::exec;
namespace metrics = nexigen::metrics;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

} // namespace

int main() {
    exec::install_execution_manager_metric_sink_factory();

    constexpr std::string_view run_id = "run-em-test";
    const std::string service_name = "Nexigen/" + std::string(run_id) + "/Metrics";

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return 1;
    }
    const auto name = com::ServiceName::create(service_name.c_str());
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return 1;
    }
    auto subscriber = com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(
        *node, *name, 256U, 16U);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return 1;
    }

    exec::ExecutionManagerMetrics metrics{1U, run_id};
    NX_CHECK(metrics.register_group("budgeted").has_value());
    metrics.add_throttled_usec("budgeted", 700U);
    NX_CHECK(metrics.start().has_value());
    NX_CHECK(metrics.to_string().find("sink_active=true") != std::string::npos);

    // Let the subscriber complete discovery before the publisher starts.
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    NX_CHECK(metrics.publish().has_value());

    bool received = false;
    for (int attempt = 0; attempt < 200 && !received; ++attempt) {
        auto got = subscriber->receive();
        if (!got.has_value() || !got->has_value()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        const metrics::MetricFrame& frame = (*got)->payload();
        const std::string_view metric_name{frame.record.identity.metric_name};
        received = metric_name == "exec.cpu.throttled_usec.budgeted" &&
                   frame.record.scalar.counter == 700U && frame.app_id_text() == "EXEC";
    }
    NX_CHECK(received);

    std::printf("total: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
