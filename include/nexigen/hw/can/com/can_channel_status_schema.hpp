// nexigen::hw::can — `CanChannelStatus` producer-announced schema descriptor
// (change event-schema-announcer).
//
// Builds the `nexigen.pod.v1` field-layout descriptor a CAN producer announces
// on the run's schema channel, so a type-agnostic recorder embeds the status
// layout and later decodes the payload into fields.
#pragma once

#include <array>
#include <string>

#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/wire/can/can_channel_status.hpp>
#include <nexigen/recorder/schema_layout.hpp>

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
    constexpr std::array<nexigen::recorder::schema::FieldDescriptor, 11> fields{{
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
    const std::string fields_json = nexigen::recorder::schema::fields_to_json(fields);
    const std::string data = "{\"type\":\"object\",\"fields\":" + fields_json + "}";
    return com::make_schema_descriptor(wire::can::CanChannelStatus::IOX2_TYPE_NAME,
                                       "nexigen.pod.v1", data);
}

} // namespace nexigen::hw::can
