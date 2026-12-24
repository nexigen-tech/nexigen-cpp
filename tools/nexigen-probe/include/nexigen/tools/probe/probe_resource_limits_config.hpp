// nexigen::tools::probe — ProbeResourceLimitsConfig (process-local resource limits and inherited
// cgroup constraints).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>
#include "probe_cgroup_limits_config.hpp"

namespace nexigen::tools::probe {

/// @brief process-local resource limits and inherited cgroup constraints.
struct ProbeResourceLimitsConfig {
    std::uint64_t memory_limit_bytes = 0ULL; ///< memory_limit_bytes.
    std::uint64_t max_open_files = 0ULL;     ///< max_open_files.
    ProbeCgroupLimitsConfig cgroup{};        ///< cgroup.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value JSON diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeResourceLimitsConfig& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeResourceLimitsConfig& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeResourceLimitsConfig& value) noexcept;

} // namespace nexigen::tools::probe
