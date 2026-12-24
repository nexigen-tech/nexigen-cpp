// nexigen::tools::probe — ProbeOfflineConfig (bounded offline snapshot configuration).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace nexigen::tools::probe {

/// @brief bounded offline snapshot configuration.
struct ProbeOfflineConfig {
    std::string capture_path{};            ///< capture_path.
    std::uint64_t max_bytes = 16777216ULL; ///< max_bytes.
    std::uint32_t max_samples = 60U;       ///< max_samples.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value JSON diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeOfflineConfig& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeOfflineConfig& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeOfflineConfig& value) noexcept;

} // namespace nexigen::tools::probe
