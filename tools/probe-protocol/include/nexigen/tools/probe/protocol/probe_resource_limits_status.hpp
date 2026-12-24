// nexigen::tools::probe::protocol — ProbeResourceLimitsStatus (effective resource limit status).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief effective resource limit status.
struct ProbeResourceLimitsStatus {
    std::uint64_t memory_limit_bytes = 0;      ///< memory_limit_bytes.
    std::uint64_t max_open_files = 0;          ///< max_open_files.
    std::uint64_t cgroup_cpu_quota_us = 0;     ///< cgroup_cpu_quota_us.
    std::uint64_t cgroup_cpu_period_us = 0;    ///< cgroup_cpu_period_us.
    std::uint64_t cgroup_memory_max_bytes = 0; ///< cgroup_memory_max_bytes.
    std::uint64_t cgroup_pids_max = 0;         ///< cgroup_pids_max.
    std::uint8_t flags = 0;                    ///< flags.
    std::uint8_t reserved[7]{};                ///< reserved.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbeResourceLimitsStatus) == 56,
              "ProbeResourceLimitsStatus layout size must stay 56 bytes");

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbeResourceLimitsStatus& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbeResourceLimitsStatus& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbeResourceLimitsStatus& value) noexcept;

} // namespace nexigen::tools::probe::protocol
