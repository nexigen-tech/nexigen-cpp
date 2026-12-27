// nexigen::canopen — one decoded emergency frame.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/wire/can/can_message.hpp>

namespace nexigen::canopen {

/// @brief Emergency frame observed on `0x080 + node`.
struct EmcyEvent {
    /// @brief Maximum manufacturer data bytes in one EMCY frame.
    static constexpr std::size_t max_producer_data{5U};

    std::uint8_t node_id{0};                                     ///< Sending node id.
    std::uint16_t error_code{0};                                 ///< Emergency error code.
    std::uint8_t error_register{0};                              ///< Error register byte.
    std::array<std::uint8_t, max_producer_data> producer_data{}; ///< Manufacturer bytes.
    std::uint8_t producer_size{0};                               ///< Valid manufacturer bytes.

    /// @brief Cold-path diagnostic rendering.
    /// @return One-line event summary.
    [[nodiscard]] std::string to_string() const {
        return std::format("EmcyEvent(node={}, code=0x{:04x}, register=0x{:02x}, data={})", node_id,
                           error_code, error_register, producer_size);
    }
};

/// @brief Free helper mirroring `EmcyEvent::to_string`.
[[nodiscard]] inline std::string to_string(const EmcyEvent& event) {
    return event.to_string();
}

/// @brief Decode an emergency frame without mutating any state.
/// @param message Frame to inspect.
/// @return Event, or `std::nullopt` when the frame is not an EMCY frame.
[[nodiscard]] std::optional<EmcyEvent>
decode_emcy(const nexigen::wire::can::CanMessage& message) noexcept;

/// @brief Serialize one EMCY event.
void to_json(nlohmann::json& j, const EmcyEvent& event);
/// @brief Parse one EMCY event without throwing.
void from_json(const nlohmann::json& j, EmcyEvent& event) noexcept;

} // namespace nexigen::canopen

// nexigen::canopen — canonical names for CiA 301 emergency error codes.

namespace nexigen::canopen {

/// @brief Canonical name of a common emergency error code.
/// @param code 16-bit EMCY code.
/// @return Static-storage name, or an empty view for unknown codes.
[[nodiscard]] std::string_view emcy_code_name(std::uint16_t code) noexcept;

} // namespace nexigen::canopen
