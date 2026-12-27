// COM-gated transport mapping tests for nexigen::hw::can.
#include <cstdio>
#include <cstdint>

#include <nexigen/com/event/event_header.hpp>
#include <nexigen/wire/can/can_message.hpp>
#include <nexigen/hw/can/com/can_transport.hpp>

#include <nexigen/com/pubsub/timestamp_domain.hpp>
namespace can = nexigen::hw::can;
namespace wire = nexigen::wire::can;
namespace com = nexigen::com;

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
} // namespace

int main() {
    wire::CanMessage message{};
    message.kind = wire::CanMessageKind::ClassicData;
    message.hardware_timestamp_ns = 1234;
    message.hardware_sequence = 17;
    message.frame_flags.bits =
        wire::CanFrameFlags::has_hardware_timestamp | wire::CanFrameFlags::has_hardware_sequence;

    const com::EventTime time = can::event_time(message);
    check(time.ns == 1234U, "event time ns");
    check(time.domain == com::TimestampDomain::Hardware, "event time domain");

    const com::HardwareMetadata metadata = can::hardware_metadata(message);
    check(metadata.has_sequence && metadata.sequence == 17U, "hardware sequence");
    check(metadata.has_ticks && metadata.native_ticks == 1234U, "native ticks");
    check(metadata.has_canonical && metadata.canonical_ns == 1234U, "canonical ns");

    check(can::event_code_for(wire::CanMessageKind::ClassicData) == wire::event_rx, "rx code");
    check(can::event_code_for(wire::CanMessageKind::Error) == wire::event_error, "error code");
    check(can::event_code_for(wire::CanMessageKind::BusIdle) == wire::event_bus_idle, "idle code");
    check(can::event_code_for(wire::CanMessageKind::Overload) == wire::event_overload,
          "overload code");
    check(can::event_code_for(wire::CanMessageKind::FdData) == wire::event_rx, "fd rx code");
    check(can::event_code_for(wire::CanMessageKind::Remote) == wire::event_rx, "remote rx code");

    wire::CanMessage fallback{};
    fallback.kind = wire::CanMessageKind::ClassicData;
    fallback.timestamp_source = wire::CanTimestampSource::DriverFallback;
    fallback.hardware_timestamp_ns = 77U;
    const com::EventTime fallback_time = can::event_time(fallback);
    check(fallback_time.ns == 77U, "fallback time ns");
    check(fallback_time.domain == com::TimestampDomain::MonotonicRaw, "fallback time domain");
    const com::HardwareMetadata bare = can::hardware_metadata(fallback);
    check(!bare.has_sequence && !bare.has_ticks, "bare metadata flags");
    check(bare.has_canonical && bare.canonical_ns == 77U && bare.native_ticks == 77U,
          "bare metadata canonical");

    const com::ChannelConfig batch = can::batch_channel_config();
    // @scenario hw/can/transport#Configured limits are applied
    check(batch.queue_size == 32U && batch.history_size == 8U, "batch channel config");
    check(batch.validate().has_value(), "batch channel config valid");
    const com::ChannelConfig status = can::status_channel_config();
    check(status.max_publishers == 2U, "status channel config");
    check(status.validate().has_value(), "status channel config valid");

    std::printf("hw can transport: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
