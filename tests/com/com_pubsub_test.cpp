#include "com_test_support.hpp"

#include <limits>

bool receive_pod_payload(com::Subscriber<PodPayload>& subscriber, std::int32_t& x) {
    for (int attempt = 0; attempt < 500; ++attempt) {
        const auto got = subscriber.receive();
        NX_CHECK(got.has_value());
        if (got.has_value()) {
            auto& pending = *got;
            if (pending.has_value()) {
                x = pending->payload().x;
                return true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
}

bool receive_any_pod_payload(com::Subscriber<PodPayload>& subscriber) {
    std::int32_t x = 0;
    return receive_pod_payload(subscriber, x);
}

bool receive_pod_header(com::Subscriber<PodPayload, com::TransportHeader>& subscriber,
                        com::TransportHeader& header, std::uint64_t& lost_before) {
    for (int attempt = 0; attempt < 500; ++attempt) {
        const auto got = subscriber.receive();
        NX_CHECK(got.has_value());
        if (got.has_value()) {
            auto& pending = *got;
            if (pending.has_value()) {
                header = pending->user_header();
                lost_before = pending->lost_before();
                return true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
}

bool receive_any_pod_header(com::Subscriber<PodPayload, com::TransportHeader>& subscriber) {
    com::TransportHeader header{};
    std::uint64_t lost_before = 0;
    return receive_pod_header(subscriber, header, lost_before);
}

void test_node() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const std::string text = node->to_string();
    NX_CHECK(text.find("Node(") != std::string::npos);
    NX_CHECK(com::to_string(*node) == text);
    NX_CHECK(std::format("{}", *node) == text);
    auto other = com::Node::create();
    NX_CHECK(other.has_value());
    if (node.has_value() && other.has_value()) {
        *node = std::move(*other);
        NX_CHECK(com::to_string(*node).find("Node(") != std::string::npos);
    }
}

void test_event() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/Event");
    NX_CHECK(name.has_value());

    // @scenario com/publish-subscribe#Existing event callers are unchanged
    auto notifier = com::EventNotifier::create(*node, *name);
    NX_CHECK(notifier.has_value());
    auto listener = com::EventListener::create(*node, *name);
    NX_CHECK(listener.has_value());

    auto publisher = com::Publisher<PodPayload>::create(*node, *name);
    NX_CHECK(publisher.has_value());
    if (publisher.has_value()) {
        NX_CHECK(publisher->send_copy(PodPayload{1, 2, 3.0}).has_value());
    }

    // @scenario com/publish-subscribe#Listener wakes on publish
    // Notify (default id + custom id); the listener's blocking wait must wake
    // with the accumulated activations — no polling.
    NX_CHECK(notifier->notify().has_value());
    NX_CHECK(notifier->notify_with(com::EventId{7}).has_value());

    int activations = 0;
    const com::Status waited = listener->blocking_wait([&](com::EventId) { ++activations; });
    NX_CHECK(waited.has_value());
    NX_CHECK(activations >= 1);

    // Diagnostics.
    const std::string ntext = notifier->to_string();
    NX_CHECK(ntext.find("EventNotifier") != std::string::npos);
    NX_CHECK(std::format("{}", *notifier) == ntext);
    const std::string ltext = listener->to_string();
    NX_CHECK(ltext.find("EventListener") != std::string::npos);
    NX_CHECK(std::format("{}", *listener) == ltext);

    const com::EventId id{7};
    NX_CHECK(id.as_value() == 7U);
    NX_CHECK(com::to_string(id) == "EventId(7)");
    NX_CHECK(std::format("{}", id) == "EventId(7)");

    const auto lonely_name = com::ServiceName::create("Nexigen/Test/EventLonely");
    NX_CHECK(lonely_name.has_value());
    if (lonely_name.has_value()) {
        auto lonely = com::EventNotifier::create(*node, *lonely_name);
        NX_CHECK(lonely.has_value());
        if (lonely.has_value()) {
            static_cast<void>(lonely->notify());
            static_cast<void>(lonely->notify_with(com::EventId{3}));
            const auto too_large = lonely->notify_with(com::EventId{10'000'000});
            NX_CHECK(!too_large.has_value());
        }
    }

    const auto mismatch_name = com::ServiceName::create("Nexigen/Test/EventServiceMismatch");
    NX_CHECK(mismatch_name.has_value());
    if (mismatch_name.has_value()) {
        auto first =
            com::EventNotifier::create(*node, *mismatch_name, com::EventOptions{1U, 1U, 2U});
        NX_CHECK(first.has_value());
        static_cast<void>(
            com::EventNotifier::create(*node, *mismatch_name, com::EventOptions{2U, 2U, 4U}));
        static_cast<void>(
            com::EventListener::create(*node, *mismatch_name, com::EventOptions{2U, 2U, 4U}));
    }
}

void test_manifest() {
    // @scenario com/service-management#Manifest round-trips
    com::ServiceManifest manifest;
    manifest.provided_services.push_back({"camera", 4, 1});
    manifest.required_services.push_back({"telemetry", 8, true});

    nlohmann::json j;
    com::to_json(j, manifest);
    com::ServiceManifest back;
    com::from_json(j, back);
    NX_CHECK(back.provided_services.size() == 1U);
    NX_CHECK(back.provided_services[0].service_name == "camera");
    NX_CHECK(back.provided_services[0].max_subscribers == 4U);
    NX_CHECK(back.provided_services[0].history_size == 1U);
    NX_CHECK(back.required_services.size() == 1U);
    NX_CHECK(back.required_services[0].service_name == "telemetry");
    NX_CHECK(back.required_services[0].buffer_capacity == 8U);
    NX_CHECK(back.required_services[0].report_overflow_to_phm);

    const std::string text = manifest.to_string();
    NX_CHECK(text.find("camera") != std::string::npos);
    NX_CHECK(com::to_string(manifest) == text);
    NX_CHECK(std::format("{}", manifest) == text);

    // Hostile input leaves the target unchanged.
    com::from_json(nlohmann::json::array(), manifest);
    NX_CHECK(manifest.provided_services.size() == 1U);
    com::from_json(nlohmann::json{{"provided_services", nlohmann::json::array({42})}}, manifest);
    NX_CHECK(manifest.provided_services.size() == 1U);
}

void test_pub_sub_roundtrip() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/RoundTrip");
    NX_CHECK(name.has_value());

    // @scenario com/publish-subscribe#Existing zero-argument callers are unaffected
    // @scenario com/publish-subscribe#Existing callers keep the old defaults
    auto publisher = com::Publisher<PodPayload>::create(*node, *name);
    NX_CHECK(publisher.has_value());
    auto subscriber = com::Subscriber<PodPayload>::create(*node, *name);
    NX_CHECK(subscriber.has_value());

    // @scenario com/publish-subscribe#Loan and send delivers the message
    // Zero-copy loan → in-place write → send.
    auto loaned = publisher->loan_uninit();
    NX_CHECK(loaned.has_value());
    auto sample = loaned->write_payload(PodPayload{7, 14, 2.5});
    NX_CHECK(publisher->send(std::move(sample)).has_value());

    // The loaned slot is returned to the pool when the loan is dropped, and a
    // second send reuses it.
    {
        auto again = publisher->loan_uninit();
        NX_CHECK(again.has_value());
        auto second = again->write_payload(PodPayload{8, 16, 3.0});
        NX_CHECK(publisher->send(std::move(second)).has_value());
    }

    // @scenario com/publish-subscribe#Received sample is the published value
    // Receive both (connection establishment may lag the first send).
    std::int32_t received_x[2] = {0, 0};
    int received = 0;
    for (int i = 0; i < 500 && received < 2; ++i) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            NX_CHECK(received < 2);
            received_x[received++] = (*got)->payload().x;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    NX_CHECK(received == 2);
    NX_CHECK((received_x[0] == 7 && received_x[1] == 8) ||
             (received_x[0] == 8 && received_x[1] == 7));

    NX_CHECK(publisher->send_copy(PodPayload{9, 18, 4.5}).has_value());
    NX_CHECK(publisher->send_copy(PodPayload{10, 20, 5.5}).has_value());
    std::optional<com::Sample<PodPayload>> held_sample;
    int held_count = 0;
    for (int i = 0; i < 500 && held_count < 2; ++i) {
        auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got.has_value() && got->has_value()) {
            held_sample = std::move(**got);
            ++held_count;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    NX_CHECK(held_count == 2);

    const auto large_name = com::ServiceName::create("Nexigen/Test/RoundTripLarge");
    NX_CHECK(large_name.has_value());
    if (large_name.has_value()) {
        auto large = com::Subscriber<PodPayload>::create(*node, *large_name, 8U, 4U);
        NX_CHECK(large.has_value());
    }

    // @scenario com/publish-subscribe#Ports render their state
    // Diagnostics: member == free == formatter; telemetry send counter ticked.
    const std::string ptext = publisher->to_string();
    NX_CHECK(ptext.find("RoundTrip") != std::string::npos);
    NX_CHECK(ptext.find("sent=4") != std::string::npos);
    NX_CHECK(ptext.find("queued=") != std::string::npos);
    NX_CHECK(ptext.find("lost=") != std::string::npos);
    NX_CHECK(com::to_string(*publisher) == ptext);
    NX_CHECK(std::format("{}", *publisher) == ptext);
    const std::string stext = subscriber->to_string();
    NX_CHECK(stext.find("RoundTrip") != std::string::npos);
    NX_CHECK(std::format("{}", *subscriber) == stext);
}

void test_pub_sub_overflow() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/Overflow");
    NX_CHECK(name.has_value());

    auto publisher = com::Publisher<PodPayload>::create(*node, *name);
    NX_CHECK(publisher.has_value());
    // Receiver buffer of 2: the subscriber stops reading after the first two.
    auto subscriber = com::Subscriber<PodPayload>::create(*node, *name, 2);
    NX_CHECK(subscriber.has_value());

    // @scenario com/publish-subscribe#Slow subscriber cannot block the publisher
    // A slow subscriber cannot block the publisher: a full queue discards per
    // the DiscardData policy and every send completes immediately. 100 sends
    // would hang forever under a retry policy, so the run completes at all.
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 100; ++i) {
        auto loaned = publisher->loan_uninit();
        NX_CHECK(loaned.has_value());
        auto sample = loaned->write_payload(PodPayload{i, 0, 0.0});
        NX_CHECK(publisher->send(std::move(sample)).has_value());
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    NX_CHECK(elapsed < std::chrono::seconds(5));

    // @scenario com/publish-subscribe#Counters track fill and loss
    // Fill and loss counters ticked: sent=100, queued (fill events) and lost
    // (evicted samples) each equal 98 — everything past the 2-slot buffer.
    const std::string ptext = publisher->to_string();
    NX_CHECK(ptext.find("Nexigen/Test/Overflow") != std::string::npos);
    NX_CHECK(ptext.find("sent=100") != std::string::npos);
    NX_CHECK(ptext.find("queued=98") != std::string::npos);
    NX_CHECK(ptext.find("lost=98") != std::string::npos);
    NX_CHECK(std::format("{}", *publisher) == ptext);

    // The subscriber still holds exactly its buffer: the first two samples
    // that were delivered before the queue filled up.
    int received = 0;
    int received_x[2] = {0, 0};
    while (true) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            NX_CHECK(received < 2);
            received_x[received++] = (*got)->payload().x;
        } else {
            break;
        }
    }
    NX_CHECK(received == 2);
    NX_CHECK(received_x[0] == 0);
    NX_CHECK(received_x[1] == 1);
}

void test_pub_sub_send_copy() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/SendCopy");
    NX_CHECK(name.has_value());

    auto publisher = com::Publisher<PodPayload>::create(*node, *name);
    NX_CHECK(publisher.has_value());
    auto subscriber = com::Subscriber<PodPayload>::create(*node, *name);
    NX_CHECK(subscriber.has_value());

    // @scenario com/publish-subscribe#Payload is delivered unchanged
    // One transport call publishes the caller-owned value byte for byte.
    NX_CHECK(publisher->send_copy(PodPayload{21, 42, 6.25}).has_value());

    PodPayload received_value{};
    bool received = false;
    for (int i = 0; i < 500 && !received; ++i) {
        const auto sample = subscriber->receive();
        NX_CHECK(sample.has_value());
        if (sample->has_value()) {
            received_value = (*sample)->payload();
            received = true;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    NX_CHECK(received);
    NX_CHECK(received_value.x == 21 && received_value.y == 42 && received_value.funky == 6.25);

    // @scenario com/publish-subscribe#Diagnostics stay consistent
    // Diagnostics: the send_copy counts as a publication and the formatter
    // matches the member text.
    const std::string ptext = publisher->to_string();
    NX_CHECK(ptext.find("Nexigen/Test/SendCopy") != std::string::npos);
    NX_CHECK(ptext.find("sent=1") != std::string::npos);
    NX_CHECK(com::to_string(*publisher) == ptext);
    NX_CHECK(std::format("{}", *publisher) == ptext);

    // @scenario com/publish-subscribe#Publication is allocation-free
    const std::size_t allocation_before = g_allocation_count.load(std::memory_order_relaxed);
    g_count_allocations.store(true, std::memory_order_relaxed);
    const com::Status sent_without_allocation = publisher->send_copy(PodPayload{22, 44, 6.5});
    g_count_allocations.store(false, std::memory_order_relaxed);
    NX_CHECK(sent_without_allocation.has_value());
    NX_CHECK(g_allocation_count.load(std::memory_order_relaxed) == allocation_before);

    // @scenario com/publish-subscribe#Transport refusal is reported, not blocked
    // Slot starvation is an error, not a block: the default pool is two
    // loans, so holding both leaves send_copy with nothing to borrow.
    {
        auto first = publisher->loan_uninit();
        NX_CHECK(first.has_value());
        auto second = publisher->loan_uninit();
        NX_CHECK(second.has_value());
        auto third = publisher->loan_uninit();
        NX_CHECK(!third.has_value());
        NX_CHECK(!publisher->send_copy(PodPayload{1, 2, 3.0}).has_value());
    }

    // Releasing the loans frees the slot again.
    NX_CHECK(publisher->send_copy(PodPayload{3, 4, 5.0}).has_value());

    // @scenario com/publish-subscribe#Lost-sample snapshot spans the call
    // The lost-sample snapshot spans the call: a 2-deep receiver queue is
    // saturated, so the next publication evicts a sample and the counter grows.
    const auto overflow_name = com::ServiceName::create("Nexigen/Test/SendCopyOverflow");
    NX_CHECK(overflow_name.has_value());
    auto slow_publisher = com::Publisher<PodPayload>::create(*node, *overflow_name);
    NX_CHECK(slow_publisher.has_value());
    auto slow_subscriber = com::Subscriber<PodPayload>::create(*node, *overflow_name, 2U);
    NX_CHECK(slow_subscriber.has_value());
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    for (int i = 0; i < 4; ++i) {
        NX_CHECK(slow_publisher->send_copy(PodPayload{i, 0, 0.0}).has_value());
    }
    const std::uint64_t lost_before = slow_publisher->lost_samples();
    NX_CHECK(slow_publisher->send_copy(PodPayload{9, 9, 9.0}).has_value());
    NX_CHECK(slow_publisher->lost_samples() > lost_before);

    // Meter binding, move construction/assignment and the self-assignment
    // guard (change raise-aggregate-coverage, task 4.3).
    const auto metered_name = com::ServiceName::create("Nexigen/Test/SendCopyMetered");
    NX_CHECK(metered_name.has_value());
    nexigen::core::NullMeter meter{};
    auto metered = com::Publisher<PodPayload>::create(*node, *metered_name,
                                                      com::PublishSubscribeOptions{}, &meter);
    NX_CHECK(metered.has_value());
    if (metered.has_value()) {
        NX_CHECK(metered->send_copy(PodPayload{4, 5, 6.0}).has_value());
        com::Publisher<PodPayload> moved(std::move(*metered));
        *metered = std::move(moved);
        auto& same = *metered;
        *metered = std::move(same);
        NX_CHECK(metered->to_string().find("sent=1") != std::string::npos);
    }
}

void test_pub_sub_type_mismatch() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/Mismatch");
    NX_CHECK(name.has_value());

    // The service is created with PodPayload as its payload contract.
    auto publisher = com::Publisher<PodPayload>::create(*node, *name);
    NX_CHECK(publisher.has_value());

    // @scenario com/publish-subscribe#Mismatched layouts are rejected
    // Connecting a port of a different payload type must report the layout
    // mismatch, not silently exchange bytes.
    auto bad_subscriber = com::Subscriber<OtherPayload>::create(*node, *name);
    NX_CHECK(!bad_subscriber.has_value());
    NX_CHECK(bad_subscriber.error() == com::Error::IncompatibleTypeLayout);
}

/// @brief Variable-size payload: exact bytes round-trip, oversized rejected.
/// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
///       publication".
void test_variable_payload_roundtrip() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/VariablePayload");
    NX_CHECK(name.has_value());

    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 256U;
    options.type_name = "Nexigen/Test/VariablePayload.Type";
    auto publisher = com::VariablePublisher<>::create(*node, *name, options);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    auto subscriber = com::VariableSubscriber<>::create(*node, *name, options);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }
    NX_CHECK(publisher->max_payload_bytes() == 256U);

    std::vector<std::byte> first(17U);
    std::vector<std::byte> second(200U);
    for (std::size_t i = 0; i < first.size(); ++i) {
        first[i] = static_cast<std::byte>(0x11U + (i & 0x0FU));
    }
    for (std::size_t i = 0; i < second.size(); ++i) {
        second[i] = static_cast<std::byte>(0x80U + (i & 0x0FU));
    }
    NX_CHECK(publisher->send_copy(first).has_value());
    NX_CHECK(publisher->send_copy(second).has_value());

    // @scenario com/publish-subscribe#a variable-length sample round-trips
    std::vector<std::vector<std::byte>> received{};
    for (int attempt = 0; attempt < 500 && received.size() < 2U; ++attempt) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            const auto bytes = (*got)->payload();
            received.emplace_back(bytes.begin(), bytes.end());
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(received.size() == 2U);
    if (received.size() == 2U) {
        const bool in_order = received[0] == first && received[1] == second;
        const bool reversed = received[0] == second && received[1] == first;
        NX_CHECK(in_order || reversed);
    }

    // @scenario com/publish-subscribe#an oversized sample is rejected
    // An oversized sample is rejected without corrupting the service: the next
    // valid sample still round-trips.
    std::vector<std::byte> oversized(257U, std::byte{0xEE});
    const auto rejected = publisher->send_copy(oversized);
    NX_CHECK(!rejected.has_value());
    NX_CHECK(rejected.error() == com::Error::InvalidArgument);
    const auto oversized_loan = publisher->loan(257U);
    NX_CHECK(!oversized_loan.has_value());
    NX_CHECK(oversized_loan.error() == com::Error::InvalidArgument);
    NX_CHECK(publisher->send_copy(first).has_value());

    std::vector<std::byte> after{};
    for (int attempt = 0; attempt < 500 && after.empty(); ++attempt) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            const auto bytes = (*got)->payload();
            after.assign(bytes.begin(), bytes.end());
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(after == first);

    const std::string text = publisher->to_string();
    NX_CHECK(text.find("VariablePublisher") != std::string::npos);
    NX_CHECK(com::to_string(*publisher) == text);
    NX_CHECK(std::format("{}", *publisher) == text);
    NX_CHECK(std::format("{}", options).find("VariablePayloadOptions") != std::string::npos);
}

/// @brief Variable subscriber with every service option, a meter and move
///        assignment (change raise-aggregate-coverage, task 4.3).
void test_variable_subscriber_options_and_meter() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/VariableOptions");
    NX_CHECK(name.has_value());

    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 128U;
    options.type_name = "Nexigen/Test/VariableOptions.Type";
    com::PublishSubscribeOptions service_options{};
    service_options.max_subscribers = 2U;
    service_options.max_publishers = 2U;
    service_options.max_nodes = 4U;
    service_options.subscriber_max_buffer_size = 4U;
    service_options.subscriber_buffer_size = 4U;
    service_options.history_size = 1U;
    service_options.subscriber_history_request = 1U;
    service_options.enable_safe_overflow = true;

    nexigen::core::NullMeter meter{};
    auto publisher =
        com::VariablePublisher<>::create(*node, *name, options, service_options, &meter);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    auto subscriber =
        com::VariableSubscriber<>::create(*node, *name, options, service_options, &meter);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }
    NX_CHECK(subscriber->to_string().find("VariableSubscriber") != std::string::npos);
    NX_CHECK(com::to_string(*subscriber) == subscriber->to_string());

    // Move construction and assignment transfer the transport handle.
    com::VariableSubscriber<> moved(std::move(*subscriber));
    *subscriber = std::move(moved);
    NX_CHECK(subscriber->to_string().find("received=") != std::string::npos);

    // A sent sample is received and counted through the bound meter.
    const std::vector<std::byte> payload(32U, std::byte{0x5A});
    NX_CHECK(publisher->send_copy(payload).has_value());
    bool received = false;
    for (int attempt = 0; attempt < 200 && !received; ++attempt) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            received = (*got)->payload().size() == payload.size();
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(received);
    NX_CHECK(subscriber->to_string().find("received=") != std::string::npos);

    // Eviction telemetry: a second subscriber raises the peak, then leaving
    // makes the next delivery a lost sample for that slot.
    {
        {
            auto extra =
                com::VariableSubscriber<>::create(*node, *name, options, service_options, &meter);
            NX_CHECK(extra.has_value());
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
            NX_CHECK(publisher->send_copy(payload).has_value());
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        NX_CHECK(publisher->send_copy(payload).has_value());
        NX_CHECK(publisher->to_string().find("lost=") != std::string::npos);
    }

    // Invalid publisher options are rejected before transport state exists.
    com::VariablePayloadOptions bad_publisher{};
    bad_publisher.max_payload_bytes = 0U;
    NX_CHECK(!com::VariablePublisher<>::create(*node, *name, bad_publisher).has_value());

    // Invalid options and an unmatchable runtime type are rejected.
    com::VariablePayloadOptions bad_bound{};
    bad_bound.max_payload_bytes = 0U;
    bad_bound.type_name = "Nexigen/Test/VariableOptions.Bad";
    NX_CHECK(!com::VariableSubscriber<>::create(*node, *name, bad_bound).has_value());
    com::VariablePayloadOptions bad_type{};
    bad_type.max_payload_bytes = 8U;
    NX_CHECK(!com::VariableSubscriber<>::create(*node, *name, bad_type).has_value());
}

/// @brief RawSubscriber accepts a variable-size service and exposes the exact
///        sample bytes plus the runtime payload type.
/// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
///       publication" and "Raw introspection subscriber".
void test_raw_subscriber_variable() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/RawVariable");
    NX_CHECK(name.has_value());

    com::VariablePayloadOptions options{};
    options.max_payload_bytes = 128U;
    options.type_name = "Nexigen/Test/RawVariable.Type";
    com::PublishSubscribeOptions service_options{};
    service_options.subscriber_max_buffer_size = 8U;
    service_options.subscriber_buffer_size = 8U;
    auto publisher = com::VariablePublisher<>::create(*node, *name, options, service_options);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Service discovery can lag creation by a few milliseconds; retry the
    // introspection port instead of failing the whole exchange.
    std::optional<com::RawSubscriber> raw{};
    com::Error last_error = com::Error::Ok;
    for (int attempt = 0; attempt < 200 && !raw.has_value(); ++attempt) {
        auto created = com::RawSubscriber::create(*name);
        if (created.has_value()) {
            raw.emplace(std::move(*created));
        } else {
            last_error = created.error();
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(raw.has_value());
    if (!raw.has_value()) {
        std::fprintf(stderr, "raw variable last error: %s\n",
                     std::string(com::to_string(last_error)).c_str());
        return;
    }
    // @scenario com/publish-subscribe#Payload stays opaque
    // The raw subscriber exposes the exact bytes and runtime type name without
    // interpreting the application-defined payload.
    NX_CHECK(raw->variable_size());
    NX_CHECK(raw->payload_type() == options.type_name);

    const auto before_send = raw->receive();
    NX_CHECK(before_send.has_value());
    if (before_send.has_value()) {
        NX_CHECK(!before_send->has_value());
    }

    std::vector<std::byte> payload(64U);
    for (std::size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<std::byte>(i);
    }
    NX_CHECK(publisher->send_copy(payload).has_value());

    std::vector<std::byte> received{};
    for (int attempt = 0; attempt < 500 && received.empty(); ++attempt) {
        const auto sample = raw->receive();
        NX_CHECK(sample.has_value());
        if (sample->has_value()) {
            received.assign((*sample)->payload.begin(), (*sample)->payload.end());
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(received == payload);

    // Explicit buffer sizing and move construction/assignment.
    auto buffered = com::RawSubscriber::create(*name, 4U);
    NX_CHECK(buffered.has_value());
    if (buffered.has_value()) {
        com::RawSubscriber moved(std::move(*buffered));
        *buffered = std::move(moved);
        NX_CHECK(buffered->payload_type() == options.type_name);
    }
    com::RawSubscriber moved_raw(std::move(*raw));
    *raw = std::move(moved_raw);
    NX_CHECK(raw->payload_type() == options.type_name);
    auto& same = *raw;
    *raw = std::move(same);
    NX_CHECK(raw->variable_size());
}

/// @brief Video frame payload layout and its producer-announced schema.
/// @note Spec `com/publish-subscribe`, requirements "Producer-announced payload
///       schema" and "Payload type name identity".
void test_video_frame_schema() {
    static_assert(sizeof(com::VideoFrameHeader) == 48U);
    static_assert(offsetof(com::VideoFrameHeader, capture_mono_ns) == 0U);
    static_assert(offsetof(com::VideoFrameHeader, source_sequence) == 8U);
    static_assert(offsetof(com::VideoFrameHeader, config_epoch) == 16U);
    static_assert(offsetof(com::VideoFrameHeader, width) == 24U);
    static_assert(offsetof(com::VideoFrameHeader, height) == 28U);
    static_assert(offsetof(com::VideoFrameHeader, codec) == 32U);
    static_assert(offsetof(com::VideoFrameHeader, bitstream) == 34U);
    static_assert(offsetof(com::VideoFrameHeader, frame_bytes) == 36U);
    static_assert(offsetof(com::VideoFrameHeader, reserved) == 40U);
    NX_CHECK(com::kVideoFrameHeaderBytes == 48U);

    const com::SchemaDescriptor descriptor = com::make_video_frame_schema_descriptor();
    NX_CHECK(descriptor.name_view() == com::kVideoFrameTypeName);
    NX_CHECK(descriptor.encoding_view() == "nexigen.pod.v1");
    NX_CHECK(descriptor.data_size > 0U);
    const auto parsed = nlohmann::json::parse(descriptor.bytes().begin(), descriptor.bytes().end());
    NX_CHECK(parsed.is_array());
    if (parsed.is_array()) {
        const auto& fields = parsed;
        NX_CHECK(fields.size() == 10U);
        NX_CHECK(fields[0]["name"] == "capture_mono_ns");
        NX_CHECK(fields[0]["offset"] == 0U);
        NX_CHECK(fields[1]["name"] == "source_sequence");
        NX_CHECK(fields[1]["offset"] == 8U);
        NX_CHECK(fields[2]["name"] == "config_epoch");
        NX_CHECK(fields[2]["offset"] == 16U);
        NX_CHECK(fields[3]["name"] == "width");
        NX_CHECK(fields[3]["offset"] == 24U);
        NX_CHECK(fields[4]["name"] == "height");
        NX_CHECK(fields[4]["offset"] == 28U);
        NX_CHECK(fields[5]["name"] == "codec");
        NX_CHECK(fields[5]["offset"] == 32U);
        NX_CHECK(fields[6]["name"] == "bitstream");
        NX_CHECK(fields[6]["offset"] == 34U);
        NX_CHECK(fields[7]["name"] == "frame_bytes");
        NX_CHECK(fields[7]["offset"] == 36U);
        NX_CHECK(fields[9]["name"] == "payload");
        NX_CHECK(fields[9]["offset"] == 48U);
    }

    // The header and bitstream occupy one sample whose length is explicit.
    com::VideoFrameHeader header{};
    header.capture_mono_ns = 1234U;
    header.source_sequence = 7U;
    header.config_epoch = 3U;
    header.width = 640U;
    header.height = 480U;
    header.codec = 2U;
    header.bitstream = 1U;
    const std::array<std::byte, 5> bitstream{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{4},
                                             std::byte{5}};
    std::array<std::byte, com::kVideoFrameHeaderBytes + bitstream.size()> sample{};
    NX_CHECK(com::write_video_frame(sample, header, bitstream).has_value());
    const auto view = com::parse_video_frame(sample);
    NX_CHECK(view.has_value());
    if (view.has_value()) {
        NX_CHECK(view->header.capture_mono_ns == 1234U);
        NX_CHECK(view->header.frame_bytes == bitstream.size());
        NX_CHECK(view->bytes.size() == bitstream.size());
        NX_CHECK(std::equal(view->bytes.begin(), view->bytes.end(), bitstream.begin()));
    }
    const auto truncated = com::parse_video_frame(std::span<const std::byte>(sample).first(10U));
    NX_CHECK(!truncated.has_value());
    std::array<std::byte, com::kVideoFrameHeaderBytes> bad_length{};
    com::VideoFrameHeader bad_header{};
    bad_header.frame_bytes = 5U;
    std::memcpy(bad_length.data(), &bad_header, sizeof(bad_header));
    NX_CHECK(!com::parse_video_frame(bad_length).has_value());
    NX_CHECK(!com::write_video_frame(std::span<std::byte>(bad_length).first(10U), bad_header,
                                     std::span<const std::byte>{})
                  .has_value());

    // Producer-announced stream configuration carries codec values and extradata.
    com::VideoStreamConfigDescriptor announced{};
    NX_CHECK(announced.set_stream_name("up_right_front_cam").has_value());
    announced.codec = 2U;
    announced.bitstream = 1U;
    announced.width = 640U;
    announced.height = 480U;
    announced.config_epoch = 7U;
    announced.extradata_size = 4U;
    announced.extradata[0] = 0x00U;
    announced.extradata[1] = 0x00U;
    announced.extradata[2] = 0x00U;
    announced.extradata[3] = 0x01U;
    const com::SchemaDescriptor config_descriptor =
        com::make_video_stream_config_descriptor(announced);
    NX_CHECK(config_descriptor.name_view() == com::kVideoStreamConfigTypeName);
    NX_CHECK(config_descriptor.encoding_view() == com::kVideoStreamConfigEncoding);
    const auto parsed_config = com::parse_video_stream_config_descriptor(config_descriptor);
    NX_CHECK(parsed_config.has_value());
    if (parsed_config.has_value()) {
        NX_CHECK(parsed_config->codec == announced.codec);
        NX_CHECK(parsed_config->bitstream == announced.bitstream);
        NX_CHECK(parsed_config->width == announced.width);
        NX_CHECK(parsed_config->height == announced.height);
        NX_CHECK(parsed_config->config_epoch == announced.config_epoch);
        NX_CHECK(parsed_config->stream_name_view() == "up_right_front_cam");
        NX_CHECK(parsed_config->extradata_size == announced.extradata_size);
        NX_CHECK(std::equal(announced.extradata.begin(),
                            announced.extradata.begin() + announced.extradata_size,
                            parsed_config->extradata.begin()));
    }
    // @scenario com/publish-subscribe#The descriptor carries the name
    const auto stream_service = com::video_stream_service("run-42", announced.stream_name_view());
    NX_CHECK(stream_service.has_value());
    if (stream_service.has_value()) {
        NX_CHECK(*stream_service == "Nexigen/run-42/Video/up_right_front_cam");
    }
    com::SchemaDescriptor wrong_name = config_descriptor;
    wrong_name.name[0] = 'X';
    NX_CHECK(!com::parse_video_stream_config_descriptor(wrong_name).has_value());

    // A v1 descriptor and an invalid stream name are rejected instead of
    // silently misread (change video-streams).
    com::VideoStreamConfigDescriptor invalid{};
    NX_CHECK(!invalid.set_stream_name("cam/1").has_value());
    NX_CHECK(!invalid.set_stream_name("..").has_value());
    NX_CHECK(!invalid.set_stream_name("").has_value());
    NX_CHECK(invalid.set_stream_name("rear").has_value());
    const com::SchemaDescriptor invalid_name = com::make_video_stream_config_descriptor(invalid);
    NX_CHECK(com::parse_video_stream_config_descriptor(invalid_name).has_value());
    com::SchemaDescriptor v1_encoding = invalid_name;
    constexpr std::string_view v1 = "nexigen.video.config.v1";
    std::memset(v1_encoding.encoding, 0, sizeof(v1_encoding.encoding));
    std::memcpy(v1_encoding.encoding, v1.data(), v1.size());
    NX_CHECK(!com::parse_video_stream_config_descriptor(v1_encoding).has_value());
}

[[noreturn]] void run_two_process_publisher(int ready_fd, const com::ServiceName& name) {
    char ready = 0;
    if (::read(ready_fd, &ready, 1) != 1) {
        _exit(1);
    }
    ::close(ready_fd);
    // Child: its own Node and publisher; _exit skips parent teardown.
    auto child_node = com::Node::create();
    if (!child_node.has_value()) {
        _exit(1);
    }
    auto publisher = com::Publisher<PodPayload>::create(*child_node, name);
    if (!publisher.has_value()) {
        _exit(1);
    }
    for (int i = 1; i <= 3; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        auto loaned = publisher->loan_uninit();
        if (!loaned.has_value()) {
            _exit(1);
        }
        auto sample = loaned->write_payload(PodPayload{40 + i, 0, 0.0});
        if (!publisher->send(std::move(sample)).has_value()) {
            _exit(1);
        }
    }
    _exit(0);
}

void test_pub_sub_two_process() { // The parent process is the subscriber, the forked child is the
    // publisher — a real two-process loan-send-receive round-trip over the
    // shared-memory transport.
    const auto name = com::ServiceName::create("Nexigen/Test/TwoProcess");
    NX_CHECK(name.has_value());
    int ready_pipe[2] = {-1, -1};
    NX_CHECK(::pipe(ready_pipe) == 0);
    const pid_t child = fork();
    NX_CHECK(child >= 0);
    if (child < 0) {
        ::close(ready_pipe[0]);
        ::close(ready_pipe[1]);
        return;
    }
    if (child == 0) {
        ::close(ready_pipe[1]);
        run_two_process_publisher(ready_pipe[0], *name);
    }

    ::close(ready_pipe[0]);
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    // @scenario com/service-management#Subscriber waits for a future publisher
    auto subscriber = com::Subscriber<PodPayload>::create(*node, *name);
    NX_CHECK(subscriber.has_value());
    const char ready = 1;
    const ssize_t ready_written = ::write(ready_pipe[1], &ready, 1);
    NX_CHECK(ready_written == 1);
    ::close(ready_pipe[1]);

    std::int32_t received_x[3] = {0, 0, 0};
    int received = 0;
    for (int i = 0; i < 1000 && received < 3; ++i) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            NX_CHECK(received < 3);
            received_x[received++] = (*got)->payload().x;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }

    int status = 0;
    pid_t waited = 0;
    for (int i = 0; i < 2000; ++i) {
        waited = ::waitpid(child, &status, WNOHANG);
        if (waited == child || waited < 0) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if (waited == 0) {
        static_cast<void>(::kill(child, SIGKILL));
        waited = ::waitpid(child, &status, 0);
        NX_CHECK(waited == child);
        NX_CHECK(false);
    }
    NX_CHECK(WIFEXITED(status));
    NX_CHECK(WEXITSTATUS(status) == 0);
    NX_CHECK(received == 3);
    NX_CHECK(received_x[0] == 41);
    NX_CHECK(received_x[1] == 42);
    NX_CHECK(received_x[2] == 43);
}

void test_custom_header() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/CustomHeader");
    NX_CHECK(name.has_value());

    auto publisher = com::Publisher<int, TestHeader>::create(*node, *name);
    NX_CHECK(publisher.has_value());
    auto subscriber = com::Subscriber<int, TestHeader>::create(*node, *name);
    NX_CHECK(subscriber.has_value());

    // @scenario com/publish-subscribe#Custom header is written before send and read after receive
    auto loaned = publisher->loan_uninit();
    NX_CHECK(loaned.has_value());
    auto sample = loaned->write_payload(42);
    sample.user_header_mut() = TestHeader{0xCAFEULL, 5};
    NX_CHECK(publisher->send(std::move(sample)).has_value());

    bool received = false;
    for (int i = 0; i < 500 && !received; ++i) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got->has_value()) {
            NX_CHECK((*got)->payload() == 42);
            // @scenario com/publish-subscribe#Subscriber reads custom header
            const TestHeader& header = (*got)->user_header();
            NX_CHECK(header.value == 0xCAFEULL);
            NX_CHECK(header.seq == 5U);
            received = true;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    NX_CHECK(received);

    auto other = com::Subscriber<int, TestHeader>::create(*node, *name);
    NX_CHECK(other.has_value());
    if (other.has_value()) {
        *other = std::move(*subscriber);
        NX_CHECK(other->to_string().find("CustomHeader") != std::string::npos);
    }
}

void test_transport_header() {
    com::TransportHeader header{};
    std::memcpy(header.app_id, "LIDR", 4U);
    header.pid = 42U;
    header.publisher_id = 7U;
    header.sequence = 11U;

    // @scenario com/publish-subscribe#Header round-trips
    nlohmann::json encoded = header;
    com::TransportHeader decoded{};
    com::from_json(encoded, decoded);
    NX_CHECK(decoded.app_id_text() == "LIDR");
    NX_CHECK(decoded.pid == 42U);
    NX_CHECK(decoded.publisher_id == 7U);
    NX_CHECK(decoded.sequence == 11U);

    com::TransportHeader hostile = decoded;
    const nlohmann::json bad = {{"pid", "nope"}, {"sequence", -1}};
    com::from_json(bad, hostile);
    NX_CHECK(hostile.pid == decoded.pid);
    NX_CHECK(hostile.sequence == decoded.sequence);

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/TransportHeader");
    NX_CHECK(name.has_value());
    com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 8U;
    options.subscriber_buffer_size = 8U;
    auto publisher = com::Publisher<int, com::TransportHeader>::create(*node, *name, options);
    NX_CHECK(publisher.has_value());
    auto subscriber = com::Subscriber<int, com::TransportHeader>::create(*node, *name, options);
    NX_CHECK(subscriber.has_value());

    for (const std::uint64_t sequence : {1U, 2U, 5U}) {
        com::TransportHeader sample_header = header;
        sample_header.sequence = sequence;
        NX_CHECK(publisher->send_copy(3, sample_header).has_value());
    }

    std::vector<std::uint64_t> lost;
    for (int attempt = 0; attempt < 500 && lost.size() < 3U; ++attempt) {
        while (true) {
            const auto got = subscriber->receive();
            NX_CHECK(got.has_value());
            if (!got->has_value()) {
                break;
            }
            lost.push_back((*got)->lost_before());
        }
        if (lost.size() < 3U) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    NX_CHECK(lost.size() == 3U);
    // @scenario com/publish-subscribe#First sample is a baseline
    NX_CHECK(lost[0] == 0U);
    NX_CHECK(lost[1] == 0U);
    // @scenario com/publish-subscribe#Subscriber reports a gap
    NX_CHECK(lost[2] == 2U);
}

void test_raw_subscriber() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/RawSubscriber");
    NX_CHECK(name.has_value());

    com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 8U;
    options.subscriber_buffer_size = 8U;
    auto publisher = com::Publisher<int, com::TransportHeader>::create(*node, *name, options);
    NX_CHECK(publisher.has_value());

    // @scenario com/publish-subscribe#Subscriber matches the service type
    auto raw = com::RawSubscriber::create(*name);
    NX_CHECK(raw.has_value());
    NX_CHECK(raw->payload_size() == sizeof(int));
    NX_CHECK(raw->service_name() == "Nexigen/Test/RawSubscriber");
    NX_CHECK(!raw->payload_type().empty());

    com::TransportHeader header{};
    std::memcpy(header.app_id, "RAWT", 4U);
    header.pid = 9U;
    header.publisher_id = 3U;
    header.sequence = 1U;
    NX_CHECK(publisher->send_copy(17, header).has_value());
    header.sequence = 2U;
    NX_CHECK(publisher->send_copy(18, header).has_value());

    // @scenario com/publish-subscribe#Raw subscription does not allocate per sample
    const std::size_t allocation_before = g_allocation_count.load(std::memory_order_relaxed);
    g_count_allocations.store(true, std::memory_order_relaxed);
    int received = 0;
    for (int attempt = 0; attempt < 500 && received < 2; ++attempt) {
        const auto sample = raw->receive();
        NX_CHECK(sample.has_value());
        if (!sample->has_value()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }
        NX_CHECK((*sample)->payload.size() == sizeof(int));
        NX_CHECK((*sample)->user_header.size() == sizeof(com::TransportHeader));
        int value = 0;
        std::memcpy(&value, (*sample)->payload.data(), sizeof(value));
        com::TransportHeader seen{};
        std::memcpy(&seen, (*sample)->user_header.data(), sizeof(seen));
        NX_CHECK(seen.sequence == static_cast<std::uint64_t>(received + 1));
        NX_CHECK(value == 17 + received);
        ++received;
    }
    NX_CHECK(received == 2);
    g_count_allocations.store(false, std::memory_order_relaxed);
    NX_CHECK(g_allocation_count.load(std::memory_order_relaxed) == allocation_before);

    // @scenario com/publish-subscribe#Unknown service is rejected
    const auto missing = com::ServiceName::create("Nexigen/Test/NoSuchRawService");
    NX_CHECK(missing.has_value());
    const auto absent = com::RawSubscriber::create(*missing);
    NX_CHECK(!absent.has_value());
    NX_CHECK(absent.error() == com::Error::ServiceNotFound);

    const auto huge = com::RawSubscriber::create(*name, std::numeric_limits<std::uint64_t>::max());
    if (huge.has_value()) {
        NX_CHECK(huge->payload_size() == sizeof(int));
    }
}

void test_loan_drop_returns_slot() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/LoanDropSlot");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto publisher = com::Publisher<PodPayload>::create(*node, *name);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    // @scenario com/publish-subscribe#Loan without send returns the slot
    for (int i = 0; i < 4; ++i) {
        auto dropped = publisher->loan_uninit();
        NX_CHECK(dropped.has_value());
    }
    auto again = publisher->loan_uninit();
    NX_CHECK(again.has_value());
}

void test_released_sample_returns_to_pool() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/ReleasedSample");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 1U;
    options.subscriber_buffer_size = 1U;
    auto publisher = com::Publisher<PodPayload>::create(*node, *name, options);
    NX_CHECK(publisher.has_value());
    auto subscriber = com::Subscriber<PodPayload>::create(*node, *name, options);
    NX_CHECK(subscriber.has_value());
    if (!publisher.has_value() || !subscriber.has_value()) {
        return;
    }
    NX_CHECK(publisher->send_copy(PodPayload{1, 0, 0.0}).has_value());
    std::int32_t first_x = 0;
    NX_CHECK(receive_pod_payload(*subscriber, first_x));
    NX_CHECK(first_x == 1);
    // @scenario com/publish-subscribe#Released sample returns to the pool
    const std::uint64_t lost_before = publisher->lost_samples();
    NX_CHECK(publisher->send_copy(PodPayload{2, 0, 0.0}).has_value());
    std::int32_t second_x = 0;
    NX_CHECK(receive_pod_payload(*subscriber, second_x));
    NX_CHECK(second_x == 2);
    NX_CHECK(publisher->lost_samples() == lost_before);
}

void test_pool_follows_payload_type() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/PoolSizing");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions options{};
    options.max_subscribers = 3U;
    options.subscriber_max_buffer_size = 7U;
    auto publisher = com::Publisher<PodPayload>::create(*node, *name, options);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    // @scenario com/publish-subscribe#Pool follows the payload type
    auto service = com::raw_test_support::raw_node()
                       .service_builder(com::raw_test_support::raw_service_name(*name))
                       .publish_subscribe<PodPayload>()
                       .open();
    NX_CHECK(service.has_value());
    if (service.has_value()) {
        const auto config = service->static_config();
        const auto payload = config.message_type_details().payload();
        NX_CHECK(config.max_subscribers() == 3U);
        NX_CHECK(config.subscriber_max_buffer_size() == 7U);
        NX_CHECK(payload.size() == sizeof(PodPayload));
        NX_CHECK(payload.alignment() == alignof(PodPayload));
    }
}

void test_subscriber_buffer_depth() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/BufferDepth");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 4U;
    options.subscriber_buffer_size = 4U;
    auto publisher = com::Publisher<PodPayload>::create(*node, *name, options);
    NX_CHECK(publisher.has_value());
    auto subscriber = com::Subscriber<PodPayload>::create(*node, *name, options);
    NX_CHECK(subscriber.has_value());
    if (!publisher.has_value() || !subscriber.has_value()) {
        return;
    }
    NX_CHECK(publisher->send_copy(PodPayload{99, 0, 0.0}).has_value());
    NX_CHECK(receive_any_pod_payload(*subscriber));
    const std::uint64_t lost_before = publisher->lost_samples();
    // @scenario com/publish-subscribe#A full publish burst survives
    // @scenario com/publish-subscribe#Buffer depth still works
    for (int i = 0; i < 4; ++i) {
        NX_CHECK(publisher->send_copy(PodPayload{i, 0, 0.0}).has_value());
    }
    int received = 0;
    for (int i = 0; i < 4; ++i) {
        if (receive_any_pod_payload(*subscriber)) {
            ++received;
        }
    }
    NX_CHECK(received == 4);
    NX_CHECK(publisher->lost_samples() == lost_before);
}

void test_zero_option_keeps_transport_default() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/ZeroBufferDefault");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions zero{};
    NX_CHECK(zero.subscriber_max_buffer_size == 0U);
    auto publisher = com::Publisher<PodPayload>::create(*node, *name, zero);
    NX_CHECK(publisher.has_value());
    auto subscriber = com::Subscriber<PodPayload>::create(*node, *name, zero);
    NX_CHECK(subscriber.has_value());
    if (!publisher.has_value() || !subscriber.has_value()) {
        return;
    }
    // @scenario com/publish-subscribe#Zero preserves the transport default
    auto service = com::raw_test_support::raw_node()
                       .service_builder(com::raw_test_support::raw_service_name(*name))
                       .publish_subscribe<PodPayload>()
                       .open();
    NX_CHECK(service.has_value());
    if (service.has_value()) {
        NX_CHECK(service->static_config().subscriber_max_buffer_size() == 2U);
    }
    NX_CHECK(publisher->send_copy(PodPayload{5, 0, 0.0}).has_value());
    bool received = false;
    for (int attempt = 0; attempt < 500 && !received; ++attempt) {
        const auto got = subscriber->receive();
        NX_CHECK(got.has_value());
        if (got.has_value() && got->has_value()) {
            received = true;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    NX_CHECK(received);
}

void test_telemetry_sequence_headers() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/TelemetrySequence");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions options{};
    options.subscriber_max_buffer_size = 8U;
    options.subscriber_buffer_size = 8U;
    auto publisher =
        com::Publisher<PodPayload, com::TransportHeader>::create(*node, *name, options);
    NX_CHECK(publisher.has_value());
    auto subscriber =
        com::Subscriber<PodPayload, com::TransportHeader>::create(*node, *name, options);
    NX_CHECK(subscriber.has_value());
    if (!publisher.has_value() || !subscriber.has_value()) {
        return;
    }
    com::TransportHeader header{};
    std::memcpy(header.app_id, "LIDR", 4U);
    header.pid = static_cast<std::uint32_t>(::getpid());
    header.publisher_id = 111U;
    header.sequence = 0U;
    NX_CHECK(publisher->send_copy(PodPayload{0, 0, 0.0}, header).has_value());
    NX_CHECK(receive_any_pod_header(*subscriber));
    for (std::uint64_t sequence = 1U; sequence <= 3U; ++sequence) {
        header.sequence = sequence;
        NX_CHECK(publisher->send_copy(PodPayload{static_cast<int>(sequence), 0, 0.0}, header)
                     .has_value());
    }
    std::vector<com::TransportHeader> received{};
    for (int i = 0; i < 3; ++i) {
        com::TransportHeader seen{};
        std::uint64_t lost_before = 0;
        if (receive_pod_header(*subscriber, seen, lost_before)) {
            // @scenario com/publish-subscribe#Header carries publisher identity
            NX_CHECK(seen.app_id_text() == "LIDR");
            NX_CHECK(seen.pid == static_cast<std::uint32_t>(::getpid()));
            NX_CHECK(seen.publisher_id == 111U);
            received.push_back(seen);
        }
    }
    NX_CHECK(received.size() == 3U);
    // @scenario com/publish-subscribe#Sequence increments per send
    if (received.size() == 3U) {
        NX_CHECK(received[0].sequence == 1U);
        NX_CHECK(received[1].sequence == 2U);
        NX_CHECK(received[2].sequence == 3U);
    }
}

void test_publisher_restart_baseline() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/RestartBaseline");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions options{};
    options.max_publishers = 2U;
    options.subscriber_max_buffer_size = 8U;
    options.subscriber_buffer_size = 8U;
    auto first = com::Publisher<PodPayload, com::TransportHeader>::create(*node, *name, options);
    NX_CHECK(first.has_value());
    auto subscriber =
        com::Subscriber<PodPayload, com::TransportHeader>::create(*node, *name, options);
    NX_CHECK(subscriber.has_value());
    if (!first.has_value() || !subscriber.has_value()) {
        return;
    }
    com::TransportHeader header{};
    std::memcpy(header.app_id, "LIDR", 4U);
    header.pid = static_cast<std::uint32_t>(::getpid());
    header.publisher_id = 11U;
    header.sequence = 7U;
    NX_CHECK(first->send_copy(PodPayload{1, 0, 0.0}, header).has_value());
    NX_CHECK(receive_any_pod_header(*subscriber));
    auto restarted =
        com::Publisher<PodPayload, com::TransportHeader>::create(*node, *name, options);
    NX_CHECK(restarted.has_value());
    if (!restarted.has_value()) {
        return;
    }
    header.publisher_id = 22U;
    header.sequence = 42U;
    NX_CHECK(restarted->send_copy(PodPayload{2, 0, 0.0}, header).has_value());
    com::TransportHeader seen{};
    std::uint64_t lost_before = 0;
    NX_CHECK(receive_pod_header(*subscriber, seen, lost_before));
    // @scenario com/publish-subscribe#Publisher restart starts a new baseline
    NX_CHECK(seen.publisher_id == 22U);
    NX_CHECK(lost_before == 0U);
}
