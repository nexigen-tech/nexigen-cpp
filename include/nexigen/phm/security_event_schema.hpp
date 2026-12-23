// nexigen::phm — SecurityEvent schema descriptor helper and event code
// (change platform-daemon-observability; spec phm/identity).
//
// Builds the `nexigen.pod.v1` field-layout descriptor a PHM producer
// announces on the run's schema channel so a type-agnostic recorder embeds the
// payload layout and later decodes each SecurityEvent into its four fields.
#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>

#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/phm/security_event.hpp>

namespace nexigen::phm {

/// @brief Canonical event code carried by every `SecurityEvent`.
inline constexpr std::uint32_t security_event_code = 0x50484D01U;

/// @brief Build the `nexigen.pod.v1` descriptor for `SecurityEvent`.
///
/// Field offsets, element sizes and counts are derived from the struct layout
/// (`offsetof`/`sizeof`), so a reordered or resized payload updates the
/// descriptor in lockstep. `kind` is a one-byte enum; the implicit padding is
/// preserved by the real offsets of the following fields (`process` at its
/// `offsetof` and `pid`/`uid` at their aligned offsets).
///
/// @return The filled `com::SchemaDescriptor`.
/// @note Cold path; call once per producer and re-announce via
///       `com::SchemaAnnouncer`.
[[nodiscard]] inline com::SchemaDescriptor security_event_schema() {
    const std::string fields = std::format(
        "["
        R"({{"name":"kind","type":"u8","offset":{},"element_size":{},"count":1,"stride":{}}},)"
        R"({{"name":"process","type":"char[32]","offset":{},"element_size":{},"count":{},"stride":{}}},)"
        R"({{"name":"pid","type":"u32","offset":{},"element_size":{},"count":1,"stride":{}}},)"
        R"({{"name":"uid","type":"u32","offset":{},"element_size":{},"count":1,"stride":{}}})"
        "]",
        offsetof(SecurityEvent, kind), sizeof(SecurityEvent::kind), sizeof(SecurityEvent::kind),
        offsetof(SecurityEvent, process), sizeof(SecurityEvent::process[0]),
        sizeof(SecurityEvent::process) / sizeof(SecurityEvent::process[0]),
        sizeof(SecurityEvent::process[0]), offsetof(SecurityEvent, pid), sizeof(SecurityEvent::pid),
        sizeof(SecurityEvent::pid), offsetof(SecurityEvent, uid), sizeof(SecurityEvent::uid),
        sizeof(SecurityEvent::uid));
    const std::string data = "{\"type\":\"object\",\"fields\":" + fields + "}";
    return com::make_schema_descriptor("nexigen.phm.SecurityEvent", "nexigen.pod.v1", data);
}

} // namespace nexigen::phm
