#include "com_failures_test_support.hpp"

void test_wave1_event_header_and_values() {
    com::EventHeader normal{};
    std::memcpy(normal.app_id, "APP", 3U);
    NX_CHECK(normal.app_id_text() == "APP");
    NX_CHECK(normal.app_id_text().size() == 3U);

    com::EventHeader adjacent[2]{};
    std::memset(adjacent[0].app_id, 'A', sizeof(adjacent[0].app_id));
    adjacent[1].sequence_id = 0x41ULL;
    NX_CHECK(adjacent[0].app_id_text().size() == sizeof(adjacent[0].app_id));

    com::EventHeader flags{};
    NX_CHECK(!flags.has_payload());
    NX_CHECK(!flags.has_hardware_sequence());
    NX_CHECK(!flags.has_native_ticks());
    NX_CHECK(!flags.has_hardware_timestamp());
    NX_CHECK(!flags.has_canonical_projection());
    NX_CHECK(!flags.has_hardware_event_code());
    flags.flags = com::EventHeader::has_payload_bit;
    NX_CHECK(flags.has_payload());
    flags.flags = com::EventHeader::has_hardware_sequence_bit;
    NX_CHECK(flags.has_hardware_sequence());
    flags.flags = com::EventHeader::has_hardware_timestamp_bit;
    NX_CHECK(flags.has_native_ticks());
    NX_CHECK(flags.has_hardware_timestamp());
    flags.flags = com::EventHeader::has_canonical_projection_bit;
    NX_CHECK(flags.has_canonical_projection());
    flags.flags = com::EventHeader::has_hardware_event_code_bit;
    NX_CHECK(flags.has_hardware_event_code());

    com::EventHeader header{};
    com::from_json(nlohmann::json{{"timestamp_domain", "Hardware"}}, header);
    NX_CHECK(header.domain_id == 1U);
    header.domain_id = 7U;
    com::from_json(nlohmann::json{{"timestamp_domain", "Hardware"}}, header);
    NX_CHECK(header.domain_id == 7U);
    struct HeaderWithSentinel {
        com::EventHeader header;
        std::uint64_t sentinel;
    };
    HeaderWithSentinel guarded{};
    guarded.sentinel = 0x1122334455667788ULL;
    com::from_json(nlohmann::json{{"app_id", "0123456789abcdefXYZ"}}, guarded.header);
    NX_CHECK(guarded.header.app_id_text() == "0123456789abcdef");
    NX_CHECK(guarded.sentinel == 0x1122334455667788ULL);

    com::HardwareMetadata metadata{};
    com::from_json(nlohmann::json{{"has_timestamp", true}, {"timestamp_ns", 0ULL}}, metadata);
    NX_CHECK(!metadata.has_ticks);
    com::from_json(nlohmann::json{{"has_timestamp", true}, {"timestamp_ns", 5ULL}}, metadata);
    NX_CHECK(metadata.has_ticks);

    com::ChannelConfig config{};
    NX_CHECK(config.validate().has_value());
    config.max_consumers = com::ChannelConfig::max_supported_consumers;
    config.max_publishers = com::ChannelConfig::max_supported_consumers;
    config.queue_size = 4U;
    config.history_size = 4U;
    NX_CHECK(config.validate().has_value());
    config.history_size = 5U;
    NX_CHECK(!config.validate().has_value());
    config.history_size = 0U;
    config.max_consumers = com::ChannelConfig::max_supported_consumers + 1U;
    NX_CHECK(!config.validate().has_value());
    config.max_consumers = 1U;
    config.max_publishers = com::ChannelConfig::max_supported_consumers + 1U;
    NX_CHECK(!config.validate().has_value());
    config.max_consumers = 3U;
    config.max_publishers = 2U;
    config.queue_size = 4U;
    config.history_size = 1U;
    const auto ps_options = config.publish_subscribe_options();
    NX_CHECK(ps_options.max_nodes == 5U);
    const auto ev_options = config.event_options();
    NX_CHECK(ev_options.max_nodes == 5U);
}

com::EventHeader wave1_event_header(const char* app, std::uint64_t epoch, std::uint64_t sequence) {
    com::EventHeader header{};
    const std::size_t length = std::min<std::size_t>(std::strlen(app), sizeof(header.app_id));
    std::memcpy(header.app_id, app, length);
    header.producer_epoch = epoch;
    header.sequence_id = sequence;
    return header;
}

void wave1_tracker_single_basic() {
    com::detail::EventSequenceTracker single{};
    const auto first = single.observe(wave1_event_header("APP", 7U, 5U));
    NX_CHECK(!first.has_loss);
    NX_CHECK(first.deliver);
    NX_CHECK(single.stats().has_received);
    NX_CHECK(single.stats().received == 1U);
    NX_CHECK(single.stats().first_sequence == 5U);
    NX_CHECK(single.stats().history_skipped == 5U);
    NX_CHECK(single.stats().last_sequence == 5U);
    const auto next = single.observe(wave1_event_header("APP", 7U, 6U));
    NX_CHECK(!next.has_loss);
    NX_CHECK(next.deliver);
    NX_CHECK(single.stats().received == 2U);
    const auto gap = single.observe(wave1_event_header("APP", 7U, 9U));
    NX_CHECK(gap.has_loss);
    NX_CHECK(gap.deliver);
    NX_CHECK(gap.reason == com::LossReason::TransportGap);
    NX_CHECK(gap.lost_count == 2U);
    NX_CHECK(gap.expected_sequence == 7U);
    NX_CHECK(single.stats().transport_lost == 2U);
    const auto after_gap = single.observe(wave1_event_header("APP", 7U, 10U));
    NX_CHECK(!after_gap.has_loss);
    NX_CHECK(after_gap.deliver);
    const auto duplicate = single.observe(wave1_event_header("APP", 7U, 9U));
    NX_CHECK(duplicate.has_loss);
    NX_CHECK(!duplicate.deliver);
    NX_CHECK(duplicate.reason == com::LossReason::Duplicate);
    NX_CHECK(single.stats().duplicates == 1U);
    NX_CHECK(single.stats().received == 4U);

    const auto restart = single.observe(wave1_event_header("APP", 8U, 20U));
    NX_CHECK(restart.has_loss);
    NX_CHECK(restart.deliver);
    NX_CHECK(restart.reason == com::LossReason::ProducerRestart);
    NX_CHECK(restart.old_epoch == 7U);
    NX_CHECK(restart.new_epoch == 8U);
    NX_CHECK(single.stats().restarts == 1U);
    const auto after_restart = single.observe(wave1_event_header("APP", 8U, 21U));
    NX_CHECK(!after_restart.has_loss);
    NX_CHECK(after_restart.deliver);
    const auto reset = single.observe(wave1_event_header("APP", 8U, 0U));
    NX_CHECK(reset.has_loss);
    NX_CHECK(reset.deliver);
    NX_CHECK(reset.reason == com::LossReason::UnexpectedSequenceReset);
    NX_CHECK(single.stats().unexpected_resets == 1U);
    const auto after_reset = single.observe(wave1_event_header("APP", 8U, 1U));
    NX_CHECK(!after_reset.has_loss);
    NX_CHECK(after_reset.deliver);
}

void wave1_tracker_single_edges() {
    com::detail::EventSequenceTracker zero{};
    NX_CHECK(!zero.observe(wave1_event_header("Z", 1U, 0U)).has_loss);
    const auto zero_duplicate = zero.observe(wave1_event_header("Z", 1U, 0U));
    NX_CHECK(zero_duplicate.has_loss);
    NX_CHECK(!zero_duplicate.deliver);
    NX_CHECK(zero_duplicate.reason == com::LossReason::Duplicate);
    NX_CHECK(zero.stats().duplicates == 1U);
    NX_CHECK(zero.stats().unexpected_resets == 0U);

    com::detail::EventSequenceTracker single_other{};
    static_cast<void>(single_other.observe(wave1_event_header("AAA", 3U, 5U)));
    const auto other_app = single_other.observe(wave1_event_header("BBB", 3U, 9U));
    NX_CHECK(other_app.has_loss);
    NX_CHECK(other_app.reason == com::LossReason::TransportGap);
    NX_CHECK(other_app.lost_count == 3U);
}

void wave1_tracker_multi() {
    com::detail::EventSequenceTracker multi{2U};
    static_cast<void>(multi.observe(wave1_event_header("A", 1U, 1U)));
    static_cast<void>(multi.observe(wave1_event_header("B", 2U, 10U)));
    const auto b_next = multi.observe(wave1_event_header("B", 2U, 11U));
    NX_CHECK(!b_next.has_loss);
    NX_CHECK(b_next.deliver);
    NX_CHECK(b_next.expected_sequence == 11U);
    const auto a_next = multi.observe(wave1_event_header("A", 1U, 2U));
    NX_CHECK(!a_next.has_loss);
    NX_CHECK(a_next.deliver);
    NX_CHECK(a_next.expected_sequence == 2U);
    const auto c_first = multi.observe(wave1_event_header("C", 3U, 50U));
    NX_CHECK(!c_first.has_loss);
    NX_CHECK(c_first.deliver);
    const auto b_again = multi.observe(wave1_event_header("B", 2U, 12U));
    NX_CHECK(!b_again.has_loss);
    NX_CHECK(b_again.deliver);
    NX_CHECK(b_again.expected_sequence == 12U);

    com::detail::EventSequenceTracker multi2{2U};
    static_cast<void>(multi2.observe(wave1_event_header("A", 1U, 1U)));
    const auto b_first = multi2.observe(wave1_event_header("B", 1U, 1U));
    NX_CHECK(!b_first.has_loss);
    NX_CHECK(b_first.deliver);
    NX_CHECK(b_first.expected_sequence == 0U);
}

void test_wave1_event_sequence_tracker() {
    wave1_tracker_single_basic();
    wave1_tracker_single_edges();
    wave1_tracker_multi();
}

template <class Consumer>
bool wave1_pump(Consumer& consumer, const int& events, const int& losses, int expected_total) {
    for (int attempt = 0; attempt < 2'000'000; ++attempt) {
        if (events + losses >= expected_total) {
            return true;
        }
        const auto drained = consumer.drain();
        if (!drained.has_value()) {
            return false;
        }
        std::this_thread::yield();
    }
    return events + losses >= expected_total;
}

bool wave1_send_event(com::Publisher<PodPayload, com::EventHeader>& publisher,
                      std::uint64_t sequence, std::uint64_t epoch, std::uint16_t domain_id,
                      int value) {
    com::EventHeader header{};
    header.sequence_id = sequence;
    header.producer_epoch = epoch;
    header.domain_id = domain_id;
    header.timestamp_ns = sequence * 10U;
    return publisher.send_copy(PodPayload{value, 0, 0.0}, header).has_value();
}

void wave1_event_consumer_metrics(com::Node& node) {
    const auto name = com::ServiceName::create("Nexigen/Test/Wave1/EventConsumerEdges");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.max_publishers = 1U;
    config.queue_size = 8U;
    config.history_size = 0U;
    auto channel = com::EventChannel<PodPayload>::create(node, *name, config);
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    auto publisher = com::Publisher<PodPayload, com::EventHeader>::create(
        node, *name, config.publish_subscribe_options());
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    Wave1EventMeter meter{};
    int events = 0;
    int losses = 0;
    com::LossInfo last_loss{};
    com::EventHeader last_header{};
    auto consumer = channel->consumer(
        [&](const com::EventHeader& header, const PodPayload&) {
            ++events;
            last_header = header;
        },
        [&](const com::LossInfo& info) {
            ++losses;
            last_loss = info;
        },
        meter);
    NX_CHECK(consumer.has_value());
    if (!consumer.has_value()) {
        return;
    }

    NX_CHECK(wave1_send_event(*publisher, 0U, 1U, 0U, 1));
    NX_CHECK(wave1_pump(*consumer, events, losses, 1));
    NX_CHECK(events == 1);
    NX_CHECK(losses == 0);
    NX_CHECK(last_header.sequence_id == 0U);
    NX_CHECK(meter.received.value == 1U);
    NX_CHECK(meter.received.calls == 1U);
    NX_CHECK(meter.lost.value == 0U);
    NX_CHECK(meter.lost.calls == 0U);

    NX_CHECK(wave1_send_event(*publisher, 3U, 1U, 0U, 2));
    NX_CHECK(wave1_pump(*consumer, events, losses, 3));
    NX_CHECK(events == 2);
    NX_CHECK(losses == 1);
    NX_CHECK(last_loss.reason == com::LossReason::TransportGap);
    NX_CHECK(last_loss.expected_sequence == 1U);
    NX_CHECK(last_loss.actual_sequence == 3U);
    NX_CHECK(last_loss.lost_count == 2U);
    NX_CHECK(last_loss.actual_timestamp_domain == com::TimestampDomain::MonotonicRaw);
    NX_CHECK(meter.lost.value == 2U);
    NX_CHECK(meter.lost.calls == 1U);

    NX_CHECK(wave1_send_event(*publisher, 3U, 1U, 1U, 3));
    NX_CHECK(wave1_pump(*consumer, events, losses, 4));
    NX_CHECK(events == 2);
    NX_CHECK(losses == 2);
    NX_CHECK(last_loss.reason == com::LossReason::Duplicate);
    NX_CHECK(last_loss.lost_count == 0U);
    NX_CHECK(last_loss.actual_timestamp_domain == com::TimestampDomain::Hardware);
    NX_CHECK(meter.duplicates.value == 1U);
    NX_CHECK(meter.duplicates.calls == 1U);
    NX_CHECK(meter.lost.value == 2U);
    NX_CHECK(meter.lost.calls == 1U);

    NX_CHECK(wave1_send_event(*publisher, 4U, 1U, 0U, 4));
    NX_CHECK(wave1_pump(*consumer, events, losses, 5));
    NX_CHECK(events == 3);
    NX_CHECK(losses == 2);
    NX_CHECK(meter.received.value == 3U);
    NX_CHECK(meter.received.calls == 3U);

    NX_CHECK(wave1_send_event(*publisher, 8U, 1U, 5U, 5));
    NX_CHECK(wave1_pump(*consumer, events, losses, 7));
    NX_CHECK(events == 4);
    NX_CHECK(losses == 3);
    NX_CHECK(meter.received.value == 4U);
    NX_CHECK(meter.received.calls == 4U);
    NX_CHECK(last_loss.reason == com::LossReason::TransportGap);
    NX_CHECK(last_loss.lost_count == 3U);
    NX_CHECK(last_loss.actual_timestamp_domain == com::TimestampDomain::Hardware);
}

void wave1_event_producer_meter(com::Node& node) {
    const auto name = com::ServiceName::create("Nexigen/Test/Wave1/EventProducerEdges");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.max_publishers = 1U;
    config.queue_size = 8U;
    config.history_size = 0U;
    auto channel = com::EventChannel<PodPayload>::create(node, *name, config);
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    Wave1EventMeter meter{};
    auto producer = channel->producer(meter, std::string_view("AB"));
    NX_CHECK(producer.has_value());
    NX_CHECK(meter.create_calls == 2U);
}

void wave1_event_time_helpers() {
    timespec before{};
    timespec after{};
    NX_CHECK(::clock_gettime(CLOCK_MONOTONIC_RAW, &before) == 0);
    const auto now_ns = com::detail::event_now_ns();
    NX_CHECK(::clock_gettime(CLOCK_MONOTONIC_RAW, &after) == 0);
    NX_CHECK(now_ns.has_value());
    if (now_ns.has_value()) {
        const auto as_ns = [](const timespec& ts) {
            return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
                   static_cast<std::uint64_t>(ts.tv_nsec);
        };
        NX_CHECK(*now_ns >= as_ns(before) - 1'000'000ULL);
        NX_CHECK(*now_ns <= as_ns(after) + 1'000'000ULL);
    }
    const std::uint64_t epoch_one = com::detail::make_event_epoch();
    const std::uint64_t epoch_two = com::detail::make_event_epoch();
    NX_CHECK(epoch_one != 0U);
    NX_CHECK(epoch_two != 0U);
    NX_CHECK(epoch_one != epoch_two);
    const std::uint64_t set_one = com::detail::next_event_set_id();
    const std::uint64_t set_two = com::detail::next_event_set_id();
    NX_CHECK(set_two == set_one + 1U);
}

void test_wave1_event_channel_and_time_source() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (node.has_value()) {
        wave1_event_consumer_metrics(*node);
        wave1_event_producer_meter(*node);
    }
    wave1_event_time_helpers();
}

struct Wave1E2ePod {
    std::uint64_t sequence{0};
    std::int32_t value{0};
};
struct Wave1E2eCommand {
    std::uint32_t id{0};
};
struct Wave1E2eAck {
    std::uint32_t value{0};
};
static_assert(com::concepts::Message<Wave1E2ePod>);
static_assert(com::concepts::Message<Wave1E2eCommand>);
static_assert(com::concepts::Message<Wave1E2eAck>);

void wave1_e2e_pending_counter(com::Node& node, const com::E2eConfig& config) {
    const auto name = com::ServiceName::create("Nexigen/Test/Wave1/E2ePendingCounter");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto publisher = com::E2ePublisher<Wave1E2ePod>::create(node, *name, config);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    auto pending = publisher->loan();
    NX_CHECK(pending.has_value());
    if (!pending.has_value()) {
        return;
    }
    pending->payload().sequence = 1U;
    NX_CHECK(pending->send().has_value());
    NX_CHECK(publisher->to_string().find("next_counter=2") != std::string::npos);
}

void wave1_e2e_server_counter(com::Node& node, const com::E2eConfig& config) {
    const auto name = com::ServiceName::create("Nexigen/Test/Wave1/E2eServerCounter");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto server = com::E2eServer<Wave1E2eCommand, Wave1E2eAck>::create(node, *name, config);
    NX_CHECK(server.has_value());
    if (!server.has_value()) {
        return;
    }
    com::E2eMessage<Wave1E2eCommand> request{};
    request.payload.id = 5U;
    com::e2e::seal_message(request, config.profile, config.data_id, 1U);
    const auto answer_one =
        server->handle(request, [](const Wave1E2eCommand&, com::E2eStatus, const com::E2eState&) {
            return Wave1E2eAck{1U};
        });
    NX_CHECK(answer_one.header.counter == 1U);
    com::E2eMessage<Wave1E2eCommand> request_two{};
    request_two.payload.id = 6U;
    com::e2e::seal_message(request_two, config.profile, config.data_id, 2U);
    const auto answer_two =
        server->handle(request_two, [](const Wave1E2eCommand&, com::E2eStatus,
                                       const com::E2eState&) { return Wave1E2eAck{2U}; });
    NX_CHECK(answer_two.header.counter == 2U);
}

void wave1_e2e_server_worker(com::E2eServer<Wave1E2eCommand, Wave1E2eAck>& server,
                             std::atomic<bool>& done, std::atomic<int>& served) {
    while (!done.load(std::memory_order_acquire) && served.load(std::memory_order_relaxed) < 2) {
        const auto status = server.serve_once(
            [&](const Wave1E2eCommand& request, com::E2eStatus check, const com::E2eState&) {
                served.fetch_add(check == com::E2eStatus::Ok ? 1 : 0, std::memory_order_relaxed);
                Wave1E2eAck ack{};
                ack.value = request.id + (check == com::E2eStatus::Ok ? 1U : 100U);
                return ack;
            });
        if (!status.has_value()) {
            break;
        }
        std::this_thread::yield();
    }
}

void wave1_e2e_client_counter(com::Node& node, const com::E2eConfig& config) {
    const auto name = com::ServiceName::create("Nexigen/Test/Wave1/E2eClientCounter");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto client = com::E2eClient<Wave1E2eCommand, Wave1E2eAck>::create(node, *name, config);
    auto server = com::E2eServer<Wave1E2eCommand, Wave1E2eAck>::create(node, *name, config);
    NX_CHECK(client.has_value());
    NX_CHECK(server.has_value());
    if (!client.has_value() || !server.has_value()) {
        return;
    }
    std::atomic<bool> done{false};
    std::atomic<int> served{0};
    std::thread server_thread([&]() { wave1_e2e_server_worker(*server, done, served); });
    const auto first = client->call(Wave1E2eCommand{10U}, std::chrono::milliseconds{2000});
    const auto second = client->call(Wave1E2eCommand{20U}, std::chrono::milliseconds{2000});
    done.store(true, std::memory_order_release);
    server_thread.join();
    NX_CHECK(first.has_value());
    NX_CHECK(second.has_value());
    if (first.has_value()) {
        NX_CHECK(first->payload.value == 11U);
        NX_CHECK(first->status == com::E2eStatus::Ok);
    }
    if (second.has_value()) {
        NX_CHECK(second->payload.value == 21U);
        NX_CHECK(second->status == com::E2eStatus::Ok);
    }
    NX_CHECK(served.load(std::memory_order_relaxed) == 2);
}

void wave1_video_descriptor_json() {
    com::VideoStreamConfigDescriptor parsed{};
    const auto doc = nlohmann::json{
        {"codec", 2U},          {"bitstream", 1U},
        {"width", 640U},        {"height", 480U},
        {"timebase_num", 1U},   {"timebase_den", 1000000000U},
        {"extradata_size", 2U}, {"stream_name", "cam0"},
        {"config_epoch", 7U},   {"extradata", nlohmann::json::array({0x11U, 0x22U})}};
    com::from_json(doc, parsed);
    NX_CHECK(parsed.extradata_size == 2U);
    NX_CHECK(parsed.extradata[0] == 0x11U);
    NX_CHECK(parsed.extradata[1] == 0x22U);
    NX_CHECK(parsed.stream_name_view() == "cam0");
}

void test_wave1_e2e_and_video_edges() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    com::E2eConfig config{};
    config.profile = com::E2eProfile::P04;
    config.data_id = 0x1234U;
    config.max_delta_counter = 4U;
    wave1_e2e_pending_counter(*node, config);
    wave1_e2e_server_counter(*node, config);
    wave1_e2e_client_counter(*node, config);
    wave1_video_descriptor_json();
}

void wave1_variable_zero_options(com::Node& node) {
    const auto name = com::ServiceName::create("Nexigen/Test/Wave1/VariableZeroOptions");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::VariablePayloadOptions payload{};
    payload.max_payload_bytes = 16U;
    payload.type_name = "Nexigen/Test/Wave1/VariableZeroOptions.Type";
    auto first = com::VariableSubscriber<>::create(node, *name, payload);
    auto second = com::VariableSubscriber<>::create(node, *name, payload);
    NX_CHECK(first.has_value());
    NX_CHECK(second.has_value());
    auto pub_one = com::VariablePublisher<>::create(node, *name, payload);
    NX_CHECK(pub_one.has_value());
    com::PublishSubscribeOptions buffer_req{};
    buffer_req.subscriber_max_buffer_size = 2U;
    auto pub_two = com::VariablePublisher<>::create(node, *name, payload, buffer_req);
    NX_CHECK(pub_two.has_value());
}

void wave1_variable_positive_options(com::Node& node) {
    const auto name = com::ServiceName::create("Nexigen/Test/Wave1/VariablePositiveOptions");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::VariablePayloadOptions payload{};
    payload.max_payload_bytes = 16U;
    payload.type_name = "Nexigen/Test/Wave1/VariablePositiveOptions.Type";
    com::PublishSubscribeOptions service{};
    service.max_publishers = 3U;
    service.subscriber_max_buffer_size = 3U;
    service.history_size = 3U;
    auto subscriber = com::VariableSubscriber<>::create(node, *name, payload, service);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }
    com::PublishSubscribeOptions requirement{};
    requirement.subscriber_max_buffer_size = 3U;
    auto publisher_one = com::VariablePublisher<>::create(node, *name, payload, requirement);
    auto publisher_two = com::VariablePublisher<>::create(node, *name, payload, requirement);
    auto publisher_three = com::VariablePublisher<>::create(node, *name, payload, service);
    NX_CHECK(publisher_one.has_value());
    NX_CHECK(publisher_two.has_value());
    NX_CHECK(publisher_three.has_value());
}

void wave1_variable_equal_delivery(com::Node& node) {
    const auto name = com::ServiceName::create("Nexigen/Test/Wave1/VariableEqualDelivery");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::VariablePayloadOptions payload{};
    payload.max_payload_bytes = 32U;
    payload.type_name = "Nexigen/Test/Wave1/VariableEqualDelivery.Type";
    com::PublishSubscribeOptions service{};
    service.subscriber_max_buffer_size = 4U;
    service.subscriber_buffer_size = 4U;
    ComTestMeter meter{};
    auto publisher = com::VariablePublisher<std::byte, ComTestMeter>::create(node, *name, payload,
                                                                             service, &meter);
    auto subscriber = com::VariableSubscriber<std::byte, ComTestMeter>::create(node, *name, payload,
                                                                               service, &meter);
    NX_CHECK(publisher.has_value());
    NX_CHECK(subscriber.has_value());
    if (!publisher.has_value() || !subscriber.has_value()) {
        return;
    }
    const std::vector<std::byte> sample(8U, std::byte{0x33});
    NX_CHECK(publisher->send_copy(sample).has_value());
    NX_CHECK(publisher->send_copy(sample).has_value());
    NX_CHECK(publisher->to_string().find("queued=0") != std::string::npos);
    NX_CHECK(publisher->to_string().find("lost=0") != std::string::npos);
    NX_CHECK(meter.evicted.value == 0U);
}
void test_wave1_variable_options_and_equal_delivery() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    wave1_variable_zero_options(*node);
    wave1_variable_positive_options(*node);
    wave1_variable_equal_delivery(*node);
}
