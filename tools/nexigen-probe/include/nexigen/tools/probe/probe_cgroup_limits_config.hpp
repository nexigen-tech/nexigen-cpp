// nexigen::tools::probe — ProbeCgroupLimitsConfig (read-only inherited cgroup v2 constraint
// verification).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace nexigen::tools::probe {

/// @brief read-only inherited cgroup v2 constraint verification.
struct ProbeCgroupLimitsConfig {
    std::string expected_path{};             ///< expected_path.
    std::uint64_t cpu_quota_us = 0ULL;       ///< cpu_quota_us.
    std::uint64_t cpu_period_us = 100000ULL; ///< cpu_period_us.
    std::uint64_t memory_max_bytes = 0ULL;   ///< memory_max_bytes.
    std::uint64_t pids_max = 0ULL;           ///< pids_max.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value JSON diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeCgroupLimitsConfig& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeCgroupLimitsConfig& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeCgroupLimitsConfig& value) noexcept;

} // namespace nexigen::tools::probe
