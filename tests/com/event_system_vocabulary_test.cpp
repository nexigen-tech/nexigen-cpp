#include "event_system_test_support.hpp"

#include <nexigen/com/pubsub/timestamp_domain.hpp>
void test_value_serialization() {
    // @scenario com/publish-subscribe#Options round-trip
    com::PublishSubscribeOptions ps{};
    ps.max_subscribers = 16;
    ps.max_publishers = 1;
    ps.max_nodes = 17;
    ps.subscriber_max_buffer_size = 512;
    ps.subscriber_buffer_size = 512;
    ps.history_size = 16;
    ps.subscriber_history_request = 3;
    ps.enable_safe_overflow = true;
    const nlohmann::json ps_json = ps;
    com::PublishSubscribeOptions ps_back{};
    com::from_json(ps_json, ps_back);
    NX_CHECK(ps_back.max_subscribers == 16U);
    NX_CHECK(ps_back.max_publishers == 1U);
    NX_CHECK(ps_back.max_nodes == 17U);
    NX_CHECK(ps_back.subscriber_max_buffer_size == 512U);
    NX_CHECK(ps_back.subscriber_buffer_size == 512U);
    NX_CHECK(ps_back.history_size == 16U);
    NX_CHECK(ps_back.subscriber_history_request == 3U);
    NX_CHECK(ps_back.enable_safe_overflow);
    NX_CHECK(std::format("{}", ps) == ps.to_string());

    com::EventOptions eo{};
    eo.max_listeners = 16;
    eo.max_notifiers = 1;
    eo.max_nodes = 17;
    const nlohmann::json eo_json = eo;
    com::EventOptions eo_back{};
    com::from_json(eo_json, eo_back);
    NX_CHECK(eo_back.max_listeners == 16U);
    NX_CHECK(eo_back.max_notifiers == 1U);
    NX_CHECK(eo_back.max_nodes == 17U);
    NX_CHECK(std::format("{}", eo) == eo.to_string());

    // @scenario com/publish-subscribe#Hostile JSON is rejected safely
    com::PublishSubscribeOptions ps_untouched = ps;
    com::from_json(nlohmann::json{42}, ps_untouched);
    NX_CHECK(ps_untouched.to_string() == ps.to_string());
    com::from_json(nlohmann::json{{"max_subscribers", "many"}, {"max_publishers", 1.5}},
                   ps_untouched);
    NX_CHECK(ps_untouched.to_string() == ps.to_string());

    com::EventOptions eo_untouched = eo;
    com::from_json(nlohmann::json::array(), eo_untouched);
    NX_CHECK(eo_untouched.to_string() == eo.to_string());
    com::from_json(nlohmann::json{{"max_listeners", false}, {"max_notifiers", -1}}, eo_untouched);
    NX_CHECK(eo_untouched.to_string() == eo.to_string());

    // @scenario com/event-system#Value structs serialize
    com::ChannelConfig config{};
    NX_CHECK(config.validate().has_value());
    NX_CHECK(config.max_consumers == 16U);
    NX_CHECK(config.max_publishers == 1U);
    NX_CHECK(config.queue_size == 512U);
    NX_CHECK(config.history_size == 16U);
    const auto ps_options = config.publish_subscribe_options();
    NX_CHECK(ps_options.max_subscribers == 16U);
    NX_CHECK(ps_options.max_publishers == 1U);
    NX_CHECK(ps_options.max_nodes == 17U);
    NX_CHECK(ps_options.enable_safe_overflow);
    auto two_publishers = config;
    two_publishers.max_publishers = 2U;
    const auto two_options = two_publishers.publish_subscribe_options();
    NX_CHECK(two_options.max_publishers == 2U);
    NX_CHECK(two_options.max_nodes == 18U);
    NX_CHECK(two_publishers.event_options().max_notifiers == 2U);
    const auto event_options = config.event_options();
    NX_CHECK(event_options.max_listeners == 16U);
    NX_CHECK(event_options.max_notifiers == 1U);
    NX_CHECK(event_options.max_nodes == 17U);
    const nlohmann::json config_json = config;
    com::ChannelConfig config_back{};
    com::from_json(config_json, config_back);
    NX_CHECK(config_back.max_consumers == 16U);
    NX_CHECK(config_back.default_timestamp_domain == com::TimestampDomain::MonotonicRaw);
    NX_CHECK(std::format("{}", config) == config.to_string());

    com::EventTime time{123U, com::TimestampDomain::Hardware};
    const nlohmann::json time_json = time;
    com::EventTime time_back{};
    com::from_json(time_json, time_back);
    NX_CHECK(time_back.ns == 123U);
    NX_CHECK(time_back.domain == com::TimestampDomain::Hardware);
    NX_CHECK(std::format("{}", time) == time.to_string());

    com::HardwareMetadata hw{};
    hw.sequence = 7U;
    hw.native_ticks = 900U;
    hw.event_code = 42U;
    hw.has_sequence = true;
    hw.has_ticks = true;
    hw.has_event_code = true;
    const nlohmann::json hw_json = hw;
    com::HardwareMetadata hw_back{};
    com::from_json(hw_json, hw_back);
    NX_CHECK(hw_back.sequence == 7U);
    NX_CHECK(hw_back.native_ticks == 900U);
    NX_CHECK(hw_back.event_code == 42U);
    NX_CHECK(hw_back.has_sequence && hw_back.has_ticks && hw_back.has_event_code);
    NX_CHECK(std::format("{}", hw) == hw.to_string());

    com::LossInfo loss{};
    loss.reason = com::LossReason::TransportGap;
    loss.expected_sequence = 4U;
    loss.actual_sequence = 9U;
    loss.lost_count = 5U;
    loss.actual_timestamp_domain = com::TimestampDomain::Hardware;
    const nlohmann::json loss_json = loss;
    com::LossInfo loss_back{};
    com::from_json(loss_json, loss_back);
    NX_CHECK(loss_back.reason == com::LossReason::TransportGap);
    NX_CHECK(loss_back.lost_count == 5U);
    NX_CHECK(loss_back.actual_timestamp_domain == com::TimestampDomain::Hardware);
    NX_CHECK(std::format("{}", loss) == loss.to_string());

    com::EventConsumerStats cs{};
    cs.received = 3U;
    cs.transport_lost = 2U;
    cs.restarts = 1U;
    cs.has_received = true;
    const nlohmann::json cs_json = cs;
    com::EventConsumerStats cs_back{};
    com::from_json(cs_json, cs_back);
    NX_CHECK(cs_back.received == 3U);
    NX_CHECK(cs_back.transport_lost == 2U);
    NX_CHECK(cs_back.has_received);
    NX_CHECK(std::format("{}", cs) == cs.to_string());

    com::EventProducerStats ps_stats{};
    ps_stats.published = 4U;
    ps_stats.send_failures = 1U;
    ps_stats.notify_failures = 2U;
    ps_stats.last_notify_error = com::Error::ConnectionFailure;
    ps_stats.current_sequence = 4U;
    ps_stats.current_epoch = 99U;
    const nlohmann::json producer_json = ps_stats;
    com::EventProducerStats producer_back{};
    com::from_json(producer_json, producer_back);
    NX_CHECK(producer_back.published == 4U);
    NX_CHECK(producer_back.notify_failures == 2U);
    NX_CHECK(producer_back.last_notify_error == com::Error::ConnectionFailure);
    NX_CHECK(std::format("{}", ps_stats) == ps_stats.to_string());

    NX_CHECK(com::EmptyPayload{}.to_string() == "EmptyPayload()");
    NX_CHECK(std::format("{}", com::EmptyPayload{}) == "EmptyPayload()");

    com::EventHeader header{};
    header.sequence_id = 11U;
    header.timestamp_ns = 22U;
    header.producer_epoch = 33U;
    header.ingest_timestamp_ns = 44U;
    header.hardware_sequence = 55U;
    header.native_ticks = 66U;
    header.domain_id = 7U;
    header.domain_epoch = 9U;
    header.event_code = 77U;
    header.hardware_event_code = 88U;
    std::memcpy(header.app_id, "LIDR", 4U);
    header.flags = com::EventHeader::has_canonical_projection_bit |
                   com::EventHeader::has_payload_bit | com::EventHeader::has_hardware_sequence_bit |
                   com::EventHeader::has_hardware_timestamp_bit |
                   com::EventHeader::has_hardware_event_code_bit;
    const nlohmann::json header_json = header;
    com::EventHeader header_back{};
    com::from_json(header_json, header_back);
    NX_CHECK(header_back.sequence_id == 11U);
    NX_CHECK(header_back.domain_id == 7U);
    NX_CHECK(header_back.domain_epoch == 9U);
    NX_CHECK(header_back.native_ticks == 66U);
    NX_CHECK(header_back.has_payload());
    NX_CHECK(header_back.has_hardware_sequence());
    NX_CHECK(header_back.has_hardware_timestamp());
    NX_CHECK(header_back.has_hardware_event_code());
    NX_CHECK(header_back.app_id_text() == "LIDR");
    NX_CHECK(std::format("{}", header) == header.to_string());

    com::EventHeader full{};
    std::memcpy(full.app_id, "ABCDEFGHIJKLMNOP", 16U);
    nlohmann::json full_json;
    com::to_json(full_json, full);
    com::EventHeader full_back{};
    com::from_json(full_json, full_back);
    NX_CHECK(full_back.app_id_text() == "ABCDEFGHIJKLMNOP");

    NX_CHECK(com::to_string(com::TimestampDomain::Hardware) == "Hardware");
    NX_CHECK(com::to_string(com::LossReason::UnexpectedSequenceReset) == "UnexpectedSequenceReset");
    NX_CHECK(com::to_string(com::PublishOutcome::NotifyFailed) == "NotifyFailed");
    NX_CHECK(com::to_string(com::WaitOutcome::WokenUp) == "WokenUp");
    com::PublishOutcome po{};
    NX_CHECK(com::from_string("Notified", po) && po == com::PublishOutcome::Notified);
    com::WaitOutcome wo{};
    NX_CHECK(com::from_string("Timeout", wo) && wo == com::WaitOutcome::Timeout);
    NX_CHECK(std::format("{}", com::LossReason::Duplicate) == "Duplicate");
}

template <class E, std::size_t N> void check_enum_roundtrip(const std::array<E, N>& values) {
    for (const E value : values) {
        const std::string name{com::to_string(value)};
        E parsed{};
        NX_CHECK(com::from_string(name, parsed));
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == name);

        const nlohmann::json encoded = value;
        NX_CHECK(encoded.is_string());
        if (encoded.is_string()) {
            NX_CHECK(encoded.get<std::string>() == name);
        }
        E decoded{};
        com::from_json(encoded, decoded);
        NX_CHECK(decoded == value);

        E untouched = value;
        com::from_json(nlohmann::json{42}, untouched);
        NX_CHECK(untouched == value);
        com::from_json(nlohmann::json{"Nope"}, untouched);
        NX_CHECK(untouched == value);
    }
}

// @scenario com/event-system#Enums round-trip
void test_enum_roundtrip_table() {
    check_enum_roundtrip<com::TimestampDomain>(
        std::array{com::TimestampDomain::Unknown, com::TimestampDomain::MonotonicRaw,
                   com::TimestampDomain::Monotonic, com::TimestampDomain::Realtime,
                   com::TimestampDomain::Hardware});
    check_enum_roundtrip<com::LossReason>(
        std::array{com::LossReason::TransportGap, com::LossReason::ProducerRestart,
                   com::LossReason::Duplicate, com::LossReason::UnexpectedSequenceReset});
    check_enum_roundtrip<com::PublishOutcome>(
        std::array{com::PublishOutcome::Notified, com::PublishOutcome::NotifyFailed});
    check_enum_roundtrip<com::WaitOutcome>(
        std::array{com::WaitOutcome::Events, com::WaitOutcome::Timeout, com::WaitOutcome::WokenUp});
}

void test_sequence_tracker() {
    com::detail::EventSequenceTracker tracker{};
    com::EventHeader header{};
    header.producer_epoch = 1U;

    header.sequence_id = 5U;
    // @scenario com/event-system#First sample establishes the baseline
    auto observation = tracker.observe(header);
    NX_CHECK(!observation.has_loss);
    NX_CHECK(observation.deliver);
    NX_CHECK(tracker.stats().first_sequence == 5U);
    NX_CHECK(tracker.stats().history_skipped == 5U);

    header.sequence_id = 6U;
    observation = tracker.observe(header);
    NX_CHECK(!observation.has_loss);
    NX_CHECK(observation.deliver);

    header.sequence_id = 9U;
    observation = tracker.observe(header);
    NX_CHECK(observation.has_loss);
    NX_CHECK(observation.reason == com::LossReason::TransportGap);
    NX_CHECK(observation.lost_count == 2U);
    NX_CHECK(tracker.stats().transport_lost == 2U);

    header.sequence_id = 7U;
    // @scenario com/event-system#Duplicate is dropped
    observation = tracker.observe(header);
    NX_CHECK(observation.has_loss);
    NX_CHECK(observation.reason == com::LossReason::Duplicate);
    NX_CHECK(!observation.deliver);
    NX_CHECK(tracker.stats().duplicates == 1U);
    header.sequence_id = 10U;
    observation = tracker.observe(header);
    NX_CHECK(!observation.has_loss);
    NX_CHECK(observation.deliver);

    header.sequence_id = 0U;
    header.producer_epoch = 2U;
    // @scenario com/event-system#Producer restart is reported
    observation = tracker.observe(header);
    NX_CHECK(observation.has_loss);
    NX_CHECK(observation.reason == com::LossReason::ProducerRestart);
    NX_CHECK(observation.old_epoch == 1U);
    NX_CHECK(observation.new_epoch == 2U);
    NX_CHECK(observation.lost_count == 0U);
    NX_CHECK(observation.deliver);
    NX_CHECK(tracker.stats().restarts == 1U);

    com::detail::EventSequenceTracker reset_tracker{};
    com::EventHeader reset{};
    reset.producer_epoch = 7U;
    reset.sequence_id = 5U;
    static_cast<void>(reset_tracker.observe(reset));
    reset.sequence_id = 0U;
    // @scenario com/event-system#Unexpected sequence reset is recovered
    observation = reset_tracker.observe(reset);
    NX_CHECK(observation.has_loss);
    NX_CHECK(observation.reason == com::LossReason::UnexpectedSequenceReset);
    NX_CHECK(observation.deliver);
    NX_CHECK(reset_tracker.stats().unexpected_resets == 1U);
    reset.sequence_id = 1U;
    observation = reset_tracker.observe(reset);
    NX_CHECK(!observation.has_loss);
    NX_CHECK(observation.deliver);
    NX_CHECK(reset_tracker.stats().received == 3U);
}

void test_multi_publisher_sequence_tracker() {
    com::detail::EventSequenceTracker tracker{2U};
    com::EventHeader rx{};
    rx.producer_epoch = 11U;
    std::memcpy(rx.app_id, "CANRX", 5U);
    com::EventHeader tx{};
    tx.producer_epoch = 22U;
    std::memcpy(tx.app_id, "CANTX", 5U);

    auto observation = tracker.observe(rx);
    NX_CHECK(!observation.has_loss);
    observation = tracker.observe(tx);
    NX_CHECK(!observation.has_loss);
    rx.sequence_id = 1U;
    observation = tracker.observe(rx);
    NX_CHECK(!observation.has_loss);
    tx.sequence_id = 1U;
    observation = tracker.observe(tx);
    NX_CHECK(!observation.has_loss);
    NX_CHECK(tracker.stats().restarts == 0U);
    NX_CHECK(tracker.stats().received == 4U);

    rx.sequence_id = 3U;
    observation = tracker.observe(rx);
    NX_CHECK(observation.has_loss);
    NX_CHECK(observation.reason == com::LossReason::TransportGap);
    NX_CHECK(observation.lost_count == 1U);
    NX_CHECK(observation.expected_sequence == 2U);
    NX_CHECK(tracker.stats().transport_lost == 1U);

    tx.producer_epoch = 23U;
    tx.sequence_id = 0U;
    observation = tracker.observe(tx);
    NX_CHECK(observation.has_loss);
    NX_CHECK(observation.reason == com::LossReason::ProducerRestart);
    NX_CHECK(observation.old_epoch == 22U);
    NX_CHECK(observation.new_epoch == 23U);
    NX_CHECK(tracker.stats().restarts == 1U);
}

void test_consumer_stats_reflect_every_outcome() {
    com::detail::EventSequenceTracker tracker{};
    com::EventHeader header{};
    header.producer_epoch = 1U;

    header.sequence_id = 5U;
    static_cast<void>(tracker.observe(header));
    header.sequence_id = 8U;
    static_cast<void>(tracker.observe(header));
    header.sequence_id = 7U;
    static_cast<void>(tracker.observe(header));
    header.sequence_id = 0U;
    static_cast<void>(tracker.observe(header));
    header.producer_epoch = 2U;
    header.sequence_id = 0U;
    static_cast<void>(tracker.observe(header));

    // @scenario com/event-system#Statistics reflect every outcome
    const auto& stats = tracker.stats();
    NX_CHECK(stats.received == 4U);
    NX_CHECK(stats.transport_lost == 2U);
    NX_CHECK(stats.duplicates == 1U);
    NX_CHECK(stats.unexpected_resets == 1U);
    NX_CHECK(stats.restarts == 1U);
    NX_CHECK(stats.first_sequence == 5U);
    NX_CHECK(stats.last_sequence == 0U);
    NX_CHECK(stats.history_skipped == 5U);
    NX_CHECK(stats.current_epoch == 2U);
    NX_CHECK(stats.has_received);
}

void test_runtime_object_diagnostics() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("runtime-diagnostics");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 1U;
    config.queue_size = 4U;
    config.history_size = 0U;
    auto channel = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    auto consumer =
        channel->consumer([](const com::EventHeader&, const Pod&) {}, [](const com::LossInfo&) {});
    auto producer = channel->producer();
    NX_CHECK(consumer.has_value() && producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }
    com::EventConsumerSet<1> set{*node};
    NX_CHECK(static_cast<bool>(set));
    if (!set) {
        return;
    }

    // @scenario com/event-system#Runtime objects render diagnostics
    NX_CHECK(std::format("{}", *channel) == channel->to_string());
    NX_CHECK(std::format("{}", *producer) == producer->to_string());
    NX_CHECK(std::format("{}", *consumer) == consumer->to_string());
    NX_CHECK(std::format("{}", set) == set.to_string());
}
