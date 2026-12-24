// nexigen::tools::probe — ProbeSourcePlacements (per-source collector placement overrides).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>
#include "probe_thread_placement.hpp"

namespace nexigen::tools::probe {

/// @brief per-source collector placement overrides.
struct ProbeSourcePlacements {
    ProbeThreadPlacement pmu{};     ///< pmu.
    ProbeThreadPlacement resctrl{}; ///< resctrl.
    ProbeThreadPlacement ebpf{};    ///< ebpf.
    ProbeThreadPlacement nvme{};    ///< nvme.
    ProbeThreadPlacement gpu{};     ///< gpu.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value JSON diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeSourcePlacements& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeSourcePlacements& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeSourcePlacements& value) noexcept;

} // namespace nexigen::tools::probe
