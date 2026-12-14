// nexigen::wire — compiled JSON definitions for the CAN vocabulary headers.
//
// Declared in the public headers with <nlohmann/json_fwd.hpp> (ADR 0034); the
// definitions live here so a consumer that does not serialise never compiles
// the parser. The enum helpers come from core/enum_traits.hpp; the headers
// themselves stay on core/enum_engine.hpp.
#include <cstdint>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include <nexigen/wire/can/can_channel_state.hpp>
#include <nexigen/wire/can/can_error_flags.hpp>
#include <nexigen/wire/can/can_frame_flags.hpp>
#include <nexigen/wire/can/can_message_kind.hpp>
#include <nexigen/wire/can/can_message_origin.hpp>
#include <nexigen/wire/can/can_timestamp_source.hpp>

namespace nexigen::wire::can {

void to_json(nlohmann::json& j, const CanChannelState state) {
    core::mandate::enum_to_json(j, state);
}

void from_json(const nlohmann::json& j, CanChannelState& state) noexcept {
    core::mandate::enum_from_json(j, state);
}

void to_json(nlohmann::json& j, const CanErrorFlags& flags) {
    j = flags.bits;
}

void from_json(const nlohmann::json& j, CanErrorFlags& flags) noexcept {
    if (j.is_number_unsigned()) {
        flags.bits = j.get<std::uint32_t>();
    }
}

void to_json(nlohmann::json& j, const CanFrameFlags& flags) {
    j = flags.bits;
}

void from_json(const nlohmann::json& j, CanFrameFlags& flags) noexcept {
    if (j.is_number_unsigned()) {
        flags.bits = j.get<std::uint16_t>();
    }
}

void to_json(nlohmann::json& j, const CanMessageKind kind) {
    core::mandate::enum_to_json(j, kind);
}

void from_json(const nlohmann::json& j, CanMessageKind& kind) noexcept {
    core::mandate::enum_from_json(j, kind);
}

void to_json(nlohmann::json& j, const CanMessageOrigin origin) {
    core::mandate::enum_to_json(j, origin);
}

void from_json(const nlohmann::json& j, CanMessageOrigin& origin) noexcept {
    core::mandate::enum_from_json(j, origin);
}

void to_json(nlohmann::json& j, const CanTimestampSource source) {
    core::mandate::enum_to_json(j, source);
}

void from_json(const nlohmann::json& j, CanTimestampSource& source) noexcept {
    core::mandate::enum_from_json(j, source);
}

} // namespace nexigen::wire::can
