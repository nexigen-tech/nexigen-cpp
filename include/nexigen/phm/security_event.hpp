// nexigen::phm — security event sample (change checkpoint-identity).
#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nexigen/core/concepts/logger_concept.hpp>
#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/phm/checkpoint_claim.hpp>
#include <nexigen/phm/security_event_kind.hpp>

namespace nexigen::phm {

/// @brief One security finding published on the run-scoped `Events` channel.
///
/// A fixed-size message: the PHM daemon fills it when a claim is rejected and
/// publishes it through `com::EventProducer<SecurityEvent>` with an
/// `EventHeader`. It carries what the daemon observed — the trigger, the
/// claimed process name, and the claimed pid/uid — so an operator or a future
/// IAM consumer can correlate the finding without parsing logs.
///
/// The process name is the (possibly truncated) claim name, not a kernel-attested
/// identity; see the `RS_PHM_00118` limitation.
///
/// @note Spec `phm/identity`, requirement "Security event channel".
struct SecurityEvent {
    SecurityEventKind kind{SecurityEventKind::ClaimRejected}; ///< What triggered the event.
    char process[k_claim_name_length]{}; ///< Claimed process name; may be full and unterminated.
    std::uint32_t pid{0};                ///< Claimed pid.
    std::uint32_t uid{0};                ///< Claimed uid.

    /// @brief Cold-path diagnostic rendering.
    ///
    /// @return Text of the form
    ///         `SecurityEvent(kind=<name>, process=<bounded name>, pid=<pid>,
    ///         uid=<uid>)`.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    ///       The name is read through `bounded_name`, so a full buffer cannot
    ///       overrun the sample.
    [[nodiscard]] std::string to_string() const {
        return std::format("SecurityEvent(kind={}, process={}, pid={}, uid={})",
                           nexigen::phm::to_string(kind), bounded_name(process, sizeof(process)),
                           pid, uid);
    }
};

static_assert(core::concepts::Message<SecurityEvent>);

/// @brief Free helper mirroring `SecurityEvent::to_string()` (mandate 9).
///
/// @param event Event to render.
/// @return The member diagnostic text.
/// @note Mandate 9; allocates, so cold path only. Spec `phm/identity`,
///       requirement "Security event channel".
[[nodiscard]] inline std::string to_string(const SecurityEvent& event) {
    return event.to_string();
}

} // namespace nexigen::phm

/// @brief `std::formatter` for a security event (project mandate 11).
///
/// Makes `std::format("{}", event)` equal `to_string(event)`.
///
/// @note Mandate 11 (universal `std::formatter`); spec `phm/identity`,
///       requirement "Security event channel".
template <> struct std::formatter<nexigen::phm::SecurityEvent> : std::formatter<std::string_view> {
    /// @brief Write the event diagnostic into the format context.
    ///
    /// @tparam Ctx `std::format` context type, for example
    ///         `std::format_context`.
    /// @param event Event to format.
    /// @param ctx Output context supplied by `std::format`.
    /// @return Iterator one past the last written character.
    /// @note Mandate 11; spec `phm/identity`, requirement "Security event
    ///       channel".
    template <class Ctx> auto format(const nexigen::phm::SecurityEvent& event, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(event.to_string(), ctx);
    }
};

// nexigen::phm — SecurityEvent schema descriptor helper and event code
// (change platform-daemon-observability; spec phm/identity).
//
// Builds the `nexigen.pod.v1` field-layout descriptor a PHM producer
// announces on the run's schema channel so a type-agnostic recorder embeds the
// payload layout and later decodes each SecurityEvent into its four fields.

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
