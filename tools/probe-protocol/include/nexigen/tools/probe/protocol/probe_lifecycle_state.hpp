// nexigen::tools::probe::protocol — ProbeLifecycleState vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::tools::probe::protocol {

/// @brief ProbeLifecycleState shared protocol vocabulary.
enum class ProbeLifecycleState : std::uint8_t {
    Disabled, ///< default disabled.
    Starting, ///< starting.
    Running,  ///< running.
    Degraded, ///< running degraded.
    Stopping, ///< stopping.
    Stopped,  ///< stopped.
    Failed,   ///< failed.
};

/// @brief Canonical name of a ProbeLifecycleState enumerator.
/// @param value Enumerator to render.
/// @return Static-storage name, or `"Unknown"` outside the table.
[[nodiscard]] constexpr std::string_view to_string(ProbeLifecycleState value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical ProbeLifecycleState name.
/// @param name Candidate spelling.
/// @param out Destination, untouched on failure.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, ProbeLifecycleState& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer emitting the canonical string.
/// @param j Destination JSON value.
/// @param value Enumerator to serialize.
void to_json(nlohmann::json& j, ProbeLifecycleState value);

/// @brief ADL JSON reader, non-throwing and leave-on-failure.
/// @param j Source JSON value.
/// @param value Destination, unchanged for hostile input.
void from_json(const nlohmann::json& j, ProbeLifecycleState& value) noexcept;

} // namespace nexigen::tools::probe::protocol

namespace nexigen::core {

/// @brief Vocabulary table for `nexigen::tools::probe::protocol::ProbeLifecycleState`.
template <> struct EnumTraits<nexigen::tools::probe::protocol::ProbeLifecycleState> {
    /// @brief One table row: enumerator and canonical name.
    struct Entry {
        nexigen::tools::probe::protocol::ProbeLifecycleState value; ///< Enumerator.
        std::string_view name;                                      ///< Canonical spelling.
    };
    /// @brief Name table covering every enumerator.
    static constexpr std::array<Entry, 7> entries{{
        {nexigen::tools::probe::protocol::ProbeLifecycleState::Disabled, "Disabled"},
        {nexigen::tools::probe::protocol::ProbeLifecycleState::Starting, "Starting"},
        {nexigen::tools::probe::protocol::ProbeLifecycleState::Running, "Running"},
        {nexigen::tools::probe::protocol::ProbeLifecycleState::Degraded, "Degraded"},
        {nexigen::tools::probe::protocol::ProbeLifecycleState::Stopping, "Stopping"},
        {nexigen::tools::probe::protocol::ProbeLifecycleState::Stopped, "Stopped"},
        {nexigen::tools::probe::protocol::ProbeLifecycleState::Failed, "Failed"},
    }};
    /// @brief Fallback name for unknown values.
    static constexpr std::string_view fallback = "Unknown";
};

} // namespace nexigen::core
