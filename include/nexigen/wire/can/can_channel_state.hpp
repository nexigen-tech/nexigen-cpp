#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_engine.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::wire::can {

/// @brief Health state of one CAN channel.
enum class CanChannelState : std::uint8_t {
    Active,       ///< Normal operation.
    Warning,      ///< Error-warning threshold reached.
    ErrorPassive, ///< Error-passive state.
    BusOff,       ///< Bus-off state.
    Stopped,      ///< Channel stopped by the application or driver.
    Unknown,      ///< Driver did not report a state.
};

} // namespace nexigen::wire::can

namespace nexigen::core {

/// @brief Vocabulary table for `CanChannelState`.
template <> struct EnumTraits<nexigen::wire::can::CanChannelState> {
    /// @brief One value/name row.
    struct Entry {
        nexigen::wire::can::CanChannelState value; ///< Enumerator.
        std::string_view name;                     ///< Canonical name.
    };
    /// @brief Canonical table.
    static constexpr std::array<Entry, 6> entries{{
        {nexigen::wire::can::CanChannelState::Active, "Active"},
        {nexigen::wire::can::CanChannelState::Warning, "Warning"},
        {nexigen::wire::can::CanChannelState::ErrorPassive, "ErrorPassive"},
        {nexigen::wire::can::CanChannelState::BusOff, "BusOff"},
        {nexigen::wire::can::CanChannelState::Stopped, "Stopped"},
        {nexigen::wire::can::CanChannelState::Unknown, "Unknown"},
    }};
};

} // namespace nexigen::core

namespace nexigen::wire::can {

/// @brief Canonical name of a channel state.
/// @param state State to render.
/// @return Canonical name or `Unknown`.
[[nodiscard]] constexpr std::string_view to_string(CanChannelState state) noexcept {
    return core::enum_name(state);
}

/// @brief Parse a canonical channel-state name.
/// @param name Candidate name.
/// @param out Destination, unchanged on a miss.
/// @return `true` when a name matched.
[[nodiscard]] constexpr bool from_string(std::string_view name, CanChannelState& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief Write a channel state as JSON.
/// @param j Destination.
/// @param state State to serialize.
void to_json(nlohmann::json& j, const CanChannelState state);

/// @brief Read a channel state from JSON without throwing.
/// @param j Source.
/// @param state Destination, unchanged on failure.
void from_json(const nlohmann::json& j, CanChannelState& state) noexcept;

} // namespace nexigen::wire::can

/// @brief `std::formatter` for `CanChannelState`.
template <>
struct std::formatter<nexigen::wire::can::CanChannelState> : std::formatter<std::string_view> {
    /// @brief Format the state through its canonical name.
    /// @tparam Ctx Format context.
    /// @param state State to render.
    /// @param ctx Context.
    /// @return Iterator past the text.
    template <class Ctx>
    auto format(const nexigen::wire::can::CanChannelState state, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::wire::can::to_string(state), ctx);
    }
};
