// nexigen::canopen — one decoded heartbeat or boot-up.
#pragma once

#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/canopen/nmt_state.hpp>
#include <nexigen/hw/can/can_message.hpp>

namespace nexigen::canopen {

/// @brief Heartbeat or boot-up observed on `0x700 + node`.
struct HeartbeatEvent {
    std::uint8_t node_id{0};              ///< Sending node id.
    NmtState state{NmtState::Unknown};    ///< Reported NMT state.
    bool boot_up{false};                  ///< Boot-up message when true.

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line event summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("HeartbeatEvent(node={}, state={}, boot_up={})", node_id,
                           core::enum_name(state), boot_up);
    }
};

/// @brief Free helper mirroring `HeartbeatEvent::to_string`.
[[nodiscard]] inline std::string to_string(const HeartbeatEvent& event) {
    return event.to_string();
}

/// @brief Decode a heartbeat or boot-up frame without mutating any state.
/// @param message Frame to inspect.
/// @return Event, or `std::nullopt` when the frame is not a heartbeat.
[[nodiscard]] std::optional<HeartbeatEvent>
decode_heartbeat(const nexigen::hw::can::CanMessage& message) noexcept;

/// @brief Serialize one heartbeat event.
void to_json(nlohmann::json& j, const HeartbeatEvent& event);
/// @brief Parse one heartbeat event without throwing.
void from_json(const nlohmann::json& j, HeartbeatEvent& event) noexcept;

} // namespace nexigen::canopen
