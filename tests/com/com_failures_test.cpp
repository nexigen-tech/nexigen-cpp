#include "com_test_support.hpp"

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
