// nexigen::tools::probe — ProbeSelectors (allowlisted cgroup, process and device selectors).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace nexigen::tools::probe {

/// @brief allowlisted cgroup, process and device selectors.
struct ProbeSelectors {
    std::vector<std::string> allowed_cgroups{};   ///< allowed_cgroups.
    std::vector<std::string> allowed_processes{}; ///< allowed_processes.
    std::vector<std::string> allowed_devices{};   ///< allowed_devices.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value JSON diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeSelectors& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeSelectors& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeSelectors& value) noexcept;

} // namespace nexigen::tools::probe
