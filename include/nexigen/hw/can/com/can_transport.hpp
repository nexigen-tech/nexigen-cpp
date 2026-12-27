#pragma once

#include <cstdint>
#include <array>
#include <string>
#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/wire/can/can_channel_status.hpp>
#include <nexigen/wire/schema/schema_layout.hpp>

#include <nexigen/com/pubsub/channel_config.hpp>
#include <nexigen/com/event/event_header.hpp>
#include <nexigen/com/pubsub/hardware_metadata.hpp>
#include <nexigen/wire/can/can_message.hpp>
#include <nexigen/wire/can/can_message_batch.hpp>

#include <nexigen/com/pubsub/timestamp_domain.hpp>
namespace nexigen::hw::can {

/// @brief Bounded transport settings for batch-capable virtual services.
/// @return Channel settings sized for ~11 KiB batch payloads.
[[nodiscard]] inline com::ChannelConfig batch_channel_config() noexcept {
    com::ChannelConfig config{};
    config.queue_size = 32U;
    config.history_size = 8U;
    return config;
}

/// @brief Channel configuration for one channel's shared `status` stream.
///
/// The receiver and the transmitter both publish status, so the service allows
/// two publishers and consumers track each application's sequence separately.
/// @return Status-channel configuration.
[[nodiscard]] inline com::ChannelConfig status_channel_config() noexcept {
    com::ChannelConfig config{};
    config.max_publishers = 2U;
    return config;
}

/// @brief Event code for one CAN message kind.
/// @param kind Message kind.
/// @return The transport event code.
[[nodiscard]] constexpr std::uint32_t event_code_for(wire::can::CanMessageKind kind) noexcept {
    switch (kind) {
        case wire::can::CanMessageKind::Error:       return wire::can::event_error;
        case wire::can::CanMessageKind::Overload:    return wire::can::event_overload;
        case wire::can::CanMessageKind::BusIdle:     return wire::can::event_bus_idle;
        case wire::can::CanMessageKind::ClassicData:
        case wire::can::CanMessageKind::FdData:
        case wire::can::CanMessageKind::Remote:
        default:                                     return wire::can::event_rx;
    }
}

/// @brief Build the transport event time from a CAN message.
/// @param message Source message.
/// @return Explicit time and its domain.
[[nodiscard]] inline com::EventTime event_time(const wire::can::CanMessage& message) noexcept {
    const com::TimestampDomain domain =
        message.timestamp_source == wire::can::CanTimestampSource::DriverFallback
            ? com::TimestampDomain::MonotonicRaw
            : com::TimestampDomain::Hardware;
    return com::EventTime{message.hardware_timestamp_ns, domain};
}

/// @brief Build optional hardware metadata from a CAN message.
/// @param message Source message.
/// @return Metadata preserving the hardware sequence and timestamp.
[[nodiscard]] inline com::HardwareMetadata
hardware_metadata(const wire::can::CanMessage& message) noexcept {
    com::HardwareMetadata metadata{};
    metadata.sequence = message.hardware_sequence;
    metadata.has_sequence =
        message.frame_flags.has(wire::can::CanFrameFlags::has_hardware_sequence);
    metadata.native_ticks = message.hardware_timestamp_ns;
    metadata.has_ticks = message.frame_flags.has(wire::can::CanFrameFlags::has_hardware_timestamp);
    metadata.canonical_ns = message.hardware_timestamp_ns;
    metadata.has_canonical = message.hardware_timestamp_ns != 0U;
    metadata.domain_id = 0;
    return metadata;
}

} // namespace nexigen::hw::can

// nexigen::hw::can — `CanChannelStatus` producer-announced schema descriptor
// (change event-schema-announcer).
//
// Builds the `nexigen.pod.v1` field-layout descriptor a CAN producer announces
// on the run's schema channel, so a type-agnostic recorder embeds the status
// layout and later decodes the payload into fields.

namespace nexigen::hw::can {

/// @brief Build the `nexigen.pod.v1` descriptor for `CanChannelStatus`.
///
/// Field offsets, sizes, and counts are derived from the struct layout
/// (`offsetof`/`sizeof`), so a reordered or resized status updates the
/// descriptor in lockstep. `last_error_flags` is a 32-bit mask and is spelled as
/// a scalar `u32`.
///
/// @return The filled `com::SchemaDescriptor`.
/// @note Cold path; call once per producer and re-announce via
///       `com::SchemaAnnouncer`.
[[nodiscard]] inline com::SchemaDescriptor can_channel_status_schema() {
    constexpr std::array<nexigen::wire::schema::FieldDescriptor, 11> fields{{
        NEXIGEN_SCHEMA_FIELD(wire::can::CanChannelStatus, state, "state", "u8"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanChannelStatus, tx_error_counter, "tx_error_counter",
                             "u32"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanChannelStatus, rx_error_counter, "rx_error_counter",
                             "u32"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanChannelStatus, bus_off_count, "bus_off_count", "u32"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanChannelStatus, error_frame_count, "error_frame_count",
                             "u32"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanChannelStatus, rx_count, "rx_count", "u64"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanChannelStatus, tx_count, "tx_count", "u64"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanChannelStatus, dropped_count, "dropped_count", "u64"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanChannelStatus, sequence_gap_count, "sequence_gap_count",
                             "u64"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanChannelStatus, last_error_flags, "last_error_flags",
                             "u32"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanChannelStatus, timestamp_ns, "timestamp_ns", "u64"),
    }};
    const std::string fields_json = nexigen::wire::schema::fields_to_json(fields);
    const std::string data = "{\"type\":\"object\",\"fields\":" + fields_json + "}";
    return com::make_schema_descriptor(wire::can::CanChannelStatus::IOX2_TYPE_NAME,
                                       "nexigen.pod.v1", data);
}

} // namespace nexigen::hw::can

// nexigen::hw::can — `CanMessageBatch` producer-announced schema descriptor
// (change recorder-producer-schema-publication).
//
// Builds the `nexigen.pod.v1` field-layout descriptor a CAN producer announces
// on the run's schema channel, so a type-agnostic recorder embeds the layout and
// later decodes the batch payload into fields.

namespace nexigen::hw::can {

/// @brief Build the `nexigen.pod.v1` descriptor for `CanMessageBatch`.
///
/// Field offsets, sizes, counts, and strides are derived from the struct layout
/// (`offsetof`/`sizeof`), so a reordered or resized batch updates the descriptor
/// in lockstep. The `messages` array is flattened to a byte blob (`u8[11200]`);
/// `sizeof(CanMessageBatch) == 11216` is pinned by a `static_assert`, so the
/// blob size stays in step with the envelope.
///
/// @return The filled `com::SchemaDescriptor`.
/// @note Cold path; call once per producer and re-announce via
///       `com::SchemaPublisher`.
[[nodiscard]] inline com::SchemaDescriptor can_message_batch_schema() {
    constexpr std::array<nexigen::wire::schema::FieldDescriptor, 5> fields{{
        NEXIGEN_SCHEMA_FIELD(wire::can::CanMessageBatch, first_sequence, "first_sequence", "u64"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanMessageBatch, channel_id, "channel_id", "u16"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanMessageBatch, count, "count", "u16"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanMessageBatch, reserved, "reserved", "u32"),
        NEXIGEN_SCHEMA_BLOB(wire::can::CanMessageBatch, messages, "messages", "u8[11200]"),
    }};
    const std::string fields_json = nexigen::wire::schema::fields_to_json(fields);
    const std::string data = "{\"type\":\"object\",\"fields\":" + fields_json + "}";
    return com::make_schema_descriptor(wire::can::CanMessageBatch::IOX2_TYPE_NAME, "nexigen.pod.v1",
                                       data);
}

} // namespace nexigen::hw::can
