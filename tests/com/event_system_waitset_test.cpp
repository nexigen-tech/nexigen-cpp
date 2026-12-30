#include "event_system_test_support.hpp"

class SignalingDrainConsumer final : public com::IEventConsumer {
public:
    SignalingDrainConsumer(com::EventListener listener, std::atomic<bool>& entered) noexcept
        : listener_(std::move(listener)), entered_(&entered) {}

    [[nodiscard]] com::Status drain() noexcept override {
        entered_->store(true, std::memory_order_release);
        return {};
    }

    [[nodiscard]] com::Status consume_activation() noexcept override { return {}; }

    [[nodiscard]] const com::EventListener& listener() const noexcept override { return listener_; }

    [[nodiscard]] bool attached_to_set() const noexcept override { return attached_; }

    void set_attached_to_set(bool attached) noexcept override { attached_ = attached; }

    [[nodiscard]] std::uint64_t received() const noexcept override { return 0U; }

    [[nodiscard]] std::string to_string() const override { return "SignalingDrainConsumer()"; }

private:
    com::EventListener listener_;
    std::atomic<bool>* entered_;
    bool attached_{false};
};

void test_consumer_set() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto channels = make_channel_pair(*node);
    NX_CHECK(channels.has_value());
    if (!channels.has_value()) {
        return;
    }
    auto& channel_a = channels->data;
    auto& channel_b = channels->other;

    std::size_t received_a = 0;
    std::size_t received_b = 0;
    auto consumer_a =
        channel_a.consumer([&received_a](const com::EventHeader&, const Pod&) { ++received_a; },
                           [](const com::LossInfo&) {});
    auto consumer_b =
        channel_b.consumer([&received_b](const com::EventHeader&, const Other&) { ++received_b; },
                           [](const com::LossInfo&) {});
    NX_CHECK(consumer_a.has_value() && consumer_b.has_value());
    if (!consumer_a.has_value() || !consumer_b.has_value()) {
        return;
    }

    com::EventConsumerSet<2> set{*node};
    NX_CHECK(static_cast<bool>(set));
    NX_CHECK(set.status().has_value());
    NX_CHECK(set.attach(*consumer_a).has_value());
    NX_CHECK(set.attach(*consumer_b).has_value());
    NX_CHECK(set.size() == 2U);
    // @scenario com/event-system#Consumer modes are exclusive
    NX_CHECK(!consumer_a->wait().has_value());
    const auto exclusive = consumer_a->wait();
    NX_CHECK(!exclusive.has_value() && exclusive.error() == com::Error::InvalidState);

    NX_CHECK(set.detach(*consumer_b).has_value());
    NX_CHECK(set.size() == 1U);
    NX_CHECK(std::format("{}", set) == set.to_string());
    NX_CHECK(set.detach(*consumer_a).has_value());
    NX_CHECK(set.size() == 0U);
}

void test_consumer_set_delivery() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto channels = make_channel_pair(*node);
    NX_CHECK(channels.has_value());
    if (!channels.has_value()) {
        return;
    }
    auto& channel_a = channels->data;
    auto& channel_b = channels->other;

    std::size_t received_a = 0;
    std::size_t received_b = 0;
    auto consumer_a =
        channel_a.consumer([&received_a](const com::EventHeader&, const Pod&) { ++received_a; },
                           [](const com::LossInfo&) {});
    auto consumer_b =
        channel_b.consumer([&received_b](const com::EventHeader&, const Other&) { ++received_b; },
                           [](const com::LossInfo&) {});
    NX_CHECK(consumer_a.has_value() && consumer_b.has_value());
    if (!consumer_a.has_value() || !consumer_b.has_value()) {
        return;
    }

    com::EventConsumerSet<2> set{*node};
    NX_CHECK(static_cast<bool>(set));
    NX_CHECK(set.attach(*consumer_a).has_value());
    NX_CHECK(set.attach(*consumer_b).has_value());

    auto producer_a = channel_a.producer();
    auto producer_b = channel_b.producer();
    NX_CHECK(producer_a.has_value() && producer_b.has_value());
    if (!producer_a.has_value() || !producer_b.has_value()) {
        return;
    }
    NX_CHECK(producer_a->publish_now(Pod{1U, 0U}, 1U).has_value());
    NX_CHECK(producer_b->publish_now(Other{2U}, 2U).has_value());
    const auto outcome = set.wait_for(std::chrono::milliseconds{200});
    NX_CHECK(outcome.has_value());
    if (outcome.has_value()) {
        NX_CHECK(*outcome == com::WaitOutcome::Events || *outcome == com::WaitOutcome::WokenUp);
    }
    NX_CHECK(received_a + received_b >= 1U);

    NX_CHECK(producer_a->publish_now(Pod{3U, 0U}, 3U).has_value());
    const auto blocking = set.wait();
    NX_CHECK(blocking.has_value());
    if (blocking.has_value()) {
        NX_CHECK(*blocking == com::WaitOutcome::Events);
    }
}

void test_consumer_set_capacity() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name_a = make_name("capacity-a");
    auto name_b = make_name("capacity-b");
    NX_CHECK(name_a.has_value() && name_b.has_value());
    if (!name_a.has_value() || !name_b.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    auto channel_a_result = com::EventChannel<Pod>::create(*node, *name_a, config);
    auto channel_b_result = com::EventChannel<Other>::create(*node, *name_b, config);
    NX_CHECK(channel_a_result.has_value() && channel_b_result.has_value());
    if (!channel_a_result.has_value() || !channel_b_result.has_value()) {
        return;
    }
    auto& channel_a = *channel_a_result;
    auto& channel_b = *channel_b_result;
    auto consumer_a =
        channel_a.consumer([](const com::EventHeader&, const Pod&) {}, [](const com::LossInfo&) {});
    auto consumer_b = channel_b.consumer([](const com::EventHeader&, const Other&) {},
                                         [](const com::LossInfo&) {});
    NX_CHECK(consumer_a.has_value() && consumer_b.has_value());
    if (!consumer_a.has_value() || !consumer_b.has_value()) {
        return;
    }
    com::EventConsumerSet<1> small{*node};
    NX_CHECK(static_cast<bool>(small));
    NX_CHECK(small.status().has_value());
    NX_CHECK(small.attach(*consumer_a).has_value());
    NX_CHECK(!small.attach(*consumer_b).has_value());
}

void test_idle_wait_no_spin() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    com::EventConsumerSet<1> set{*node};
    NX_CHECK(static_cast<bool>(set));
    if (!set) {
        return;
    }
    const auto warmup = set.wait_for(std::chrono::milliseconds{10});
    NX_CHECK(warmup.has_value());
    if (warmup.has_value()) {
        NX_CHECK(*warmup == com::WaitOutcome::Timeout);
    }

    // @scenario com/event-system#Idle wait does not spin
    const std::uint64_t cpu_before = thread_cpu_time_ns();
    const auto outcome = set.wait_for(std::chrono::milliseconds{100});
    const std::uint64_t cpu_after = thread_cpu_time_ns();
    NX_CHECK(outcome.has_value());
    if (outcome.has_value()) {
        NX_CHECK(*outcome == com::WaitOutcome::Timeout);
    }
    NX_CHECK(cpu_after >= cpu_before);
    if (cpu_after >= cpu_before) {
        NX_CHECK(cpu_after - cpu_before < 50'000'000ULL);
    }
}

// @scenario com/event-system#Fired consumer activation is consumed
void test_fired_consumer_wait_no_spin() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto channels = make_channel_pair(*node);
    NX_CHECK(channels.has_value());
    if (!channels.has_value()) {
        return;
    }
    auto& channel = channels->data;
    std::size_t received = 0;
    auto consumer =
        channel.consumer([&received](const com::EventHeader&, const Pod&) { ++received; },
                         [](const com::LossInfo&) {});
    auto producer = channel.producer();
    NX_CHECK(consumer.has_value() && producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }
    com::EventConsumerSet<1> set{*node};
    NX_CHECK(static_cast<bool>(set));
    NX_CHECK(set.attach(*consumer).has_value());
    NX_CHECK(producer->publish_now(Pod{7U, 0U}, 7U).has_value());
    const auto fired = set.wait_for(std::chrono::milliseconds{100});
    NX_CHECK(fired.has_value() && *fired == com::WaitOutcome::Events);
    NX_CHECK(received == 1U);

    // @scenario com/event-system#Idle wait after traffic does not spin
    const std::uint64_t cpu_before = thread_cpu_time_ns();
    const auto idle = set.wait_for(std::chrono::milliseconds{100});
    const std::uint64_t cpu_after = thread_cpu_time_ns();
    NX_CHECK(idle.has_value() && *idle == com::WaitOutcome::Timeout);
    NX_CHECK(cpu_after >= cpu_before);
    if (cpu_after >= cpu_before) {
        NX_CHECK(cpu_after - cpu_before < 50'000'000ULL);
    }

    // @scenario com/event-system#Wake activation is consumed
    set.wake_up();
    const auto woken = set.wait_for(std::chrono::milliseconds{100});
    NX_CHECK(woken.has_value() && *woken == com::WaitOutcome::WokenUp);
    // @scenario com/event-system#Wake flag is authoritative
    const std::uint64_t wake_cpu_before = thread_cpu_time_ns();
    const auto wake_idle = set.wait_for(std::chrono::milliseconds{100});
    const std::uint64_t wake_cpu_after = thread_cpu_time_ns();
    NX_CHECK(wake_idle.has_value() && *wake_idle == com::WaitOutcome::Timeout);
    NX_CHECK(wake_cpu_after >= wake_cpu_before);
    if (wake_cpu_after >= wake_cpu_before) {
        NX_CHECK(wake_cpu_after - wake_cpu_before < 50'000'000ULL);
    }
}

void test_activation_failure_surfaced() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("set-activation-failure");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    const com::EventOptions options{1U, 1U, 1U};
    auto listener = com::EventListener::create(*node, *name, options);
    auto notifier = com::EventNotifier::create(*node, *name, options);
    NX_CHECK(listener.has_value() && notifier.has_value());
    if (!listener.has_value() || !notifier.has_value()) {
        return;
    }
    FailingActivationConsumer consumer{std::move(*listener)};
    com::EventConsumerSet<1> set{*node};
    NX_CHECK(static_cast<bool>(set));
    NX_CHECK(set.attach(consumer).has_value());
    // @scenario com/event-system#Activation consumption failure is surfaced
    NX_CHECK(notifier->notify().has_value());
    const auto outcome = set.wait_for(std::chrono::milliseconds{100});
    NX_CHECK(!outcome.has_value() && outcome.error() == com::Error::ConnectionFailure);
}

void test_consumer_set_sixteen_full_capacity() {
    using Consumer =
        com::EventConsumer<Pod, std::function<void(const com::EventHeader&, const Pod&)>,
                           std::function<void(const com::LossInfo&)>>;
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name_a = make_name("set-sixteen");
    auto name_b = make_name("set-seventeen");
    NX_CHECK(name_a.has_value() && name_b.has_value());
    if (!name_a.has_value() || !name_b.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 16U;
    config.queue_size = 2U;
    config.history_size = 0U;
    auto channel_a = com::EventChannel<Pod>::create(*node, *name_a, config);
    NX_CHECK(channel_a.has_value());
    if (!channel_a.has_value()) {
        return;
    }
    std::vector<Consumer> consumers;
    consumers.reserve(17U);
    for (std::size_t i = 0; i < 16U; ++i) {
        auto consumer =
            channel_a->consumer(std::function<void(const com::EventHeader&, const Pod&)>{},
                                std::function<void(const com::LossInfo&)>{});
        NX_CHECK(consumer.has_value());
        if (!consumer.has_value()) {
            return;
        }
        consumers.push_back(std::move(*consumer));
    }

    config.max_consumers = 1U;
    auto channel_b = com::EventChannel<Pod>::create(*node, *name_b, config);
    NX_CHECK(channel_b.has_value());
    if (!channel_b.has_value()) {
        return;
    }
    auto extra = channel_b->consumer(std::function<void(const com::EventHeader&, const Pod&)>{},
                                     std::function<void(const com::LossInfo&)>{});
    NX_CHECK(extra.has_value());
    if (!extra.has_value()) {
        return;
    }
    consumers.push_back(std::move(*extra));

    com::EventConsumerSet<16> set{*node};
    NX_CHECK(static_cast<bool>(set));
    if (!set) {
        return;
    }
    for (std::size_t i = 0; i < 16U; ++i) {
        NX_CHECK(set.attach(consumers[i]).has_value());
    }
    NX_CHECK(set.size() == 16U);
    // @scenario com/event-system#Capacity is fixed
    g_allocation_count.store(0U, std::memory_order_relaxed);
    g_count_allocations.store(true, std::memory_order_relaxed);
    const auto overflow = set.attach(consumers[16]);
    g_count_allocations.store(false, std::memory_order_relaxed);
    NX_CHECK(!overflow.has_value());
    if (!overflow.has_value()) {
        NX_CHECK(overflow.error() == com::Error::OutOfSamples);
    }
    NX_CHECK(set.size() == 16U);
    NX_CHECK(g_allocation_count.load(std::memory_order_relaxed) == 0U);
}

void test_wake_from_thread() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    com::EventConsumerSet<1> set{*node};
    NX_CHECK(static_cast<bool>(set));
    if (!set) {
        return;
    }
    std::thread waker([&set] {
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
        set.wake_up();
    });
    const auto outcome = set.wait_for(std::chrono::seconds{1});
    waker.join();
    NX_CHECK(outcome.has_value());
    if (outcome.has_value()) {
        NX_CHECK(*outcome == com::WaitOutcome::WokenUp);
    }
}

void test_consumer_set_event_while_waiting() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto channels = make_channel_pair(*node);
    NX_CHECK(channels.has_value());
    if (!channels.has_value()) {
        return;
    }
    auto& channel = channels->data;
    std::size_t received = 0;
    auto consumer =
        channel.consumer([&received](const com::EventHeader&, const Pod&) { ++received; },
                         [](const com::LossInfo&) {});
    auto producer = channel.producer();
    NX_CHECK(consumer.has_value() && producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }
    com::EventConsumerSet<1> set{*node};
    NX_CHECK(static_cast<bool>(set));
    NX_CHECK(set.attach(*consumer).has_value());

    std::thread publisher([&producer] {
        std::this_thread::sleep_for(std::chrono::milliseconds{30});
        static_cast<void>(producer->publish_now(Pod{5U, 0U}, 5U));
    });
    const auto outcome = set.wait();
    publisher.join();
    NX_CHECK(outcome.has_value());
    if (outcome.has_value()) {
        NX_CHECK(*outcome == com::WaitOutcome::Events);
    }
    NX_CHECK(received == 1U);
}

void test_consumer_wait_after_publication() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto channels = make_channel_pair(*node);
    NX_CHECK(channels.has_value());
    if (!channels.has_value()) {
        return;
    }
    auto& channel = channels->data;
    std::size_t received = 0;
    auto consumer =
        channel.consumer([&received](const com::EventHeader&, const Pod&) { ++received; },
                         [](const com::LossInfo&) {});
    auto producer = channel.producer();
    NX_CHECK(consumer.has_value() && producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }

    std::thread publisher([&producer] {
        std::this_thread::sleep_for(std::chrono::milliseconds{30});
        static_cast<void>(producer->publish_now(Pod{6U, 0U}, 6U));
    });
    // @scenario com/event-system#Single consumer waits without a timeout
    const auto waited = consumer->wait();
    publisher.join();
    NX_CHECK(waited.has_value());
    NX_CHECK(received == 1U);
}

void test_consumer_create_failures() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("consumer-create-failures");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto on_event = [](const com::EventHeader&, const Pod&) {};
    auto on_loss = [](const com::LossInfo&) {};

    com::ChannelConfig invalid{};
    invalid.max_consumers = 0U;
    auto rejected = com::EventConsumer<Pod, decltype(on_event), decltype(on_loss)>::create(
        *node, *name, invalid, on_event, on_loss);
    NX_CHECK(!rejected.has_value());

    com::ChannelConfig config{};
    config.max_consumers = 1U;
    config.max_publishers = 1U;
    config.queue_size = 4U;
    config.history_size = 0U;
    auto channel = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    auto producer = channel->producer();
    NX_CHECK(producer.has_value());

    auto incompatible = com::EventConsumer<Pod, decltype(on_event), decltype(on_loss)>::create(
        *node, *name, config, on_event, on_loss);
    NX_CHECK(incompatible.has_value());

    auto other_on_event = [](const com::EventHeader&, const Other&) {};
    auto other = com::EventConsumer<Other, decltype(other_on_event), decltype(on_loss)>::create(
        *node, *name, config, other_on_event, on_loss);
    NX_CHECK(!other.has_value()); // payload type mismatch on the existing service
}

void test_consumer_set_invalid() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto channels = make_channel_pair(*node);
    NX_CHECK(channels.has_value());
    if (!channels.has_value()) {
        return;
    }
    auto& channel = channels->data;
    std::size_t received = 0;
    auto consumer =
        channel.consumer([&received](const com::EventHeader&, const Pod&) { ++received; },
                         [](const com::LossInfo&) {});
    NX_CHECK(consumer.has_value());
    if (!consumer.has_value()) {
        return;
    }

    com::EventConsumerSet<1> set{*node};
    NX_CHECK(static_cast<bool>(set));
    NX_CHECK(set.attach(*consumer).has_value());
    NX_CHECK(!set.attach(*consumer).has_value()); // already attached
    com::EventConsumerSet<1> other{*node};
    NX_CHECK(static_cast<bool>(other));
    NX_CHECK(!other.attach(*consumer).has_value()); // attached to another set
    NX_CHECK(set.detach(*consumer).has_value());
    NX_CHECK(!set.detach(*consumer).has_value()); // no longer attached
    NX_CHECK(set.drain_all().has_value());        // no attachments
}

void test_consumer_set_timeout_and_text() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    com::EventConsumerSet<1> set{*node};
    NX_CHECK(static_cast<bool>(set));
    if (!set) {
        return;
    }
    // No attachment and no wake: wait_for reports Timeout.
    const auto timed = set.wait_for(std::chrono::milliseconds{5});
    NX_CHECK(timed.has_value());
    if (timed.has_value()) {
        NX_CHECK(*timed == com::WaitOutcome::Timeout);
    }
    static_cast<void>(set.wait_for(std::chrono::milliseconds{0}));
    const auto negative = set.wait_for(std::chrono::milliseconds{-5});
    if (!negative.has_value()) {
        NX_CHECK(negative.error() != com::Error::Ok);
    }
    // A coalesced wake-up is observed by the blocking wait.
    set.wake_up();
    const auto woken = set.wait();
    NX_CHECK(woken.has_value());
    if (woken.has_value()) {
        NX_CHECK(*woken == com::WaitOutcome::WokenUp);
    }
    NX_CHECK(set.to_string().find("EventConsumerSet") != std::string::npos);
    NX_CHECK(set.size() == 0U);
}

void test_endpoint_limits() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto data_name = make_name("limit-data");
    NX_CHECK(data_name.has_value());
    if (!data_name.has_value()) {
        return;
    }
    const com::PublishSubscribeOptions options{16U, 1U, 17U, 4U, 4U, 0U, 0U, true};
    auto publisher = com::Publisher<Pod>::create(*node, *data_name, options);
    NX_CHECK(publisher.has_value());
    // @scenario com/publish-subscribe#Subscriber and publisher limits are applied
    auto created = com::raw_test_support::raw_node()
                       .service_builder(com::raw_test_support::raw_service_name(*data_name))
                       .publish_subscribe<Pod>()
                       .open();
    NX_CHECK(created.has_value());
    if (created.has_value()) {
        const auto service = created->static_config();
        NX_CHECK(service.max_subscribers() == 16U);
        NX_CHECK(service.max_publishers() == 1U);
        NX_CHECK(service.max_nodes() == 17U);
    }
    auto extra_publisher = com::Publisher<Pod>::create(*node, *data_name, options);
    NX_CHECK(!extra_publisher.has_value());
    std::vector<com::Subscriber<Pod>> subscribers;
    subscribers.reserve(16U);
    for (std::size_t i = 0; i < 16U; ++i) {
        auto subscriber = com::Subscriber<Pod>::create(*node, *data_name, options);
        NX_CHECK(subscriber.has_value());
        if (subscriber.has_value()) {
            subscribers.push_back(std::move(*subscriber));
        }
    }
    NX_CHECK(subscribers.size() == 16U);
    auto extra_subscriber = com::Subscriber<Pod>::create(*node, *data_name, options);
    NX_CHECK(!extra_subscriber.has_value());

    auto event_name = make_name("limit-event");
    NX_CHECK(event_name.has_value());
    if (!event_name.has_value()) {
        return;
    }
    const com::EventOptions event_options{16U, 1U, 17U};
    auto notifier = com::EventNotifier::create(*node, *event_name, event_options);
    NX_CHECK(notifier.has_value());
    // @scenario com/publish-subscribe#Event listener limit is applied
    std::vector<com::EventListener> listeners;
    listeners.reserve(16U);
    for (std::size_t i = 0; i < 16U; ++i) {
        auto listener = com::EventListener::create(*node, *event_name, event_options);
        NX_CHECK(listener.has_value());
        if (listener.has_value()) {
            listeners.push_back(std::move(*listener));
        }
    }
    NX_CHECK(listeners.size() == 16U);
    auto extra_listener = com::EventListener::create(*node, *event_name, event_options);
    NX_CHECK(!extra_listener.has_value());
    auto extra_notifier = com::EventNotifier::create(*node, *event_name, event_options);
    NX_CHECK(!extra_notifier.has_value());
}

/// Creation failures leave a typed invalid set whose guarded operations all
/// surface the original creation error.
void test_consumer_set_invalid_status() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto channels = make_channel_pair(*node);
    NX_CHECK(channels.has_value());
    if (!channels.has_value()) {
        return;
    }
    auto consumer = channels->data.consumer([](const com::EventHeader&, const Pod&) {},
                                            [](const com::LossInfo&) {});
    NX_CHECK(consumer.has_value());
    if (!consumer.has_value()) {
        return;
    }

    // A pre-existing notifier consumes the single allowed notifier slot.
    {
        const auto next = com::detail::next_event_set_id();
        const std::string wake = std::format("Nexigen/EventSet/Wake/{}/{}", ::getpid(), next + 1U);
        auto name = com::ServiceName::create(wake.c_str());
        NX_CHECK(name.has_value());
        const com::EventOptions options{1U, 1U, 1U};
        auto existing = com::EventNotifier::create(*node, *name, options);
        NX_CHECK(existing.has_value());
        com::EventConsumerSet<1> invalid{*node};
        NX_CHECK(!static_cast<bool>(invalid));
        NX_CHECK(!invalid.status().has_value());
        NX_CHECK(!invalid.attach(*consumer).has_value());
        NX_CHECK(!invalid.detach(*consumer).has_value());
        NX_CHECK(!invalid.drain_all().has_value());
        NX_CHECK(!invalid.wait().has_value());
        NX_CHECK(!invalid.wait_for(std::chrono::milliseconds{1}).has_value());
    }

    // A pre-existing listener consumes the single allowed listener slot, so
    // the notifier opens and the listener creation fails.
    {
        const auto next = com::detail::next_event_set_id();
        const std::string wake = std::format("Nexigen/EventSet/Wake/{}/{}", ::getpid(), next + 1U);
        auto name = com::ServiceName::create(wake.c_str());
        NX_CHECK(name.has_value());
        const com::EventOptions options{1U, 1U, 1U};
        auto existing = com::EventListener::create(*node, *name, options);
        NX_CHECK(existing.has_value());
        com::EventConsumerSet<1> invalid{*node};
        NX_CHECK(!static_cast<bool>(invalid));
        NX_CHECK(!invalid.status().has_value());
    }
}

void test_consumer_set_drain_failure() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("drain-failure");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    const com::EventOptions options{1U, 1U, 1U};
    auto listener = com::EventListener::create(*node, *name, options);
    auto notifier = com::EventNotifier::create(*node, *name, options);
    NX_CHECK(listener.has_value() && notifier.has_value());
    if (!listener.has_value() || !notifier.has_value()) {
        return;
    }
    FailingDrainConsumer consumer(std::move(*listener));
    com::EventConsumerSet<1> set{*node};
    NX_CHECK(static_cast<bool>(set));
    NX_CHECK(set.attach(consumer).has_value());
    const auto drained = set.drain_all();
    NX_CHECK(!drained.has_value() && drained.error() == com::Error::ConnectionFailure);
    const auto timed = set.wait_for(std::chrono::milliseconds{5});
    NX_CHECK(!timed.has_value() && timed.error() == com::Error::ConnectionFailure);
    NX_CHECK(notifier->notify().has_value());
    const auto waited = set.wait();
    NX_CHECK(!waited.has_value() && waited.error() == com::Error::ConnectionFailure);
}

void test_consumer_set_process_failures() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("drain-after-activation");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    const com::EventOptions options{1U, 1U, 2U};
    auto listener = com::EventListener::create(*node, *name, options);
    auto notifier = com::EventNotifier::create(*node, *name, options);
    NX_CHECK(listener.has_value() && notifier.has_value());
    if (listener.has_value() && notifier.has_value()) {
        FailingDrainAfterActivationConsumer consumer(std::move(*listener));
        com::EventConsumerSet<1> set{*node};
        NX_CHECK(static_cast<bool>(set));
        NX_CHECK(set.attach(consumer).has_value());
        NX_CHECK(notifier->notify().has_value());
        const auto waited = set.wait();
        NX_CHECK(!waited.has_value() && waited.error() == com::Error::ConnectionFailure);
    }

    auto channels = make_channel_pair(*node);
    NX_CHECK(channels.has_value());
    if (!channels.has_value()) {
        return;
    }
    auto real = channels->data.consumer([](const com::EventHeader&, const Pod&) {},
                                        [](const com::LossInfo&) {});
    NX_CHECK(real.has_value());
    if (!real.has_value()) {
        return;
    }
    com::EventConsumerSet<2> set{*node};
    NX_CHECK(static_cast<bool>(set));
    NX_CHECK(set.capacity() == 2U);
    NX_CHECK(set.attach(*real).has_value());
    ListenerAliasConsumer alias{real->listener()};
    const auto duplicate_listener = set.attach(alias);
    NX_CHECK(!duplicate_listener.has_value());
    NX_CHECK(set.size() == 1U);
}

void test_metered_event_endpoints() {
    FaultGuard guard;
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("metered-events");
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
    EventTestMeter meter{};
    std::size_t events = 0;
    std::size_t losses = 0;
    auto consumer = channel.consumer([&events](const com::EventHeader&, const Pod&) { ++events; },
                                     [&losses](const com::LossInfo&) { ++losses; }, meter);
    auto producer = channel.producer(meter, "METERED");
    NX_CHECK(consumer.has_value() && producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }
    com::detail::EventProducerFaults::fail_loan = true;
    NX_CHECK(!producer->publish_now(Pod{0U, 0U}, 1U).has_value());
    com::detail::EventProducerFaults::fail_loan = false;
    NX_CHECK(meter.publish_failed.value == 1U);
    NX_CHECK(producer->publish_now(Pod{1U, 0U}, 1U).has_value());
    NX_CHECK(meter.published.value == 1U);
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(events == 1U && meter.received.value == 1U);
    for (std::uint64_t index = 2U; index < 6U; ++index) {
        NX_CHECK(producer->publish_now(Pod{index, 0U}, 1U).has_value());
    }
    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(losses == 1U);
    NX_CHECK(meter.lost.value == 2U);

    auto second_name = make_name("metered-events-plain");
    NX_CHECK(second_name.has_value());
    if (second_name.has_value()) {
        auto second_channel = com::EventChannel<Pod>::create(*node, *second_name);
        NX_CHECK(second_channel.has_value());
        if (second_channel.has_value()) {
            auto plain = second_channel->producer(meter);
            NX_CHECK(plain.has_value());
        }
    }
}

void test_metered_duplicate_loss() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("metered-duplicate");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 1U;
    config.max_publishers = 1U;
    config.queue_size = 4U;
    config.history_size = 0U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    EventTestMeter meter{};
    std::size_t losses = 0;
    auto consumer = channel_result->consumer([](const com::EventHeader&, const Pod&) {},
                                             [&losses](const com::LossInfo&) { ++losses; }, meter);
    NX_CHECK(consumer.has_value());
    if (!consumer.has_value()) {
        return;
    }
    auto publisher = com::Publisher<Pod, com::EventHeader>::create(
        *node, *name, config.publish_subscribe_options());
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    for (int index = 0; index < 2; ++index) {
        auto loaned = publisher->loan_uninit();
        NX_CHECK(loaned.has_value());
        auto sample = loaned->write_payload(Pod{1U, 0U});
        com::EventHeader header{};
        header.sequence_id = 5U;
        header.producer_epoch = 1U;
        header.app_id[0] = 'A';
        sample.user_header_mut() = header;
        NX_CHECK(publisher->send(std::move(sample)).has_value());
    }
    // @scenario com/publish-subscribe#Event duplicates are counted
    NX_CHECK(consumer->drain().has_value());
    NX_CHECK(losses == 1U);
    NX_CHECK(meter.duplicates.value == 1U);
    NX_CHECK(meter.received.value == 1U);
}

void test_consumer_wake_from_thread() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    com::EventConsumerSet<1> set{*node};
    NX_CHECK(static_cast<bool>(set));
    if (!set) {
        return;
    }
    std::thread waker([&set] {
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
        set.wake_up();
    });
    const auto outcome = set.wait();
    waker.join();
    NX_CHECK(outcome.has_value());
    if (outcome.has_value()) {
        NX_CHECK(*outcome == com::WaitOutcome::WokenUp);
    }
}

void test_event_create_error_paths() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("create-errors");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig invalid{};
    invalid.max_consumers = 0U;
    const auto bad_producer = com::EventProducer<Pod>::create(*node, *name, invalid);
    NX_CHECK(!bad_producer.has_value());

    com::ChannelConfig config{};
    config.max_consumers = 1U;
    config.max_publishers = 1U;
    config.queue_size = 4U;
    config.history_size = 0U;

    const auto other_name = make_name("producer-type-mismatch");
    NX_CHECK(other_name.has_value());
    if (!other_name.has_value()) {
        return;
    }
    auto other_channel = com::EventChannel<Other>::create(*node, *other_name, config);
    NX_CHECK(other_channel.has_value());
    if (other_channel.has_value()) {
        auto other_producer = other_channel->producer();
        NX_CHECK(other_producer.has_value());
        auto mismatched = com::EventProducer<Pod>::create(*node, *other_name, config);
        NX_CHECK(!mismatched.has_value());
    }

    const auto limited_name = make_name("producer-notifier-limit");
    NX_CHECK(limited_name.has_value());
    if (!limited_name.has_value()) {
        return;
    }
    const com::EventOptions options{1U, 1U, 2U};
    auto first_notifier = com::EventNotifier::create(*node, *limited_name, options);
    NX_CHECK(first_notifier.has_value());
    auto limited = com::EventProducer<Pod>::create(*node, *limited_name, config);
    NX_CHECK(!limited.has_value());

    const auto consumer_name = make_name("consumer-listener-limit");
    NX_CHECK(consumer_name.has_value());
    if (!consumer_name.has_value()) {
        return;
    }
    auto pub = com::Publisher<Pod, com::EventHeader>::create(*node, *consumer_name,
                                                             config.publish_subscribe_options());
    auto first_listener = com::EventListener::create(*node, *consumer_name, config.event_options());
    NX_CHECK(pub.has_value() && first_listener.has_value());
    auto on_event = [](const com::EventHeader&, const Pod&) {};
    auto on_loss = [](const com::LossInfo&) {};
    auto no_listener = com::EventConsumer<Pod, decltype(on_event), decltype(on_loss)>::create(
        *node, *consumer_name, config, on_event, on_loss);
    NX_CHECK(!no_listener.has_value());
}

void test_failed_send_preserves_sequence() {
    FaultGuard guard;
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("failed-send");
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
    std::vector<com::EventHeader> received;
    auto consumer = channel.consumer(
        [&received](const com::EventHeader& header, const Pod&) { received.push_back(header); },
        [](const com::LossInfo&) {});
    auto producer = channel.producer();
    NX_CHECK(consumer.has_value() && producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }

    auto outcome = producer->publish_now(Pod{1U, 1U}, 1U);
    NX_CHECK(outcome.has_value());
    if (outcome.has_value()) {
        NX_CHECK(*outcome == com::PublishOutcome::Notified);
    }
    NX_CHECK(producer->stats().published == 1U);
    NX_CHECK(producer->stats().current_sequence == 1U);

    // @scenario com/event-system#Failed send does not consume a sequence
    com::detail::EventProducerFaults::fail_send = true;
    const auto failed = producer->publish_now(Pod{2U, 2U}, 2U);
    NX_CHECK(!failed.has_value());
    if (!failed.has_value()) {
        NX_CHECK(failed.error() == com::Error::UnableToDeliver);
    }
    NX_CHECK(producer->stats().published == 1U);
    NX_CHECK(producer->stats().current_sequence == 1U);
    NX_CHECK(producer->stats().send_failures == 1U);
    com::detail::EventProducerFaults::fail_send = false;

    com::detail::EventProducerFaults::fail_loan = true;
    const auto no_sample = producer->publish_now(Pod{3U, 3U}, 3U);
    NX_CHECK(!no_sample.has_value());
    if (!no_sample.has_value()) {
        NX_CHECK(no_sample.error() == com::Error::OutOfSamples);
    }
    NX_CHECK(producer->stats().published == 1U);
    NX_CHECK(producer->stats().current_sequence == 1U);
    NX_CHECK(producer->stats().send_failures == 2U);
    com::detail::EventProducerFaults::fail_loan = false;

    const auto recovered = producer->publish_now(Pod{4U, 4U}, 4U);
    NX_CHECK(recovered.has_value());
    if (recovered.has_value()) {
        NX_CHECK(*recovered == com::PublishOutcome::Notified);
    }
    NX_CHECK(producer->stats().published == 2U);
    NX_CHECK(producer->stats().current_sequence == 2U);

    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(received.size() == 2U);
    if (received.size() == 2U) {
        NX_CHECK(received[0].sequence_id == 0U);
        NX_CHECK(received[1].sequence_id == 1U);
    }
}

void test_notify_failure_and_retry() {
    FaultGuard guard;
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("failed-notify");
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
    std::vector<com::EventHeader> received;
    auto consumer = channel.consumer(
        [&received](const com::EventHeader& header, const Pod&) { received.push_back(header); },
        [](const com::LossInfo&) {});
    auto producer = channel.producer();
    NX_CHECK(consumer.has_value() && producer.has_value());
    if (!consumer.has_value() || !producer.has_value()) {
        return;
    }

    // @scenario com/event-system#Notify failure is distinct from publish failure
    com::detail::EventProducerFaults::fail_notify = true;
    const auto outcome = producer->publish_now(Pod{7U, 7U}, 7U);
    NX_CHECK(outcome.has_value());
    if (outcome.has_value()) {
        NX_CHECK(*outcome == com::PublishOutcome::NotifyFailed);
    }
    NX_CHECK(producer->stats().published == 1U);
    NX_CHECK(producer->stats().current_sequence == 1U);
    NX_CHECK(producer->stats().notify_failures == 1U);
    NX_CHECK(producer->stats().last_notify_error == com::Error::ConnectionFailure);

    NX_CHECK(!producer->notify().has_value());
    NX_CHECK(producer->stats().notify_failures == 2U);
    com::detail::EventProducerFaults::fail_notify = false;
    NX_CHECK(producer->notify().has_value());
    NX_CHECK(producer->stats().published == 1U);
    NX_CHECK(producer->stats().current_sequence == 1U);

    NX_CHECK(consumer->wait().has_value());
    NX_CHECK(received.size() == 1U);
    if (received.size() == 1U) {
        NX_CHECK(received[0].sequence_id == 0U);
        NX_CHECK(received[0].event_code == 7U);
    }

    const auto second = producer->publish_now(Pod{8U, 8U}, 8U);
    NX_CHECK(second.has_value());
    if (second.has_value()) {
        NX_CHECK(*second == com::PublishOutcome::Notified);
    }
    NX_CHECK(producer->stats().published == 2U);
    NX_CHECK(producer->stats().current_sequence == 2U);
}

void test_consumer_set_wakes_on_single_consumer() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto channels = make_channel_pair(*node);
    NX_CHECK(channels.has_value());
    if (!channels.has_value()) {
        return;
    }
    auto& channel_a = channels->data;
    auto& channel_b = channels->other;
    std::size_t received_a = 0;
    std::size_t received_b = 0;
    auto consumer_a =
        channel_a.consumer([&received_a](const com::EventHeader&, const Pod&) { ++received_a; },
                           [](const com::LossInfo&) {});
    auto consumer_b =
        channel_b.consumer([&received_b](const com::EventHeader&, const Other&) { ++received_b; },
                           [](const com::LossInfo&) {});
    NX_CHECK(consumer_a.has_value() && consumer_b.has_value());
    if (!consumer_a.has_value() || !consumer_b.has_value()) {
        return;
    }
    com::EventConsumerSet<2> set{*node};
    NX_CHECK(static_cast<bool>(set));
    NX_CHECK(set.attach(*consumer_a).has_value());
    NX_CHECK(set.attach(*consumer_b).has_value());
    auto producer_a = channel_a.producer();
    NX_CHECK(producer_a.has_value());
    if (!producer_a.has_value()) {
        return;
    }
    NX_CHECK(producer_a->publish_now(Pod{5U, 0U}, 5U).has_value());
    // @scenario com/event-system#Set wakes on any consumer
    const auto outcome = set.wait_for(std::chrono::milliseconds{200});
    NX_CHECK(outcome.has_value());
    if (outcome.has_value()) {
        NX_CHECK(*outcome == com::WaitOutcome::Events);
    }
    NX_CHECK(received_a == 1U);
    NX_CHECK(received_b == 0U);
}

void wake_and_publish(com::EventConsumerSet<2>& set,
                      com::Publisher<Pod, com::EventHeader>& publisher, std::atomic<bool>& entered,
                      std::atomic<bool>& finished, bool& published) {
    while (!entered.load(std::memory_order_acquire) && !finished.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    if (!entered.load(std::memory_order_acquire)) {
        return;
    }
    set.wake_up();
    auto loaned = publisher.loan_uninit();
    if (!loaned.has_value()) {
        return;
    }
    auto sample = loaned->write_payload(Pod{9U, 0U});
    com::EventHeader header{};
    header.sequence_id = 0U;
    header.producer_epoch = 1U;
    header.app_id[0] = 'R';
    sample.user_header_mut() = header;
    published = publisher.send(std::move(sample)).has_value();
}

void test_wake_up_interrupts_wait_and_preserves_data() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("wake-pending-data");
    auto signal_name = make_name("wake-signal");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    NX_CHECK(signal_name.has_value());
    if (!signal_name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 1U;
    config.max_publishers = 1U;
    config.queue_size = 4U;
    config.history_size = 0U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    auto& channel = *channel_result;
    std::size_t received = 0;
    auto consumer =
        channel.consumer([&received](const com::EventHeader&, const Pod&) { ++received; },
                         [](const com::LossInfo&) {});
    NX_CHECK(consumer.has_value());
    if (!consumer.has_value()) {
        return;
    }
    const com::EventOptions signal_options{1U, 1U, 1U};
    auto signal_listener = com::EventListener::create(*node, *signal_name, signal_options);
    NX_CHECK(signal_listener.has_value());
    if (!signal_listener.has_value()) {
        return;
    }
    auto publisher = com::Publisher<Pod, com::EventHeader>::create(
        *node, *name, config.publish_subscribe_options());
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    com::EventConsumerSet<2> set{*node};
    NX_CHECK(static_cast<bool>(set));
    NX_CHECK(set.attach(*consumer).has_value());
    std::atomic<bool> entered{false};
    SignalingDrainConsumer signal{std::move(*signal_listener), entered};
    NX_CHECK(set.attach(signal).has_value());
    std::atomic<bool> finished{false};
    bool published = false;
    std::thread waker([&] { wake_and_publish(set, *publisher, entered, finished, published); });
    const auto outcome = set.wait_for(std::chrono::seconds{1});
    finished.store(true, std::memory_order_release);
    waker.join();
    // @scenario com/event-system#Wake-up interrupts the wait
    NX_CHECK(outcome.has_value());
    if (outcome.has_value()) {
        NX_CHECK(*outcome == com::WaitOutcome::WokenUp);
    }
    NX_CHECK(received == 0U);
    NX_CHECK(published);
    const auto later = set.wait_for(std::chrono::milliseconds{200});
    NX_CHECK(later.has_value());
    if (later.has_value()) {
        NX_CHECK(*later == com::WaitOutcome::Events);
    }
    NX_CHECK(received == 1U);
}

void test_exact_gap_loss_callback() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("exact-gap-callback");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 1U;
    config.max_publishers = 1U;
    config.queue_size = 4U;
    config.history_size = 0U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    std::size_t received = 0;
    std::vector<com::LossInfo> losses;
    auto consumer =
        channel_result->consumer([&received](const com::EventHeader&, const Pod&) { ++received; },
                                 [&losses](const com::LossInfo& info) { losses.push_back(info); });
    auto publisher = com::Publisher<Pod, com::EventHeader>::create(
        *node, *name, config.publish_subscribe_options());
    NX_CHECK(consumer.has_value() && publisher.has_value());
    if (!consumer.has_value() || !publisher.has_value()) {
        return;
    }
    auto send = [&publisher](std::uint64_t sequence) {
        auto loaned = publisher->loan_uninit();
        if (!loaned.has_value()) {
            return false;
        }
        auto sample = loaned->write_payload(Pod{sequence, 0U});
        com::EventHeader header{};
        header.sequence_id = sequence;
        header.producer_epoch = 1U;
        header.app_id[0] = 'A';
        sample.user_header_mut() = header;
        return publisher->send(std::move(sample)).has_value();
    };
    NX_CHECK(send(9U));
    NX_CHECK(send(13U));
    NX_CHECK(consumer->drain().has_value());
    // @scenario com/event-system#Gap reports the exact loss
    NX_CHECK(received == 2U);
    NX_CHECK(losses.size() == 1U);
    if (losses.size() == 1U) {
        NX_CHECK(losses[0].reason == com::LossReason::TransportGap);
        NX_CHECK(losses[0].expected_sequence == 10U);
        NX_CHECK(losses[0].actual_sequence == 13U);
        NX_CHECK(losses[0].lost_count == 3U);
    }
}

void test_multi_publisher_gap_and_new_baseline() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto name = make_name("multi-publisher-gap");
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    com::ChannelConfig config{};
    config.max_consumers = 1U;
    config.max_publishers = 2U;
    config.queue_size = 8U;
    config.history_size = 0U;
    auto channel_result = com::EventChannel<Pod>::create(*node, *name, config);
    NX_CHECK(channel_result.has_value());
    if (!channel_result.has_value()) {
        return;
    }
    std::vector<std::string> applications;
    std::vector<com::LossInfo> losses;
    auto consumer = channel_result->consumer(
        [&applications](const com::EventHeader& header, const Pod&) {
            applications.emplace_back(std::string{header.app_id_text()});
        },
        [&losses](const com::LossInfo& info) { losses.push_back(info); });
    auto publisher = com::Publisher<Pod, com::EventHeader>::create(
        *node, *name, config.publish_subscribe_options());
    NX_CHECK(consumer.has_value() && publisher.has_value());
    if (!consumer.has_value() || !publisher.has_value()) {
        return;
    }
    auto send = [&publisher](std::uint64_t sequence, const char* application) {
        auto loaned = publisher->loan_uninit();
        if (!loaned.has_value()) {
            return false;
        }
        auto sample = loaned->write_payload(Pod{sequence, 0U});
        com::EventHeader header{};
        header.sequence_id = sequence;
        header.producer_epoch = 1U;
        std::memcpy(header.app_id, application, std::strlen(application));
        sample.user_header_mut() = header;
        return publisher->send(std::move(sample)).has_value();
    };
    NX_CHECK(send(0U, "CANRX"));
    NX_CHECK(send(0U, "CANTX"));
    NX_CHECK(consumer->drain().has_value());
    // @scenario com/event-system#New publisher establishes its own baseline
    NX_CHECK(applications.size() == 2U);
    NX_CHECK(losses.empty());
    if (applications.size() == 2U) {
        NX_CHECK(applications[0] == "CANRX");
        NX_CHECK(applications[1] == "CANTX");
    }
    NX_CHECK(send(1U, "CANTX"));
    NX_CHECK(send(2U, "CANRX"));
    NX_CHECK(consumer->drain().has_value());
    // @scenario com/event-system#Gaps stay per publisher
    NX_CHECK(applications.size() == 4U);
    NX_CHECK(losses.size() == 1U);
    if (losses.size() == 1U) {
        NX_CHECK(losses[0].reason == com::LossReason::TransportGap);
        NX_CHECK(losses[0].expected_sequence == 1U);
        NX_CHECK(losses[0].actual_sequence == 2U);
        NX_CHECK(losses[0].lost_count == 1U);
    }
}
