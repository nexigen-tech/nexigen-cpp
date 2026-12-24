// nexigen::tools::probe — ProbeThreadPlacement (per-role CPU placement and failure semantics).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/thread_management_json.hpp>

namespace nexigen::tools::probe {

/// @brief per-role CPU placement and failure semantics.
struct ProbeThreadPlacement {
    runtime::CpuSet cpus{};                                                     ///< cpus.
    runtime::ThreadApplyMode apply_mode = runtime::ThreadApplyMode::BestEffort; ///< apply_mode.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value JSON diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeThreadPlacement& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeThreadPlacement& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeThreadPlacement& value) noexcept;

} // namespace nexigen::tools::probe
