#include "com_test_support.hpp"

#include <nexigen/com/event_time_source.hpp>

#include <nexigen/com/pubsub/timestamp_domain.hpp>
struct ComTestMeter {
    struct Counter {
        std::uint64_t value{0};
        void add(std::uint64_t delta) noexcept { value += delta; }
        void inc() noexcept { ++value; }
    };

    Counter published{};
    Counter publish_failed{};
    Counter evicted{};
    Counter received{};
    Counter lost{};

    template <auto... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view name,
                                                                 std::string_view = {}) noexcept {
        if (name == "published") return &published;
        if (name == "publish_failed") return &publish_failed;
        if (name == "evicted") return &evicted;
        if (name == "received") return &received;
        if (name == "lost") return &lost;
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
};

static_assert(nexigen::core::concepts::MeterLike<ComTestMeter>);

struct PartialMeter {
    struct Counter {
        std::uint64_t value{0};
        void add(std::uint64_t delta) noexcept { value += delta; }
        void inc() noexcept { ++value; }
    };

    Counter published{};
    Counter received{};

    template <auto... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view name,
                                                                 std::string_view = {}) noexcept {
        if (name == "published") return &published;
        if (name == "received") return &received;
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
};

static_assert(nexigen::core::concepts::MeterLike<PartialMeter>);

struct EmptyMeter {
    struct Counter {
        std::uint64_t value{0};
        void add(std::uint64_t delta) noexcept { value += delta; }
        void inc() noexcept { ++value; }
    };

    template <auto... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view,
                                                                 std::string_view = {}) noexcept {
        return std::unexpected(nexigen::core::ErrorCode::SystemError);
    }
};

static_assert(nexigen::core::concepts::MeterLike<EmptyMeter>);

template <class Endpoint> struct EndpointMeter;
template <class T, class H, class M> struct EndpointMeter<com::Publisher<T, H, M>> {
    using type = M;
};
template <class T, class H, class M> struct EndpointMeter<com::Subscriber<T, H, M>> {
    using type = M;
};
template <class T, class M> struct EndpointMeter<com::EventProducer<T, M>> {
    using type = M;
};
template <class T, class OnEvent, class OnLoss, class M>
struct EndpointMeter<com::EventConsumer<T, OnEvent, OnLoss, M>> {
    using type = M;
};
using EventCallback = void (*)(const com::EventHeader&, const PodPayload&);
using LossCallback = void (*)(const com::LossInfo&);

// @scenario com/publish-subscribe#Default meter disables counters
static_assert(
    std::is_same_v<EndpointMeter<com::Publisher<PodPayload>>::type, nexigen::core::NullMeter>);
static_assert(
    std::is_same_v<EndpointMeter<com::Subscriber<PodPayload>>::type, nexigen::core::NullMeter>);
static_assert(
    std::is_same_v<EndpointMeter<com::EventProducer<PodPayload>>::type, nexigen::core::NullMeter>);
static_assert(
    std::is_same_v<EndpointMeter<com::EventConsumer<PodPayload, EventCallback, LossCallback>>::type,
                   nexigen::core::NullMeter>);
// @scenario com/publish-subscribe#Meter is the last template argument
static_assert(std::is_same_v<
              EndpointMeter<com::Publisher<PodPayload, com::TransportHeader, ComTestMeter>>::type,
              ComTestMeter>);
static_assert(std::is_same_v<
              EndpointMeter<com::Subscriber<PodPayload, com::TransportHeader, ComTestMeter>>::type,
              ComTestMeter>);
static_assert(std::is_same_v<EndpointMeter<com::EventProducer<PodPayload, ComTestMeter>>::type,
                             ComTestMeter>);
static_assert(std::is_same_v<EndpointMeter<com::EventConsumer<PodPayload, EventCallback,
                                                              LossCallback, ComTestMeter>>::type,
                             ComTestMeter>);

bool receive_pod_with_retry(com::Subscriber<PodPayload, void, ComTestMeter>& subscriber) {
    for (int attempt = 0; attempt < 500; ++attempt) {
        const auto got = subscriber.receive();
        NX_CHECK(got.has_value());
        if (got.has_value() && got->has_value()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{2});
    }
    return false;
}

void test_partial_meter_bindings() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto channel_name = com::ServiceName::create("Nexigen/Test/PartialMeterEvents");
    NX_CHECK(channel_name.has_value());
    if (channel_name.has_value()) {
        com::ChannelConfig config{};
        config.max_consumers = 2U;
        config.queue_size = 4U;
        config.history_size = 0U;
        auto channel = com::EventChannel<PodPayload>::create(*node, *channel_name, config);
        NX_CHECK(channel.has_value());
        if (channel.has_value()) {
            PartialMeter meter{};
            auto producer = channel->producer(meter, "PARTIAL");
            auto consumer = channel->consumer([](const com::EventHeader&, const PodPayload&) {},
                                              [](const com::LossInfo&) {}, meter);
            NX_CHECK(producer.has_value() && consumer.has_value());
        }
    }
    auto pub_name = com::ServiceName::create("Nexigen/Test/PartialMeterPub");
    NX_CHECK(pub_name.has_value());
    if (pub_name.has_value()) {
        PartialMeter meter{};
        auto publisher = com::Publisher<PodPayload, void, PartialMeter>::create(
            *node, *pub_name, com::PublishSubscribeOptions{}, &meter);
        auto subscriber = com::Subscriber<PodPayload, void, PartialMeter>::create(
            *node, *pub_name, com::PublishSubscribeOptions{}, &meter);
        NX_CHECK(publisher.has_value() && subscriber.has_value());
    }
    auto var_name = com::ServiceName::create("Nexigen/Test/PartialMeterVar");
    NX_CHECK(var_name.has_value());
    if (var_name.has_value()) {
        com::VariablePayloadOptions options{};
        options.max_payload_bytes = 16U;
        options.type_name = "Nexigen/Test/PartialMeterVar.Type";
        PartialMeter meter{};
        auto publisher = com::VariablePublisher<std::byte, PartialMeter>::create(
            *node, *var_name, options, com::PublishSubscribeOptions{}, &meter);
        auto subscriber = com::VariableSubscriber<std::byte, PartialMeter>::create(
            *node, *var_name, options, com::PublishSubscribeOptions{}, &meter);
        NX_CHECK(publisher.has_value() && subscriber.has_value());
    }
}

void test_metered_publisher_failure() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto pub_name = com::ServiceName::create("Nexigen/Test/MeteredPublisherFailure");
    NX_CHECK(pub_name.has_value());
    if (!pub_name.has_value()) {
        return;
    }
    ComTestMeter meter{};
    auto publisher = com::Publisher<PodPayload, void, ComTestMeter>::create(
        *node, *pub_name, com::PublishSubscribeOptions{}, &meter);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    auto first = publisher->loan_uninit();
    auto second = publisher->loan_uninit();
    NX_CHECK(first.has_value() && second.has_value());
    NX_CHECK(!publisher->send_copy(PodPayload{1, 2, 3.0}).has_value());
    NX_CHECK(meter.publish_failed.value == 1U);
}

void test_metered_subscriber_loss() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto sub_name = com::ServiceName::create("Nexigen/Test/MeteredSubscriberLoss");
    NX_CHECK(sub_name.has_value());
    if (!sub_name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 8U;
    options.subscriber_buffer_size = 8U;
    ComTestMeter meter{};
    auto publisher = com::Publisher<int, com::TransportHeader>::create(*node, *sub_name, options);
    auto subscriber = com::Subscriber<int, com::TransportHeader, ComTestMeter>::create(
        *node, *sub_name, options, &meter);
    NX_CHECK(publisher.has_value() && subscriber.has_value());
    if (!publisher.has_value() || !subscriber.has_value()) {
        return;
    }
    com::TransportHeader header{};
    std::memcpy(header.app_id, "MTR", 3U);
    header.publisher_id = 1U;
    header.sequence = 1U;
    NX_CHECK(publisher->send_copy(1, header).has_value());
    header.sequence = 4U;
    NX_CHECK(publisher->send_copy(2, header).has_value());
    std::size_t received = 0;
    for (int attempt = 0; attempt < 500 && received < 2U; ++attempt) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got.has_value() && got->has_value()) {
            ++received;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds{5});
        }
    }
    NX_CHECK(received == 2U);
    NX_CHECK(meter.lost.value == 2U);
    auto second = com::Subscriber<int, com::TransportHeader, ComTestMeter>::create(*node, *sub_name,
                                                                                   options, &meter);
    NX_CHECK(second.has_value());
    if (second.has_value()) {
        *subscriber = std::move(*second);
        NX_CHECK(subscriber->to_string().find("MeteredSubscriberLoss") != std::string::npos);
    }
}

void test_empty_meter_bindings() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto events_name = com::ServiceName::create("Nexigen/Test/EmptyMeterEvents");
    NX_CHECK(events_name.has_value());
    if (!events_name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.queue_size = 4U;
    config.history_size = 0U;
    auto channel = com::EventChannel<PodPayload>::create(*node, *events_name, config);
    NX_CHECK(channel.has_value());
    if (channel.has_value()) {
        EmptyMeter meter{};
        auto producer = channel->producer(meter, "EMPTY");
        auto consumer = channel->consumer([](const com::EventHeader&, const PodPayload&) {},
                                          [](const com::LossInfo&) {}, meter);
        NX_CHECK(producer.has_value() && consumer.has_value());
    }
    auto pub_name = com::ServiceName::create("Nexigen/Test/EmptyMeterPubSub");
    NX_CHECK(pub_name.has_value());
    if (pub_name.has_value()) {
        EmptyMeter meter{};
        auto publisher = com::Publisher<PodPayload, void, EmptyMeter>::create(
            *node, *pub_name, com::PublishSubscribeOptions{}, &meter);
        auto subscriber = com::Subscriber<PodPayload, void, EmptyMeter>::create(
            *node, *pub_name, com::PublishSubscribeOptions{}, &meter);
        NX_CHECK(publisher.has_value() && subscriber.has_value());
    }
    auto var_name = com::ServiceName::create("Nexigen/Test/EmptyMeterVar");
    NX_CHECK(var_name.has_value());
    if (var_name.has_value()) {
        com::VariablePayloadOptions options{};
        options.max_payload_bytes = 16U;
        options.type_name = "Nexigen/Test/EmptyMeterVar.Type";
        EmptyMeter meter{};
        auto publisher = com::VariablePublisher<std::byte, EmptyMeter>::create(
            *node, *var_name, options, com::PublishSubscribeOptions{}, &meter);
        auto subscriber = com::VariableSubscriber<std::byte, EmptyMeter>::create(
            *node, *var_name, options, com::PublishSubscribeOptions{}, &meter);
        NX_CHECK(publisher.has_value() && subscriber.has_value());
    }
}

void test_client_server_create_failures() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = com::ServiceName::create("Nexigen/Test/ClientMismatch");
    NX_CHECK(name.has_value());
    if (name.has_value()) {
        auto server = com::Server<MethodRequest, MethodResponse>::create(*node, *name);
        NX_CHECK(server.has_value());
        auto client = com::Client<MethodRequest, OtherPayload>::create(*node, *name);
        NX_CHECK(!client.has_value());
    }
    auto second_name = com::ServiceName::create("Nexigen/Test/ServerMismatch");
    NX_CHECK(second_name.has_value());
    if (second_name.has_value()) {
        auto client = com::Client<MethodRequest, MethodResponse>::create(*node, *second_name);
        NX_CHECK(client.has_value());
        auto server = com::Server<MethodRequest, OtherPayload>::create(*node, *second_name);
        NX_CHECK(!server.has_value());
    }

    auto client_limit_name = com::ServiceName::create("Nexigen/Test/ClientLimit");
    NX_CHECK(client_limit_name.has_value());
    if (client_limit_name.has_value()) {
        auto service = node->handle()
                           .service_builder(client_limit_name->handle())
                           .request_response<MethodRequest, MethodResponse>()
                           .max_clients(1U)
                           .max_servers(1U)
                           .max_nodes(4U)
                           .open_or_create();
        NX_CHECK(service.has_value());
        auto first = com::Client<MethodRequest, MethodResponse>::create(*node, *client_limit_name);
        auto second = com::Client<MethodRequest, MethodResponse>::create(*node, *client_limit_name);
        NX_CHECK(first.has_value());
        NX_CHECK(!second.has_value());
    }

    auto server_limit_name = com::ServiceName::create("Nexigen/Test/ServerLimit");
    NX_CHECK(server_limit_name.has_value());
    if (server_limit_name.has_value()) {
        auto service = node->handle()
                           .service_builder(server_limit_name->handle())
                           .request_response<MethodRequest, MethodResponse>()
                           .max_clients(1U)
                           .max_servers(1U)
                           .max_nodes(4U)
                           .open_or_create();
        NX_CHECK(service.has_value());
        auto first = com::Server<MethodRequest, MethodResponse>::create(*node, *server_limit_name);
        auto second = com::Server<MethodRequest, MethodResponse>::create(*node, *server_limit_name);
        NX_CHECK(first.has_value());
        NX_CHECK(!second.has_value());
    }
}

void test_client_send_exhaustion() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/ClientExhaustion");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto client = com::Client<MethodRequest, MethodResponse>::create(*node, *name);
    auto server = com::Server<MethodRequest, MethodResponse>::create(*node, *name);
    NX_CHECK(client.has_value() && server.has_value());
    if (!client.has_value()) {
        return;
    }
    std::vector<com::PendingResponse<MethodRequest, MethodResponse>> pending;
    bool exhausted = false;
    for (int index = 0; index < 8; ++index) {
        auto sent = client->send(MethodRequest{index});
        if (!sent.has_value()) {
            exhausted = true;
            break;
        }
        pending.push_back(std::move(*sent));
    }
    NX_CHECK(exhausted);
    NX_CHECK(client->pending_count() == pending.size());
    const auto blocked = client->call(MethodRequest{99}, std::chrono::milliseconds{5});
    NX_CHECK(!blocked.has_value());
}

void test_variable_publisher_failures() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 64U;
    options.type_name = "Nexigen/Test/VariableFailure.Type";

    auto mismatch_name = com::ServiceName::create("Nexigen/Test/VariableMismatch");
    NX_CHECK(mismatch_name.has_value());
    if (mismatch_name.has_value()) {
        auto fixed = com::Publisher<int>::create(*node, *mismatch_name);
        NX_CHECK(fixed.has_value());
        auto mismatch = com::VariablePublisher<>::create(*node, *mismatch_name, options);
        NX_CHECK(!mismatch.has_value());
    }

    auto name = com::ServiceName::create("Nexigen/Test/VariableLoanExhaust");
    NX_CHECK(name.has_value());
    if (name.has_value()) {
        auto publisher = com::VariablePublisher<>::create(*node, *name, options);
        NX_CHECK(publisher.has_value());
        if (publisher.has_value()) {
            std::vector<com::VariableSampleMut<>> held;
            bool exhausted = false;
            for (int attempt = 0; attempt < 16; ++attempt) {
                auto loaned = publisher->loan(8U);
                if (!loaned.has_value()) {
                    exhausted = true;
                    break;
                }
                held.push_back(std::move(*loaned));
            }
            NX_CHECK(exhausted);
            const std::vector<std::byte> payload(8U, std::byte{0x42});
            NX_CHECK(!publisher->send_copy(payload).has_value());
            held.clear();
            NX_CHECK(publisher->send_copy(std::span<const std::byte>{}).has_value());
            auto& same = *publisher;
            *publisher = std::move(same);
            NX_CHECK(publisher->to_string().find("VariablePublisher") != std::string::npos);
        }
    }
}

void test_variable_publisher_move_assignment() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 64U;
    options.type_name = "Nexigen/Test/VariableMove.Type";
    const auto first_name = com::ServiceName::create("Nexigen/Test/VariableMoveFirst");
    const auto second_name = com::ServiceName::create("Nexigen/Test/VariableMoveSecond");
    NX_CHECK(first_name.has_value() && second_name.has_value());
    if (!first_name.has_value() || !second_name.has_value()) {
        return;
    }
    auto first = com::VariablePublisher<>::create(*node, *first_name, options);
    auto second = com::VariablePublisher<>::create(*node, *second_name, options);
    NX_CHECK(first.has_value() && second.has_value());
    if (!first.has_value() || !second.has_value()) {
        return;
    }
    *first = std::move(*second);
    NX_CHECK(first->to_string().find("VariableMoveSecond") != std::string::npos);
    auto& same = *first;
    *first = std::move(same);
    NX_CHECK(first->to_string().find("VariableMoveSecond") != std::string::npos);
}

void test_com_mutation_boundaries() {
    for (const std::string_view edge : {"A", "Z", "a", "z", "0", "9", "_", "-"}) {
        NX_CHECK(com::is_safe_id(edge));
    }
    NX_CHECK(!com::is_safe_id("."));
    NX_CHECK(!com::is_safe_id(".."));
    const std::string max_id(com::kSafeIdMaxBytes, 'a');
    NX_CHECK(com::is_safe_id(max_id));
    NX_CHECK(!com::is_safe_id(std::string(com::kSafeIdMaxBytes + 1U, 'a')));

    com::TransportHeader header{};
    std::memcpy(header.app_id, "ABCDEFGHIJKLMNOP", sizeof(header.app_id));
    NX_CHECK(header.app_id_text().size() == sizeof(header.app_id));
    com::from_json(nlohmann::json{{"app_id", "short"}}, header);
    NX_CHECK(header.app_id_text() == "short");
    for (std::size_t i = 5U; i < sizeof(header.app_id); ++i) {
        NX_CHECK(header.app_id[i] == '\0');
    }

    std::array<std::byte, com::kVideoFrameHeaderBytes> frame_bytes{};
    com::VideoFrameHeader frame_header{};
    frame_header.frame_bytes = 0U;
    std::memcpy(frame_bytes.data(), &frame_header, sizeof(frame_header));
    const auto parsed = com::parse_video_frame(frame_bytes);
    NX_CHECK(parsed.has_value());
    if (parsed.has_value()) {
        NX_CHECK(parsed->bytes.empty());
    }

    com::VideoStreamConfigDescriptor config{};
    const std::string max_name(com::kVideoStreamConfigNameBytes, 'b');
    NX_CHECK(config.set_stream_name(max_name).has_value());
    NX_CHECK(config.stream_name_view() == max_name);
    config.extradata_size = static_cast<std::uint16_t>(com::kVideoStreamConfigExtradataBytes);
    config.stream_name_size = static_cast<std::uint16_t>(com::kVideoStreamConfigNameBytes);
    const auto descriptor = com::make_video_stream_config_descriptor(config);
    NX_CHECK(com::parse_video_stream_config_descriptor(descriptor).has_value());
}

void test_com_mutation_manifest_text() {
    com::ServiceManifest manifest{};
    manifest.provided_services = {{"Nexigen/Test/A", 1U, 0U, {}}, {"Nexigen/Test/B", 2U, 1U, {}}};
    manifest.required_services = {{"Nexigen/Test/C", 2U, false, {}},
                                  {"Nexigen/Test/D", 4U, true, {}}};
    const std::string text = manifest.to_string();
    NX_CHECK(text.find("provided=[, ") == std::string::npos);
    NX_CHECK(text.find("required=[, ") == std::string::npos);
    const std::size_t a = text.find("Nexigen/Test/A");
    const std::size_t b = text.find("Nexigen/Test/B");
    const std::size_t c = text.find("Nexigen/Test/C");
    const std::size_t d = text.find("Nexigen/Test/D");
    NX_CHECK(a != std::string::npos && b != std::string::npos);
    NX_CHECK(c != std::string::npos && d != std::string::npos);
    NX_CHECK(a < b);
    NX_CHECK(c < d);
}

void test_com_mutation_variable_arithmetic() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) return;

    auto name = com::ServiceName::create("Nexigen/Test/MutationVariableArithmetic");
    NX_CHECK(name.has_value());
    if (!name.has_value()) return;
    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 16U;
    options.type_name = "Nexigen/Test/MutationVariableArithmetic.Type";
    auto publisher = com::VariablePublisher<>::create(*node, *name, options);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) return;
    NX_CHECK(publisher->max_payload_bytes() == 16U);
    NX_CHECK(publisher->loan(16U).has_value());
    NX_CHECK(!publisher->loan(17U).has_value());
    const std::vector<std::byte> exact(16U, std::byte{0x11});
    NX_CHECK(publisher->send_copy(exact).has_value());
    const std::vector<std::byte> over(17U, std::byte{0x22});
    NX_CHECK(!publisher->send_copy(over).has_value());

    auto exact_name = com::ServiceName::create("Nexigen/Test/MutationVariableExact");
    NX_CHECK(exact_name.has_value());
    if (!exact_name.has_value()) return;
    com::VariablePayloadOptions exact_options{};
    exact_options.max_payload_bytes = sizeof(std::byte);
    exact_options.type_name = "Nexigen/Test/MutationVariableExact.Type";
    auto exact_publisher = com::VariablePublisher<>::create(*node, *exact_name, exact_options);
    NX_CHECK(exact_publisher.has_value());
    auto exact_subscriber = com::VariableSubscriber<>::create(*node, *exact_name, exact_options);
    NX_CHECK(exact_subscriber.has_value());
}

void test_com_mutation_variable_telemetry() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) return;
    auto name = com::ServiceName::create("Nexigen/Test/MutationVariableTelemetry");
    NX_CHECK(name.has_value());
    if (!name.has_value()) return;

    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 64U;
    options.type_name = "Nexigen/Test/MutationVariableTelemetry.Type";
    com::PublishSubscribeOptions service{};
    service.max_subscribers = 2U;
    service.max_publishers = 2U;
    ComTestMeter meter{};
    auto publisher = com::VariablePublisher<std::byte, ComTestMeter>::create(*node, *name, options,
                                                                             service, &meter);
    NX_CHECK(publisher.has_value());
    auto subscriber = com::VariableSubscriber<std::byte, ComTestMeter>::create(
        *node, *name, options, service, &meter);
    NX_CHECK(subscriber.has_value());
    if (!publisher.has_value() || !subscriber.has_value()) return;

    const std::vector<std::byte> payload(8U, std::byte{0x5A});
    NX_CHECK(publisher->send_copy(payload).has_value());
    bool received = false;
    for (int attempt = 0; attempt < 200 && !received; ++attempt) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got.has_value() && got->has_value()) {
            received = true;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(received);
    NX_CHECK(meter.published.value == 1U);
    NX_CHECK(meter.received.value == 1U);

    {
        auto extra = com::VariableSubscriber<std::byte, ComTestMeter>::create(*node, *name, options,
                                                                              service, &meter);
        NX_CHECK(extra.has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        NX_CHECK(publisher->send_copy(payload).has_value());
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    for (;;) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (!got.has_value() || !got->has_value()) break;
    }
    const std::uint64_t lost_before = publisher->lost_samples();
    NX_CHECK(publisher->send_copy(payload).has_value());
    NX_CHECK(publisher->lost_samples() == lost_before + 1U);
    NX_CHECK(meter.evicted.value == 1U);
    NX_CHECK(meter.published.value == 3U);
}

void test_com_mutation_fixed_telemetry() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) return;
    auto name = com::ServiceName::create("Nexigen/Test/MutationFixedTelemetry");
    NX_CHECK(name.has_value());
    if (!name.has_value()) return;

    com::PublishSubscribeOptions service{};
    service.max_subscribers = 2U;
    service.max_publishers = 2U;
    ComTestMeter meter{};
    auto publisher =
        com::Publisher<PodPayload, void, ComTestMeter>::create(*node, *name, service, &meter);
    NX_CHECK(publisher.has_value());
    auto subscriber =
        com::Subscriber<PodPayload, void, ComTestMeter>::create(*node, *name, service, &meter);
    NX_CHECK(subscriber.has_value());
    if (!publisher.has_value() || !subscriber.has_value()) return;

    const PodPayload payload{1, 2, 3.0};
    NX_CHECK(publisher->send_copy(payload).has_value());
    bool received = false;
    for (int attempt = 0; attempt < 200 && !received; ++attempt) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got.has_value() && got->has_value()) {
            received = true;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(received);
    NX_CHECK(meter.published.value == 1U);
    NX_CHECK(meter.received.value == 1U);

    {
        auto extra =
            com::Subscriber<PodPayload, void, ComTestMeter>::create(*node, *name, service, &meter);
        NX_CHECK(extra.has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        NX_CHECK(publisher->send_copy(payload).has_value());
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    for (;;) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (!got.has_value() || !got->has_value()) break;
    }
    const std::uint64_t lost_before = publisher->lost_samples();
    NX_CHECK(publisher->send_copy(payload).has_value());
    NX_CHECK(publisher->lost_samples() == lost_before + 1U);
    NX_CHECK(meter.evicted.value == 1U);
    NX_CHECK(meter.published.value == 3U);
}

void test_com_mutation_service_limits() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) return;

    com::PublishSubscribeOptions limits{};
    limits.max_publishers = 1U;
    limits.max_subscribers = 1U;

    auto pub_name = com::ServiceName::create("Nexigen/Test/MutationLimitPub");
    NX_CHECK(pub_name.has_value());
    if (pub_name.has_value()) {
        auto first = com::Publisher<PodPayload>::create(*node, *pub_name, limits);
        NX_CHECK(first.has_value());
        auto second = com::Publisher<PodPayload>::create(*node, *pub_name, limits);
        NX_CHECK(!second.has_value());
    }

    auto sub_name = com::ServiceName::create("Nexigen/Test/MutationLimitSub");
    NX_CHECK(sub_name.has_value());
    if (sub_name.has_value()) {
        auto first = com::Subscriber<PodPayload>::create(*node, *sub_name, limits);
        NX_CHECK(first.has_value());
        auto second = com::Subscriber<PodPayload>::create(*node, *sub_name, limits);
        NX_CHECK(!second.has_value());
    }

    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 16U;
    options.type_name = "Nexigen/Test/MutationLimitVar.Type";
    auto var_sub_name = com::ServiceName::create("Nexigen/Test/MutationLimitVarSub");
    NX_CHECK(var_sub_name.has_value());
    if (var_sub_name.has_value()) {
        auto first = com::VariableSubscriber<>::create(*node, *var_sub_name, options, limits);
        NX_CHECK(first.has_value());
        auto second = com::VariableSubscriber<>::create(*node, *var_sub_name, options, limits);
        NX_CHECK(!second.has_value());
    }
    auto var_pub_name = com::ServiceName::create("Nexigen/Test/MutationLimitVarPub");
    NX_CHECK(var_pub_name.has_value());
    if (var_pub_name.has_value()) {
        auto first = com::VariablePublisher<>::create(*node, *var_pub_name, options, limits);
        NX_CHECK(first.has_value());
        auto second = com::VariablePublisher<>::create(*node, *var_pub_name, options, limits);
        NX_CHECK(!second.has_value());
    }
}

void test_com_mutation_event_limits() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) return;

    com::EventOptions options{};
    options.max_notifiers = 1U;
    auto notifier_name = com::ServiceName::create("Nexigen/Test/MutationLimitNotifier");
    NX_CHECK(notifier_name.has_value());
    if (notifier_name.has_value()) {
        // @scenario com/publish-subscribe#Event notifier limit is applied
        auto first = com::EventNotifier::create(*node, *notifier_name, options);
        NX_CHECK(first.has_value());
        auto second = com::EventNotifier::create(*node, *notifier_name, options);
        NX_CHECK(!second.has_value());
    }

    com::EventOptions listener_options{};
    listener_options.max_listeners = 1U;
    auto listener_name = com::ServiceName::create("Nexigen/Test/MutationLimitListener");
    NX_CHECK(listener_name.has_value());
    if (listener_name.has_value()) {
        auto first = com::EventListener::create(*node, *listener_name, listener_options);
        NX_CHECK(first.has_value());
        auto second = com::EventListener::create(*node, *listener_name, listener_options);
        NX_CHECK(!second.has_value());
    }
}

void test_producer_loss_total() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/MeteredProducerLoss");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    ComTestMeter meter{};
    auto publisher = com::Publisher<PodPayload, void, ComTestMeter>::create(
        *node, *name, com::PublishSubscribeOptions{}, &meter);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    {
        auto first = publisher->loan_uninit();
        auto second = publisher->loan_uninit();
        NX_CHECK(first.has_value() && second.has_value());
        NX_CHECK(!publisher->send_copy(PodPayload{1, 0, 0.0}).has_value());
        NX_CHECK(!publisher->send_copy(PodPayload{2, 0, 0.0}).has_value());
        NX_CHECK(!publisher->send_copy(PodPayload{3, 0, 0.0}).has_value());
    }
    // @scenario com/publish-subscribe#Producer loss total is carried
    NX_CHECK(meter.publish_failed.value == 3U);
    NX_CHECK(publisher->send_copy(PodPayload{4, 5, 6.0}).has_value());
    NX_CHECK(meter.published.value == 1U);
    NX_CHECK(meter.publish_failed.value == 3U);
}

void test_endpoint_activity_counters() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/EndpointActivity");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 1U;
    options.subscriber_buffer_size = 1U;
    ComTestMeter meter{};
    auto publisher =
        com::Publisher<PodPayload, void, ComTestMeter>::create(*node, *name, options, &meter);
    NX_CHECK(publisher.has_value());
    auto subscriber =
        com::Subscriber<PodPayload, void, ComTestMeter>::create(*node, *name, options, &meter);
    NX_CHECK(subscriber.has_value());
    if (!publisher.has_value() || !subscriber.has_value()) {
        return;
    }
    NX_CHECK(publisher->send_copy(PodPayload{99, 0, 0.0}).has_value());
    NX_CHECK(receive_pod_with_retry(*subscriber));
    meter.published.value = 0U;
    meter.publish_failed.value = 0U;
    meter.evicted.value = 0U;
    meter.received.value = 0U;
    meter.lost.value = 0U;
    // @scenario com/publish-subscribe#Counters track endpoint activity
    NX_CHECK(publisher->send_copy(PodPayload{1, 0, 0.0}).has_value());
    NX_CHECK(publisher->send_copy(PodPayload{2, 0, 0.0}).has_value());
    NX_CHECK(publisher->lost_samples() == 1U);
    NX_CHECK(receive_pod_with_retry(*subscriber));
    NX_CHECK(publisher->send_copy(PodPayload{3, 0, 0.0}).has_value());
    NX_CHECK(receive_pod_with_retry(*subscriber));
    NX_CHECK(publisher->send_copy(PodPayload{4, 0, 0.0}).has_value());
    NX_CHECK(receive_pod_with_retry(*subscriber));
    {
        auto first = publisher->loan_uninit();
        auto second = publisher->loan_uninit();
        NX_CHECK(first.has_value() && second.has_value());
        NX_CHECK(!publisher->send_copy(PodPayload{5, 0, 0.0}).has_value());
    }
    NX_CHECK(meter.published.value == 4U);
    NX_CHECK(meter.publish_failed.value == 1U);
    NX_CHECK(meter.evicted.value == 1U);
}

void test_subscriber_counts_gap_three() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/SubscriberGapThree");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 8U;
    options.subscriber_buffer_size = 8U;
    ComTestMeter meter{};
    auto publisher = com::Publisher<int, com::TransportHeader>::create(*node, *name, options);
    auto subscriber = com::Subscriber<int, com::TransportHeader, ComTestMeter>::create(
        *node, *name, options, &meter);
    NX_CHECK(publisher.has_value());
    NX_CHECK(subscriber.has_value());
    if (!publisher.has_value() || !subscriber.has_value()) {
        return;
    }
    com::TransportHeader header{};
    std::memcpy(header.app_id, "GAP3", 4U);
    header.publisher_id = 11U;
    header.sequence = 1U;
    NX_CHECK(publisher->send_copy(1, header).has_value());
    header.sequence = 5U;
    NX_CHECK(publisher->send_copy(2, header).has_value());
    // @scenario com/publish-subscribe#Subscriber counts received and lost
    std::size_t received = 0;
    std::uint64_t lost = 0;
    for (int attempt = 0; attempt < 500 && received < 2U; ++attempt) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (!got.has_value()) {
            std::this_thread::sleep_for(std::chrono::milliseconds{2});
            continue;
        }
        auto& pending = *got;
        if (!pending.has_value()) {
            std::this_thread::sleep_for(std::chrono::milliseconds{2});
            continue;
        }
        lost += pending->lost_before();
        ++received;
    }
    NX_CHECK(received == 2U);
    NX_CHECK(lost == 3U);
    NX_CHECK(meter.received.value == 2U);
    NX_CHECK(meter.lost.value == 3U);
}
// --- mutation-wave1 behavior tests (change mutation-wave1, ADR 0070).

struct Wave1EventMeter {
    struct Counter {
        std::uint64_t value{0};
        std::uint64_t calls{0};
        void add(std::uint64_t delta) noexcept {
            value += delta;
            ++calls;
        }
        void inc() noexcept {
            value += 1U;
            ++calls;
        }
    };
    Counter published{};
    Counter publish_failed{};
    Counter received{};
    Counter lost{};
    Counter duplicates{};
    std::uint64_t create_calls{0};

    template <auto... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view name,
                                                                 std::string_view = {}) noexcept {
        ++create_calls;
        if (name == "published") {
            return &published;
        }
        if (name == "publish_failed") {
            return &publish_failed;
        }
        if (name == "received") {
            return &received;
        }
        if (name == "lost") {
            return &lost;
        }
        if (name == "duplicates") {
            return &duplicates;
        }
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
};
static_assert(nexigen::core::concepts::MeterLike<Wave1EventMeter>);

template <class Fn> bool wave1_spin(Fn&& fn) {
    for (int attempt = 0; attempt < 2'000'000; ++attempt) {
        if (fn()) {
            return true;
        }
        std::this_thread::yield();
    }
    return false;
}

using Wave1HeaderPublisher = com::Publisher<int, com::TransportHeader>;
using Wave1HeaderSubscriber = com::Subscriber<int, com::TransportHeader>;

bool wave1_receive_loss(Wave1HeaderSubscriber& subscriber, std::uint64_t& lost) {
    bool got = false;
    const bool delivered = wave1_spin([&]() {
        auto result = subscriber.receive();
        if (!result.has_value()) {
            return false;
        }
        if (!result->has_value()) {
            return false;
        }
        lost = (*result)->lost_before();
        got = true;
        return true;
    });
    return delivered && got;
}

bool wave1_send_header(Wave1HeaderPublisher& publisher, int value, std::uint64_t publisher_id,
                       std::uint64_t sequence) {
    com::TransportHeader header{};
    std::memcpy(header.app_id, "WAVE", 4U);
    header.publisher_id = publisher_id;
    header.sequence = sequence;
    return publisher.send_copy(value, header).has_value();
}

void wave1_event_default_configs(com::Node& node) {
    const auto notifier_name = com::ServiceName::create("Nexigen/Test/Wave1/EventDefaultNotifier");
    NX_CHECK(notifier_name.has_value());
    if (notifier_name.has_value()) {
        auto notifier = com::EventNotifier::create(node, *notifier_name);
        NX_CHECK(notifier.has_value());
        if (notifier.has_value()) {
            auto service = node.handle().service_builder(notifier_name->handle()).event().open();
            NX_CHECK(service.has_value());
            if (service.has_value()) {
                const auto config = service->static_config();
                NX_CHECK(config.max_listeners() == 16U);
                NX_CHECK(config.max_notifiers() == 16U);
                NX_CHECK(config.max_nodes() == 36U);
            }
        }
    }
    const auto listener_name = com::ServiceName::create("Nexigen/Test/Wave1/EventDefaultListener");
    NX_CHECK(listener_name.has_value());
    if (listener_name.has_value()) {
        auto listener = com::EventListener::create(node, *listener_name);
        NX_CHECK(listener.has_value());
        if (listener.has_value()) {
            auto service = node.handle().service_builder(listener_name->handle()).event().open();
            NX_CHECK(service.has_value());
            if (service.has_value()) {
                const auto config = service->static_config();
                NX_CHECK(config.max_listeners() == 16U);
                NX_CHECK(config.max_notifiers() == 16U);
                NX_CHECK(config.max_nodes() == 36U);
            }
        }
    }
}

void wave1_event_configured_options(com::Node& node) {
    const auto notifier_name = com::ServiceName::create("Nexigen/Test/Wave1/EventNotifierOptions");
    NX_CHECK(notifier_name.has_value());
    if (notifier_name.has_value()) {
        com::EventOptions options{};
        options.max_listeners = 3U;
        options.max_notifiers = 2U;
        options.max_nodes = 7U;
        auto notifier = com::EventNotifier::create(node, *notifier_name, options);
        NX_CHECK(notifier.has_value());
        if (notifier.has_value()) {
            auto service = node.handle().service_builder(notifier_name->handle()).event().open();
            NX_CHECK(service.has_value());
            if (service.has_value()) {
                const auto config = service->static_config();
                NX_CHECK(config.max_listeners() == 3U);
                NX_CHECK(config.max_notifiers() == 2U);
                NX_CHECK(config.max_nodes() == 7U);
            }
        }
    }
    const auto listener_name = com::ServiceName::create("Nexigen/Test/Wave1/EventListenerOptions");
    NX_CHECK(listener_name.has_value());
    if (listener_name.has_value()) {
        com::EventOptions options{};
        options.max_listeners = 5U;
        options.max_notifiers = 4U;
        options.max_nodes = 9U;
        auto listener = com::EventListener::create(node, *listener_name, options);
        NX_CHECK(listener.has_value());
        if (listener.has_value()) {
            auto service = node.handle().service_builder(listener_name->handle()).event().open();
            NX_CHECK(service.has_value());
            if (service.has_value()) {
                const auto config = service->static_config();
                NX_CHECK(config.max_listeners() == 5U);
                NX_CHECK(config.max_notifiers() == 4U);
                NX_CHECK(config.max_nodes() == 9U);
            }
        }
    }
}

void wave1_event_try_wait(com::Node& node) {
    const auto name = com::ServiceName::create("Nexigen/Test/Wave1/EventTryWait");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::EventOptions options{};
    options.max_listeners = 2U;
    options.max_notifiers = 2U;
    options.max_nodes = 4U;
    auto listener = com::EventListener::create(node, *name, options);
    auto notifier = com::EventNotifier::create(node, *name, options);
    NX_CHECK(listener.has_value());
    NX_CHECK(notifier.has_value());
    if (!listener.has_value() || !notifier.has_value()) {
        return;
    }
    static_cast<void>(listener->try_wait([](com::EventId) {}));
    NX_CHECK(notifier->notify_with(com::EventId{5}).has_value());
    std::vector<std::uint32_t> ids;
    const auto collected = listener->try_wait(
        [&ids](com::EventId id) { ids.push_back(static_cast<std::uint32_t>(id.as_value())); });
    NX_CHECK(collected.has_value());
    if (collected.has_value()) {
        NX_CHECK(*collected >= 1U);
        NX_CHECK(!ids.empty());
        NX_CHECK(ids.front() == 5U);
        NX_CHECK(ids.size() == *collected);
    }
    bool invoked = false;
    const auto empty = listener->try_wait([&invoked](com::EventId) { invoked = true; });
    NX_CHECK(empty.has_value());
    if (empty.has_value()) {
        NX_CHECK(*empty == 0U);
    }
    NX_CHECK(!invoked);
}

void test_wave1_event_options_and_try_wait() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    wave1_event_default_configs(*node);
    wave1_event_configured_options(*node);
    wave1_event_try_wait(*node);
}

void test_wave1_pubsub_options_config() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/Wave1/PubSubOptions");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions options{};
    options.max_subscribers = 3U;
    options.max_publishers = 2U;
    options.max_nodes = 6U;
    options.subscriber_max_buffer_size = 5U;
    options.subscriber_buffer_size = 4U;
    options.history_size = 2U;
    options.subscriber_history_request = 1U;
    options.enable_safe_overflow = true;
    auto publisher = com::Publisher<PodPayload>::create(*node, *name, options);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    auto service =
        node->handle().service_builder(name->handle()).publish_subscribe<PodPayload>().open();
    NX_CHECK(service.has_value());
    if (service.has_value()) {
        const auto config = service->static_config();
        NX_CHECK(config.max_subscribers() == 3U);
        NX_CHECK(config.max_publishers() == 2U);
        NX_CHECK(config.max_nodes() == 6U);
        NX_CHECK(config.subscriber_max_buffer_size() == 5U);
        NX_CHECK(config.history_size() == 2U);
        NX_CHECK(config.has_safe_overflow());
    }
    auto subscriber = com::Subscriber<PodPayload>::create(*node, *name, options);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }

    const auto var_name = com::ServiceName::create("Nexigen/Test/Wave1/VariableOptions");
    NX_CHECK(var_name.has_value());
    if (!var_name.has_value()) {
        return;
    }
    com::VariablePayloadOptions payload_options{};
    payload_options.max_payload_bytes = 64U;
    payload_options.type_name = "Nexigen/Test/Wave1/VariableOptions.Type";
    auto var_publisher =
        com::VariablePublisher<>::create(*node, *var_name, payload_options, options);
    NX_CHECK(var_publisher.has_value());
    auto var_subscriber =
        com::VariableSubscriber<>::create(*node, *var_name, payload_options, options);
    NX_CHECK(var_subscriber.has_value());
    if (!var_publisher.has_value() || !var_subscriber.has_value()) {
        return;
    }
    const std::vector<std::byte> payload(12U, std::byte{0x5A});
    NX_CHECK(var_publisher->send_copy(payload).has_value());
    bool got_sample = false;
    const bool received = wave1_spin([&]() {
        auto got = var_subscriber->receive();
        if (!got.has_value()) {
            return false;
        }
        if (!got->has_value()) {
            return false;
        }
        got_sample = (*got)->payload().size() == payload.size();
        return true;
    });
    NX_CHECK(received);
    NX_CHECK(got_sample);
}

void test_wave1_transport_header_edges() {
    com::TransportHeader header{};
    std::memcpy(header.app_id, "ABCDEFGHIJKLMNOP", sizeof(header.app_id));
    header.pid = 42U;
    NX_CHECK(header.app_id_text().size() == sizeof(header.app_id));
    NX_CHECK(header.app_id_text() == "ABCDEFGHIJKLMNOP");

    com::TransportHeader long_id{};
    com::from_json(nlohmann::json{{"app_id", "0123456789abcdefXYZ"}}, long_id);
    NX_CHECK(long_id.app_id_text().size() == sizeof(long_id.app_id));
    NX_CHECK(long_id.app_id_text() == "0123456789abcdef");
    com::TransportHeader cleared{};
    std::memcpy(cleared.app_id, "OLD", 3U);
    com::from_json(nlohmann::json{{"app_id", ""}}, cleared);
    NX_CHECK(cleared.app_id_text().empty());
    nlohmann::json encoded;
    com::to_json(encoded, long_id);
    NX_CHECK(encoded["app_id"] == "0123456789abcdef");
}

void wave1_sequence_basic(Wave1HeaderPublisher& publisher, Wave1HeaderSubscriber& subscriber) {
    std::uint64_t lost = 0U;
    NX_CHECK(wave1_send_header(publisher, 1, 1U, 1U));
    NX_CHECK(wave1_receive_loss(subscriber, lost));
    NX_CHECK(lost == 0U);
    NX_CHECK(wave1_send_header(publisher, 2, 1U, 2U));
    NX_CHECK(wave1_receive_loss(subscriber, lost));
    NX_CHECK(lost == 0U);
    NX_CHECK(wave1_send_header(publisher, 3, 1U, 2U));
    NX_CHECK(wave1_receive_loss(subscriber, lost));
    NX_CHECK(lost == 0U);
    NX_CHECK(wave1_send_header(publisher, 4, 1U, 1U));
    NX_CHECK(wave1_receive_loss(subscriber, lost));
    NX_CHECK(lost == 0U);
    NX_CHECK(wave1_send_header(publisher, 5, 1U, 3U));
    NX_CHECK(wave1_receive_loss(subscriber, lost));
    NX_CHECK(lost == 0U);
    NX_CHECK(wave1_send_header(publisher, 6, 1U, 5U));
    NX_CHECK(wave1_receive_loss(subscriber, lost));
    NX_CHECK(lost == 1U);
}

void wave1_sequence_overflow(Wave1HeaderPublisher& publisher, Wave1HeaderSubscriber& subscriber) {
    std::uint64_t lost = 0U;
    for (std::uint64_t publisher_id = 2U; publisher_id <= 17U; ++publisher_id) {
        NX_CHECK(wave1_send_header(publisher, static_cast<int>(publisher_id), publisher_id, 1U));
        NX_CHECK(wave1_receive_loss(subscriber, lost));
        NX_CHECK(lost == 0U);
    }
    NX_CHECK(wave1_send_header(publisher, 21, 18U, 4U));
    NX_CHECK(wave1_receive_loss(subscriber, lost));
    NX_CHECK(lost == 0U);
    NX_CHECK(wave1_send_header(publisher, 22, 1U, 7U));
    NX_CHECK(wave1_receive_loss(subscriber, lost));
    NX_CHECK(lost == 1U);
}

void test_wave1_subscriber_sequence_cursor() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/Wave1/SequenceCursor");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions options{};
    options.max_publishers = 2U;
    options.subscriber_max_buffer_size = 32U;
    options.subscriber_buffer_size = 32U;
    auto publisher = Wave1HeaderPublisher::create(*node, *name, options);
    auto subscriber = Wave1HeaderSubscriber::create(*node, *name, options);
    NX_CHECK(publisher.has_value());
    NX_CHECK(subscriber.has_value());
    if (!publisher.has_value() || !subscriber.has_value()) {
        return;
    }
    wave1_sequence_basic(*publisher, *subscriber);
    wave1_sequence_overflow(*publisher, *subscriber);
}

void test_wave1_publisher_and_variable_moves() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/Wave1/FixedMove");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    ComTestMeter meter{};
    auto publisher = com::Publisher<PodPayload, void, ComTestMeter>::create(
        *node, *name, com::PublishSubscribeOptions{}, &meter);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    NX_CHECK(publisher->send_copy(PodPayload{1, 2, 3.0}).has_value());
    com::Publisher<PodPayload, void, ComTestMeter> moved(std::move(*publisher));
    NX_CHECK(moved.to_string().find("sent=1") != std::string::npos);
    NX_CHECK(moved.send_copy(PodPayload{4, 5, 6.0}).has_value());
    NX_CHECK(meter.published.value == 2U);
    *publisher = std::move(moved);
    NX_CHECK(publisher->to_string().find("sent=2") != std::string::npos);
    auto& same = *publisher;
    *publisher = std::move(same);
    NX_CHECK(publisher->to_string().find("sent=2") != std::string::npos);
}

void wave1_variable_moves(com::Node& node) {
    const auto name = com::ServiceName::create("Nexigen/Test/Wave1/VariableMove");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::VariablePayloadOptions payload{};
    payload.max_payload_bytes = 32U;
    payload.type_name = "Nexigen/Test/Wave1/VariableMove.Type";
    ComTestMeter meter{};
    auto publisher = com::VariablePublisher<std::byte, ComTestMeter>::create(
        node, *name, payload, com::PublishSubscribeOptions{}, &meter);
    auto subscriber = com::VariableSubscriber<std::byte, ComTestMeter>::create(
        node, *name, payload, com::PublishSubscribeOptions{}, &meter);
    NX_CHECK(publisher.has_value());
    NX_CHECK(subscriber.has_value());
    if (!publisher.has_value() || !subscriber.has_value()) {
        return;
    }
    const std::vector<std::byte> sample(4U, std::byte{0x11});
    NX_CHECK(publisher->send_copy(sample).has_value());
    bool received = false;
    const bool got = wave1_spin([&]() {
        auto result = subscriber->receive();
        if (!result.has_value()) {
            return false;
        }
        if (!result->has_value()) {
            return false;
        }
        received = (*result)->payload().size() == sample.size();
        return true;
    });
    NX_CHECK(got);
    NX_CHECK(received);
    NX_CHECK(meter.received.value == 1U);

    com::VariableSubscriber<std::byte, ComTestMeter> moved_sub(std::move(*subscriber));
    NX_CHECK(moved_sub.to_string().find("VariableMove") != std::string::npos);
    NX_CHECK(meter.received.value == 1U);
    *subscriber = std::move(moved_sub);
    NX_CHECK(subscriber->to_string().find("VariableMove") != std::string::npos);
    NX_CHECK(meter.received.value == 1U);
    auto& same_sub = *subscriber;
    *subscriber = std::move(same_sub);
    NX_CHECK(subscriber->to_string().find("VariableMove") != std::string::npos);
    const auto empty = subscriber->receive();
    NX_CHECK(empty.has_value());
    if (empty.has_value()) {
        NX_CHECK(!empty->has_value());
    }

    com::VariablePublisher<std::byte, ComTestMeter> moved_pub(std::move(*publisher));
    NX_CHECK(moved_pub.to_string().find("VariableMove") != std::string::npos);
    NX_CHECK(moved_pub.to_string().find("sent=1") != std::string::npos);
    NX_CHECK(moved_pub.max_payload_bytes() == payload.max_payload_bytes);
    NX_CHECK(moved_pub.send_copy(sample).has_value());
    NX_CHECK(meter.published.value == 2U);
    auto& same_pub = moved_pub;
    moved_pub = std::move(same_pub);
    NX_CHECK(moved_pub.to_string().find("VariableMove") != std::string::npos);
}

void wave1_variable_invalid(com::Node& node) {
    const auto name = com::ServiceName::create("Nexigen/Test/Wave1/VariableInvalid");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::VariablePayloadOptions too_small{};
    too_small.max_payload_bytes = 0U;
    too_small.type_name = "Nexigen/Test/Wave1/VariableInvalid.Type";
    NX_CHECK(!com::VariablePublisher<>::create(node, *name, too_small).has_value());
    NX_CHECK(!com::VariableSubscriber<>::create(node, *name, too_small).has_value());
    com::VariablePayloadOptions no_name{};
    no_name.max_payload_bytes = 16U;
    no_name.type_name = "";
    NX_CHECK(!com::VariablePublisher<>::create(node, *name, no_name).has_value());
    NX_CHECK(!com::VariableSubscriber<>::create(node, *name, no_name).has_value());
}

void test_wave1_variable_moves_and_invalid() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    wave1_variable_moves(*node);
    wave1_variable_invalid(*node);
}

void test_wave1_publisher_header_exhaustion_and_raw() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto raw_name = com::ServiceName::create("Nexigen/Test/Wave1/RawNoHeader");
    NX_CHECK(raw_name.has_value());
    if (!raw_name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions raw_options{};
    raw_options.subscriber_max_buffer_size = 8U;
    raw_options.subscriber_buffer_size = 8U;
    auto publisher = com::Publisher<int>::create(*node, *raw_name, raw_options);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    std::optional<com::RawSubscriber> raw_holder{};
    com::Error raw_error = com::Error::Ok;
    for (int attempt = 0; attempt < 200 && !raw_holder.has_value(); ++attempt) {
        auto created = com::RawSubscriber::create(*raw_name);
        if (created.has_value()) {
            raw_holder.emplace(std::move(*created));
        } else {
            raw_error = created.error();
            std::this_thread::yield();
        }
    }
    auto& raw = raw_holder;
    NX_CHECK(raw.has_value());
    if (!raw.has_value()) {
        std::fprintf(stderr, "raw wave1 error: %s\n",
                     std::string(com::to_string(raw_error)).c_str());
        return;
    }
    NX_CHECK(raw->payload_size() == sizeof(int));
    NX_CHECK(!raw->variable_size());
    NX_CHECK(!raw->payload_type().empty());
    const auto empty = raw->receive();
    NX_CHECK(empty.has_value() && !empty->has_value());
    NX_CHECK(publisher->send_copy(77).has_value());
    bool got = false;
    const bool delivered = wave1_spin([&]() {
        auto sample = raw->receive();
        if (!sample.has_value()) {
            return false;
        }
        if (!sample->has_value()) {
            return false;
        }
        NX_CHECK((*sample)->payload.size() == sizeof(int));
        NX_CHECK((*sample)->user_header.empty());
        int value = 0;
        std::memcpy(&value, (*sample)->payload.data(), sizeof(value));
        got = value == 77;
        return true;
    });
    NX_CHECK(delivered);
    NX_CHECK(got);
}

bool wave1_method_exchange(com::Client<MethodRequest, MethodResponse>& client,
                           com::Server<MethodRequest, MethodResponse>& server) {
    auto pending = client.send(MethodRequest{55});
    NX_CHECK(pending.has_value());
    if (!pending.has_value()) {
        return false;
    }
    std::optional<com::ServerRequest<MethodRequest, MethodResponse>> request;
    const bool got_request = wave1_spin([&]() {
        auto received = server.receive();
        if (!received.has_value() || !received->has_value()) {
            return false;
        }
        request.emplace(std::move(**received));
        return true;
    });
    NX_CHECK(got_request);
    NX_CHECK(request.has_value());
    if (!request.has_value()) {
        return false;
    }
    NX_CHECK(server.pending_count() == 1U);
    NX_CHECK(request->to_string() == "ServerRequest()");
    NX_CHECK(com::to_string(*request) == request->to_string());
    NX_CHECK(request->payload().id == 55);
    NX_CHECK(request->send_copy(MethodResponse{99}).has_value());
    NX_CHECK(server.pending_count() == 0U);
    const auto answered = pending->receive();
    NX_CHECK(answered.has_value());
    if (answered.has_value() && answered->has_value()) {
        NX_CHECK((*answered)->value == 99);
    }
    return true;
}

bool wave1_method_second_pending(com::Client<MethodRequest, MethodResponse>& client,
                                 com::Server<MethodRequest, MethodResponse>& server) {
    auto pending = client.send(MethodRequest{56});
    NX_CHECK(pending.has_value());
    if (!pending.has_value()) {
        return false;
    }
    std::optional<com::ServerRequest<MethodRequest, MethodResponse>> request;
    const bool got_request = wave1_spin([&]() {
        auto received = server.receive();
        if (!received.has_value() || !received->has_value()) {
            return false;
        }
        request.emplace(std::move(**received));
        return true;
    });
    NX_CHECK(got_request);
    NX_CHECK(request.has_value());
    if (!request.has_value()) {
        return false;
    }
    NX_CHECK(server.pending_count() == 1U);
    NX_CHECK(request->payload().id == 56);
    NX_CHECK(request->send_copy(MethodResponse{100}).has_value());
    NX_CHECK(server.pending_count() == 0U);
    return true;
}

void test_wave1_method_and_server_edges() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/Wave1/MethodEdges");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto client = com::Client<MethodRequest, MethodResponse>::create(*node, *name);
    auto server = com::Server<MethodRequest, MethodResponse>::create(*node, *name);
    NX_CHECK(client.has_value());
    NX_CHECK(server.has_value());
    if (!client.has_value() || !server.has_value()) {
        return;
    }
    const auto idle = server->receive();
    NX_CHECK(idle.has_value() && !idle->has_value());
    if (wave1_method_exchange(*client, *server)) {
        wave1_method_second_pending(*client, *server);
    }
}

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
