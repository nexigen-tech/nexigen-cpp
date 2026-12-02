// nexigen::canopen — NMT command vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::canopen {

/// @brief CANopen NMT command carried on `0x000`.
enum class NmtCommand : std::uint8_t {
    Start,              ///< Enter Operational.
    Stop,               ///< Enter Stopped.
    PreOperational,     ///< Enter Pre-operational.
    ResetNode,          ///< Reset the node application.
    ResetCommunication, ///< Reset the communication layer.
    Unknown,            ///< Not a recognised command.
};

} // namespace nexigen::canopen

namespace nexigen::core {

/// @brief Vocabulary table for `NmtCommand`.
template <> struct EnumTraits<nexigen::canopen::NmtCommand> {
    /// @brief One value/name row.
    struct Entry {
        nexigen::canopen::NmtCommand value; ///< Enumerator.
        std::string_view name;              ///< Canonical name.
    };
    /// @brief Canonical table.
    static constexpr std::array<Entry, 6> entries{{
        {nexigen::canopen::NmtCommand::Start, "Start"},
        {nexigen::canopen::NmtCommand::Stop, "Stop"},
        {nexigen::canopen::NmtCommand::PreOperational, "PreOperational"},
        {nexigen::canopen::NmtCommand::ResetNode, "ResetNode"},
        {nexigen::canopen::NmtCommand::ResetCommunication, "ResetCommunication"},
        {nexigen::canopen::NmtCommand::Unknown, "Unknown"},
    }};
};

} // namespace nexigen::core

namespace nexigen::canopen {

/// @brief Canonical name of an NMT command.
/// @param value Command to render.
/// @return Static-storage canonical name.
[[nodiscard]] constexpr std::string_view to_string(NmtCommand value) noexcept {
    return core::enum_name(value);
}
/// @brief Parse an NMT command.
/// @param name Candidate vocabulary spelling.
/// @param out Destination, untouched on a miss.
/// @return `true` when the name matched.
[[nodiscard]] constexpr bool from_string(std::string_view name, NmtCommand& out) noexcept {
    return core::enum_value(name, out);
}
/// @brief Write an NMT command as JSON.
/// @param j Destination JSON value.
/// @param value Command to serialize.
inline void to_json(nlohmann::json& j, const NmtCommand value) {
    core::mandate::enum_to_json(j, value);
}
/// @brief Read an NMT command without throwing.
/// @param j Source JSON value.
/// @param value Destination, untouched on failure.
inline void from_json(const nlohmann::json& j, NmtCommand& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

} // namespace nexigen::canopen
