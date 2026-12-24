// nexigen::tools::probe — resource-limit plan, validation and read-only cgroup verification.
#pragma once

#include <cstdint>
#include <string>

#include <nexigen/core/result.hpp>
#include <nexigen/tools/probe/protocol/probe_resource_limits_status.hpp>

#include "nexigen/tools/probe/probe_config.hpp"
#include "nexigen/tools/probe/probe_platform.hpp"

namespace nexigen::tools::probe {

/// @brief Startup memory and file-descriptor plan computed before resource access.
struct ProbeResourcePlan {
    std::uint64_t memory_bytes = 0;          ///< Preallocation memory bound in bytes.
    std::uint64_t open_fds = 0;              ///< Maximum concurrently open descriptors.
    std::uint64_t latest_values_entries = 0; ///< Latest-values table capacity.
};

/// @brief Compute the fixed startup allocation and open-fd plan.
/// @param config Validated configuration.
/// @return Plan bounds.
[[nodiscard]] ProbeResourcePlan compute_probe_resource_plan(const ProbeConfig& config) noexcept;

/// @brief Validate limits, lower RLIMIT_AS/RLIMIT_NOFILE (when configured), and
///        verify inherited cgroup v2 constraints read-only before resources open.
/// @param platform Syscall facade.
/// @param config Validated configuration.
/// @param plan Startup plan.
/// @param status Receives effective applied/verified limit status.
/// @return `Ok` or diagnostic naming the rejected limit/cgroup constraint.
[[nodiscard]] nexigen::core::Result<void, std::string>
verify_and_apply_resource_limits(ProbePlatform& platform, const ProbeConfig& config,
                                 const ProbeResourcePlan& plan,
                                 protocol::ProbeResourceLimitsStatus& status);

} // namespace nexigen::tools::probe
