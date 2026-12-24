// nexigen::tools::probe — ProbeSourceConfig (per-source enable and bounded ring configuration).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace nexigen::tools::probe {

/// @brief per-source enable and bounded ring configuration.
struct ProbeSourceConfig {
    bool enabled = false;                ///< enabled.
    std::uint32_t ring_slots = 1024U;    ///< ring_slots.
    std::uint32_t ring_bytes = 1048576U; ///< ring_bytes.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value JSON diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeSourceConfig& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeSourceConfig& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeSourceConfig& value) noexcept;

} // namespace nexigen::tools::probe
