// Test-only MetricFrame producer for nexigen-metricsd (change
// raise-aggregate-coverage, task 5.2): publishes a burst of counter frames so
// the daemon's aggregation window and history flush run.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <thread>

#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/metrics/metric_frame.hpp>

namespace com = nexigen::com;
namespace metrics = nexigen::metrics;

namespace {

[[nodiscard]] metrics::MetricFrame make_frame(std::uint64_t value) {
    metrics::MetricFrame frame{};
    std::memcpy(frame.app_id, "TEST", 4U);
    frame.pid = 1U;
    frame.timestamp_ns = 1;
    std::snprintf(frame.record.identity.meter_name, sizeof(frame.record.identity.meter_name),
                  "smoke");
    std::snprintf(frame.record.identity.meter_version, sizeof(frame.record.identity.meter_version),
                  "1.0");
    std::snprintf(frame.record.identity.metric_name, sizeof(frame.record.identity.metric_name),
                  "smoke_counter");
    frame.record.kind = metrics::MetricKind::Counter;
    frame.record.scalar.counter = value;
    return frame;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: metricsd_frames_producer <service> <count>\n");
        return 2;
    }
    const auto count = static_cast<std::uint32_t>(std::strtoul(argv[2], nullptr, 10));
    if (count == 0U) {
        return 2;
    }
    auto node = com::Node::create();
    if (!node) {
        std::fprintf(stderr, "node creation failed\n");
        return 2;
    }
    const auto service = com::ServiceName::create(argv[1]);
    const std::string event_name = std::string(argv[1]) + "Event";
    const auto event = com::ServiceName::create(event_name.c_str());
    if (!service || !event) {
        std::fprintf(stderr, "service name rejected\n");
        return 2;
    }
    auto publisher =
        com::Publisher<metrics::MetricFrame, com::TransportHeader>::create(*node, *service);
    auto notifier = com::EventNotifier::create(*node, *event);
    if (!publisher || !notifier) {
        std::fprintf(stderr, "channel creation failed\n");
        return 2;
    }

    com::TransportHeader header{};
    std::memcpy(header.app_id, "TEST", 4U);
    header.pid = 1U;
    for (std::uint32_t index = 0; index < count; ++index) {
        header.sequence = index + 1U;
        const metrics::MetricFrame frame = make_frame(index + 1U);
        if (!publisher->send_copy(frame, header).has_value() || !notifier->notify().has_value()) {
            std::fprintf(stderr, "send %u failed\n", index);
            return 1;
        }
        if ((index % 8U) == 0U) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
    }
    std::printf("sent=%u\n", count);
    return 0;
}
