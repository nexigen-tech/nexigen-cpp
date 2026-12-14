// nexigen::hw::can — `CanMessageBatch` producer-announced schema descriptor
// (change recorder-producer-schema-publication).
//
// Builds the `nexigen.pod.v1` field-layout descriptor a CAN producer announces
// on the run's schema channel, so a type-agnostic recorder embeds the layout and
// later decodes the batch payload into fields.
#pragma once

#include <array>
#include <string>

#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/wire/can/can_message_batch.hpp>
#include <nexigen/recorder/schema_layout.hpp>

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
    constexpr std::array<nexigen::recorder::schema::FieldDescriptor, 5> fields{{
        NEXIGEN_SCHEMA_FIELD(wire::can::CanMessageBatch, first_sequence, "first_sequence", "u64"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanMessageBatch, channel_id, "channel_id", "u16"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanMessageBatch, count, "count", "u16"),
        NEXIGEN_SCHEMA_FIELD(wire::can::CanMessageBatch, reserved, "reserved", "u32"),
        NEXIGEN_SCHEMA_BLOB(wire::can::CanMessageBatch, messages, "messages", "u8[11200]"),
    }};
    const std::string fields_json = nexigen::recorder::schema::fields_to_json(fields);
    const std::string data = "{\"type\":\"object\",\"fields\":" + fields_json + "}";
    return com::make_schema_descriptor(wire::can::CanMessageBatch::IOX2_TYPE_NAME, "nexigen.pod.v1",
                                       data);
}

} // namespace nexigen::hw::can
