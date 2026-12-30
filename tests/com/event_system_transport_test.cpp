#include "event_system_test_support.hpp"

#include <nexigen/hw/can/com/can_transport.hpp>
#include <nexigen/wire/can/can_message.hpp>

#include <nexigen/com/pubsub/timestamp_domain.hpp>
void test_channel_roundtrip() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("roundtrip");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }

    com::ChannelConfig config{};
    config.max_consumers = 4U;
    config.queue_size = 8U;
    config.history_size = 4U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;

    std::vector<com::EventHeader> received;
    std::vector<com::LossInfo> losses;
    auto consumer = channel.consumer(
        [&received](const com::EventHeader& header, const Pod& payload) {
            (void)payload;
            received.push_back(header);
        },
        [&losses](const com::LossInfo& info) { losses.push_back(info); });
    NX_CHECK(consumer.has_value());
    if (!consumer.has_value()) {
        return;
    }
    auto producer = channel.producer(std::string_view{"CN_LOOP_1_FULL16"});
    NX_CHECK(producer.has_value());
    if (!producer.has_value()) {
        return;
    }

    // @scenario com/event-system#Publish consumes one transport sequence
    Pod first{10U, 1U};
    auto outcome = producer->publish_now(first, 0x1234U);
    NX_CHECK(outcome.has_value());
    NX_CHECK(*outcome == com::PublishOutcome::Notified);
    Pod second{20U, 2U};
    outcome = producer->publish_now(second, 0x1235U);
    NX_CHECK(outcome.has_value());
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(received.size() == 2U);
    if (received.size() == 2U) {
        NX_CHECK(received[0].sequence_id == 0U);
        NX_CHECK(received[0].event_code == 0x1234U);
        NX_CHECK(received[0].has_payload());
        // @scenario com/event-system#Sixteen-byte identifier travels whole
        NX_CHECK(received[0].app_id_text() == "CN_LOOP_1_FULL16");
        // @scenario com/event-system#Software event time is host-domain
        NX_CHECK(received[0].domain_id == 0U);
        NX_CHECK(received[0].has_canonical_projection());
        NX_CHECK(received[0].ingest_timestamp_ns > 0U);
        NX_CHECK(received[0].timestamp_ns == received[0].ingest_timestamp_ns);
        NX_CHECK(!received[0].has_hardware_sequence());
        NX_CHECK(!received[0].has_hardware_timestamp());
        NX_CHECK(!received[0].has_hardware_event_code());
        // @scenario com/event-system#Normal publication keeps the epoch
        NX_CHECK(received[1].sequence_id == 1U);
        NX_CHECK(received[1].producer_epoch != 0U);
        NX_CHECK(received[1].producer_epoch == received[0].producer_epoch);
    }
    NX_CHECK(losses.empty());
    NX_CHECK(consumer->stats().received == 2U);

    // @scenario com/event-system#Consumer reports producer restart
    producer->on_source_reset();
    Pod third{30U, 3U};
    outcome = producer->publish_now(third, 0x1236U);
    NX_CHECK(outcome.has_value());
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(received.size() == 3U);
    if (received.size() == 3U) {
        NX_CHECK(received[2].sequence_id == 0U);
    }
    // @scenario com/event-system#Single-publisher channel is unchanged
    NX_CHECK(losses.size() == 1U);
    if (losses.size() == 1U) {
        NX_CHECK(channel.config().max_publishers == 1U);
        NX_CHECK(losses[0].reason == com::LossReason::ProducerRestart);
        NX_CHECK(losses[0].new_epoch != losses[0].old_epoch);
    }
    NX_CHECK(std::format("{}", channel) == channel.to_string());
    NX_CHECK(std::format("{}", *producer) == producer->to_string());
    NX_CHECK(std::format("{}", *consumer) == consumer->to_string());
}

void test_multi_publisher_channel() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("multi-publisher");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_publishers = 2U;
    config.max_consumers = 1U;
    config.queue_size = 8U;
    config.history_size = 0U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;
    std::vector<std::uint64_t> sequences;
    std::vector<com::LossInfo> losses;
    auto consumer =
        channel.consumer([&sequences](const com::EventHeader& header,
                                      const Pod&) { sequences.push_back(header.sequence_id); },
                         [&losses](const com::LossInfo& info) { losses.push_back(info); });
    NX_CHECK(consumer.has_value());
    if (!consumer.has_value()) {
        return;
    }
    auto rx = channel.producer(std::string_view{"CANRX"});
    auto tx = channel.producer(std::string_view{"CANTX"});
    NX_CHECK(rx.has_value());
    NX_CHECK(tx.has_value());
    if (!rx.has_value() || !tx.has_value()) {
        return;
    }
    // @scenario com/event-system#Interleaved publishers do not restart
    const Pod payload{1U, 1U};
    NX_CHECK(rx->publish_now(payload, 0x100U).has_value());
    NX_CHECK(tx->publish_now(payload, 0x101U).has_value());
    NX_CHECK(rx->publish_now(payload, 0x102U).has_value());
    NX_CHECK(tx->publish_now(payload, 0x103U).has_value());
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(sequences.size() == 4U);
    NX_CHECK(losses.empty());
    NX_CHECK(consumer->stats().received == 4U);
    NX_CHECK(consumer->stats().restarts == 0U);

    // @scenario com/event-system#One publisher restarts
    rx->on_source_reset();
    NX_CHECK(rx->publish_now(payload, 0x104U).has_value());
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(losses.size() == 1U);
    if (losses.size() == 1U) {
        NX_CHECK(losses[0].reason == com::LossReason::ProducerRestart);
        NX_CHECK(losses[0].new_epoch != losses[0].old_epoch);
    }
}

void test_empty_payload_and_hardware() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("hardware");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.queue_size = 4U;
    config.history_size = 2U;
    auto channel_result = com::EventChannel<com::EmptyPayload>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;

    std::vector<com::EventHeader> received;
    auto consumer =
        channel.consumer([&received](const com::EventHeader& header,
                                     const com::EmptyPayload&) { received.push_back(header); },
                         [](const com::LossInfo&) {});
    NX_CHECK(consumer.has_value());
    if (!consumer.has_value()) {
        return;
    }
    auto producer = channel.producer();
    NX_CHECK(producer.has_value());
    if (!producer.has_value()) {
        return;
    }

    com::HardwareMetadata hardware{};
    hardware.sequence = 77U;
    hardware.native_ticks = 123456U;
    hardware.canonical_ns = 123456U;
    hardware.has_canonical = true;
    hardware.domain_id = 7U;
    hardware.domain_epoch = 5U;
    hardware.event_code = 0xABCU;
    hardware.has_sequence = true;
    hardware.has_ticks = true;
    hardware.has_event_code = true;
    const auto outcome =
        producer->publish(com::EmptyPayload{}, 0x55U,
                          com::EventTime{123456U, com::TimestampDomain::Hardware}, hardware);
    NX_CHECK(outcome.has_value());
    NX_CHECK(*outcome == com::PublishOutcome::Notified);
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(received.size() == 1U);
    if (received.size() == 1U) {
        const auto& header = received[0];
        // @scenario com/event-system#Empty payload is supported
        NX_CHECK(!header.has_payload());
        // @scenario com/event-system#Hardware metadata is preserved
        NX_CHECK(header.has_hardware_sequence());
        NX_CHECK(header.has_hardware_timestamp());
        NX_CHECK(header.has_hardware_event_code());
        NX_CHECK(header.hardware_sequence == 77U);
        NX_CHECK(header.native_ticks == 123456U);
        NX_CHECK(header.hardware_event_code == 0xABCU);
        NX_CHECK(header.domain_id == hardware.domain_id);
        NX_CHECK(header.has_canonical_projection());
        NX_CHECK(header.timestamp_ns == 123456U);
        NX_CHECK(header.ingest_timestamp_ns > 0U);
    }
}

void test_gap_from_slow_consumer() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("gap");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.queue_size = 2U;
    config.history_size = 0U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;

    std::vector<com::LossInfo> losses;
    std::size_t received = 0;
    auto consumer =
        channel.consumer([&received](const com::EventHeader&, const Pod&) { ++received; },
                         [&losses](const com::LossInfo& info) { losses.push_back(info); });
    NX_CHECK(consumer.has_value());
    if (!consumer.has_value()) {
        return;
    }
    auto producer = channel.producer();
    NX_CHECK(producer.has_value());
    if (!producer.has_value()) {
        return;
    }

    NX_CHECK(producer->publish_now(Pod{0U, 0U}, 1U).has_value());
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(received == 1U);

    for (std::uint64_t i = 1U; i <= 4U; ++i) {
        NX_CHECK(producer->publish_now(Pod{i, 0U}, 1U).has_value());
    }
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(losses.size() == 1U);
    if (losses.size() == 1U) {
        NX_CHECK(losses[0].reason == com::LossReason::TransportGap);
        NX_CHECK(losses[0].lost_count == 2U);
    }
    NX_CHECK(consumer->stats().transport_lost == 2U);
    NX_CHECK(received == 3U);
}

void test_event_options_and_limits() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("event-limit");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    const com::EventOptions options{1U, 1U, 1U};
    auto notifier = com::EventNotifier::create(*node, *name, options);
    NX_CHECK(notifier.has_value());
    auto listener_one = com::EventListener::create(*node, *name, options);
    NX_CHECK(listener_one.has_value());
    auto listener_two = com::EventListener::create(*node, *name, options);
    NX_CHECK(!listener_two.has_value());
    NX_CHECK(!listener_two.has_value() && listener_two.error() == com::Error::CreationFailed);
}

void test_default_channel_and_std_function() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("defaults");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto channel_result = com::EventChannel<Pod>::create(*node, *name);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;
    // @scenario com/event-system#Defaults match the event contract
    NX_CHECK(channel.config().max_consumers == 16U);
    NX_CHECK(channel.config().max_publishers == 1U);
    NX_CHECK(channel.config().queue_size == 512U);
    NX_CHECK(channel.config().history_size == 16U);

    // @scenario com/event-system#std::function callbacks are accepted
    std::function<void(const com::EventHeader&, const Pod&)> on_event = [](const com::EventHeader&,
                                                                           const Pod&) {};
    std::function<void(const com::LossInfo&)> on_loss = [](const com::LossInfo&) {};
    auto consumer = channel.consumer(std::move(on_event), std::move(on_loss));
    NX_CHECK(consumer.has_value());
    auto producer = channel.producer();
    NX_CHECK(producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }
    NX_CHECK(producer->publish_now(Pod{1U, 2U}, 3U).has_value());
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(consumer->stats().received == 1U);

    {
        // @scenario com/event-system#Minimal channel uses defaults
        auto created = com::raw_test_support::raw_node()
                           .service_builder(com::raw_test_support::raw_service_name(*name))
                           .publish_subscribe<Pod>()
                           .user_header<com::EventHeader>()
                           .open();
        NX_CHECK(created.has_value());
        if (created.has_value()) {
            const auto service = created->static_config();
            NX_CHECK(service.max_subscribers() == 16U);
            NX_CHECK(service.max_publishers() == 1U);
            NX_CHECK(service.max_nodes() == 17U);
            NX_CHECK(service.subscriber_max_buffer_size() == 512U);
            NX_CHECK(service.history_size() == 16U);
            NX_CHECK(service.has_safe_overflow());
        }
    }

    // @scenario com/event-system#Second publisher is rejected
    auto second = channel.producer();
    NX_CHECK(!second.has_value());
}

void test_empty_publish_overload_and_timeout() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("empty-overload");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto channel_result = com::EventChannel<com::EmptyPayload>::create(*node, *name);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;
    std::size_t received = 0;
    bool saw_payload = false;
    auto consumer = channel.consumer(
        [&received, &saw_payload](const com::EventHeader& header, const com::EmptyPayload&) {
            ++received;
            saw_payload = header.has_payload();
        },
        [](const com::LossInfo&) {});
    NX_CHECK(consumer.has_value());
    auto producer = channel.producer();
    NX_CHECK(producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }
    // @scenario com/event-system#Empty payload is published
    NX_CHECK(producer->publish_now(0x99U).has_value());
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(received == 1U);
    NX_CHECK(!saw_payload);

    com::EventConsumerSet<1> set{*node};
    NX_CHECK(static_cast<bool>(set));
    // @scenario com/event-system#Timeout is a normal outcome
    const auto timeout = set.wait_for(std::chrono::milliseconds{2});
    NX_CHECK(timeout.has_value());
    if (timeout.has_value()) {
        NX_CHECK(*timeout == com::WaitOutcome::Timeout);
    }
}

void test_hardware_ring() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("hardware-ring");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto channel_result = com::EventChannel<Pod>::create(*node, *name);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;
    std::vector<com::EventHeader> received;
    auto consumer = channel.consumer(
        [&received](const com::EventHeader& header, const Pod&) { received.push_back(header); },
        [](const com::LossInfo&) {});
    NX_CHECK(consumer.has_value());
    auto producer = channel.producer();
    NX_CHECK(producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }

    nexigen::runtime::SpscRingBuffer<com::HardwareEvent<Pod>, 8U> ring{};
    com::HardwareEvent<Pod> event{};
    event.hardware_sequence = 12U;
    event.native_ticks = 3456U;
    event.domain_id = 7U;
    event.domain_epoch = 9U;
    event.hardware_event_code = 0x77U;
    event.has_sequence = true;
    event.has_ticks = true;
    event.has_event_code = true;
    event.payload = Pod{42U, 7U};
    NX_CHECK(ring.try_push(event).has_value());
    com::HardwareEvent<Pod> popped{};
    NX_CHECK(ring.try_pop(popped).has_value());

    com::HardwareMetadata metadata{};
    metadata.sequence = popped.hardware_sequence;
    metadata.native_ticks = popped.native_ticks;
    metadata.domain_id = popped.domain_id;
    metadata.domain_epoch = popped.domain_epoch;
    metadata.event_code = popped.hardware_event_code;
    metadata.has_sequence = popped.has_sequence;
    metadata.has_ticks = popped.has_ticks;
    metadata.has_event_code = popped.has_event_code;
    const auto outcome = producer->publish(
        popped.payload, 0x77U, com::EventTime{popped.native_ticks, com::TimestampDomain::Hardware},
        metadata);
    NX_CHECK(outcome.has_value());
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(received.size() == 1U);
    if (received.size() == 1U) {
        // @scenario com/event-system#FPGA metadata crosses the gateway
        NX_CHECK(received[0].hardware_sequence == 12U);
        NX_CHECK(received[0].native_ticks == 3456U);
        NX_CHECK(received[0].hardware_event_code == 0x77U);
        NX_CHECK(received[0].domain_id != 0U);
        NX_CHECK(received[0].domain_id == 7U);
        NX_CHECK(received[0].domain_epoch == 9U);
        NX_CHECK(received[0].has_hardware_sequence());
        NX_CHECK(received[0].has_hardware_timestamp());
        NX_CHECK(received[0].has_hardware_event_code());
    }

    // The ring is quiesced (popped above); a new source lifecycle changes the
    // producer epoch and the domain epoch while ticks stay raw.
    const std::uint64_t first_epoch = received.empty() ? 0U : received[0].producer_epoch;
    producer->on_source_reset();
    event.native_ticks = 3500U;
    event.domain_epoch = 10U;
    NX_CHECK(ring.try_push(event).has_value());
    NX_CHECK(ring.try_pop(popped).has_value());
    metadata.native_ticks = popped.native_ticks;
    metadata.domain_epoch = popped.domain_epoch;
    NX_CHECK(producer
                 ->publish(popped.payload, 0x78U,
                           com::EventTime{popped.native_ticks, com::TimestampDomain::Hardware},
                           metadata)
                 .has_value());
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(received.size() == 2U);
    if (received.size() == 2U) {
        // @scenario com/event-system#Source reset starts a new lifecycle
        NX_CHECK(received[1].native_ticks == 3500U); // unchanged by the gateway
        NX_CHECK(received[1].domain_epoch == 10U);
        NX_CHECK(received[1].producer_epoch != first_epoch);
        NX_CHECK(received[1].sequence_id == 0U);
        NX_CHECK(received[1].producer_epoch != received[0].producer_epoch);
    }
}

void test_partial_hardware_flags() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("partial-hardware");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.queue_size = 4U;
    config.history_size = 0U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;
    std::vector<com::EventHeader> received;
    auto consumer = channel.consumer(
        [&received](const com::EventHeader& header, const Pod&) { received.push_back(header); },
        [](const com::LossInfo&) {});
    auto producer = channel.producer();
    NX_CHECK(consumer.has_value() && producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }

    com::HardwareMetadata sequence_only{};
    sequence_only.sequence = 5U;
    sequence_only.has_sequence = true;
    NX_CHECK(producer
                 ->publish(Pod{1U, 0U}, 1U, com::EventTime{100U, com::TimestampDomain::Hardware},
                           sequence_only)
                 .has_value());

    com::HardwareMetadata timestamp_only{};
    timestamp_only.native_ticks = 200U;
    timestamp_only.domain_id = 7U;
    timestamp_only.has_ticks = true;
    NX_CHECK(producer
                 ->publish(Pod{2U, 0U}, 2U, com::EventTime{200U, com::TimestampDomain::Hardware},
                           timestamp_only)
                 .has_value());

    com::HardwareMetadata code_only{};
    code_only.event_code = 7U;
    code_only.has_event_code = true;
    NX_CHECK(producer
                 ->publish(Pod{3U, 0U}, 3U, com::EventTime{300U, com::TimestampDomain::Hardware},
                           code_only)
                 .has_value());

    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(received.size() == 3U);
    if (received.size() == 3U) {
        // @scenario com/event-system#Optional hardware fields are explicit
        NX_CHECK(received[0].has_hardware_sequence());
        NX_CHECK(!received[0].has_hardware_timestamp());
        NX_CHECK(!received[0].has_hardware_event_code());
        NX_CHECK(!received[1].has_hardware_sequence());
        NX_CHECK(received[1].has_hardware_timestamp());
        NX_CHECK(!received[1].has_hardware_event_code());
        NX_CHECK(!received[2].has_hardware_sequence());
        NX_CHECK(!received[2].has_hardware_timestamp());
        NX_CHECK(received[2].has_hardware_event_code());
    }
}

void test_source_reset_after_quiescence() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("reset-order");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.queue_size = 4U;
    config.history_size = 0U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;
    std::vector<com::EventHeader> headers;
    std::vector<std::uint64_t> payloads;
    std::vector<com::LossInfo> losses;
    auto consumer = channel.consumer(
        [&headers, &payloads](const com::EventHeader& header, const Pod& payload) {
            headers.push_back(header);
            payloads.push_back(payload.value);
        },
        [&losses](const com::LossInfo& info) { losses.push_back(info); });
    auto producer = channel.producer();
    NX_CHECK(consumer.has_value() && producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }

    nexigen::runtime::SpscRingBuffer<com::HardwareEvent<Pod>, 8U> ring{};
    com::HardwareEvent<Pod> old_event{};
    old_event.payload = Pod{1U, 0U};
    old_event.native_ticks = 100U;
    old_event.domain_epoch = 5U;
    old_event.hardware_event_code = 1U;
    old_event.has_ticks = true;
    old_event.has_event_code = true;
    NX_CHECK(ring.try_push(old_event).has_value());
    com::HardwareEvent<Pod> popped{};
    NX_CHECK(ring.try_pop(popped).has_value());
    com::HardwareMetadata old_metadata{};
    old_metadata.native_ticks = popped.native_ticks;
    old_metadata.domain_id = popped.domain_id;
    old_metadata.domain_epoch = popped.domain_epoch;
    old_metadata.event_code = popped.hardware_event_code;
    old_metadata.has_ticks = popped.has_ticks;
    old_metadata.has_event_code = popped.has_event_code;
    NX_CHECK(producer
                 ->publish(popped.payload, 0x10U,
                           com::EventTime{popped.native_ticks, com::TimestampDomain::Hardware},
                           old_metadata)
                 .has_value());
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(headers.size() == 1U);
    const std::uint64_t old_epoch = headers[0].producer_epoch;

    com::HardwareEvent<Pod> stale{};
    stale.payload = Pod{2U, 0U};
    stale.native_ticks = 200U;
    stale.has_ticks = true;
    NX_CHECK(ring.try_push(stale).has_value());
    com::HardwareEvent<Pod> discarded{};
    while (ring.try_pop(discarded).has_value()) {}

    producer->on_source_reset();

    com::HardwareEvent<Pod> fresh{};
    fresh.payload = Pod{3U, 0U};
    fresh.native_ticks = 300U;
    fresh.domain_epoch = 6U;
    fresh.hardware_event_code = 3U;
    fresh.has_ticks = true;
    fresh.has_event_code = true;
    NX_CHECK(ring.try_push(fresh).has_value());
    NX_CHECK(ring.try_pop(popped).has_value());
    com::HardwareMetadata fresh_metadata{};
    fresh_metadata.native_ticks = popped.native_ticks;
    fresh_metadata.domain_id = popped.domain_id;
    fresh_metadata.domain_epoch = popped.domain_epoch;
    fresh_metadata.event_code = popped.hardware_event_code;
    fresh_metadata.has_ticks = popped.has_ticks;
    fresh_metadata.has_event_code = popped.has_event_code;
    NX_CHECK(producer
                 ->publish(popped.payload, 0x11U,
                           com::EventTime{popped.native_ticks, com::TimestampDomain::Hardware},
                           fresh_metadata)
                 .has_value());
    NX_CHECK(consumer->wait().has_value());
    // @scenario com/event-system#Source reset follows ring quiescence
    NX_CHECK(headers.size() == 2U && payloads.size() == 2U);
    if (headers.size() == 2U && payloads.size() == 2U) {
        NX_CHECK(headers[1].producer_epoch != old_epoch);
        NX_CHECK(headers[1].sequence_id == 0U);
        NX_CHECK(headers[1].domain_epoch == 6U);
        NX_CHECK(headers[0].domain_epoch == 5U);
        NX_CHECK(headers[1].domain_epoch != headers[0].domain_epoch);
        NX_CHECK(payloads[0] == 1U);
        NX_CHECK(payloads[1] == 3U);
    }
    NX_CHECK(losses.size() == 1U);
    if (losses.size() == 1U) {
        NX_CHECK(losses[0].reason == com::LossReason::ProducerRestart);
    }
}

void test_channel_port_isolation() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name_a = make_name("ports-producer");
    auto name_b = make_name("ports-consumer");
    NX_CHECK(name_a.has_value() && name_b.has_value());
    if (!name_a.has_value() || !name_b.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 1U;
    config.queue_size = 2U;
    config.history_size = 0U;

    auto producer_channel = com::EventChannel<Pod>::create(*node, *name_a, config);
    NX_CHECK(producer_channel.has_value());
    if (!producer_channel.has_value()) {
        return;
    }
    auto producer = producer_channel->producer();
    NX_CHECK(producer.has_value());
    // @scenario com/event-system#Producer creates no subscriber
    auto external_subscriber = com::Subscriber<Pod, com::EventHeader>::create(
        *node, *name_a, config.publish_subscribe_options());
    auto external_listener = com::EventListener::create(*node, *name_a, config.event_options());
    NX_CHECK(external_subscriber.has_value());
    NX_CHECK(external_listener.has_value());

    auto consumer_channel = com::EventChannel<Pod>::create(*node, *name_b, config);
    NX_CHECK(consumer_channel.has_value());
    if (!consumer_channel.has_value()) {
        return;
    }
    auto consumer = consumer_channel->consumer([](const com::EventHeader&, const Pod&) {},
                                               [](const com::LossInfo&) {});
    NX_CHECK(consumer.has_value());
    // @scenario com/event-system#Consumer creates no publisher
    auto external_publisher = com::Publisher<Pod, com::EventHeader>::create(
        *node, *name_b, config.publish_subscribe_options());
    auto external_notifier = com::EventNotifier::create(*node, *name_b, config.event_options());
    NX_CHECK(external_publisher.has_value());
    NX_CHECK(external_notifier.has_value());
}

void test_event_node_limit() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("node-limit");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    const com::EventOptions options{1U, 1U, 1U};
    auto notifier = com::EventNotifier::create(*node, *name, options);
    NX_CHECK(notifier.has_value());
    if (!notifier.has_value()) {
        return;
    }

    // @scenario com/publish-subscribe#Event node limit is applied
    const pid_t child = fork();
    NX_CHECK(child >= 0);
    if (child == 0) {
        auto child_node = com::Node::create();
        if (!child_node.has_value()) {
            _exit(2);
        }
        auto listener = com::EventListener::create(*child_node, *name, options);
        _exit(listener.has_value() ? 1 : 0);
    }

    int status = 0;
    NX_CHECK(waitpid(child, &status, 0) == child);
    NX_CHECK(WIFEXITED(status));
    NX_CHECK(WEXITSTATUS(status) == 0);
}

void test_config_validation_and_options() {
    com::ChannelConfig invalid{};
    invalid.max_consumers = 0U;
    NX_CHECK(!invalid.validate().has_value());
    invalid = com::ChannelConfig{};
    invalid.max_consumers = 17U;
    NX_CHECK(!invalid.validate().has_value());
    invalid = com::ChannelConfig{};
    invalid.queue_size = 1U;
    invalid.history_size = 2U;
    NX_CHECK(!invalid.validate().has_value());
    invalid = com::ChannelConfig{};
    invalid.default_timestamp_domain = com::TimestampDomain::Unknown;
    NX_CHECK(!invalid.validate().has_value());
    invalid = com::ChannelConfig{};
    invalid.max_publishers = 0U;
    NX_CHECK(!invalid.validate().has_value());
    invalid.max_publishers = 17U;
    NX_CHECK(!invalid.validate().has_value());

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto invalid_name = make_name("invalid-channel");
    NX_CHECK(invalid_name.has_value());
    if (invalid_name.has_value()) {
        com::ChannelConfig invalid_channel{};
        invalid_channel.max_consumers = 0U;
        const auto rejected = com::EventChannel<Pod>::create(*node, *invalid_name, invalid_channel);
        NX_CHECK(!rejected.has_value());
        if (!rejected.has_value()) {
            NX_CHECK(rejected.error() == com::Error::InvalidArgument);
        }
    }

    auto name = make_name("options");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions small{};
    small.max_subscribers = 2U;
    small.max_publishers = 1U;
    small.max_nodes = 3U;
    small.subscriber_max_buffer_size = 4U;
    small.subscriber_buffer_size = 4U;
    small.history_size = 2U;
    small.enable_safe_overflow = true;
    auto publisher = com::Publisher<Pod>::create(*node, *name, small);
    NX_CHECK(publisher.has_value());
    // @scenario com/publish-subscribe#Safe overflow and history settings are applied
    auto created = com::raw_test_support::raw_node()
                       .service_builder(com::raw_test_support::raw_service_name(*name))
                       .publish_subscribe<Pod>()
                       .open();
    NX_CHECK(created.has_value());
    if (created.has_value()) {
        const auto service = created->static_config();
        NX_CHECK(service.max_subscribers() == 2U);
        NX_CHECK(service.max_publishers() == 1U);
        NX_CHECK(service.max_nodes() == 3U);
        NX_CHECK(service.subscriber_max_buffer_size() == 4U);
        NX_CHECK(service.history_size() == 2U);
        NX_CHECK(service.has_safe_overflow());
    }
    auto compatible = com::Subscriber<Pod>::create(*node, *name, small);
    NX_CHECK(compatible.has_value());
    com::PublishSubscribeOptions large = small;
    large.max_subscribers = 4U;
    large.max_nodes = 5U;
    // @scenario com/publish-subscribe#Incompatible options are rejected
    auto incompatible = com::Subscriber<Pod>::create(*node, *name, large);
    NX_CHECK(!incompatible.has_value());
}

void test_history_configuration() {
    com::ChannelConfig config{};
    config.queue_size = 8U;
    config.history_size = 4U;
    const auto options = config.publish_subscribe_options();
    NX_CHECK(options.history_size == 4U);
    NX_CHECK(options.subscriber_history_request == 4U);
    NX_CHECK(options.subscriber_max_buffer_size == 8U);
    NX_CHECK(options.enable_safe_overflow);
}

void test_hardware_sequence_is_trace_only() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("trace-only");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.queue_size = 4U;
    config.history_size = 0U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;
    std::vector<std::uint64_t> sequences;
    std::vector<std::uint64_t> transport_sequences;
    std::size_t losses = 0;
    auto consumer = channel.consumer(
        [&sequences, &transport_sequences](const com::EventHeader& header, const Pod&) {
            sequences.push_back(header.hardware_sequence);
            transport_sequences.push_back(header.sequence_id);
        },
        [&losses](const com::LossInfo&) { ++losses; });
    NX_CHECK(consumer.has_value());
    auto producer = channel.producer();
    NX_CHECK(producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }
    for (const std::uint64_t hardware : {10U, 2U, 7U}) {
        com::HardwareMetadata hw{};
        hw.sequence = hardware;
        hw.has_sequence = true;
        NX_CHECK(producer
                     ->publish(Pod{hardware, 0U}, 1U,
                               com::EventTime{0U, com::TimestampDomain::Hardware}, hw)
                     .has_value());
    }
    NX_CHECK(consumer->wait().has_value());
    // @scenario com/event-system#Non-monotonic hardware sequence is trace-only
    NX_CHECK(losses == 0U);
    NX_CHECK(sequences.size() == 3U);
    NX_CHECK(sequences[0] == 10U && sequences[1] == 2U && sequences[2] == 7U);
    NX_CHECK(transport_sequences.size() == 3U);
    NX_CHECK(transport_sequences[0] == 0U && transport_sequences[1] == 1U &&
             transport_sequences[2] == 2U);
}

void test_notify_outcome_mapping() {
    const com::Status success{};
    NX_CHECK(com::detail::publish_outcome_from_notify(success) == com::PublishOutcome::Notified);
    const com::Status failed = std::unexpected(com::Error::ConnectionFailure);
    NX_CHECK(com::detail::publish_outcome_from_notify(failed) == com::PublishOutcome::NotifyFailed);
}

void test_allocation_free_hot_paths() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("alloc");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.queue_size = 8U;
    config.history_size = 0U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;
    auto producer = channel.producer();
    auto consumer =
        channel.consumer([](const com::EventHeader&, const Pod&) {}, [](const com::LossInfo&) {});
    NX_CHECK(producer.has_value() && consumer.has_value());
    if (!producer.has_value() || !consumer.has_value()) {
        return;
    }
    NX_CHECK(producer->publish_now(Pod{0U, 0U}, 1U).has_value());
    NX_CHECK(consumer->wait().has_value());

    nexigen::runtime::SpscRingBuffer<com::HardwareEvent<Pod>, 8U> ring{};
    com::HardwareEvent<Pod> event{};
    event.payload = Pod{1U, 1U};
    event.native_ticks = 10U;
    event.has_ticks = true;
    com::HardwareEvent<Pod> popped{};

    // @scenario com/event-system#ISR path is allocation-free
    g_allocation_count.store(0U, std::memory_order_relaxed);
    g_count_allocations.store(true, std::memory_order_relaxed);
    NX_CHECK(ring.try_push(event).has_value());
    NX_CHECK(ring.try_pop(popped).has_value());
    NX_CHECK(producer->publish_now(popped.payload, 1U).has_value());
    NX_CHECK(consumer->drain().has_value());
    g_count_allocations.store(false, std::memory_order_relaxed);
    NX_CHECK(g_allocation_count.load(std::memory_order_relaxed) == 0U);
}

void test_hardware_timestamp_domain_provenance() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("hardware-domain");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.queue_size = 4U;
    config.history_size = 0U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;
    std::vector<com::EventHeader> received;
    auto consumer = channel.consumer(
        [&received](const com::EventHeader& header, const Pod&) { received.push_back(header); },
        [](const com::LossInfo&) {});
    auto producer = channel.producer();
    NX_CHECK(consumer.has_value() && producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }
    com::HardwareMetadata hw{};
    hw.native_ticks = 123456U;
    hw.domain_id = 7U;
    hw.domain_epoch = 5U;
    hw.has_ticks = true;
    const auto outcome = producer->publish(
        Pod{1U, 0U}, 0x42U, com::EventTime{123456U, com::TimestampDomain::Hardware}, hw);
    NX_CHECK(outcome.has_value());
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(received.size() == 1U);
    if (received.size() == 1U) {
        // @scenario com/event-system#Timestamp domains are distinguished
        const auto& header = received[0];
        NX_CHECK(header.has_hardware_timestamp());
        NX_CHECK(header.domain_id == 7U);
        NX_CHECK(header.domain_epoch == 5U);
        NX_CHECK(header.native_ticks == 123456U);
        NX_CHECK(!header.has_canonical_projection());
        NX_CHECK(header.timestamp_ns == 0U);
        NX_CHECK(header.ingest_timestamp_ns > 0U);
    }
}

void test_canonical_projection_optional() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("canonical-projection");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.queue_size = 4U;
    config.history_size = 0U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;
    std::vector<com::EventHeader> received;
    auto consumer = channel.consumer(
        [&received](const com::EventHeader& header, const Pod&) { received.push_back(header); },
        [](const com::LossInfo&) {});
    auto producer = channel.producer();
    NX_CHECK(consumer.has_value() && producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }
    com::HardwareMetadata marked{};
    marked.native_ticks = 500U;
    marked.domain_id = 7U;
    marked.domain_epoch = 5U;
    marked.canonical_ns = 777U;
    marked.has_canonical = true;
    marked.has_ticks = true;
    NX_CHECK(
        producer
            ->publish(Pod{1U, 0U}, 1U, com::EventTime{500U, com::TimestampDomain::Hardware}, marked)
            .has_value());
    com::HardwareMetadata unmarked{};
    unmarked.native_ticks = 600U;
    unmarked.domain_id = 7U;
    unmarked.domain_epoch = 5U;
    unmarked.canonical_ns = 999U;
    unmarked.has_canonical = false;
    unmarked.has_ticks = true;
    NX_CHECK(producer
                 ->publish(Pod{2U, 0U}, 2U, com::EventTime{600U, com::TimestampDomain::Hardware},
                           unmarked)
                 .has_value());
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(received.size() == 2U);
    if (received.size() == 2U) {
        // @scenario com/event-system#Canonical projection is optional
        NX_CHECK(received[0].has_canonical_projection());
        NX_CHECK(received[0].timestamp_ns == 777U);
        NX_CHECK(received[0].native_ticks == 500U);
        NX_CHECK(!received[1].has_canonical_projection());
        NX_CHECK(received[1].timestamp_ns == 0U);
        NX_CHECK(received[1].native_ticks == 600U);
    }
}

void test_application_code_travels_with_header() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("application-code");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 1U;
    config.max_publishers = 2U;
    config.queue_size = 4U;
    config.history_size = 0U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;
    std::vector<com::EventHeader> headers;
    auto consumer = channel.consumer(
        [&headers](const com::EventHeader& header, const Pod&) { headers.push_back(header); },
        [](const com::LossInfo&) {});
    auto stamped = channel.producer(std::string_view{"CN_LOOP_1"});
    auto unstamped = channel.producer();
    NX_CHECK(consumer.has_value() && stamped.has_value() && unstamped.has_value());
    if (!consumer.has_value() || !stamped.has_value() || !unstamped.has_value()) {
        return;
    }
    NX_CHECK(stamped->publish_now(Pod{1U, 0U}, 1U).has_value());
    NX_CHECK(unstamped->publish_now(Pod{2U, 0U}, 2U).has_value());
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(headers.size() == 2U);
    // @scenario com/event-system#Application code travels with the header
    bool found_stamped = false;
    bool found_unstamped = false;
    for (const auto& header : headers) {
        if (header.event_code == 1U) {
            NX_CHECK(header.app_id_text() == "CN_LOOP_1");
            found_stamped = true;
        }
        if (header.event_code == 2U) {
            NX_CHECK(header.app_id_text().empty());
            found_unstamped = true;
        }
    }
    NX_CHECK(found_stamped);
    NX_CHECK(found_unstamped);
}

void test_producer_stamps_application_code() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("producer-app-id");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 1U;
    config.queue_size = 4U;
    config.history_size = 0U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;
    std::vector<com::EventHeader> headers;
    auto consumer = channel.consumer(
        [&headers](const com::EventHeader& header, const Pod&) { headers.push_back(header); },
        [](const com::LossInfo&) {});
    auto producer = channel.producer(std::string_view{"LIDR"});
    NX_CHECK(consumer.has_value() && producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }
    NX_CHECK(producer->publish_now(Pod{1U, 0U}, 1U).has_value());
    NX_CHECK(producer->publish_now(Pod{2U, 0U}, 2U).has_value());
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(headers.size() == 2U);
    if (headers.size() == 2U) {
        // @scenario com/event-system#Producer stamps the application code
        NX_CHECK(headers[0].app_id_text() == "LIDR");
        NX_CHECK(headers[1].app_id_text() == "LIDR");
    }
}

void test_channel_limit_rejections() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto rejected = [&node](std::string_view suffix, const com::ChannelConfig& config) {
        auto name = make_name(suffix);
        if (!name.has_value()) {
            return false;
        }
        const auto created = com::EventChannel<Pod>::create(*node, *name, config);
        return !created.has_value() && created.error() == com::Error::InvalidArgument;
    };
    com::ChannelConfig zero_consumers{};
    zero_consumers.max_consumers = 0U;
    com::ChannelConfig high_consumers{};
    high_consumers.max_consumers = 17U;
    // @scenario com/event-system#Invalid limits are rejected
    NX_CHECK(rejected("invalid-consumers-zero", zero_consumers));
    NX_CHECK(rejected("invalid-consumers-high", high_consumers));

    com::ChannelConfig zero_publishers{};
    zero_publishers.max_publishers = 0U;
    com::ChannelConfig high_publishers{};
    high_publishers.max_publishers = 17U;
    // @scenario com/event-system#Invalid publisher limit is rejected
    NX_CHECK(rejected("invalid-publishers-zero", zero_publishers));
    NX_CHECK(rejected("invalid-publishers-high", high_publishers));

    com::ChannelConfig history_over_queue{};
    history_over_queue.queue_size = 4U;
    history_over_queue.history_size = 5U;
    // @scenario com/event-system#History cannot exceed the queue
    NX_CHECK(rejected("history-over-queue", history_over_queue));
}

void check_two_publisher_service(com::Node& node) {
    auto second_name = make_name("service-limits-16-2");
    NX_CHECK(second_name.has_value());
    if (!second_name.has_value()) {
        return;
    }
    com::ChannelConfig two_config{};
    two_config.max_consumers = 16U;
    two_config.max_publishers = 2U;
    two_config.queue_size = 8U;
    two_config.history_size = 0U;
    auto two_channel = com::EventChannel<Pod>::create(node, *second_name, two_config);
    NX_CHECK(two_channel.has_value());
    if (!two_channel.has_value()) {
        return;
    }
    auto rx = two_channel->producer(std::string_view{"CANRX"});
    auto tx = two_channel->producer(std::string_view{"CANTX"});
    std::size_t received = 0;
    auto consumer =
        two_channel->consumer([&received](const com::EventHeader&, const Pod&) { ++received; },
                              [](const com::LossInfo&) {});
    NX_CHECK(rx.has_value());
    if (!rx.has_value()) {
        return;
    }
    NX_CHECK(tx.has_value());
    if (!tx.has_value()) {
        return;
    }
    NX_CHECK(consumer.has_value());
    if (!consumer.has_value()) {
        return;
    }
    // @scenario com/event-system#Two publishers share one service
    auto two_created = com::raw_test_support::raw_node()
                           .service_builder(com::raw_test_support::raw_service_name(*second_name))
                           .publish_subscribe<Pod>()
                           .user_header<com::EventHeader>()
                           .open();
    NX_CHECK(two_created.has_value());
    if (two_created.has_value()) {
        const auto service = two_created->static_config();
        NX_CHECK(service.max_subscribers() == 16U);
        NX_CHECK(service.max_publishers() == 2U);
        NX_CHECK(service.max_nodes() == 18U);
    }
    NX_CHECK(rx->publish_now(Pod{1U, 0U}, 1U).has_value());
    NX_CHECK(tx->publish_now(Pod{2U, 0U}, 2U).has_value());
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(received == 2U);
}

void test_channel_service_limits() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("service-limits-16-1");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 16U;
    config.max_publishers = 1U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto producer = channel_result->producer();
    NX_CHECK(producer.has_value());
    if (!producer.has_value()) {
        return;
    }
    auto created = com::raw_test_support::raw_node()
                       .service_builder(com::raw_test_support::raw_service_name(*name))
                       .publish_subscribe<Pod>()
                       .user_header<com::EventHeader>()
                       .open();
    NX_CHECK(created.has_value());
    if (created.has_value()) {
        // @scenario com/event-system#Service limits follow the configuration
        const auto service = created->static_config();
        NX_CHECK(service.max_subscribers() == 16U);
        NX_CHECK(service.max_publishers() == 1U);
        NX_CHECK(service.max_nodes() == 17U);
        NX_CHECK(service.subscriber_max_buffer_size() == 512U);
        NX_CHECK(service.history_size() == 16U);
        NX_CHECK(service.has_safe_overflow());
    }
    check_two_publisher_service(*node);
}

void test_driver_preserves_raw_ticks() {
    nexigen::wire::can::CanMessage message{};
    message.hardware_timestamp_ns = 0x123456789ULL;
    message.frame_flags.bits = nexigen::wire::can::CanFrameFlags::has_hardware_timestamp;
    const auto time = nexigen::hw::can::event_time(message);
    const auto metadata = nexigen::hw::can::hardware_metadata(message);
    // @scenario com/event-system#Driver does not convert ticks
    NX_CHECK(time.ns == 0x123456789ULL);
    NX_CHECK(time.domain == com::TimestampDomain::Hardware);
    NX_CHECK(metadata.has_ticks);
    NX_CHECK(metadata.native_ticks == 0x123456789ULL);
}
