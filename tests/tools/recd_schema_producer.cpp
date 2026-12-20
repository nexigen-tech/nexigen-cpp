// Test-only producer: announces two event payload schemas on the run-scoped
// schema channel (`Nexigen/<run_id>/Schema`) and publishes one CanMessageBatch
// event on `Nexigen/<run_id>/Events`, so the nexigen-recd schema smoke test can
// verify the recorder embeds schemas and decodes the matching event.
#include <chrono>
#include <cstdio>
#include <thread>

#include <nexigen/com/event/event_channel.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/wire/can/can_message_batch.hpp>
#include <nexigen/hw/can/com/can_message_batch_schema.hpp>
#include <nexigen/hw/can/com/can_transport.hpp>
#include <nexigen/synchro/sync_payload_schema.hpp>

namespace {

nexigen::wire::can::CanMessageBatch make_event_payload() {
    using namespace nexigen;
    wire::can::CanMessageBatch batch{};
    batch.channel_id = 1U;
    batch.first_sequence = 1U;
    batch.count = 1U;
    wire::can::CanMessage message{};
    message.kind = wire::can::CanMessageKind::ClassicData;
    message.channel_id = 1U;
    message.can_id = 0x123U;
    message.dlc = 8U;
    message.data[0] = 0x42U;
    message.timestamp_source = wire::can::CanTimestampSource::Simulated;
    message.hardware_timestamp_ns = 1'000'000U;
    batch.messages[0] = message;
    return batch;
}

} // namespace

int main() {
    using namespace nexigen;
    const std::string service = com::run_scoped_service("Schema", "");
    if (service.empty()) {
        std::fprintf(stderr, "recd-schema-producer: NEXIGEN_RUN_ID must be set\n");
        return 1;
    }
    auto node = com::Node::create();
    if (!node.has_value()) {
        return 1;
    }
    const auto name = com::ServiceName::create(service.c_str());
    if (!name) {
        return 1;
    }
    auto publisher = com::Publisher<com::SchemaDescriptor>::create(*node, *name);
    if (!publisher) {
        return 1;
    }
    const std::string events_service = com::run_scoped_service("Events", "");
    auto events_name = com::ServiceName::create(events_service.c_str());
    if (!events_name.has_value()) {
        return 1;
    }
    auto events = com::EventChannel<wire::can::CanMessageBatch>::create(
        *node, *events_name, hw::can::batch_channel_config());
    if (!events.has_value()) {
        return 1;
    }
    auto event_producer = events->producer("SCHEMA");
    if (!event_producer.has_value()) {
        return 1;
    }

    const com::SchemaDescriptor batch = hw::can::can_message_batch_schema();
    const com::SchemaDescriptor sync = synchro::sync_payload_schema();
    std::printf("ready\n");
    std::fflush(stdout);

    // Re-announce both descriptors every 200 ms from one thread (a Publisher is
    // single-threaded), then publish one matching event once a late recorder has
    // had time to subscribe and embed the schemas.
    const auto started = std::chrono::steady_clock::now();
    const auto deadline = started + std::chrono::milliseconds(1500);
    bool event_published = false;
    while (std::chrono::steady_clock::now() < deadline) {
        static_cast<void>(publisher->send_copy(batch));
        static_cast<void>(publisher->send_copy(sync));
        if (!event_published &&
            std::chrono::steady_clock::now() - started >= std::chrono::milliseconds(800)) {
            const wire::can::CanMessageBatch payload = make_event_payload();
            const wire::can::CanMessage& first = payload.messages[0];
            const auto outcome =
                event_producer->publish(payload, wire::can::event_rx, hw::can::event_time(first),
                                        hw::can::hardware_metadata(first));
            if (!outcome.has_value()) {
                return 1;
            }
            event_published = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    return 0;
}
