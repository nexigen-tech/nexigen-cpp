// End-to-end MetricsDaemon pipeline (change add-metrics-daemon; spec
// metrics/metrics-daemon): MetricProvider → ComMetricSink → subscriber →
// JSONL history. COM-gated.
#include <chrono>
#include "../support/metrics_config_drafts.hpp"
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include <unistd.h>

#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/metrics/detail/history_writer.hpp>
#include <nexigen/metrics/com_metric_sink.hpp>
#include <nexigen/metrics/com_metric_sink_config.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>

namespace metrics = nexigen::metrics;
namespace com = nexigen::com;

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

void run_suite(const char* name, void (*body)()) {
    const int checks_before = g_checks;
    const int failures_before = g_failures;
    body();
    std::printf("[%-22s] %d checks, %d failed\n", name, g_checks - checks_before,
                g_failures - failures_before);
}

void test_daemon_e2e() {
    // @scenario metrics/metrics-daemon#Daemon has no HTTP or Prometheus surface
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    metrics::MetricSinkDraft sink_config;
    sink_config.app_id = nexigen::core::AppId::from_literal("LIDR");
    sink_config.service_name = "Nexigen/Test/MetricsdE2E";
    sink_config.subscriber_max_buffer_size = 16;
    metrics::ComMetricSink sink{sink_config, &*node};
    NX_CHECK(sink.start().has_value());

    const auto service = com::ServiceName::create(sink_config.service_name.c_str());
    NX_CHECK(service.has_value());
    auto subscriber = com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(
        *node, *service, 16U, 16U);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }

    const std::string event_service = sink_config.service_name + "Event";
    const auto event_name = com::ServiceName::create(event_service.c_str());
    NX_CHECK(event_name.has_value());
    auto listener = com::EventListener::create(*node, *event_name);
    NX_CHECK(listener.has_value());

    metrics::MetricProviderDraft provider_config;
    provider_config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{provider_config, sink};
    auto meter = provider.get_meter("e2e", "1.0");
    NX_CHECK(meter.has_value());
    auto counter = (*meter)->create_counter("e2e_total");
    NX_CHECK(counter.has_value());
    (*counter)->add(5U);

    std::this_thread::sleep_for(std::chrono::milliseconds(100)); // discovery
    NX_CHECK(provider.collect_now().has_value());

    // Daemon-side drain: frames → history window.
    std::vector<metrics::MetricFrame> window;
    for (int attempt = 0; attempt < 1000 && window.empty(); ++attempt) {
        bool drained = false;
        for (;;) {
            auto got = subscriber->receive();
            if (!got || !got->has_value()) {
                break;
            }
            window.push_back((*got)->payload());
            drained = true;
        }
        if (!drained) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    // @scenario metrics/metrics-daemon#Frame arrives and is processed
    NX_CHECK(window.size() >= 1U);

    // JSONL history line for the window.
    char path[] = "/tmp/nexigen_metricsd_e2e_XXXXXX";
    const int fd = ::mkstemp(path);
    NX_CHECK(fd >= 0);
    if (fd >= 0) {
        ::close(fd);
        metrics::detail::HistoryWriter writer{path, 1U << 20};
        NX_CHECK(writer.open());
        if (!window.empty()) {
            std::string line = metrics::detail::build_history_line(window.data(), window.size());
            line.push_back('\n');
            NX_CHECK(writer.append(line));
        }
        writer.flush();
        writer.close();

        std::ifstream file(path);
        const std::string content((std::istreambuf_iterator<char>(file)),
                                  std::istreambuf_iterator<char>());
        NX_CHECK(content.find("e2e_total") != std::string::npos);
        NX_CHECK(content.find("record_count") != std::string::npos);
        NX_CHECK(content.find("\"mono_ns\"") != std::string::npos);
        NX_CHECK(content.find("\"boot\"") != std::string::npos);
        ::unlink(path);
    }

    sink.stop();
}

} // namespace

int main() {
    run_suite("daemon_e2e", test_daemon_e2e);
    std::printf("total: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
