// nexigen::tools::probe — ProbePlacementConfig (per-role probe thread placement configuration).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>
#include "probe_source_placements.hpp"
#include "probe_thread_placement.hpp"

namespace nexigen::tools::probe {

/// @brief per-role probe thread placement configuration.
struct ProbePlacementConfig {
    ProbeThreadPlacement default_placement{}; ///< default_placement.
    ProbeThreadPlacement main_placement{};    ///< main_placement.
    ProbeSourcePlacements sources{};          ///< sources.
    ProbeThreadPlacement dispatcher{};        ///< dispatcher.
    ProbeThreadPlacement endpoint{};          ///< endpoint.
    ProbeThreadPlacement offline_writer{};    ///< offline_writer.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value JSON diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbePlacementConfig& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbePlacementConfig& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbePlacementConfig& value) noexcept;

} // namespace nexigen::tools::probe
