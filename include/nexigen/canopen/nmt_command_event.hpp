// nexigen::canopen — one decoded NMT command.
#pragma once

#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/canopen/nmt_command.hpp>
#include <nexigen/canopen/nmt_state.hpp>
#include <nexigen/wire/can/can_message.hpp>

namespace nexigen::canopen {

/// @brief NMT command observed on `0x000`.
struct NmtCommandEvent {
    NmtCommand command{NmtCommand::Unknown};     ///< Decoded command.
    std::uint8_t target{0};                      ///< Target node, `0` for broadcast.
    NmtState resulting_state{NmtState::Unknown}; ///< State the target enters.

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line event summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("NmtCommandEvent(command={}, target={}, state={})",
                           core::enum_name(command), target, core::enum_name(resulting_state));
    }
};

/// @brief Free helper mirroring `NmtCommandEvent::to_string`.
[[nodiscard]] inline std::string to_string(const NmtCommandEvent& event) {
    return event.to_string();
}

/// @brief Decode an NMT command frame without mutating any state.
/// @param message Frame to inspect.
/// @return Event, or `std::nullopt` when the frame is not an NMT command.
[[nodiscard]] std::optional<NmtCommandEvent>
decode_nmt_command(const nexigen::wire::can::CanMessage& message) noexcept;

/// @brief Serialize one NMT command event.
void to_json(nlohmann::json& j, const NmtCommandEvent& event);
/// @brief Parse one NMT command event without throwing.
void from_json(const nlohmann::json& j, NmtCommandEvent& event) noexcept;

} // namespace nexigen::canopen
