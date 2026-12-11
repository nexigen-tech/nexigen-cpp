// nexigen::synchro — `SyncPayload` producer-announced schema descriptor
// (change event-schema-announcer).
//
// Builds the `nexigen.pod.v1` field-layout descriptor the phase generator
// announces on the run's schema channel, so a type-agnostic recorder embeds the
// payload layout and later decodes each phase into fields.
#pragma once

#include <array>
#include <string>

#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/recorder/schema_layout.hpp>
#include <nexigen/synchro/sync_payload.hpp>

namespace nexigen::synchro {

/// @brief Build the `nexigen.pod.v1` descriptor for `SyncPayload`.
///
/// Field offsets, sizes, and counts are derived from the struct layout
/// (`offsetof`/`sizeof`), so a reordered or resized payload updates the
/// descriptor in lockstep. `sizeof(SyncPayload) == 32` is pinned by a
/// `static_assert` in the payload header.
///
/// @return The filled `com::SchemaDescriptor`.
/// @note Cold path; call once per producer and re-announce via
///       `com::SchemaAnnouncer`.
[[nodiscard]] inline com::SchemaDescriptor sync_payload_schema() {
    constexpr std::array<nexigen::recorder::schema::FieldDescriptor, 5> fields{{
        NEXIGEN_SCHEMA_FIELD(SyncPayload, cycle_number, "cycle_number", "u64"),
        NEXIGEN_SCHEMA_FIELD(SyncPayload, phase_index, "phase_index", "u32"),
        NEXIGEN_SCHEMA_FIELD(SyncPayload, phases_total, "phases_total", "u32"),
        NEXIGEN_SCHEMA_FIELD(SyncPayload, scheduled_time_ns, "scheduled_time_ns", "u64"),
        NEXIGEN_SCHEMA_FIELD(SyncPayload, cycle_period_ns, "cycle_period_ns", "u64"),
    }};
    const std::string fields_json = nexigen::recorder::schema::fields_to_json(fields);
    const std::string data = "{\"type\":\"object\",\"fields\":" + fields_json + "}";
    return com::make_schema_descriptor(SyncPayload::IOX2_TYPE_NAME, "nexigen.pod.v1", data);
}

} // namespace nexigen::synchro
