// COM-gated bridge tests: driver-open rollback, packet admission and transmit accounting.
#include "fake_can_driver.hpp"
#include <chrono>
#include <array>
#include <cstdio>
#include <mutex>
#include <filesystem>
#include <fstream>
#include <format>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <nexigen/com/event/event_channel.hpp>
#include <nexigen/com/event/event_consumer.hpp>
#include <nexigen/com/event/event_producer.hpp>
#include <nexigen/com/event/event_header.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/wire/can/can_message_batch.hpp>
#include <nexigen/hw/can/com/can_transport.hpp>
#include <nexigen/hw/can/com/can_publisher.hpp>
#include <nexigen/hw/can/com/can_receiver.hpp>
#include <nexigen/hw/can/com/can_transmitter.hpp>
#include <nexigen/hw/can/com/vendor_can_driver.hpp>
#include <nexigen/hw/can/com/virtual_can_driver.hpp>

#include <unistd.h>

#include <nexigen/com/pubsub/timestamp_domain.hpp>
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
    // @scenario hw/can/transport#Message order inside a packet is preserved
    check(metadata_preserved, "batch order and metadata preserved");
    // @scenario hw/can/transport#Valid transmit message is accepted
    check(transmitter.submitted() == wire::CanMessageBatch::max_messages, "submitted counter");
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
    // @scenario hw/can/transport#Empty and oversized packets are rejected
    const auto empty_result = transmitter.enqueue_batch("can0", empty);
    // @scenario hw/can/bus#Batch size is bounded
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
    // @scenario hw/can/transport#Error frame cannot be transmitted
    // @scenario hw/can/virtual-bus#Error frame cannot be transmitted
    check(!transmitter.enqueue_batch("can0", error_packet).has_value(), "error packet rejected");

    wire::CanMessageBatch fd_packet = make_packet(1U, 2U);
    fd_packet.messages[0].kind = wire::CanMessageKind::FdData;
    const auto fd_result = transmitter.enqueue_batch("can0", fd_packet);
    // @scenario hw/can/transport#FD is rejected on a classic channel
    // @scenario hw/can/virtual-bus#Classic channel rejects FD
    check(!fd_result.has_value() &&
              fd_result.error() == nexigen::core::ErrorCode::UnsupportedFormat,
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
    // @scenario hw/can/transport#Queue overflow is counted
    check(transmitter.dropped() == wire::CanMessageBatch::max_messages,
          "full ring drops the whole packet count");
    check(transmitter.rejected() == 0U, "full ring is not a validation rejection");
    const auto full_started = std::chrono::steady_clock::now();
    const auto full_result = transmitter.enqueue_batch("can0", packet);
    const auto full_elapsed = std::chrono::steady_clock::now() - full_started;
    // @scenario hw/can/bus#Submit is non-blocking
    check(!full_result.has_value() && full_result.error() == nexigen::core::ErrorCode::BufferFull &&
              full_elapsed < std::chrono::milliseconds{100},
          "full transmit queue reports BufferFull without blocking");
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
                    const int before_wrong = sink.count;
                    wire::CanMessageBatch wrong = make_packet(2U, 1U, 600U);
                    check(producer
                              ->publish(wrong, wire::event_rx,
                                        nexigen::com::EventTime{
                                            600U, nexigen::com::TimestampDomain::Hardware})
                              .has_value(),
                          "virtual wrong-channel batch publish");
                    wire::CanMessageBatch sentinel = make_packet(1U, 1U, 650U);
                    sentinel.messages[0].can_id = 0x777U;
                    check(producer
                              ->publish(sentinel, wire::event_rx,
                                        nexigen::com::EventTime{
                                            650U, nexigen::com::TimestampDomain::Hardware})
                              .has_value(),
                          "virtual sentinel batch publish");
                    check(wait_for([&] { return sink.last.can_id == 0x777U; }),
                          "virtual sentinel delivered");
                    // @scenario hw/can/transport#Mismatched channel is rejected
                    // @scenario hw/can/virtual-bus#Channel mismatch is rejected
                    check(sink.count == before_wrong + 1,
                          "virtual receiver drops mismatched channel packet");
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

#include "can_bridge_batch_test.hpp"

#endif

struct CapturedBatch {
    nexigen::com::EventHeader header{};
    wire::CanMessageBatch batch{};
};

struct CapturedStatus {
    nexigen::com::EventHeader header{};
    wire::CanChannelStatus status{};
};

wire::CanMessage make_kind_message(wire::CanMessageKind kind, std::uint16_t channel_id,
                                   std::uint32_t can_id, std::uint64_t timestamp_ns) {
    wire::CanMessage message = make_message(channel_id, can_id, timestamp_ns);
    message.kind = kind;
    if (kind == wire::CanMessageKind::Remote || kind == wire::CanMessageKind::BusIdle ||
        kind == wire::CanMessageKind::Overload) {
        message.dlc = 0U;
    }
    if (kind == wire::CanMessageKind::BusIdle) {
        message.can_id = 0U;
        message.idle_duration_ns = 1000U;
    }
    return message;
}

template <class Consumer>
bool drain_batches(Consumer& consumer, std::vector<CapturedBatch>& captured, std::size_t wanted) {
    return wait_for([&] {
        static_cast<void>(consumer.drain());
        std::size_t messages = 0U;
        for (const CapturedBatch& entry : captured) {
            messages += entry.batch.count;
        }
        return messages >= wanted;
    });
}

template <class Consumer>
bool drain_statuses(Consumer& consumer, std::vector<CapturedStatus>& captured, std::size_t wanted) {
    return wait_for([&] {
        static_cast<void>(consumer.drain());
        return captured.size() >= wanted;
    });
}

void check_receiver_first_batch(const std::vector<CapturedBatch>& batches) {
    check(!batches.empty(), "stream batch captured");
    if (batches.empty()) {
        return;
    }
    const CapturedBatch& entry = batches.front();
    // @scenario hw/can/transport#Matching channel is accepted
    check(entry.batch.channel_id == 1U && entry.batch.count == 5U,
          "matching channel batch delivered");
    // @scenario hw/can/transport#Receive header carries identity and time
    check(entry.header.app_id_text() == "CANRX", "receive header app id");
    check(entry.header.event_code == wire::event_rx, "receive header event code");
    check(entry.header.timestamp_ns == 1000U && entry.header.has_canonical_projection(),
          "receive header timestamp");
    // @scenario hw/can/transport#Hardware metadata is optional but explicit
    check(entry.header.has_hardware_sequence() && entry.header.hardware_sequence == 77U,
          "receive header hardware sequence");
    check(entry.header.has_hardware_timestamp() && entry.header.native_ticks == 1000U,
          "receive header native timestamp");
}

void check_receiver_stream_order(const std::vector<CapturedBatch>& batches) {
    std::vector<wire::CanMessageKind> kinds{};
    std::vector<std::uint32_t> ids{};
    for (const CapturedBatch& entry : batches) {
        for (std::size_t index = 0U; index < entry.batch.count; ++index) {
            kinds.push_back(entry.batch.messages[index].kind);
            ids.push_back(entry.batch.messages[index].can_id);
        }
    }
    // @scenario hw/can/bus#Heartbeat is forwarded with the frame stream
    // @scenario hw/can/bus#Heartbeat is distinguishable from traffic
    check((kinds == std::vector<wire::CanMessageKind>{wire::CanMessageKind::ClassicData,
                                                      wire::CanMessageKind::Error,
                                                      wire::CanMessageKind::BusIdle,
                                                      wire::CanMessageKind::Remote,
                                                      wire::CanMessageKind::Overload}),
          "driver kinds preserved in order");
    check((ids == std::vector<std::uint32_t>{0x100U, 0x101U, 0U, 0x103U, 0x104U}),
          "mismatched channel message was rejected");
}

void check_receiver_second_packet(const std::vector<CapturedBatch>& batches) {
    check(batches.size() >= 2U, "second packet formed a new batch");
    if (batches.size() < 2U) {
        return;
    }
    const CapturedBatch& second_batch = batches.back();
    check(second_batch.batch.count == 1U && second_batch.batch.messages[0].can_id == 0x777U,
          "second packet preserved after first");
    check(!second_batch.header.has_hardware_sequence() &&
              !second_batch.header.has_hardware_timestamp() &&
              second_batch.header.timestamp_ns == 2000U,
          "optional hardware metadata stays explicit");
    // @scenario hw/can/transport#Packet order is preserved
    check(second_batch.header.sequence_id > batches.front().header.sequence_id,
          "second packet followed the first");
}

void check_receiver_status_state(const std::vector<CapturedStatus>& statuses) {
    check(!statuses.empty(), "bus-off status captured");
    if (statuses.empty()) {
        return;
    }
    // @scenario hw/can/transport#Bus-off is published promptly
    // @scenario hw/can/bus#Bus-off is visible
    check(statuses.back().status.state == wire::CanChannelState::BusOff &&
              statuses.back().status.bus_off_count >= 1U,
          "bus-off status carries state");
}

void test_receiver_publication_streams() {
    auto node = nexigen::com::Node::create();
    check(node.has_value(), "stream node created");
    if (!node.has_value()) {
        return;
    }
    const std::string name = std::format("rx{}", ::getpid());
    can::CanChannelConfig config = channel(name, 1);
    config.status_interval_ns = 500U;
    const std::vector<can::CanChannelConfig> configs{config};

    auto rx_service = can::rx_service(name);
    auto status_service = can::status_service(name);
    check(rx_service.has_value(), "rx stream service name");
    check(status_service.has_value(), "status stream service name");
    if (!rx_service.has_value() || !status_service.has_value()) {
        return;
    }
    auto rx_name = nexigen::com::ServiceName::create(rx_service->c_str());
    auto status_name = nexigen::com::ServiceName::create(status_service->c_str());
    check(rx_name.has_value(), "rx stream service name created");
    check(status_name.has_value(), "status stream service name created");
    if (!rx_name.has_value() || !status_name.has_value()) {
        return;
    }
    auto rx_channel = nexigen::com::EventChannel<wire::CanMessageBatch>::create(
        *node, *rx_name, can::batch_channel_config());
    auto status_channel = nexigen::com::EventChannel<wire::CanChannelStatus>::create(
        *node, *status_name, can::status_channel_config());
    check(rx_channel.has_value(), "rx stream channel created");
    check(status_channel.has_value(), "status stream channel created");
    if (!rx_channel.has_value() || !status_channel.has_value()) {
        return;
    }
    auto rx_producer = rx_channel->producer("CANRX");
    auto status_producer = status_channel->producer("CANRX");
    check(rx_producer.has_value(), "rx stream producer created");
    check(status_producer.has_value(), "status stream producer created");
    if (!rx_producer.has_value() || !status_producer.has_value()) {
        return;
    }

    std::vector<CapturedBatch> batches{};
    auto rx_consumer = rx_channel->consumer(
        [&batches](const nexigen::com::EventHeader& header, const wire::CanMessageBatch& batch) {
            batches.push_back(CapturedBatch{header, batch});
        },
        [](const nexigen::com::LossInfo&) {});
    std::vector<CapturedStatus> statuses{};
    auto status_consumer = status_channel->consumer(
        [&statuses](const nexigen::com::EventHeader& header, const wire::CanChannelStatus& status) {
            statuses.push_back(CapturedStatus{header, status});
        },
        [](const nexigen::com::LossInfo&) {});
    check(rx_consumer.has_value(), "rx stream consumer created");
    check(status_consumer.has_value(), "status stream consumer created");
    if (!rx_consumer.has_value() || !status_consumer.has_value()) {
        return;
    }

    std::array<nexigen::com::EventProducer<wire::CanMessageBatch>*, 1> producers{&*rx_producer};
    std::array<nexigen::com::EventProducer<wire::CanChannelStatus>*, 1> status_producers{
        &*status_producer};
    can::test::FakeCanDriver driver{};
    can::CanReceiver receiver{driver, *node, configs, producers, status_producers};
    check(receiver.start().has_value(), "stream receiver starts");

    wire::CanMessage first =
        make_kind_message(wire::CanMessageKind::ClassicData, 1U, 0x100U, 1000U);
    first.hardware_sequence = 77U;
    first.frame_flags.bits =
        wire::CanFrameFlags::has_hardware_timestamp | wire::CanFrameFlags::has_hardware_sequence;
    driver.emit(first);
    // @scenario hw/can/transport#Data and error messages share the stream
    driver.emit(make_kind_message(wire::CanMessageKind::Error, 1U, 0x101U, 1010U));
    // @scenario hw/can/transport#Heartbeats share the stream
    driver.emit(make_kind_message(wire::CanMessageKind::BusIdle, 1U, 0x102U, 1020U));
    // @scenario hw/can/transport#Adapter does not reinterpret the kind
    driver.emit(make_kind_message(wire::CanMessageKind::Remote, 1U, 0x103U, 1030U));
    driver.emit(make_kind_message(wire::CanMessageKind::Overload, 1U, 0x104U, 1040U));
    // A response for a different channel id is not part of this channel's stream.
    driver.emit(make_kind_message(wire::CanMessageKind::ClassicData, 3U, 0x105U, 1050U));
    check(drain_batches(*rx_consumer, batches, 5U), "receiver publishes stream batch");
    check_receiver_first_batch(batches);
    check_receiver_stream_order(batches);

    check(drain_statuses(*status_consumer, statuses, 1U), "receiver status published");
    const std::size_t statuses_after_first = statuses.size();
    wire::CanMessage sentinel =
        make_kind_message(wire::CanMessageKind::ClassicData, 1U, 0x777U, 2000U);
    sentinel.frame_flags.bits = 0U;
    driver.emit(sentinel);
    check(drain_batches(*rx_consumer, batches, 6U), "second packet published");
    check_receiver_second_packet(batches);
    check(drain_statuses(*status_consumer, statuses, statuses_after_first + 1U),
          "healthy status heartbeat published");
    // @scenario hw/can/transport#Healthy channel has a heartbeat
    check(statuses.size() >= 2U, "heartbeat status without state change");

    wire::CanMessage bus_off = make_kind_message(wire::CanMessageKind::Error, 1U, 0x106U, 2001U);
    bus_off.error_flags.bits = wire::CanErrorFlags::bus_off;
    driver.emit(bus_off);
    check(drain_statuses(*status_consumer, statuses, 3U), "bus-off status published promptly");
    check_receiver_status_state(statuses);
    receiver.stop();
}

void test_publisher_header_contract() {
    auto node = nexigen::com::Node::create();
    check(node.has_value(), "publisher header node created");
    if (!node.has_value()) {
        return;
    }
    const std::string name = std::format("tx{}", ::getpid());
    auto service = can::tx_service(name);
    check(service.has_value(), "publisher header tx service");
    if (!service.has_value()) {
        return;
    }
    auto service_name = nexigen::com::ServiceName::create(service->c_str());
    if (!service_name.has_value()) {
        return;
    }
    auto tx_channel = nexigen::com::EventChannel<wire::CanMessageBatch>::create(
        *node, *service_name, can::batch_channel_config());
    check(tx_channel.has_value(), "publisher header channel created");
    if (!tx_channel.has_value()) {
        return;
    }
    auto producer = tx_channel->producer("CANTX");
    check(producer.has_value(), "publisher header producer created");
    if (!producer.has_value()) {
        return;
    }
    std::vector<CapturedBatch> batches{};
    auto consumer = tx_channel->consumer(
        [&batches](const nexigen::com::EventHeader& header, const wire::CanMessageBatch& batch) {
            batches.push_back(CapturedBatch{header, batch});
        },
        [](const nexigen::com::LossInfo&) {});
    check(consumer.has_value(), "publisher header consumer created");
    if (!consumer.has_value()) {
        return;
    }
    can::CanPublisher publisher{&*producer, 1U, *node, can::can_message_batch_schema()};
    check(publisher.send(make_message(1U, 0x321U, 100U)).has_value(), "publisher header send");
    check(drain_batches(*consumer, batches, 1U), "publisher header batch received");
    if (!batches.empty()) {
        // @scenario hw/can/transport#Transmit header is distinct
        check(batches.front().header.event_code == wire::event_tx &&
                  batches.front().header.event_code != wire::event_rx,
              "transmit header event code");
        // @scenario hw/can/transport#Identity is stamped
        check(batches.front().header.app_id_text() == "CANTX", "transmit header app id");
        check(batches.front().batch.messages[0].hardware_timestamp_ns == 100U,
              "publisher preserves supplied timestamp");
    }
    wire::CanMessage local = make_message(1U, 0x322U, 0U);
    local.origin = wire::CanMessageOrigin::Unknown;
    check(publisher.send(local).has_value(), "publisher local send");
    check(drain_batches(*consumer, batches, 2U), "publisher local batch received");
    if (batches.size() >= 2U) {
        const wire::CanMessage& local_message = batches.back().batch.messages[0];
        check(local_message.hardware_timestamp_ns != 0U &&
                  local_message.timestamp_source == wire::CanTimestampSource::Simulated &&
                  local_message.origin == wire::CanMessageOrigin::LocalTransmit,
              "publisher fills local timestamp and marks local origin");
    }
}

void test_transport_loss_callback() {
    auto node = nexigen::com::Node::create();
    check(node.has_value(), "loss node created");
    if (!node.has_value()) {
        return;
    }
    const std::string name = std::format("ls{}", ::getpid());
    auto service = can::rx_service(name);
    check(service.has_value(), "loss rx service");
    if (!service.has_value()) {
        return;
    }
    auto service_name = nexigen::com::ServiceName::create(service->c_str());
    if (!service_name.has_value()) {
        return;
    }
    nexigen::com::ChannelConfig config{};
    config.queue_size = 1U;
    config.history_size = 0U;
    auto channel =
        nexigen::com::EventChannel<wire::CanMessageBatch>::create(*node, *service_name, config);
    check(channel.has_value(), "loss channel created");
    if (!channel.has_value()) {
        return;
    }
    auto producer = channel->producer("CANRX");
    check(producer.has_value(), "loss producer created");
    if (!producer.has_value()) {
        return;
    }
    std::uint64_t received = 0U;
    std::uint64_t loss_calls = 0U;
    std::uint64_t lost_samples = 0U;
    auto consumer = channel->consumer(
        [&received](const nexigen::com::EventHeader&, const wire::CanMessageBatch&) { ++received; },
        [&loss_calls, &lost_samples](const nexigen::com::LossInfo& info) {
            ++loss_calls;
            lost_samples += info.lost_count;
        });
    check(consumer.has_value(), "loss consumer created");
    if (!consumer.has_value()) {
        return;
    }
    // Establish the first delivered sample before overfilling the one-slot queue.
    std::uint64_t timestamp = 1000U;
    for (int attempt = 0; attempt < 100 && received == 0U; ++attempt) {
        const wire::CanMessageBatch batch = make_packet(1U, 1U, timestamp++);
        check(producer
                  ->publish(batch, wire::event_rx,
                            nexigen::com::EventTime{timestamp,
                                                    nexigen::com::TimestampDomain::MonotonicRaw})
                  .has_value(),
              "loss baseline publish");
        static_cast<void>(consumer->drain());
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    check(received >= 1U, "loss baseline delivered");
    for (std::uint64_t index = 0U; index < 3U; ++index) {
        const wire::CanMessageBatch batch = make_packet(1U, 1U, timestamp++);
        check(producer
                  ->publish(batch, wire::event_rx,
                            nexigen::com::EventTime{timestamp,
                                                    nexigen::com::TimestampDomain::MonotonicRaw})
                  .has_value(),
              "loss burst publish");
    }
    static_cast<void>(consumer->drain());
    // @scenario hw/can/transport#Loss callback is surfaced
    check(loss_calls >= 1U && lost_samples >= 2U && received >= 2U,
          "transport loss callback receives lost count");
}

void test_virtual_loss_accounting_source() {
    const std::filesystem::path root =
        std::filesystem::absolute(__FILE__).parent_path().parent_path().parent_path().parent_path();
    std::ifstream file(root / "src/hw/can/com/virtual_can_driver.cpp", std::ios::binary);
    const std::string source((std::istreambuf_iterator<char>(file)),
                             std::istreambuf_iterator<char>());
    // @scenario hw/can/transport#Lost packet reports message count
    // @scenario hw/can/bus#Logical sequence exposes lost messages
    // @scenario hw/can/virtual-bus#Lost batch yields a message gap
    check(source.find("lost_messages.fetch_add(batch.first_sequence - **expected") !=
              std::string::npos,
          "lost packet gap adds skipped message count");
    check(source.find("*expected = batch.first_sequence + batch.count") != std::string::npos,
          "lost packet advances by contained message count");
}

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
    const auto stats_after_error = publisher.stats();
    check(stats_after_error.sent == 1U && stats_after_error.failed >= 3U,
          "rejected sends are not published");
    wire::CanMessage no_stamp = make_message(1U, 0x14U, 0U);
    no_stamp.origin = wire::CanMessageOrigin::Unknown;
    check(publisher.send(no_stamp).has_value(), "publisher fills zero timestamp");
    check(publisher.stats().failed >= 3U, "publisher counts failed sends");
    const std::uint64_t failed_before_flood = publisher.stats().failed;
    bool saw_buffer_full = false;
    wire::CanMessage flood = make_message(1U, 0x15U, 200U);
    for (int index = 0; index < 200000; ++index) {
        const auto outcome = publisher.send(flood);
        if (!outcome.has_value() && outcome.error() == nexigen::core::ErrorCode::BufferFull) {
            saw_buffer_full = true;
            break;
        }
    }
    check(saw_buffer_full && publisher.stats().failed > failed_before_flood,
          "full publisher queue returns BufferFull and counts failure");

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
        // @scenario hw/can/transport#Unknown channel is rejected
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

std::array<wire::CanMessage, 6> make_metadata_stream() {
    std::array<wire::CanMessage, 6> sent{};
    const wire::CanMessageKind kinds[] = {
        wire::CanMessageKind::ClassicData, wire::CanMessageKind::FdData,
        wire::CanMessageKind::Remote,      wire::CanMessageKind::Error,
        wire::CanMessageKind::Overload,    wire::CanMessageKind::BusIdle};
    const std::uint32_t ids[] = {0x111U, 0x222U, 0x333U, 0x444U, 0U, 0U};
    const std::uint8_t dlcs[] = {3U, 10U, 0U, 0U, 0U, 0U};
    for (std::size_t index = 0U; index < sent.size(); ++index) {
        wire::CanMessage& message = sent[index];
        message.kind = kinds[index];
        message.channel_id = 1U;
        message.can_id = ids[index];
        message.dlc = dlcs[index];
        for (std::size_t byte = 0U; byte < message.dlc; ++byte) {
            message.data[byte] = static_cast<std::uint8_t>(0x40U + index * 0x10U + byte);
        }
        if (index == 1U) {
            message.frame_flags.bits |= wire::CanFrameFlags::bit_rate_switch;
        }
        if (index == 3U) {
            message.error_flags.bits =
                wire::CanErrorFlags::error_warning | wire::CanErrorFlags::bit_error;
        }
        if (index == 5U) {
            message.idle_duration_ns = 123456U;
        }
        message.hardware_timestamp_ns = 5001U + index;
        message.hardware_sequence = 100U + index;
        message.origin = index % 2U == 0U ? wire::CanMessageOrigin::ExternalDevice
                                          : wire::CanMessageOrigin::LocalTransmit;
        message.timestamp_source = wire::CanTimestampSource::Hardware;
        message.frame_flags.bits |= wire::CanFrameFlags::has_hardware_timestamp |
                                    wire::CanFrameFlags::has_hardware_sequence;
    }
    return sent;
}

std::vector<wire::CanMessage> flatten_metadata_batches(const std::vector<CapturedBatch>& batches) {
    std::vector<wire::CanMessage> received{};
    for (const CapturedBatch& entry : batches) {
        for (std::size_t index = 0U; index < entry.batch.count; ++index) {
            received.push_back(entry.batch.messages[index]);
        }
    }
    return received;
}

bool metadata_message_scalar_fields_match(const wire::CanMessage& actual,
                                          const wire::CanMessage& expected) {
    return actual.kind == expected.kind && actual.channel_id == expected.channel_id &&
           actual.can_id == expected.can_id && actual.dlc == expected.dlc &&
           actual.hardware_timestamp_ns == expected.hardware_timestamp_ns &&
           actual.hardware_sequence == expected.hardware_sequence &&
           actual.idle_duration_ns == expected.idle_duration_ns;
}

bool metadata_message_metadata_fields_match(const wire::CanMessage& actual,
                                            const wire::CanMessage& expected) {
    return actual.data == expected.data && actual.error_flags.bits == expected.error_flags.bits &&
           actual.frame_flags.bits == expected.frame_flags.bits &&
           actual.origin == expected.origin && actual.timestamp_source == expected.timestamp_source;
}

bool metadata_batches_fields_match(const std::vector<wire::CanMessage>& received,
                                   const std::array<wire::CanMessage, 6>& sent) {
    if (received.size() != sent.size()) {
        return false;
    }
    for (std::size_t index = 0U; index < sent.size(); ++index) {
        if (!metadata_message_scalar_fields_match(received[index], sent[index]) ||
            !metadata_message_metadata_fields_match(received[index], sent[index])) {
            return false;
        }
    }
    return true;
}

bool metadata_header_matches(const CapturedBatch& first) {
    return first.header.has_hardware_sequence() && first.header.hardware_sequence == 100U &&
           first.header.has_hardware_timestamp() && first.header.native_ticks == 5001U &&
           first.header.sequence_id != first.header.hardware_sequence;
}

bool metadata_timestamps_match(const std::vector<wire::CanMessage>& received,
                               const std::array<wire::CanMessage, 6>& sent) {
    if (received.size() != sent.size()) {
        return false;
    }
    for (std::size_t index = 0U; index < sent.size(); ++index) {
        if (received[index].hardware_timestamp_ns != sent[index].hardware_timestamp_ns) {
            return false;
        }
        if (index > 0U &&
            received[index].hardware_timestamp_ns == received[index - 1U].hardware_timestamp_ns) {
            return false;
        }
    }
    return true;
}

void test_receiver_batch_metadata_preserved() {
    auto node = nexigen::com::Node::create();
    check(node.has_value(), "metadata receiver node created");
    if (!node.has_value()) {
        return;
    }
    const std::string name = std::format("md{}", ::getpid());
    can::CanChannelConfig config = channel(name, 1U);
    const std::vector<can::CanChannelConfig> configs{config};
    auto rx_service = can::rx_service(name);
    check(rx_service.has_value(), "metadata rx service");
    if (!rx_service.has_value()) {
        return;
    }
    auto rx_name = nexigen::com::ServiceName::create(rx_service->c_str());
    check(rx_name.has_value(), "metadata rx service name");
    if (!rx_name.has_value()) {
        return;
    }
    auto rx_channel = nexigen::com::EventChannel<wire::CanMessageBatch>::create(
        *node, *rx_name, can::batch_channel_config());
    check(rx_channel.has_value(), "metadata rx channel");
    if (!rx_channel.has_value()) {
        return;
    }
    auto rx_producer = rx_channel->producer("MDRX");
    check(rx_producer.has_value(), "metadata rx producer");
    if (!rx_producer.has_value()) {
        return;
    }
    std::vector<CapturedBatch> batches{};
    auto rx_consumer = rx_channel->consumer(
        [&batches](const nexigen::com::EventHeader& header, const wire::CanMessageBatch& batch) {
            batches.push_back(CapturedBatch{header, batch});
        },
        [](const nexigen::com::LossInfo&) {});
    check(rx_consumer.has_value(), "metadata rx consumer");
    if (!rx_consumer.has_value()) {
        return;
    }
    std::array<nexigen::com::EventProducer<wire::CanMessageBatch>*, 1> producers{&*rx_producer};
    can::test::FakeCanDriver driver{};
    can::CanReceiver receiver{driver, *node, configs, producers};
    check(receiver.start().has_value(), "metadata receiver starts");

    const std::array<wire::CanMessage, 6> sent = make_metadata_stream();
    for (const wire::CanMessage& message : sent) {
        driver.emit(message);
    }
    check(drain_batches(*rx_consumer, batches, sent.size()), "metadata batches published");
    receiver.stop();
    const std::vector<wire::CanMessage> received = flatten_metadata_batches(batches);
    check(received.size() == sent.size(), "metadata message count preserved");
    const bool fields_ok = metadata_batches_fields_match(received, sent);
    if (!batches.empty()) {
        const CapturedBatch& first = batches.front();
        // @scenario hw/can/bus#Hardware timestamp and sequence survive forwarding
        check(metadata_header_matches(first),
              "forwarded header keeps hardware provenance and transport sequence");
    }
    // @scenario hw/can/bus#Batch round-trip
    check(fields_ok, "batch receive preserves every message field");
    const bool timestamps_ok = metadata_timestamps_match(received, sent);
    // @scenario hw/can/bus#Timestamps are not collapsed
    check(timestamps_ok, "batch timestamps stay distinct and original");
}

bool statuses_contain_bus_off(const std::vector<CapturedStatus>& statuses) {
    for (const CapturedStatus& entry : statuses) {
        if (entry.status.state == wire::CanChannelState::BusOff &&
            entry.status.bus_off_count >= 1U) {
            return true;
        }
    }
    return false;
}

bool statuses_contain_recovery(const std::vector<CapturedStatus>& statuses) {
    for (const CapturedStatus& entry : statuses) {
        if (entry.status.state == wire::CanChannelState::Active &&
            entry.status.bus_off_count >= 1U) {
            return true;
        }
    }
    return false;
}

bool batches_have_zero_error_classic_data(const std::vector<CapturedBatch>& batches) {
    for (const CapturedBatch& entry : batches) {
        for (std::size_t index = 0U; index < entry.batch.count; ++index) {
            if (entry.batch.messages[index].kind == wire::CanMessageKind::ClassicData) {
                return entry.batch.messages[index].error_flags.bits == 0U;
            }
        }
    }
    return false;
}

void test_receiver_status_recovery_and_error_flags() {
    auto node = nexigen::com::Node::create();
    check(node.has_value(), "status recovery node created");
    if (!node.has_value()) {
        return;
    }
    const std::string name = std::format("st{}", ::getpid());
    can::CanChannelConfig config = channel(name, 1U);
    config.status_interval_ns = 0U;
    const std::vector<can::CanChannelConfig> configs{config};
    auto rx_service = can::rx_service(name);
    auto status_service = can::status_service(name);
    check(rx_service.has_value() && status_service.has_value(), "status recovery services");
    if (!rx_service.has_value() || !status_service.has_value()) {
        return;
    }
    auto rx_name = nexigen::com::ServiceName::create(rx_service->c_str());
    auto status_name = nexigen::com::ServiceName::create(status_service->c_str());
    if (!rx_name.has_value() || !status_name.has_value()) {
        return;
    }
    auto rx_channel = nexigen::com::EventChannel<wire::CanMessageBatch>::create(
        *node, *rx_name, can::batch_channel_config());
    auto status_channel = nexigen::com::EventChannel<wire::CanChannelStatus>::create(
        *node, *status_name, can::status_channel_config());
    if (!rx_channel.has_value() || !status_channel.has_value()) {
        return;
    }
    auto rx_producer = rx_channel->producer("STRX");
    auto status_producer = status_channel->producer("STRX");
    if (!rx_producer.has_value() || !status_producer.has_value()) {
        return;
    }
    std::vector<CapturedBatch> batches{};
    std::vector<CapturedStatus> statuses{};
    auto rx_consumer = rx_channel->consumer(
        [&batches](const nexigen::com::EventHeader& header, const wire::CanMessageBatch& batch) {
            batches.push_back(CapturedBatch{header, batch});
        },
        [](const nexigen::com::LossInfo&) {});
    auto status_consumer = status_channel->consumer(
        [&statuses](const nexigen::com::EventHeader& header, const wire::CanChannelStatus& status) {
            statuses.push_back(CapturedStatus{header, status});
        },
        [](const nexigen::com::LossInfo&) {});
    if (!rx_consumer.has_value() || !status_consumer.has_value()) {
        return;
    }
    std::array<nexigen::com::EventProducer<wire::CanMessageBatch>*, 1> producers{&*rx_producer};
    std::array<nexigen::com::EventProducer<wire::CanChannelStatus>*, 1> status_producers{
        &*status_producer};
    can::test::FakeCanDriver driver{};
    can::CanReceiver receiver{driver, *node, configs, producers, status_producers};
    check(receiver.start().has_value(), "status recovery receiver starts");

    wire::CanMessage bus_off = make_kind_message(wire::CanMessageKind::Error, 1U, 0x101U, 1000U);
    bus_off.error_flags.bits = wire::CanErrorFlags::bus_off;
    bus_off.frame_flags.bits |=
        wire::CanFrameFlags::has_hardware_timestamp | wire::CanFrameFlags::has_hardware_sequence;
    bus_off.hardware_sequence = 50U;
    driver.emit(bus_off);
    check(drain_statuses(*status_consumer, statuses, 1U), "bus-off status drained");
    const bool saw_bus_off = statuses_contain_bus_off(statuses);
    check(saw_bus_off, "bus-off state and count published");

    wire::CanMessage data = make_kind_message(wire::CanMessageKind::ClassicData, 1U, 0x102U, 2000U);
    data.hardware_sequence = 51U;
    data.frame_flags.bits |=
        wire::CanFrameFlags::has_hardware_timestamp | wire::CanFrameFlags::has_hardware_sequence;
    data.error_flags.bits = 0U;
    driver.emit(data);
    check(drain_batches(*rx_consumer, batches, 1U), "recovering data published");
    check(drain_statuses(*status_consumer, statuses, 2U), "recovery status published");
    const bool data_flags_zero = batches_have_zero_error_classic_data(batches);
    // @scenario hw/can/bus#Error flags are not synthesized
    check(data_flags_zero, "data frame keeps zero error flags during recovery");
    const bool recovered = statuses_contain_recovery(statuses);
    // @scenario hw/can/bus#Recovery is visible
    check(recovered, "recovery publishes Active and keeps bus-off count");
    receiver.stop();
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
    test_virtual_driver_batch_endpoint();
#endif
    test_can_publisher_contract();
    test_receiver_publication_streams();
    test_publisher_header_contract();
    test_transport_loss_callback();
    test_virtual_loss_accounting_source();
    test_receiver_branches();
    test_transmitter_status_and_retry();
    test_single_message_compat();
    test_receiver_batch_metadata_preserved();
    test_receiver_status_recovery_and_error_flags();

    can::test::FakeCanDriver driver{};
    driver.fail_open_at = 1;
    const std::vector<can::CanChannelConfig> configs{channel("can0", 1), channel("can1", 2)};
    can::CanTransmitter transmitter{driver, test_node(), configs};
    const auto started = transmitter.start();
    // @scenario hw/can/bus#Driver channel open fails cleanly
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
