// nexigen::tools::probe::protocol — ProbeSourceState vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::tools::probe::protocol {

/// @brief ProbeSourceState shared protocol vocabulary.
enum class ProbeSourceState : std::uint8_t {
    Disabled,    ///< disabled by configuration.
    Available,   ///< available and collecting.
    Degraded,    ///< partially available.
    Unavailable, ///< unavailable.
};

/// @brief Canonical name of a ProbeSourceState enumerator.
/// @param value Enumerator to render.
/// @return Static-storage name, or `"Unknown"` outside the table.
[[nodiscard]] constexpr std::string_view to_string(ProbeSourceState value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical ProbeSourceState name.
/// @param name Candidate spelling.
/// @param out Destination, untouched on failure.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, ProbeSourceState& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer emitting the canonical string.
/// @param j Destination JSON value.
/// @param value Enumerator to serialize.
void to_json(nlohmann::json& j, ProbeSourceState value);

/// @brief ADL JSON reader, non-throwing and leave-on-failure.
/// @param j Source JSON value.
/// @param value Destination, unchanged for hostile input.
void from_json(const nlohmann::json& j, ProbeSourceState& value) noexcept;

} // namespace nexigen::tools::probe::protocol

namespace nexigen::core {

/// @brief Vocabulary table for `nexigen::tools::probe::protocol::ProbeSourceState`.
template <> struct EnumTraits<nexigen::tools::probe::protocol::ProbeSourceState> {
    /// @brief One table row: enumerator and canonical name.
    struct Entry {
        nexigen::tools::probe::protocol::ProbeSourceState value; ///< Enumerator.
        std::string_view name;                                   ///< Canonical spelling.
    };
    /// @brief Name table covering every enumerator.
    static constexpr std::array<Entry, 4> entries{{
        {nexigen::tools::probe::protocol::ProbeSourceState::Disabled, "Disabled"},
        {nexigen::tools::probe::protocol::ProbeSourceState::Available, "Available"},
        {nexigen::tools::probe::protocol::ProbeSourceState::Degraded, "Degraded"},
        {nexigen::tools::probe::protocol::ProbeSourceState::Unavailable, "Unavailable"},
    }};
    /// @brief Fallback name for unknown values.
    static constexpr std::string_view fallback = "Unknown";
};

} // namespace nexigen::core
