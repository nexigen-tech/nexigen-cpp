#include "com_failures_test_support.hpp"

void wave1_event_default_configs(com::Node& node) {
    const auto notifier_name = com::ServiceName::create("Nexigen/Test/Wave1/EventDefaultNotifier");
    NX_CHECK(notifier_name.has_value());
    if (notifier_name.has_value()) {
        auto notifier = com::EventNotifier::create(node, *notifier_name);
        NX_CHECK(notifier.has_value());
        if (notifier.has_value()) {
            auto service =
                com::raw_test_support::raw_node()
                    .service_builder(com::raw_test_support::raw_service_name(*notifier_name))
                    .event()
                    .open();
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
            auto service =
                com::raw_test_support::raw_node()
                    .service_builder(com::raw_test_support::raw_service_name(*listener_name))
                    .event()
                    .open();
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
            auto service =
                com::raw_test_support::raw_node()
                    .service_builder(com::raw_test_support::raw_service_name(*notifier_name))
                    .event()
                    .open();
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
            auto service =
                com::raw_test_support::raw_node()
                    .service_builder(com::raw_test_support::raw_service_name(*listener_name))
                    .event()
                    .open();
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
    auto service = com::raw_test_support::raw_node()
                       .service_builder(com::raw_test_support::raw_service_name(*name))
                       .publish_subscribe<PodPayload>()
                       .open();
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
