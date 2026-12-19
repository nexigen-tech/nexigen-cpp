// COM-gated bridge tests: driver-open rollback, packet admission and transmit accounting.
#include "fake_can_driver.hpp"
#include <chrono>
#include <array>
#include <cstdio>
#include <format>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <nexigen/com/event/event_producer.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/hw/can/can_service_names.hpp>
#include <nexigen/wire/can/can_message_batch.hpp>
#include <nexigen/hw/can/com/can_message_batch_schema.hpp>
#include <nexigen/hw/can/com/can_publisher.hpp>
#include <nexigen/hw/can/com/can_receiver.hpp>
#include <nexigen/hw/can/com/can_transmitter.hpp>
#include <nexigen/hw/can/com/vendor_can_driver.hpp>
#include <nexigen/hw/can/com/virtual_can_driver.hpp>

#include <unistd.h>

namespace can = nexigen::hw::can;
namespace wire = nexigen::wire::can;

#if defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define NEXIGEN_BRIDGE_TSAN 1
#endif
#endif
#if defined(__SANITIZE_THREAD__)
#ifndef NEXIGEN_BRIDGE_TSAN
#define NEXIGEN_BRIDGE_TSAN 1
#endif
#endif

namespace {
int failures = 0;
int checks = 0;

void check(bool condition, const char* text) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL %s\n", text);
    }
}

can::CanChannelConfig channel(std::string name, std::uint16_t id) {
    can::CanChannelConfig config{};
    config.name = std::move(name);
    config.channel_id = id;
    config.driver_channel = config.name;
    config.bit_rate = 500'000;
    return config;
}

wire::CanMessage make_message(std::uint16_t channel_id, std::uint32_t can_id,
                              std::uint64_t timestamp_ns) {
    wire::CanMessage message{};
    message.kind = wire::CanMessageKind::ClassicData;
    message.channel_id = channel_id;
    message.can_id = can_id;
    message.dlc = 1U;
    message.data[0] = static_cast<std::uint8_t>(can_id & 0xFFU);
    message.timestamp_source = wire::CanTimestampSource::Simulated;
    message.hardware_timestamp_ns = timestamp_ns;
    message.frame_flags.bits = wire::CanFrameFlags::has_hardware_timestamp;
    return message;
}

wire::CanMessageBatch make_packet(std::uint16_t channel_id, std::size_t count,
                                  std::uint64_t base_timestamp = 1000U) {
    wire::CanMessageBatch packet{};
    packet.channel_id = channel_id;
    packet.count = static_cast<std::uint16_t>(count);
    for (std::size_t index = 0; index < count; ++index) {
        packet.messages[index] = make_message(
            channel_id, static_cast<std::uint32_t>(0x100U + index), base_timestamp + index);
    }
    return packet;
}

/// @brief Process-wide transport node for the receivers/transmitters under test.
nexigen::com::Node& test_node() {
    static std::optional<nexigen::com::Node> node = []() -> std::optional<nexigen::com::Node> {
        auto created = nexigen::com::Node::create();
        check(created.has_value(), "transport node created");
        if (!created.has_value()) {
            return std::nullopt;
        }
        return std::optional<nexigen::com::Node>{std::move(*created)};
    }();
    return *node;
}

template <class Predicate> bool wait_for(Predicate predicate) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds{800};
    while (std::chrono::steady_clock::now() < deadline) {
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{2});
    }
    return predicate();
}

void test_packet_admission() {
    can::test::FakeCanDriver driver{};
    can::CanChannelConfig config = channel("can0", 1);
    config.fd_enabled = true;
    const std::vector<can::CanChannelConfig> configs{config};
    can::CanTransmitter transmitter{driver, test_node(), configs};
    check(transmitter.start().has_value(), "packet transmitter starts");
    wire::CanMessageBatch packet = make_packet(1U, wire::CanMessageBatch::max_messages);
    for (std::size_t index = 0; index < packet.count; ++index) {
        wire::CanMessage& message = packet.messages[index];
        message.hardware_sequence = 5000U + index;
        message.frame_flags.bits |= wire::CanFrameFlags::has_hardware_sequence;
        switch (index % 3U) {
            case 0:
                message.kind = wire::CanMessageKind::ClassicData;
                message.dlc = 8U;
                break;
            case 1:
                message.kind = wire::CanMessageKind::FdData;
                message.dlc = 8U;
                break;
            default:
                message.kind = wire::CanMessageKind::Remote;
                message.dlc = 0U;
                break;
        }
        message.data[0] = static_cast<std::uint8_t>(index);
    }
    check(transmitter.enqueue_batch("can0", packet).has_value(), "packet admitted");
    check(wait_for([&] { return transmitter.submitted() == wire::CanMessageBatch::max_messages; }),
          "packet submitted");
    transmitter.stop();

    check(driver.batches.size() == 1U, "one driver batch");
    bool metadata_preserved = !driver.batches.empty();
    if (!driver.batches.empty()) {
        const wire::CanMessageBatch& batch = driver.batches.front();
        metadata_preserved = batch.count == wire::CanMessageBatch::max_messages;
        for (std::size_t index = 0; index < batch.count; ++index) {
            const wire::CanMessage& message = batch.messages[index];
            const wire::CanMessageKind expected_kind =
                index % 3U == 0U   ? wire::CanMessageKind::ClassicData
                : index % 3U == 1U ? wire::CanMessageKind::FdData
                                   : wire::CanMessageKind::Remote;
            metadata_preserved = metadata_preserved && message.hardware_sequence == 5000U + index &&
                                 message.kind == expected_kind &&
                                 message.can_id == 0x100U + index &&
                                 message.hardware_timestamp_ns == 1000U + index &&
                                 message.data[0] == static_cast<std::uint8_t>(index);
        }
        check(batch.messages.front().hardware_timestamp_ns == 1000U, "batch first timestamp");
        check(batch.messages.front().can_id == 0x100U, "batch first identifier");
        check(batch.messages.back().hardware_timestamp_ns == 1099U, "batch last timestamp");
        check(batch.messages.back().can_id == 0x163U, "batch last identifier");
    }
    check(metadata_preserved, "batch order and metadata preserved");
    check(transmitter.submitted() == wire::CanMessageBatch::max_messages, "submitted counter");
    check(transmitter.dropped() == 0U, "no drops");
    check(transmitter.rejected() == 0U, "no rejections");
    check(transmitter.failed() == 0U, "no failures");
    const std::string text = transmitter.to_string();
    check(text.find("channels=1") != std::string::npos, "diagnostic reports channels");
    check(text.find("submitted=100") != std::string::npos, "diagnostic reports submitted");
    check(std::format("{}", transmitter) == text, "formatter matches diagnostic");
}

void test_packet_rejection() {
    can::test::FakeCanDriver driver{};
    const std::vector<can::CanChannelConfig> configs{channel("can0", 1)};
    can::CanTransmitter transmitter{driver, test_node(), configs};

    wire::CanMessageBatch empty{};
    empty.channel_id = 1U;
    const auto empty_result = transmitter.enqueue_batch("can0", empty);
    check(!empty_result.has_value() &&
              empty_result.error() == nexigen::core::ErrorCode::InvalidArgument,
          "empty packet rejected with InvalidArgument");
    check(transmitter.rejected() == 0U, "empty packet changes no counters");

    wire::CanMessageBatch oversized = make_packet(1U, 1U);
    oversized.count = 101U;
    const auto oversized_result = transmitter.enqueue_batch("can0", oversized);
    check(!oversized_result.has_value() &&
              oversized_result.error() == nexigen::core::ErrorCode::InvalidArgument,
          "oversized packet rejected with InvalidArgument");
    check(transmitter.rejected() == 101U, "oversized packet counts rejected messages");

    wire::CanMessageBatch wrong_channel = make_packet(2U, 2U);
    check(!transmitter.enqueue_batch("can0", wrong_channel).has_value(),
          "packet channel mismatch rejected");

    wire::CanMessageBatch wrong_member = make_packet(1U, 2U);
    wrong_member.messages[1].channel_id = 2U;
    check(!transmitter.enqueue_batch("can0", wrong_member).has_value(),
          "contained channel mismatch rejected");

    wire::CanMessageBatch error_packet = make_packet(1U, 2U);
    error_packet.messages[0].kind = wire::CanMessageKind::Error;
    error_packet.messages[0].dlc = 0U;
    check(!transmitter.enqueue_batch("can0", error_packet).has_value(), "error packet rejected");

    wire::CanMessageBatch fd_packet = make_packet(1U, 2U);
    fd_packet.messages[0].kind = wire::CanMessageKind::FdData;
    check(!transmitter.enqueue_batch("can0", fd_packet).has_value(),
          "fd packet rejected on classic channel");

    check(transmitter.rejected() == 109U, "rejections counted per message");
    check(transmitter.dropped() == 0U, "rejection does not count as a drop");
    check(transmitter.submitted() == 0U, "rejected packet was not submitted");

    const wire::CanMessageBatch valid = make_packet(1U, 2U);
    check(transmitter.enqueue_batch("can0", valid).has_value(),
          "valid packet still admitted after rejections");
}

void test_full_queue_accounting() {
    can::test::FakeCanDriver driver{};
    const std::vector<can::CanChannelConfig> configs{channel("can0", 1)};
    can::CanTransmitter transmitter{driver, test_node(), configs};
    const wire::CanMessageBatch packet = make_packet(1U, wire::CanMessageBatch::max_messages);
    for (int attempt = 0; attempt < 15; ++attempt) {
        check(transmitter.enqueue_batch("can0", packet).has_value(), "ring slot admitted");
    }
    check(!transmitter.enqueue_batch("can0", packet).has_value(), "full ring rejects packet");
    check(transmitter.dropped() == wire::CanMessageBatch::max_messages,
          "full ring drops the whole packet count");
    check(transmitter.rejected() == 0U, "full ring is not a validation rejection");
}

void test_backpressure_accounting() {
    can::test::FakeCanDriver driver{};
    driver.submit_status = std::unexpected(nexigen::core::ErrorCode::SystemError);
    const std::vector<can::CanChannelConfig> configs{channel("can0", 1)};
    can::CanTransmitter transmitter{driver, test_node(), configs};
    check(transmitter.start().has_value(), "backpressure transmitter starts");
    const wire::CanMessageBatch packet = make_packet(1U, 50U);
    check(transmitter.enqueue_batch("can0", packet).has_value(), "backpressure packet admitted");
    check(wait_for([&] { return transmitter.failed() == 50U; }), "packet failure counted");
    transmitter.stop();
    check(transmitter.submitted() == 0U, "failed packet is not submitted");
    check(transmitter.failed() == 50U, "failure counted per message");
    check(transmitter.dropped() == 0U, "driver failure is not a queue drop");
}

class CountingSink final : public can::ICanMessageSink {
public:
    int count{0};
    wire::CanMessage last{};
    void on_message(const wire::CanMessage& message) noexcept override {
        ++count;
        last = message;
    }
};

void test_vendor_driver_contract() {
    can::VendorCanDriver driver{};
    const auto caps = driver.capabilities();
    check(caps.has_value(), "vendor capabilities available");
    if (caps.has_value()) {
        check(caps->supports_fd && caps->supports_remote && caps->hardware_timestamps,
              "vendor capabilities flags");
        check(caps->hardware_sequence && caps->error_frames && caps->overload_frames,
              "vendor capabilities diagnostics");
        check(caps->heartbeats && caps->max_channels == 16U, "vendor capabilities limits");
    }
    const can::CanChannelConfig config = channel("can0", 1);
    CountingSink sink{};
    const auto opened = driver.open_channel(config, sink);
    check(!opened.has_value() && opened.error() == nexigen::core::ErrorCode::NotInitialized,
          "vendor open not initialized");
    const auto submitted = driver.submit("can0", make_message(1U, 0x123U, 10U));
    check(!submitted.has_value() && submitted.error() == nexigen::core::ErrorCode::NotInitialized,
          "vendor submit not initialized");
    const auto closed = driver.close_channel("can0");
    check(!closed.has_value() && closed.error() == nexigen::core::ErrorCode::NotInitialized,
          "vendor close not initialized");
}

#if !defined(NEXIGEN_BRIDGE_TSAN)
void test_virtual_driver_contract() {
    const std::string name = std::format("vc{}", ::getpid());
    can::VirtualCanDriver driver{"virtual-test"};
    check(driver.usable(), "virtual driver usable");
    const auto caps = driver.capabilities();
    check(caps.has_value() && caps->batch_submission && caps->supports_fd, "virtual capabilities");
    CountingSink sink{};
    can::CanChannelConfig invalid = channel(name, 1);
    invalid.bit_rate = 0;
    const auto invalid_open = driver.open_channel(invalid, sink);
    check(!invalid_open.has_value() &&
              invalid_open.error() == nexigen::core::ErrorCode::InvalidArgument,
          "virtual open rejects invalid config");
    const can::CanChannelConfig config = channel(name, 1);
    check(driver.open_channel(config, sink).has_value(), "virtual open succeeds");
    const auto duplicate = driver.open_channel(config, sink);
    check(!duplicate.has_value() && duplicate.error() == nexigen::core::ErrorCode::Conflict,
          "virtual duplicate open rejected");
    wire::CanMessage message = make_message(1U, 0x321U, 42U);
    check(driver.submit("missing", message).error() == nexigen::core::ErrorCode::NotFound,
          "virtual submit missing channel");
    check(driver.submit(name, message).has_value(), "virtual single submit succeeds");
    wire::CanMessageBatch packet = make_packet(1U, 2U);
    check(driver.submit_batch(name, packet).has_value(), "virtual batch submit succeeds");
    wire::CanMessageBatch empty{};
    const auto invalid_batch = driver.submit_batch(name, empty);
    check(!invalid_batch.has_value() &&
              invalid_batch.error() == nexigen::core::ErrorCode::InvalidArgument,
          "virtual batch rejects invalid packet");
    check(driver.close_channel(name).has_value(), "virtual close succeeds");
    check(driver.close_channel(name).error() == nexigen::core::ErrorCode::NotFound,
          "virtual close missing channel");
    check(driver.submit(name, message).error() == nexigen::core::ErrorCode::NotFound,
          "virtual submit after close");

    const can::CanChannelConfig rx_config = channel(name, 1);
    check(driver.open_channel(rx_config, sink).has_value(), "virtual reopen for rx");
    auto node = nexigen::com::Node::create();
    check(node.has_value(), "virtual rx node created");
    if (node.has_value()) {
        auto service = can::vbus_rx_service(name);
        check(service.has_value(), "virtual rx service name");
        if (service.has_value()) {
            auto service_name = nexigen::com::ServiceName::create(service->c_str());
            check(service_name.has_value(), "virtual rx service name created");
            if (service_name.has_value()) {
                auto producer = nexigen::com::EventProducer<wire::CanMessageBatch>::create(
                    *node, *service_name, can::batch_channel_config(), "VBRX");
                check(producer.has_value(), "virtual rx producer created");
                if (producer.has_value()) {
                    const wire::CanMessageBatch batch = make_packet(1U, 1U, 500U);
                    bool delivered = false;
                    for (int attempt = 0; attempt < 100 && !delivered; ++attempt) {
                        static_cast<void>(
                            producer->publish(batch, wire::event_rx,
                                              nexigen::com::EventTime{
                                                  500U, nexigen::com::TimestampDomain::Hardware}));
                        delivered = wait_for([&] { return sink.count >= 1; });
                    }
                    check(delivered, "virtual rx delivers batch callback");
                    wire::CanMessageBatch wrong = make_packet(2U, 1U, 600U);
                    static_cast<void>(producer->publish(
                        wrong, wire::event_rx,
                        nexigen::com::EventTime{600U, nexigen::com::TimestampDomain::Hardware}));
                    wire::CanMessageBatch gap = batch;
                    gap.first_sequence = 20U;
                    const int before_gap = sink.count;
                    check(producer
                              ->publish(gap, wire::event_rx,
                                        nexigen::com::EventTime{
                                            700U, nexigen::com::TimestampDomain::Hardware})
                              .has_value(),
                          "virtual rx gap publish");
                    check(wait_for([&] { return sink.count >= before_gap + 1; }),
                          "virtual rx gap delivered");
                }
            }
        }
    }
}

void test_virtual_driver_attach_limit() {
    can::VirtualCanDriver driver{"virtual-limit"};
    std::array<CountingSink, 17> sinks{};
    bool failed = false;
    for (std::size_t index = 0U; index < sinks.size(); ++index) {
        const std::string name = std::format("lim{}{}", ::getpid(), index);
        const can::CanChannelConfig config = channel(name, static_cast<std::uint16_t>(index + 1U));
        const auto opened = driver.open_channel(config, sinks[index]);
        if (!opened.has_value()) {
            check(index == 16U, "virtual attach limit at sixteenth slot");
            check(opened.error() == nexigen::core::ErrorCode::SystemError,
                  "virtual attach failure is SystemError");
            failed = true;
            break;
        }
    }
    check(failed, "virtual open hits consumer capacity");
}

#endif

void test_can_publisher_contract() {
    auto node = nexigen::com::Node::create();
    check(node.has_value(), "publisher node created");
    if (!node.has_value()) {
        return;
    }
    const std::string name = std::format("pub{}", ::getpid());
    auto service = can::tx_service(name);
    check(service.has_value(), "publisher tx service");
    if (!service.has_value()) {
        return;
    }
    auto service_name = nexigen::com::ServiceName::create(service->c_str());
    check(service_name.has_value(), "publisher service name");
    if (!service_name.has_value()) {
        return;
    }
    auto producer = nexigen::com::EventProducer<wire::CanMessageBatch>::create(
        *node, *service_name, can::batch_channel_config());
    check(producer.has_value(), "publisher event producer");
    if (!producer.has_value()) {
        return;
    }
    can::CanPublisher publisher{&*producer, 1U, *node, can::can_message_batch_schema()};
    check(publisher.to_string().find("channel_id=1") != std::string::npos, "publisher to_string");
    check(std::format("{}", publisher) == publisher.to_string(), "publisher formatter");
    wire::CanMessage valid = make_message(1U, 0x10U, 100U);
    check(publisher.send(valid).has_value(), "publisher accepts valid message");
    check(wait_for([&] { return publisher.stats().sent >= 1U; }), "publisher flushes batch");
    wire::CanMessage wrong = make_message(2U, 0x11U, 100U);
    check(publisher.send(wrong).error() == nexigen::core::ErrorCode::InvalidArgument,
          "publisher rejects wrong channel");
    wire::CanMessage invalid = make_message(1U, 0x12U, 100U);
    invalid.dlc = 9U;
    check(publisher.send(invalid).error() == nexigen::core::ErrorCode::InvalidArgument,
          "publisher rejects invalid message");
    wire::CanMessage error = make_message(1U, 0x13U, 100U);
    error.kind = wire::CanMessageKind::Error;
    error.dlc = 0U;
    check(publisher.send(error).error() == nexigen::core::ErrorCode::InvalidArgument,
          "publisher rejects error frame");
    wire::CanMessage no_stamp = make_message(1U, 0x14U, 0U);
    no_stamp.origin = wire::CanMessageOrigin::Unknown;
    check(publisher.send(no_stamp).has_value(), "publisher fills zero timestamp");
    check(publisher.stats().failed >= 3U, "publisher counts failed sends");

    can::CanPublisher unbound{nullptr, 1U, *node, can::can_message_batch_schema()};
    check(unbound.send(valid).error() == nexigen::core::ErrorCode::NotInitialized,
          "publisher rejects null producer");
}

void test_receiver_branches() {
    auto node = nexigen::com::Node::create();
    check(node.has_value(), "receiver node created");
    if (!node.has_value()) {
        return;
    }
    const std::string name = std::format("rx{}", ::getpid());
    can::CanChannelConfig config = channel(name, 1);
    config.status_interval_ns = 0U;
    const std::vector<can::CanChannelConfig> configs{config};
    auto rx_service = can::rx_service(name);
    auto status_service = can::status_service(name);
    check(rx_service.has_value() && status_service.has_value(), "receiver service names");
    if (!rx_service.has_value() || !status_service.has_value()) {
        return;
    }
    auto rx_name = nexigen::com::ServiceName::create(rx_service->c_str());
    auto status_name = nexigen::com::ServiceName::create(status_service->c_str());
    if (!rx_name.has_value() || !status_name.has_value()) {
        return;
    }
    auto producer = nexigen::com::EventProducer<wire::CanMessageBatch>::create(
        *node, *rx_name, can::batch_channel_config());
    auto status_producer = nexigen::com::EventProducer<wire::CanChannelStatus>::create(
        *node, *status_name, can::status_channel_config());
    check(producer.has_value() && status_producer.has_value(), "receiver producers created");
    if (!producer.has_value() || !status_producer.has_value()) {
        return;
    }
    std::array<nexigen::com::EventProducer<wire::CanMessageBatch>*, 1> producers{&*producer};
    std::array<nexigen::com::EventProducer<wire::CanChannelStatus>*, 1> statuses{&*status_producer};
    can::test::FakeCanDriver driver{};
    can::CanReceiver receiver{driver, *node, configs, producers, statuses};
    check(receiver.to_string().find("channels=1") != std::string::npos, "receiver to_string");
    check(std::format("{}", receiver) == receiver.to_string(), "receiver formatter");
    wire::CanMessage unknown = make_message(9U, 0x1U, 10U);
    receiver.on_message(unknown);
    check(receiver.start().has_value(), "receiver starts with producers");
    driver.emit(make_message(1U, 0x20U, 100U));
    driver.emit(make_message(1U, 0x21U, 110U));
    check(wait_for([&] { return receiver.to_string().find("published=0") == std::string::npos; }),
          "receiver publishes message batch");
    receiver.stop();
    check(producer->stats().published >= 1U, "receiver batch publish recorded");
    check(status_producer->stats().published >= 1U, "receiver status publish recorded");
    receiver.stop();

    can::CanChannelConfig drop_config = channel(name, 1);
    drop_config.drop_oldest = true;
    const std::vector<can::CanChannelConfig> drop_configs{drop_config};
    std::array<nexigen::com::EventProducer<wire::CanMessageBatch>*, 1> nulls{nullptr};
    can::test::FakeCanDriver drop_driver{};
    can::CanReceiver dropping{drop_driver, *node, drop_configs, nulls};
    for (int index = 0; index < 5000; ++index) {
        dropping.on_message(make_message(1U, static_cast<std::uint32_t>(index), 100U));
    }
    check(dropping.start().has_value(), "dropping receiver starts");
    drop_driver.emit(make_message(1U, 0x99U, 200U));
    dropping.stop();
    check(drop_driver.opened.empty(), "dropping receiver closes channels");
}

void test_transmitter_status_and_retry() {
    auto node = nexigen::com::Node::create();
    check(node.has_value(), "transmitter node created");
    if (!node.has_value()) {
        return;
    }
    const std::string name = std::format("tx{}", ::getpid());
    can::CanChannelConfig config = channel(name, 1);
    config.status_interval_ns = 0U;
    const std::vector<can::CanChannelConfig> configs{config};
    auto status_service = can::status_service(name);
    if (!status_service.has_value()) {
        return;
    }
    auto status_name = nexigen::com::ServiceName::create(status_service->c_str());
    if (!status_name.has_value()) {
        return;
    }
    auto status_producer = nexigen::com::EventProducer<wire::CanChannelStatus>::create(
        *node, *status_name, can::status_channel_config());
    check(status_producer.has_value(), "transmitter status producer");
    if (!status_producer.has_value()) {
        return;
    }
    std::array<nexigen::com::EventProducer<wire::CanChannelStatus>*, 1> statuses{&*status_producer};

    {
        can::test::FakeCanDriver driver{};
        driver.fail_submits = 2;
        can::CanTransmitter transmitter{driver, *node, configs, statuses};
        wire::CanMessageBatch reserved = make_packet(1U, 1U);
        reserved.reserved = 1U;
        check(!transmitter.enqueue_batch(name, reserved).has_value(),
              "transmitter rejects reserved batch field");
        check(transmitter.enqueue("missing", make_message(1U, 0x33U, 100U)).error() ==
                  nexigen::core::ErrorCode::NotFound,
              "transmitter rejects unknown channel");
        check(transmitter.start().has_value(), "transmitter starts with status");
        check(transmitter.enqueue(name, make_message(1U, 0x31U, 100U)).has_value(),
              "retry message enqueued");
        check(wait_for([&] { return transmitter.submitted() == 1U; }), "retry message delivered");
        transmitter.stop();
        check(driver.opened.empty(), "retry stop closes channels");
    }
    {
        can::test::FakeCanDriver driver{};
        driver.submit_status = std::unexpected(nexigen::core::ErrorCode::SystemError);
        can::CanTransmitter transmitter{driver, *node, configs, statuses};
        check(transmitter.start().has_value(), "failing transmitter starts");
        check(transmitter.enqueue(name, make_message(1U, 0x32U, 100U)).has_value(),
              "failing message enqueued");
        check(wait_for([&] { return transmitter.failed() == 1U; }), "system error counted");
        transmitter.stop();
        check(driver.opened.empty(), "failing stop closes channels");
    }
    {
        can::test::FakeCanDriver driver{};
        can::CanTransmitter transmitter{driver, *node, configs, statuses};
        check(transmitter.start().has_value(), "status transmitter starts");
        const std::uint64_t before = status_producer->stats().published;
        driver.emit(make_message(1U, 0x30U, 100U));
        check(status_producer->stats().published == before + 1U,
              "transmitter publishes driver status");
        transmitter.stop();
        check(driver.opened.empty(), "status stop closes channels");
    }
}

void test_single_message_compat() {
    can::test::FakeCanDriver driver{};
    const std::vector<can::CanChannelConfig> configs{channel("can0", 1)};
    can::CanTransmitter transmitter{driver, test_node(), configs};
    check(transmitter.start().has_value(), "single transmitter starts");
    wire::CanMessage message = make_message(1U, 0x123U, 0U);
    message.origin = wire::CanMessageOrigin::Unknown;
    message.timestamp_source = wire::CanTimestampSource::Hardware;
    check(transmitter.enqueue("can0", message).has_value(), "single message enqueued");
    check(wait_for([&] { return transmitter.submitted() == 1U; }), "single message submitted");
    transmitter.stop();
    check(!driver.submitted.empty(), "single message reached the driver");
    if (!driver.submitted.empty()) {
        check(driver.submitted[0].hardware_timestamp_ns != 0U, "zero timestamp filled");
        check(driver.submitted[0].origin == wire::CanMessageOrigin::LocalTransmit, "origin set");
    }
}
} // namespace

int main() {
    test_packet_admission();
    test_packet_rejection();
    test_full_queue_accounting();
    test_backpressure_accounting();
    test_vendor_driver_contract();
#if !defined(NEXIGEN_BRIDGE_TSAN)
    test_virtual_driver_contract();
    test_virtual_driver_attach_limit();
#endif
    test_can_publisher_contract();
    test_receiver_branches();
    test_transmitter_status_and_retry();
    test_single_message_compat();

    can::test::FakeCanDriver driver{};
    driver.fail_open_at = 1;
    const std::vector<can::CanChannelConfig> configs{channel("can0", 1), channel("can1", 2)};
    can::CanTransmitter transmitter{driver, test_node(), configs};
    const auto started = transmitter.start();
    check(!started.has_value(), "second open fails");
    check(driver.opened.empty(), "first channel rolled back");

    can::test::FakeCanDriver receiver_driver{};
    receiver_driver.fail_open_at = 1;
    std::array<nexigen::com::EventProducer<wire::CanMessageBatch>*, 2> producers{nullptr, nullptr};
    can::CanReceiver receiver{receiver_driver, test_node(), configs, producers};
    check(!receiver.start().has_value(), "receiver second open fails");
    check(receiver_driver.opened.empty(), "receiver first channel rolled back");

    const std::vector<can::CanChannelConfig> one{channel("can0", 1)};
    driver.fail_open_at = -1;
    driver.open_attempts = 0;
    can::CanTransmitter retry{driver, test_node(), one};
    check(retry.start().has_value(), "retry transmitter starts");
    wire::CanMessage message = make_message(1U, 0x123U, 0U);
    check(retry.enqueue("can0", message).has_value(), "retry enqueue");
    check(wait_for([&] { return retry.submitted() == 1U; }), "bounded retry delivered");
    retry.stop();
    check(!driver.submitted.empty(), "submitted");
    check(driver.opened.empty(), "stop closes channel");

    std::printf("hw can bridge: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
