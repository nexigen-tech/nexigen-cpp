// Unit tests for the COM-free nexigen::hw::can vocabulary and message model.
#include <array>
#include <cstdio>
#include <cstdint>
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
    wire::CanMessage error{};
    error.kind = wire::CanMessageKind::Error;
    error.error_flags.bits = wire::CanErrorFlags::bus_off;
    tracker.observe(error);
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
    std::printf("hw can core: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
