struct BatchRecordingSink final : can::ICanMessageSink {
    mutable std::mutex mutex_{};
    std::vector<wire::CanMessage> messages{};

    void on_message(const wire::CanMessage& message) noexcept override {
        const std::lock_guard<std::mutex> lock(mutex_);
        messages.push_back(message);
    }

    void clear() {
        const std::lock_guard<std::mutex> lock(mutex_);
        messages.clear();
    }

    [[nodiscard]] std::vector<wire::CanMessage> snapshot() const {
        const std::lock_guard<std::mutex> lock(mutex_);
        return messages;
    }
};

template <class Consumer>
void verify_virtual_legacy_submit(const std::string& name, can::VirtualCanDriver& driver,
                                  Consumer& consumer,
                                  std::vector<wire::CanMessageBatch>& captured) {
    const wire::CanMessage single = make_message(1U, 0x321U, 3000U);
    captured.clear();
    check(driver.submit(name, single).has_value(), "legacy endpoint submit");
    bool got_legacy = false;
    for (int attempt = 0; attempt < 5 && !got_legacy; ++attempt) {
        got_legacy = wait_for([&] {
            static_cast<void>(consumer.drain());
            return !captured.empty() && captured.back().count == 1U &&
                   captured.back().messages[0].can_id == 0x321U;
        });
        if (!got_legacy) {
            static_cast<void>(driver.submit(name, single));
        }
    }
    // @scenario hw/can/virtual-bus#Legacy endpoint remains usable
    check(got_legacy, "individual submit becomes a one-message batch on vbus/tx");
    if (got_legacy) {
        check(captured.back().messages[0].data[0] == 0x21U, "legacy endpoint payload");
        check(captured.back().messages[0].hardware_timestamp_ns == 3000U,
              "legacy endpoint timestamp");
    }
}

void verify_virtual_tx_batch(const std::string& name, can::VirtualCanDriver& driver,
                             nexigen::com::Node& node) {
    auto tx_service = can::vbus_tx_service(name);
    check(tx_service.has_value(), "batch endpoint tx service");
    if (!tx_service.has_value()) {
        return;
    }
    auto tx_name = nexigen::com::ServiceName::create(tx_service->c_str());
    check(tx_name.has_value(), "batch endpoint tx service name");
    if (!tx_name.has_value()) {
        return;
    }
    auto tx_channel = nexigen::com::EventChannel<wire::CanMessageBatch>::create(
        node, *tx_name, can::batch_channel_config());
    check(tx_channel.has_value(), "batch endpoint tx channel");
    if (!tx_channel.has_value()) {
        return;
    }
    std::vector<wire::CanMessageBatch> captured{};
    auto consumer = tx_channel->consumer(
        [&captured](const nexigen::com::EventHeader&, const wire::CanMessageBatch& batch) {
            captured.push_back(batch);
        },
        [](const nexigen::com::LossInfo&) {});
    check(consumer.has_value(), "batch endpoint tx consumer");
    if (!consumer.has_value()) {
        return;
    }

    const wire::CanMessageBatch packet = make_packet(1U, 3U, 2000U);
    check(driver.submit_batch(name, packet).has_value(), "batch endpoint submit");
    bool got_batch = false;
    for (int attempt = 0; attempt < 5 && !got_batch; ++attempt) {
        got_batch = wait_for([&] {
            static_cast<void>(consumer->drain());
            return !captured.empty() && captured.back().count == 3U;
        });
        if (!got_batch) {
            static_cast<void>(driver.submit_batch(name, packet));
        }
    }
    // @scenario hw/can/virtual-bus#Batch endpoint is negotiated
    check(got_batch, "virtual batch request reaches vbus/tx as a CanMessageBatch");
    if (got_batch) {
        check(captured.back().channel_id == 1U, "virtual batch channel id");
        check(captured.back().messages[0].can_id == 0x100U, "virtual batch first id");
        check(captured.back().messages[1].can_id == 0x101U, "virtual batch second id");
        check(captured.back().messages[2].can_id == 0x102U, "virtual batch third id");
        check(captured.back().messages[2].hardware_timestamp_ns == 2002U,
              "virtual batch last timestamp");
    }

    verify_virtual_legacy_submit(name, driver, *consumer, captured);
}

void verify_virtual_rx_batch(const std::string& name, can::VirtualCanDriver& driver,
                             nexigen::com::Node& node, BatchRecordingSink& sink) {
    auto rx_service = can::vbus_rx_service(name);
    check(rx_service.has_value(), "batch rx service");
    if (!rx_service.has_value()) {
        return;
    }
    auto rx_name = nexigen::com::ServiceName::create(rx_service->c_str());
    check(rx_name.has_value(), "batch rx service name");
    if (!rx_name.has_value()) {
        return;
    }
    auto rx_channel = nexigen::com::EventChannel<wire::CanMessageBatch>::create(
        node, *rx_name, can::batch_channel_config());
    check(rx_channel.has_value(), "batch rx channel");
    if (!rx_channel.has_value()) {
        return;
    }
    auto producer = rx_channel->producer("VBRX");
    check(producer.has_value(), "batch rx producer");
    if (!producer.has_value()) {
        return;
    }
    const wire::CanMessageBatch packet = make_packet(1U, 3U, 2000U);
    sink.clear();
    bool got_expanded = false;
    for (int attempt = 0; attempt < 5 && !got_expanded; ++attempt) {
        static_cast<void>(producer->publish(
            packet, wire::event_rx,
            nexigen::com::EventTime{2000U, nexigen::com::TimestampDomain::Hardware}));
        got_expanded = wait_for([&] { return sink.snapshot().size() >= 3U; });
    }
    check(got_expanded, "virtual driver expands vbus/rx batch to the sink");
    const std::vector<wire::CanMessage> expanded = sink.snapshot();
    if (got_expanded && expanded.size() >= 3U) {
        check(expanded[0].can_id == 0x100U, "expanded first id");
        check(expanded[1].can_id == 0x101U, "expanded second id");
        check(expanded[2].can_id == 0x102U, "expanded third id");
    }
    check(driver.close_channel(name).has_value(), "batch endpoint close");
}

void test_virtual_driver_batch_endpoint() {
    const std::string name = std::format("vb{}", ::getpid());
    can::VirtualCanDriver driver{"virtual-batch"};
    BatchRecordingSink sink{};
    const can::CanChannelConfig config = channel(name, 1);
    check(driver.open_channel(config, sink).has_value(), "batch endpoint open");
    auto node = nexigen::com::Node::create();
    check(node.has_value(), "batch endpoint node");
    if (!node.has_value()) {
        return;
    }
    verify_virtual_tx_batch(name, driver, *node);
    verify_virtual_rx_batch(name, driver, *node, sink);
}
