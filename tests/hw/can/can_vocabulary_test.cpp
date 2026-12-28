// Unit tests for the COM-free nexigen::hw::can vocabulary and message model.
#include <array>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <type_traits>

#include <nlohmann/json.hpp>

#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/wire/can/can_channel_state.hpp>
#include <nexigen/wire/can/can_channel_status.hpp>
#include <nexigen/hw/can/can_driver_capabilities.hpp>
#include <nexigen/wire/can/can_error_flags.hpp>
#include <nexigen/wire/can/can_message.hpp>
#include <nexigen/wire/can/can_frame_flags.hpp>
#include <nexigen/wire/can/can_message.hpp>
#include <nexigen/wire/can/can_message_batch.hpp>
#include <nexigen/wire/can/can_message_kind.hpp>
#include <nexigen/wire/can/can_message_origin.hpp>
#include <nexigen/wire/can/can_timestamp_source.hpp>
#include <nexigen/hw/can/can_monitor_filter.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/hw/can/can_channel_tracker.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/hw/can/can_message_ring.hpp>

#include "fake_can_driver.hpp"

namespace can = nexigen::hw::can;
namespace wire = nexigen::wire::can;
namespace core = nexigen::core;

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

void test_vocabulary() {
    wire::CanMessageKind kind = wire::CanMessageKind::ClassicData;
    check(wire::to_string(kind) == "ClassicData", "kind name");
    check(wire::from_string("FdData", kind) && kind == wire::CanMessageKind::FdData, "kind parse");
    nlohmann::json json = kind;
    wire::CanMessageKind parsed = wire::CanMessageKind::ClassicData;
    wire::from_json(json, parsed);
    check(parsed == kind, "kind json");
    // @scenario hw/can/bus#Message kind formats directly
    check(std::format("{}", kind) == "FdData", "kind format");

    wire::CanChannelState state = wire::CanChannelState::BusOff;
    check(wire::to_string(state) == "BusOff", "state name");
    check(std::format("{}", wire::CanTimestampSource::Simulated) == "Simulated", "source format");
    check(wire::to_string(wire::CanMessageOrigin::LocalTransmit) == "LocalTransmit", "origin name");
}

void test_flags() {
    wire::CanErrorFlags errors{};
    errors.bits = wire::CanErrorFlags::bit_error | wire::CanErrorFlags::crc_error;
    check(errors.any(), "errors any");
    check(errors.to_string() == "bit_error,crc_error", "errors to_string");

    wire::CanFrameFlags flags{};
    flags.bits = wire::CanFrameFlags::bit_rate_switch | wire::CanFrameFlags::has_hardware_timestamp;
    check(flags.to_string() == "brs,hardware_timestamp", "frame flags to_string");
}

void test_message() {
    static_assert(sizeof(wire::CanMessage) == 112U, "CanMessage must stay 112 bytes");
    // @scenario hw/can/bus#Message remains trivially copyable
    static_assert(std::is_trivially_copyable_v<wire::CanMessage>);

    wire::CanMessage message{};
    message.kind = wire::CanMessageKind::ClassicData;
    message.channel_id = 1;
    message.can_id = 0x123;
    message.dlc = 2;
    message.hardware_timestamp_ns = 42;
    message.hardware_sequence = 7;
    message.origin = wire::CanMessageOrigin::ExternalDevice;
    message.data[0] = 0xAA;
    message.data[1] = 0x55;
    check(message.validate().has_value(), "classic message valid");

    nlohmann::json json;
    wire::to_json(json, message);
    wire::CanMessage restored{};
    wire::from_json(json, restored);
    check(restored.kind == message.kind, "message kind json");
    check(restored.hardware_timestamp_ns == 42U, "message timestamp json");
    check(restored.hardware_sequence == 7U, "message sequence json");
    check(restored.data[0] == 0xAAU && restored.data[1] == 0x55U, "message data json");

    wire::CanMessage fd{};
    fd.kind = wire::CanMessageKind::FdData;
    fd.dlc = 64;
    check(fd.validate().has_value(), "fd message valid");
    fd.dlc = 65;
    check(!fd.validate().has_value(), "fd oversize rejected");

    wire::CanMessage remote{};
    remote.kind = wire::CanMessageKind::Remote;
    remote.dlc = 0;
    check(remote.validate().has_value(), "remote valid");
    remote.dlc = 1;
    check(!remote.validate().has_value(), "remote payload rejected");

    wire::CanMessage idle{};
    idle.kind = wire::CanMessageKind::BusIdle;
    idle.idle_duration_ns = 1'000'000'000ULL;
    check(idle.validate().has_value(), "heartbeat valid");
    idle.can_id = 1;
    check(!idle.validate().has_value(), "heartbeat id rejected");
}

void test_config_and_services() {
    can::CanChannelConfig config{};
    config.name = "can0";
    config.channel_id = 1;
    config.driver_channel = "can0";
    config.bit_rate = 500'000;
    check(config.validate().has_value(), "config valid");

    config.name = "CAN0";
    check(!config.validate().has_value(), "uppercase name rejected");
    config.name = "can0";
    config.rx_ring = 0;
    check(!config.validate().has_value(), "zero ring rejected");
    config.rx_ring = 4096;

    auto service = can::rx_service("can0");
    // @scenario hw/can/transport#Services are derived from the channel name
    check(service.has_value() && *service == "nexigen/hw/can/can0/rx", "rx service");
    auto status = can::status_service("bad/name");
    // @scenario hw/can/transport#Invalid names never reach the transport
    check(!status.has_value() && status.error() == core::ErrorCode::InvalidArgument,
          "bad channel service rejected");

    can::CanChannelConfig second = config;
    second.name = "can1";
    second.channel_id = 2;
    const can::CanChannelConfig list[] = {config, second};
    check(can::validate_channels(list).has_value(), "unique channel list");
    const can::CanChannelConfig duplicate[] = {config, config};
    // @scenario hw/can/transport#Two channels cannot share a service
    check(!can::validate_channels(duplicate).has_value(), "duplicate channel rejected");
    const auto duplicate_status = can::validate_channels(duplicate);
    // @scenario hw/can/bus#Duplicate channel name is rejected
    check(!duplicate_status.has_value() &&
              duplicate_status.error() == core::ErrorCode::InvalidArgument,
          "duplicate channel rejection reports InvalidArgument");
    can::CanChannelConfig duplicate_id = second;
    duplicate_id.name = "can2";
    duplicate_id.channel_id = config.channel_id;
    const can::CanChannelConfig duplicate_ids[] = {config, duplicate_id};
    check(!can::validate_channels(duplicate_ids).has_value(), "duplicate channel id rejected");
    can::CanChannelConfig invalid_member = config;
    invalid_member.bit_rate = 0U;
    const can::CanChannelConfig invalid_list[] = {invalid_member};
    check(!can::validate_channels(invalid_list).has_value(), "invalid member rejected");

    std::array<can::CanChannelConfig, 17> many{};
    for (std::size_t i = 0; i < many.size(); ++i) {
        many[i] = config;
        many[i].name = "ch" + std::to_string(i);
        many[i].channel_id = static_cast<std::uint16_t>(i + 1U);
    }
    check(!can::validate_channels(many).has_value(), "seventeen channels rejected");
}

void test_channel_config_contract() {
    can::CanChannelConfig config{};
    config.name = "can0";
    config.channel_id = 3;
    config.driver_channel = "vcan0";
    config.bit_rate = 500'000;
    config.fd_enabled = true;
    config.rx_ring = 2048;
    config.tx_queue = 512;
    config.drop_oldest = true;
    config.heartbeat_interval_ns = 123U;
    config.status_interval_ns = 456U;
    check(config.to_string().find("CanChannelConfig") != std::string::npos, "config to_string");
    check(std::format("{}", config) == config.to_string(), "config formatter");
    nlohmann::json encoded;
    can::to_json(encoded, config);
    can::CanChannelConfig restored{};
    can::from_json(encoded, restored);
    check(restored.name == "can0" && restored.channel_id == 3U, "config json header");
    check(restored.driver_channel == "vcan0" && restored.bit_rate == 500'000U,
          "config json driver");
    check(restored.fd_enabled && restored.drop_oldest, "config json flags");
    check(restored.rx_ring == 2048U && restored.tx_queue == 512U, "config json capacities");
    check(restored.heartbeat_interval_ns == 123U && restored.status_interval_ns == 456U,
          "config json intervals");
    can::CanChannelConfig kept = config;
    can::from_json(nlohmann::json::array(), kept);
    check(kept.to_string() == config.to_string(), "config json non-object ignored");
    can::from_json(nlohmann::json{{"name", 5}, {"bit_rate", "fast"}, {"fd", "yes"}}, kept);
    check(kept.name == "can0" && kept.bit_rate == 500'000U && kept.fd_enabled,
          "config json mistyped fields ignored");

    config.name.clear();
    check(config.validate().error() == core::ErrorCode::InvalidArgument, "empty name rejected");
    config.name = "can0";
    config.driver_channel.clear();
    check(!config.validate().has_value(), "empty driver channel rejected");
    config.driver_channel = "vcan0";
    config.bit_rate = 0;
    check(!config.validate().has_value(), "zero bit rate rejected");
    config.bit_rate = 500'000;
    config.tx_queue = 0;
    check(!config.validate().has_value(), "zero tx queue rejected");
    config.rx_ring = (1U << 20U) + 1U;
    config.tx_queue = 1024;
    check(!config.validate().has_value(), "rx ring over bound rejected");
    config.rx_ring = 4096;
    config.tx_queue = (1U << 20U) + 1U;
    check(!config.validate().has_value(), "tx queue over bound rejected");
    config.rx_ring = 1U << 20U;
    config.tx_queue = 1U << 20U;
    check(config.validate().has_value(), "max capacities accepted");
}

void test_service_names() {
    auto rx = can::rx_service("can0");
    auto tx = can::tx_service("can0");
    auto status = can::status_service("can0");
    auto vbus_rx = can::vbus_rx_service("can0");
    auto vbus_tx = can::vbus_tx_service("can0");
    check(rx.has_value() && *rx == "nexigen/hw/can/can0/rx", "rx service");
    check(tx.has_value() && *tx == "nexigen/hw/can/can0/tx", "tx service");
    // @scenario hw/can/transport#Status is bound to the channel
    check(status.has_value() && *status == "nexigen/hw/can/can0/status", "status service");
    check(vbus_rx.has_value() && *vbus_rx == "nexigen/hw/can/can0/vbus/rx", "vbus rx service");
    check(vbus_tx.has_value() && *vbus_tx == "nexigen/hw/can/can0/vbus/tx", "vbus tx service");
    auto empty_rx = can::rx_service("");
    check(!empty_rx.has_value() && empty_rx.error() == core::ErrorCode::InvalidArgument,
          "empty rx service rejected");
    check(!can::tx_service("CAN").has_value(), "uppercase tx service rejected");
    check(!can::vbus_rx_service("bad/name").has_value(), "invalid vbus rx service rejected");
    check(!can::vbus_tx_service("bad/name").has_value(), "invalid vbus tx service rejected");
}

void test_driver_capabilities() {
    can::CanDriverCapabilities caps{};
    caps.supports_fd = true;
    caps.supports_remote = true;
    caps.hardware_timestamps = true;
    caps.hardware_sequence = true;
    caps.error_frames = true;
    caps.overload_frames = true;
    caps.heartbeats = true;
    caps.batch_submission = true;
    caps.max_channels = 16;
    nlohmann::json encoded;
    can::to_json(encoded, caps);
    can::CanDriverCapabilities parsed{};
    can::from_json(encoded, parsed);
    check(parsed.supports_fd && parsed.supports_remote && parsed.hardware_timestamps,
          "capabilities json feature flags");
    check(parsed.hardware_sequence && parsed.error_frames && parsed.overload_frames,
          "capabilities json diagnostic flags");
    check(parsed.heartbeats && parsed.batch_submission && parsed.max_channels == 16U,
          "capabilities json max channels");
    check(caps.to_string().find("max_channels=16") != std::string::npos, "capabilities to_string");
    can::CanDriverCapabilities kept = caps;
    can::from_json(nlohmann::json::array(), kept);
    check(kept.max_channels == 16U, "capabilities non-object ignored");
    can::from_json(nlohmann::json{{"max_channels", "many"}, {"supports_fd", 1}}, kept);
    check(kept.max_channels == 16U && kept.supports_fd, "capabilities mistyped fields ignored");
}

class DefaultBatchDriver final : public can::CanDriver {
public:
    core::Status submit_status{};
    int submits{0};
    [[nodiscard]] core::Result<can::CanDriverCapabilities> capabilities() noexcept override {
        return can::CanDriverCapabilities{};
    }
    [[nodiscard]] core::Status open_channel(const can::CanChannelConfig&,
                                            can::ICanMessageSink&) noexcept override {
        return {};
    }
    [[nodiscard]] core::Status submit(std::string_view, const wire::CanMessage&) noexcept override {
        ++submits;
        return submit_status;
    }
    [[nodiscard]] core::Status close_channel(std::string_view) noexcept override { return {}; }
};

void test_default_batch_fallback() {
    DefaultBatchDriver driver{};
    wire::CanMessageBatch batch{};
    batch.channel_id = 1U;
    batch.count = 2U;
    batch.messages[0].kind = wire::CanMessageKind::ClassicData;
    batch.messages[0].channel_id = 1U;
    batch.messages[1].kind = wire::CanMessageKind::ClassicData;
    batch.messages[1].channel_id = 1U;
    // @scenario hw/can/bus#Batch submission falls back
    check(driver.submit_batch("can0", batch).has_value(), "default batch submits members");
    check(driver.submits == 2, "default batch counts each member");
    wire::CanMessageBatch invalid{};
    invalid.channel_id = 1U;
    const auto rejected = driver.submit_batch("can0", invalid);
    check(!rejected.has_value() && rejected.error() == core::ErrorCode::InvalidArgument,
          "default batch rejects invalid packet");
    check(driver.submits == 2, "invalid batch stops before submit");
    driver.submit_status = std::unexpected(core::ErrorCode::BufferFull);
    const auto failed = driver.submit_batch("can0", batch);
    check(!failed.has_value() && failed.error() == core::ErrorCode::BufferFull,
          "default batch propagates first failure");
    check(driver.submits == 3, "default batch stops on first failure");
}

void test_status() {
    wire::CanChannelStatus status{};
    status.state = wire::CanChannelState::BusOff;
    status.bus_off_count = 2;
    status.rx_count = 10;
    status.last_error_flags.bits = wire::CanErrorFlags::bus_off;
    nlohmann::json json;
    wire::to_json(json, status);
    wire::CanChannelStatus restored{};
    wire::from_json(json, restored);
    check(restored.state == wire::CanChannelState::BusOff, "status state json");
    check(restored.bus_off_count == 2U, "status counter json");

    can::CanChannelTracker tracker{};
    wire::CanMessage first{};
    first.kind = wire::CanMessageKind::ClassicData;
    first.frame_flags.bits = wire::CanFrameFlags::has_hardware_sequence;
    first.hardware_sequence = 1;
    tracker.observe(first);
    first.hardware_sequence = 3;
    tracker.observe(first);
    check(tracker.status().rx_count == 2U, "tracker rx count");
    check(tracker.status().sequence_gap_count == 1U, "tracker gap");
    wire::CanMessage heartbeat{};
    heartbeat.kind = wire::CanMessageKind::BusIdle;
    heartbeat.idle_duration_ns = 5000U;
    heartbeat.frame_flags.bits = wire::CanFrameFlags::has_hardware_sequence;
    heartbeat.hardware_sequence = 4U;
    tracker.observe(heartbeat);
    check(tracker.status().rx_count == 2U && tracker.status().error_frame_count == 0U,
          "heartbeat excluded from received messages");
    wire::CanMessage error{};
    error.kind = wire::CanMessageKind::Error;
    error.error_flags.bits = wire::CanErrorFlags::bus_off;
    tracker.observe(error);
    check(tracker.status().error_frame_count == 1U && tracker.status().rx_count == 2U,
          "error counted separately from data");
    wire::CanChannelStatus counters = tracker.status();
    counters.dropped_count = 1U;
    // @scenario hw/can/bus#Counters accumulate
    check(counters.rx_count == 2U && counters.error_frame_count == 1U &&
              counters.sequence_gap_count == 1U && counters.dropped_count == 1U,
          "status distinguishes rx, error, gap and dropped counters");
    check(tracker.status().state == wire::CanChannelState::BusOff, "tracker bus-off");
    check(tracker.status().bus_off_count == 1U, "tracker bus-off count");
    error.error_flags.bits = wire::CanErrorFlags::error_warning;
    tracker.observe(error);
    check(tracker.status().state == wire::CanChannelState::Warning, "tracker warning");
    error.error_flags.bits = wire::CanErrorFlags::error_passive;
    tracker.observe(error);
    check(tracker.status().state == wire::CanChannelState::ErrorPassive, "tracker passive");
    error.error_flags.bits = 0;
    tracker.observe(error);
    check(tracker.status().state == wire::CanChannelState::Active, "tracker recovery");
    static_cast<void>(tracker.consume_state_changed());
    tracker.set_state(wire::CanChannelState::Active);
    check(!tracker.consume_state_changed(), "tracker same state is not a change");
    tracker.set_state(wire::CanChannelState::Warning);
    check(tracker.consume_state_changed(), "tracker state change latched");
    error.error_flags.bits = 1U; // Unknown error bit maps back to Active.
    tracker.observe(error);
    check(tracker.status().state == wire::CanChannelState::Active, "tracker unknown flag active");
}

class RecordingSink final : public can::ICanMessageSink {
public:
    wire::CanMessage last{};
    int count{0};
    void on_message(const wire::CanMessage& message) noexcept override {
        last = message;
        ++count;
    }
};

void test_monitor_filter() {
    wire::CanMessage message{};
    message.channel_id = 1;
    message.can_id = 0x123;
    message.kind = wire::CanMessageKind::ClassicData;
    message.origin = wire::CanMessageOrigin::ExternalDevice;
    can::CanMonitorFilter filter{};
    check(can::matches(filter, message, "can0"), "filter default");
    filter.channel = "can1";
    check(!can::matches(filter, message, "can0"), "filter channel");
    filter.channel.clear();
    filter.has_id = true;
    filter.id = 0x123;
    check(can::matches(filter, message, "can0"), "filter id match");
    filter.id = 0x124;
    check(!can::matches(filter, message, "can0"), "filter id miss");
    filter.has_id = false;
    filter.has_kind = true;
    filter.kind = wire::CanMessageKind::Error;
    check(!can::matches(filter, message, "can0"), "filter kind");
    filter.has_kind = false;
    filter.has_origin = true;
    filter.origin = wire::CanMessageOrigin::ExternalDevice;
    check(can::matches(filter, message, "can0"), "filter origin match");
    filter.origin = wire::CanMessageOrigin::LocalTransmit;
    check(!can::matches(filter, message, "can0"), "filter origin miss");
    filter.has_origin = false;
    filter.errors_only = true;
    check(!can::matches(filter, message, "can0"), "filter errors only");
    message.kind = wire::CanMessageKind::Error;
    check(can::matches(filter, message, "can0"), "filter errors only match");
}

void test_ring() {
    nexigen::hw::can::detail::CanMessageRing<4> ring{};
    wire::CanMessage message{};
    message.can_id = 1;
    check(ring.try_push(message), "ring push");
    message.can_id = 2;
    check(ring.try_push(message), "ring push 2");
    wire::CanMessage out{};
    check(ring.try_pop(out) && out.can_id == 1, "ring pop fifo");
    check(ring.try_pop(out) && out.can_id == 2, "ring pop 2");
    check(!ring.try_pop(out), "ring empty");
    for (int i = 0; i < 3; ++i) {
        check(ring.try_push(message), "ring fill");
    }
    check(!ring.try_push(message), "ring full");
}

void test_batch_ring() {
    nexigen::hw::can::detail::CanBatchRing<4> ring{};
    wire::CanMessageBatch packet{};
    packet.channel_id = 1U;
    packet.count = 1U;
    packet.messages[0].channel_id = 1U;
    packet.messages[0].can_id = 1U;
    check(ring.try_push(packet), "batch ring push");
    packet.messages[0].can_id = 2U;
    check(ring.try_push(packet), "batch ring push 2");
    wire::CanMessageBatch out{};
    check(ring.try_pop(out) && out.messages[0].can_id == 1U, "batch ring pop fifo");
    check(ring.try_pop(out) && out.messages[0].can_id == 2U, "batch ring pop 2");
    check(!ring.try_pop(out), "batch ring empty");
    for (int i = 0; i < 3; ++i) {
        check(ring.try_push(packet), "batch ring fill");
    }
    check(!ring.try_push(packet), "batch ring full");
}

void test_batch() {
    wire::CanMessageBatch batch{};
    batch.channel_id = 1U;
    batch.first_sequence = 100U;
    batch.count = 2U;
    batch.messages[0].kind = wire::CanMessageKind::ClassicData;
    batch.messages[0].channel_id = 1U;
    batch.messages[0].dlc = 2U;
    batch.messages[0].hardware_timestamp_ns = 1000U;
    batch.messages[1].kind = wire::CanMessageKind::Remote;
    batch.messages[1].channel_id = 1U;
    batch.messages[1].dlc = 0U;
    batch.messages[1].hardware_timestamp_ns = 2000U;
    check(batch.validate().has_value(), "batch validates");
    check(std::format("{}", batch).find("count=2") != std::string::npos, "batch formats");

    nlohmann::json json = batch;
    wire::CanMessageBatch parsed{};
    wire::from_json(json, parsed);
    check(parsed.count == 2U && parsed.first_sequence == 100U, "batch json header");
    check(parsed.messages[0].hardware_timestamp_ns == 1000U, "batch json timestamp");
    check(parsed.messages[1].kind == wire::CanMessageKind::Remote, "batch json kind");

    can::CanDriverCapabilities caps{};
    caps.batch_submission = true;
    nlohmann::json caps_json = caps;
    can::CanDriverCapabilities caps_parsed{};
    can::from_json(caps_json, caps_parsed);
    check(caps_parsed.batch_submission, "batch capability json");
    check(std::format("{}", caps).find("batch=true") != std::string::npos,
          "batch capability format");

    wire::CanMessageBatch invalid{};
    check(!invalid.validate().has_value(), "empty batch rejected");
    invalid.count = wire::CanMessageBatch::max_messages + 1U;
    check(!invalid.validate().has_value(), "oversized batch rejected");
    invalid.count = 1U;
    invalid.channel_id = 2U;
    invalid.messages[0].channel_id = 1U;
    check(!invalid.validate().has_value(), "batch channel mismatch rejected");
    invalid.channel_id = 1U;
    invalid.messages[0].channel_id = 1U;
    invalid.first_sequence = UINT64_MAX;
    check(!invalid.validate().has_value(), "batch sequence overflow rejected");
    nlohmann::json oversized_json = json;
    oversized_json["count"] = 101U;
    wire::CanMessageBatch unchanged = batch;
    wire::from_json(oversized_json, unchanged);
    check(unchanged.count == batch.count, "oversized batch json rejected");

    can::test::FakeCanDriver driver{};
    driver.caps.supports_remote = true;
    can::CanChannelConfig config{};
    config.name = "can0";
    config.channel_id = 1U;
    config.driver_channel = "can0";
    config.bit_rate = 500'000U;
    RecordingSink sink{};
    check(driver.open_channel(config, sink).has_value(), "batch driver open");
    check(driver.submit_batch("can0", batch).has_value(), "batch fallback submits");
    check(driver.submitted.size() == 2U, "batch fallback count");
    check(driver.submitted[0].hardware_timestamp_ns == 1000U, "batch fallback timestamp");
}

void test_driver_contract() {
    can::test::FakeCanDriver driver{};
    driver.caps.supports_fd = false;
    driver.caps.supports_remote = false;
    driver.caps.hardware_timestamps = true;
    driver.caps.hardware_sequence = true;
    driver.caps.error_frames = true;
    driver.caps.heartbeats = true;

    auto capabilities = driver.capabilities();
    check(capabilities.has_value() && capabilities->hardware_timestamps, "driver capabilities");

    can::CanChannelConfig config{};
    config.name = "can0";
    config.channel_id = 1;
    config.driver_channel = "can0";
    config.bit_rate = 500'000;
    RecordingSink sink{};
    check(driver.open_channel(config, sink).has_value(), "driver open");
    check(driver.submit("can1", wire::CanMessage{}).error() == core::ErrorCode::NotFound,
          "unknown channel");

    wire::CanMessage fd{};
    fd.kind = wire::CanMessageKind::FdData;
    fd.dlc = 64;
    check(driver.submit("can0", fd).error() == core::ErrorCode::UnsupportedFormat, "fd gated");

    wire::CanMessage remote{};
    remote.kind = wire::CanMessageKind::Remote;
    check(driver.submit("can0", remote).error() == core::ErrorCode::UnsupportedFormat,
          "remote gated");
    // @scenario hw/can/bus#Capabilities gate unsupported frames
    check(driver.submitted.empty(), "unsupported frames are not delivered");

    wire::CanMessage data{};
    data.kind = wire::CanMessageKind::ClassicData;
    data.hardware_timestamp_ns = 123;
    data.hardware_sequence = 9;
    data.error_flags.bits = wire::CanErrorFlags::crc_error;
    data.origin = wire::CanMessageOrigin::ExternalDevice;
    check(driver.submit("can0", data).has_value(), "classic submit");
    check(driver.submitted.size() == 1U, "submit recorded");

    driver.emit(data);
    check(sink.count == 1 && sink.last.hardware_timestamp_ns == 123U,
          "driver sink preserves timestamp");
    check(sink.last.hardware_sequence == 9U, "driver sink preserves sequence");
    check(sink.last.error_flags.bits == wire::CanErrorFlags::crc_error,
          "driver sink preserves errors");
    data.kind = wire::CanMessageKind::BusIdle;
    data.dlc = 0;
    data.hardware_timestamp_ns = 77;
    data.idle_duration_ns = 5000;
    driver.emit(data);
    check(sink.last.kind == wire::CanMessageKind::BusIdle && sink.last.idle_duration_ns == 5000U,
          "driver sink preserves heartbeat");

    check(driver.close_channel("can0").has_value(), "driver close");
    check(!driver.close_channel("can0").has_value(), "driver close twice");
}

wire::CanMessage make_classic_shape_message() {
    wire::CanMessage classic{};
    classic.kind = wire::CanMessageKind::ClassicData;
    classic.channel_id = 1U;
    classic.can_id = 0x123U;
    classic.dlc = 8U;
    for (std::size_t index = 0U; index < 8U; ++index) {
        classic.data[index] = static_cast<std::uint8_t>(0x10U + index);
    }
    classic.hardware_timestamp_ns = 111U;
    classic.hardware_sequence = 7U;
    classic.origin = wire::CanMessageOrigin::ExternalDevice;
    classic.timestamp_source = wire::CanTimestampSource::Hardware;
    return classic;
}

wire::CanMessage make_fd_shape_message() {
    wire::CanMessage fd{};
    fd.kind = wire::CanMessageKind::FdData;
    fd.channel_id = 1U;
    fd.can_id = 0x456U;
    fd.dlc = 64U;
    fd.frame_flags.bits = wire::CanFrameFlags::bit_rate_switch;
    fd.hardware_timestamp_ns = 222U;
    fd.hardware_sequence = 8U;
    for (std::size_t index = 0U; index < 64U; ++index) {
        fd.data[index] = static_cast<std::uint8_t>(index ^ 0xA5U);
    }
    return fd;
}

wire::CanMessage make_remote_shape_message() {
    wire::CanMessage remote{};
    remote.kind = wire::CanMessageKind::Remote;
    remote.channel_id = 1U;
    remote.can_id = 0x321U;
    remote.dlc = 0U;
    remote.hardware_timestamp_ns = 333U;
    remote.hardware_sequence = 9U;
    return remote;
}

wire::CanMessage make_error_shape_message() {
    wire::CanMessage error{};
    error.kind = wire::CanMessageKind::Error;
    error.channel_id = 1U;
    error.can_id = 0x111U;
    error.dlc = 0U;
    error.error_flags.bits = wire::CanErrorFlags::bit_error;
    error.hardware_timestamp_ns = 444U;
    error.hardware_sequence = 10U;
    return error;
}

wire::CanMessage make_overload_shape_message() {
    wire::CanMessage overload{};
    overload.kind = wire::CanMessageKind::Overload;
    overload.channel_id = 1U;
    overload.can_id = 0x112U;
    overload.dlc = 0U;
    overload.hardware_timestamp_ns = 555U;
    overload.hardware_sequence = 11U;
    return overload;
}

bool classic_shape_matches(const wire::CanMessage& actual, const wire::CanMessage& expected) {
    if (actual.kind != wire::CanMessageKind::ClassicData || actual.channel_id != 1U ||
        actual.can_id != 0x123U || actual.dlc != 8U || actual.hardware_timestamp_ns != 111U ||
        actual.hardware_sequence != 7U || actual.error_flags.bits != 0U) {
        return false;
    }
    return actual.data == expected.data;
}

bool fd_shape_matches(const wire::CanMessage& actual, const wire::CanMessage& expected) {
    if (actual.kind != wire::CanMessageKind::FdData || actual.channel_id != 1U ||
        actual.can_id != 0x456U || actual.dlc != 64U ||
        !actual.frame_flags.has(wire::CanFrameFlags::bit_rate_switch) ||
        actual.hardware_timestamp_ns != 222U || actual.hardware_sequence != 8U) {
        return false;
    }
    return actual.data == expected.data;
}

bool remote_shape_matches(const wire::CanMessage& actual) {
    const std::array<std::uint8_t, wire::CanMessage::max_payload> empty{};
    return actual.kind == wire::CanMessageKind::Remote && actual.can_id == 0x321U &&
           actual.dlc == 0U && actual.data == empty;
}

bool error_and_overload_shapes_match(const wire::CanMessage& error,
                                     const wire::CanMessage& overload) {
    const std::array<std::uint8_t, wire::CanMessage::max_payload> empty{};
    return error.kind == wire::CanMessageKind::Error && error.dlc == 0U && error.data == empty &&
           overload.kind == wire::CanMessageKind::Overload && overload.dlc == 0U &&
           overload.data == empty;
}

void test_bus_message_shapes() {
    can::test::FakeCanDriver driver{};
    driver.caps.supports_fd = true;
    driver.caps.supports_remote = true;
    can::CanChannelConfig config{};
    config.name = "can0";
    config.channel_id = 1U;
    config.driver_channel = "can0";
    config.bit_rate = 500'000U;
    RecordingSink sink{};
    check(driver.open_channel(config, sink).has_value(), "message shape driver open");

    const wire::CanMessage classic = make_classic_shape_message();
    check(classic.validate().has_value(), "classic 8-byte valid");
    driver.emit(classic);
    // @scenario hw/can/bus#Classic data frame is represented
    check(classic_shape_matches(sink.last, classic), "classic data frame fields preserved");

    const wire::CanMessage fd = make_fd_shape_message();
    check(fd.validate().has_value(), "fd 64-byte valid");
    driver.emit(fd);
    // @scenario hw/can/bus#CAN FD data frame is represented
    check(fd_shape_matches(sink.last, fd), "fd data frame fields preserved");

    const wire::CanMessage remote = make_remote_shape_message();
    check(remote.validate().has_value(), "remote valid");
    driver.emit(remote);
    // @scenario hw/can/bus#Remote frame is explicit
    check(remote_shape_matches(sink.last), "remote frame carries kind, id and no payload");

    const wire::CanMessage error = make_error_shape_message();
    const wire::CanMessage overload = make_overload_shape_message();
    check(error.validate().has_value() && overload.validate().has_value(),
          "error and overload valid");
    driver.emit(error);
    const wire::CanMessage emitted_error = sink.last;
    driver.emit(overload);
    const wire::CanMessage emitted_overload = sink.last;
    // @scenario hw/can/bus#Error and overload frames are explicit
    check(error_and_overload_shapes_match(emitted_error, emitted_overload),
          "error and overload frames carry kind and no payload");

    wire::CanMessage oversized{};
    oversized.kind = wire::CanMessageKind::ClassicData;
    oversized.can_id = 0x10U;
    oversized.dlc = 9U;
    const auto oversized_status = oversized.validate();
    // @scenario hw/can/bus#Oversized classic payload is rejected
    check(!oversized_status.has_value() &&
              oversized_status.error() == core::ErrorCode::InvalidArgument,
          "classic payload above 8 is InvalidArgument");

    wire::CanMessage fd_remote{};
    fd_remote.kind = wire::CanMessageKind::Remote;
    fd_remote.can_id = 0x55U;
    fd_remote.dlc = 0U;
    fd_remote.frame_flags.bits = wire::CanFrameFlags::bit_rate_switch;
    const auto fd_remote_status = fd_remote.validate();
    // @scenario hw/can/bus#CAN FD remote is rejected
    check(!fd_remote_status.has_value() &&
              fd_remote_status.error() == core::ErrorCode::InvalidArgument,
          "remote with FD bit_rate_switch is InvalidArgument");
}

void test_timestamp_sources_visible() {
    can::test::FakeCanDriver driver{};
    can::CanChannelConfig config{};
    config.name = "can0";
    config.channel_id = 1U;
    config.driver_channel = "can0";
    config.bit_rate = 500'000U;
    RecordingSink sink{};
    check(driver.open_channel(config, sink).has_value(), "timestamp source driver open");
    const wire::CanTimestampSource sources[] = {wire::CanTimestampSource::Hardware,
                                                wire::CanTimestampSource::DriverFallback,
                                                wire::CanTimestampSource::Simulated};
    bool ok = true;
    for (const wire::CanTimestampSource source : sources) {
        wire::CanMessage message{};
        message.kind = wire::CanMessageKind::ClassicData;
        message.channel_id = 1U;
        message.can_id = 0x100U;
        message.dlc = 1U;
        message.hardware_timestamp_ns = 42U;
        message.timestamp_source = source;
        driver.emit(message);
        ok = ok && sink.last.timestamp_source == source && sink.last.hardware_timestamp_ns == 42U;
    }
    // @scenario hw/can/bus#Timestamp source is visible
    check(ok, "timestamp source is preserved for every source");
}

void test_batch_submission_nonblocking() {
    can::test::FakeCanDriver driver{};
    driver.caps.batch_submission = true;
    can::CanChannelConfig config{};
    config.name = "can0";
    config.channel_id = 1U;
    config.driver_channel = "can0";
    config.bit_rate = 500'000U;
    RecordingSink sink{};
    check(driver.open_channel(config, sink).has_value(), "busy batch driver open");
    wire::CanMessageBatch batch{};
    batch.channel_id = 1U;
    batch.count = 2U;
    for (std::size_t index = 0U; index < batch.count; ++index) {
        batch.messages[index].kind = wire::CanMessageKind::ClassicData;
        batch.messages[index].channel_id = 1U;
        batch.messages[index].can_id = static_cast<std::uint32_t>(0x10U + index);
        batch.messages[index].dlc = 1U;
    }
    driver.fail_submits = 1;
    const auto result = driver.submit_batch("can0", batch);
    // @scenario hw/can/bus#Batch submission is non-blocking
    check(!result.has_value() && result.error() == core::ErrorCode::BufferFull &&
              driver.batches.empty() && driver.submitted.empty(),
          "busy batch driver returns BufferFull without delivery");
}

void test_driver_contract_is_os_neutral() {
    const std::filesystem::path root =
        std::filesystem::absolute(__FILE__).parent_path().parent_path().parent_path().parent_path();
    const char* forbidden[] = {"<linux/", "<sys/",        "<net/",   "<unistd.h>",
                               "CAN_RAW", "sockaddr_can", "socket(", "ioctl("};
    bool scanned = false;
    bool ok = true;
    for (const char* directory : {"include/nexigen/hw/can", "include/nexigen/wire/can"}) {
        const std::filesystem::path base = root / directory;
        if (!std::filesystem::exists(base)) {
            ok = false;
            continue;
        }
        for (const auto& entry : std::filesystem::recursive_directory_iterator(base)) {
            if (!entry.is_regular_file() || entry.path().extension().string() != ".hpp") {
                continue;
            }
            scanned = true;
            std::ifstream file(entry.path(), std::ios::binary);
            const std::string text((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
            for (const char* token : forbidden) {
                if (text.find(token) != std::string::npos) {
                    ok = false;
                }
            }
        }
    }
    // @scenario hw/can/bus#The contract names no operating-system API
    check(scanned && ok, "CAN public contract headers name no OS API");
}

void test_kind_roundtrip_all() {
    struct KindCase {
        wire::CanMessageKind value;
        const char* name;
    };
    const KindCase cases[] = {{wire::CanMessageKind::ClassicData, "ClassicData"},
                              {wire::CanMessageKind::FdData, "FdData"},
                              {wire::CanMessageKind::Remote, "Remote"},
                              {wire::CanMessageKind::Error, "Error"},
                              {wire::CanMessageKind::Overload, "Overload"},
                              {wire::CanMessageKind::BusIdle, "BusIdle"}};
    bool ok = true;
    for (const KindCase& entry : cases) {
        wire::CanMessageKind parsed = wire::CanMessageKind::ClassicData;
        const std::string_view text = wire::to_string(entry.value);
        nlohmann::json encoded;
        wire::to_json(encoded, entry.value);
        wire::CanMessageKind restored = wire::CanMessageKind::ClassicData;
        wire::from_json(encoded, restored);
        ok = ok && text == entry.name && wire::from_string(entry.name, parsed) &&
             parsed == entry.value && encoded == entry.name && restored == entry.value;
    }
    // @scenario hw/can/bus#Message kind round-trips
    check(ok, "every message kind round-trips through text and JSON");
}

wire::CanMessage make_roundtrip_message() {
    wire::CanMessage message{};
    message.kind = wire::CanMessageKind::FdData;
    message.channel_id = 9U;
    message.can_id = 0x1ABCDEFU;
    message.extended = true;
    message.dlc = 13U;
    for (std::size_t index = 0U; index < message.dlc; ++index) {
        message.data[index] = static_cast<std::uint8_t>(index + 1U);
    }
    message.hardware_timestamp_ns = 987654321ULL;
    message.hardware_sequence = 4242U;
    message.idle_duration_ns = 777U;
    message.timestamp_source = wire::CanTimestampSource::DriverFallback;
    message.origin = wire::CanMessageOrigin::ExternalDevice;
    message.error_flags.bits = wire::CanErrorFlags::bit_error | wire::CanErrorFlags::crc_error;
    message.frame_flags.bits =
        wire::CanFrameFlags::bit_rate_switch | wire::CanFrameFlags::error_state_indicator |
        wire::CanFrameFlags::has_hardware_timestamp | wire::CanFrameFlags::has_hardware_sequence;
    return message;
}

wire::CanChannelStatus make_roundtrip_status() {
    wire::CanChannelStatus status{};
    status.state = wire::CanChannelState::BusOff;
    status.tx_error_counter = 11U;
    status.rx_error_counter = 12U;
    status.bus_off_count = 13U;
    status.error_frame_count = 14U;
    status.rx_count = 15U;
    status.tx_count = 16U;
    status.dropped_count = 17U;
    status.sequence_gap_count = 18U;
    status.last_error_flags.bits = wire::CanErrorFlags::bit_error | wire::CanErrorFlags::bus_off;
    status.timestamp_ns = 123456789ULL;
    return status;
}

bool message_scalar_fields_match(const wire::CanMessage& restored,
                                 const wire::CanMessage& original) {
    if (restored.kind != wire::CanMessageKind::FdData || restored.channel_id != 9U ||
        restored.can_id != 0x1ABCDEFU || !restored.extended || restored.dlc != 13U ||
        restored.hardware_timestamp_ns != 987654321ULL || restored.hardware_sequence != 4242U ||
        restored.idle_duration_ns != 777U) {
        return false;
    }
    return restored.timestamp_source == original.timestamp_source;
}

bool message_metadata_fields_match(const wire::CanMessage& restored,
                                   const wire::CanMessage& original) {
    return restored.origin == original.origin &&
           restored.error_flags.bits == original.error_flags.bits &&
           restored.frame_flags.bits == original.frame_flags.bits && restored.data == original.data;
}

bool status_counter_fields_match(const wire::CanChannelStatus& restored,
                                 const wire::CanChannelStatus& original) {
    return restored.state == wire::CanChannelState::BusOff &&
           restored.tx_error_counter == original.tx_error_counter &&
           restored.rx_error_counter == original.rx_error_counter &&
           restored.bus_off_count == original.bus_off_count &&
           restored.error_frame_count == original.error_frame_count &&
           restored.rx_count == original.rx_count;
}

bool status_detail_fields_match(const wire::CanChannelStatus& restored,
                                const wire::CanChannelStatus& original) {
    return restored.tx_count == original.tx_count &&
           restored.dropped_count == original.dropped_count &&
           restored.sequence_gap_count == original.sequence_gap_count &&
           restored.last_error_flags.bits == original.last_error_flags.bits &&
           restored.timestamp_ns == original.timestamp_ns;
}

void test_message_status_json_roundtrip() {
    const wire::CanMessage message = make_roundtrip_message();
    nlohmann::json message_json;
    wire::to_json(message_json, message);
    wire::CanMessage restored{};
    wire::from_json(message_json, restored);
    const bool message_ok = message_scalar_fields_match(restored, message) &&
                            message_metadata_fields_match(restored, message);

    const wire::CanChannelStatus status = make_roundtrip_status();
    nlohmann::json status_json;
    wire::to_json(status_json, status);
    wire::CanChannelStatus restored_status{};
    wire::from_json(status_json, restored_status);
    const bool status_ok = status_counter_fields_match(restored_status, status) &&
                           status_detail_fields_match(restored_status, status);
    // @scenario hw/can/bus#Message and status round-trip through JSON
    check(message_ok && status_ok, "message and status JSON round-trip all fields");
}

void test_hostile_json_does_not_throw() {
    bool ok = true;
    wire::CanMessageKind kind = wire::CanMessageKind::FdData;
    for (const nlohmann::json& hostile :
         {nlohmann::json::array(), nlohmann::json(5), nlohmann::json("NoSuchKind")}) {
        wire::from_json(hostile, kind);
        ok = ok && kind == wire::CanMessageKind::FdData;
    }
    wire::CanMessage message{};
    message.kind = wire::CanMessageKind::ClassicData;
    message.can_id = 0x123U;
    message.dlc = 2U;
    message.data[0] = 0xAAU;
    message.hardware_timestamp_ns = 42U;
    const std::string before = wire::to_string(message);
    const auto data_before = message.data;
    wire::from_json(nlohmann::json::array(), message);
    wire::from_json(nlohmann::json{{"can_id", "bad"}, {"dlc", true}, {"kind", "NoSuchKind"}},
                    message);
    ok = ok && wire::to_string(message) == before && message.data == data_before &&
         message.kind == wire::CanMessageKind::ClassicData && message.can_id == 0x123U &&
         message.dlc == 2U;
    wire::CanChannelStatus status{};
    status.state = wire::CanChannelState::Warning;
    status.rx_count = 9U;
    status.timestamp_ns = 55U;
    const std::string status_before = wire::to_string(status);
    wire::from_json(nlohmann::json(3), status);
    wire::from_json(nlohmann::json{{"state", "Bogus"}, {"rx_count", "many"}}, status);
    ok = ok && wire::to_string(status) == status_before &&
         status.state == wire::CanChannelState::Warning && status.rx_count == 9U &&
         status.timestamp_ns == 55U;
    wire::CanErrorFlags flags{};
    flags.bits = wire::CanErrorFlags::bit_error;
    wire::from_json(nlohmann::json("bad"), flags);
    ok = ok && flags.bits == wire::CanErrorFlags::bit_error;
    // @scenario hw/can/bus#Hostile JSON does not throw
    check(ok, "hostile CAN JSON leaves values unchanged");
}

void test_batch_format() {
    wire::CanMessageBatch batch{};
    batch.channel_id = 7U;
    batch.count = 3U;
    batch.first_sequence = 42U;
    for (std::size_t index = 0U; index < batch.count; ++index) {
        batch.messages[index].channel_id = 7U;
        batch.messages[index].kind = wire::CanMessageKind::ClassicData;
        batch.messages[index].can_id = static_cast<std::uint32_t>(0x20U + index);
        batch.messages[index].dlc = 1U;
    }
    const std::string text = std::format("{}", batch);
    // @scenario hw/can/bus#Batch formats canonically
    check(text.find("channel=7") != std::string::npos &&
              text.find("count=3") != std::string::npos &&
              text.find("first_sequence=42") != std::string::npos,
          "batch format names channel, count and first sequence");
}

wire::CanMessage make_batch_json_message(wire::CanMessageKind kind, std::size_t index) {
    wire::CanMessage message{};
    message.channel_id = 5U;
    message.kind = kind;
    message.can_id =
        kind == wire::CanMessageKind::BusIdle ? 0U : static_cast<std::uint32_t>(0x300U + index);
    message.dlc = kind == wire::CanMessageKind::ClassicData
                      ? 3U
                      : (kind == wire::CanMessageKind::FdData ? 10U : 0U);
    for (std::size_t byte = 0U; byte < message.dlc; ++byte) {
        message.data[byte] = static_cast<std::uint8_t>(0x30U + index + byte);
    }
    message.error_flags.bits = index == 3U ? wire::CanErrorFlags::bit_error : 0U;
    message.frame_flags.bits =
        wire::CanFrameFlags::has_hardware_timestamp | wire::CanFrameFlags::has_hardware_sequence;
    message.hardware_timestamp_ns = 1000U + index;
    message.hardware_sequence = 100U + index;
    message.idle_duration_ns = index == 5U ? 5555U : 0U;
    message.origin = index % 2U == 0U ? wire::CanMessageOrigin::ExternalDevice
                                      : wire::CanMessageOrigin::LocalTransmit;
    message.timestamp_source = wire::CanTimestampSource::Hardware;
    return message;
}

wire::CanMessageBatch make_batch_json_fixture() {
    wire::CanMessageBatch batch{};
    batch.channel_id = 5U;
    batch.first_sequence = 900U;
    batch.count = 6U;
    const wire::CanMessageKind kinds[] = {
        wire::CanMessageKind::ClassicData, wire::CanMessageKind::FdData,
        wire::CanMessageKind::Remote,      wire::CanMessageKind::Error,
        wire::CanMessageKind::Overload,    wire::CanMessageKind::BusIdle};
    for (std::size_t index = 0U; index < batch.count; ++index) {
        batch.messages[index] = make_batch_json_message(kinds[index], index);
    }
    return batch;
}

bool batch_message_scalar_fields_match(const wire::CanMessage& actual,
                                       const wire::CanMessage& expected) {
    return actual.kind == expected.kind && actual.channel_id == expected.channel_id &&
           actual.can_id == expected.can_id && actual.dlc == expected.dlc &&
           actual.hardware_timestamp_ns == expected.hardware_timestamp_ns &&
           actual.hardware_sequence == expected.hardware_sequence &&
           actual.idle_duration_ns == expected.idle_duration_ns;
}

bool batch_message_payload_fields_match(const wire::CanMessage& actual,
                                        const wire::CanMessage& expected) {
    return actual.data == expected.data && actual.error_flags.bits == expected.error_flags.bits &&
           actual.frame_flags.bits == expected.frame_flags.bits &&
           actual.origin == expected.origin && actual.timestamp_source == expected.timestamp_source;
}

bool batch_json_fields_match(const wire::CanMessageBatch& restored,
                             const wire::CanMessageBatch& batch) {
    if (restored.channel_id != 5U || restored.first_sequence != 900U || restored.count != 6U ||
        restored.reserved != 0U) {
        return false;
    }
    for (std::size_t index = 0U; index < batch.count; ++index) {
        if (!batch_message_scalar_fields_match(restored.messages[index], batch.messages[index]) ||
            !batch_message_payload_fields_match(restored.messages[index], batch.messages[index])) {
            return false;
        }
    }
    return true;
}

void test_batch_json_roundtrip() {
    const wire::CanMessageBatch batch = make_batch_json_fixture();
    check(batch.validate().has_value(), "round-trip batch valid");
    nlohmann::json json;
    wire::to_json(json, batch);
    wire::CanMessageBatch restored{};
    wire::from_json(json, restored);
    const bool ok = batch_json_fields_match(restored, batch);
    // @scenario hw/can/bus#Batch round-trips through JSON
    check(ok, "batch JSON round-trips every message field");
}

void test_batch_capabilities_roundtrip() {
    can::CanDriverCapabilities caps{};
    caps.supports_fd = true;
    caps.heartbeats = true;
    caps.batch_submission = true;
    caps.max_channels = 16U;
    nlohmann::json json;
    can::to_json(json, caps);
    can::CanDriverCapabilities restored{};
    can::from_json(json, restored);
    const std::string text = std::format("{}", caps);
    // @scenario hw/can/bus#Batch capabilities round-trip
    check(restored.supports_fd && restored.heartbeats && restored.batch_submission &&
              restored.max_channels == 16U && text.find("fd=true") != std::string::npos &&
              text.find("batch=true") != std::string::npos &&
              text.find("heartbeats=true") != std::string::npos,
          "batch capability JSON and format preserve flags");
}

void test_hostile_batch_json() {
    wire::CanMessageBatch batch{};
    batch.channel_id = 3U;
    batch.count = 2U;
    batch.first_sequence = 77U;
    batch.messages[0].channel_id = 3U;
    batch.messages[0].kind = wire::CanMessageKind::ClassicData;
    batch.messages[0].can_id = 0x111U;
    batch.messages[0].dlc = 1U;
    batch.messages[0].data[0] = 0x22U;
    batch.messages[0].hardware_timestamp_ns = 100U;
    batch.messages[1].channel_id = 3U;
    batch.messages[1].kind = wire::CanMessageKind::Remote;
    batch.messages[1].can_id = 0x112U;
    batch.messages[1].dlc = 0U;
    batch.messages[1].hardware_timestamp_ns = 200U;
    const std::string before = wire::to_string(batch);
    bool ok = true;
    wire::CanMessageBatch array_input = batch;
    wire::from_json(nlohmann::json::array(), array_input);
    ok = ok && wire::to_string(array_input) == before && array_input.messages[0].can_id == 0x111U;
    wire::CanMessageBatch wrong_types = batch;
    wire::from_json(nlohmann::json{{"count", "two"}, {"messages", "none"}, {"first_sequence", 5}},
                    wrong_types);
    ok = ok && wire::to_string(wrong_types) == before && wrong_types.count == 2U &&
         wrong_types.first_sequence == 77U;
    wire::CanMessageBatch empty_messages = batch;
    wire::from_json(nlohmann::json{{"count", 2U}, {"messages", nlohmann::json::array()}},
                    empty_messages);
    ok = ok && wire::to_string(empty_messages) == before && empty_messages.count == 2U;
    wire::CanMessageBatch oversized = batch;
    nlohmann::json oversized_json;
    wire::to_json(oversized_json, batch);
    oversized_json["count"] = 101U;
    wire::from_json(oversized_json, oversized);
    ok = ok && wire::to_string(oversized) == before && oversized.count == 2U;
    // @scenario hw/can/bus#Hostile batch JSON does not throw
    check(ok, "hostile batch JSON leaves destination unchanged");
}

void test_bus_channel_configuration_and_names() {
    can::CanChannelConfig config{};
    config.name = "can0";
    config.channel_id = 1U;
    config.driver_channel = "can0";
    config.bit_rate = 500'000U;
    const auto rx = can::rx_service(config.name);
    const auto tx = can::tx_service(config.name);
    const auto status = can::status_service(config.name);
    // @scenario hw/can/bus#Valid channel configuration is accepted
    check(config.validate().has_value() && rx.has_value() && tx.has_value() && status.has_value(),
          "valid channel config and bound services");

    can::CanChannelConfig invalid = config;
    invalid.name.clear();
    bool empty_rejected = !invalid.validate().has_value() &&
                          invalid.validate().error() == core::ErrorCode::InvalidArgument;
    invalid.name = "bad/name";
    bool slash_rejected = !invalid.validate().has_value() &&
                          invalid.validate().error() == core::ErrorCode::InvalidArgument;
    invalid.name = std::string(33U, 'a');
    bool long_rejected = !invalid.validate().has_value() &&
                         invalid.validate().error() == core::ErrorCode::InvalidArgument;
    // @scenario hw/can/bus#Invalid channel name is rejected
    check(empty_rejected && slash_rejected && long_rejected,
          "empty, slash and overlong channel names are InvalidArgument");
}

} // namespace

int main() {
    test_vocabulary();
    test_flags();
    test_message();
    test_config_and_services();
    test_channel_config_contract();
    test_service_names();
    test_driver_capabilities();
    test_default_batch_fallback();
    test_status();
    test_monitor_filter();
    test_ring();
    test_batch_ring();
    test_batch();
    test_driver_contract();
    test_bus_message_shapes();
    test_timestamp_sources_visible();
    test_batch_submission_nonblocking();
    test_driver_contract_is_os_neutral();
    test_kind_roundtrip_all();
    test_message_status_json_roundtrip();
    test_hostile_json_does_not_throw();
    test_batch_format();
    test_batch_json_roundtrip();
    test_batch_capabilities_roundtrip();
    test_hostile_batch_json();
    test_bus_channel_configuration_and_names();
    std::printf("hw can core: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
