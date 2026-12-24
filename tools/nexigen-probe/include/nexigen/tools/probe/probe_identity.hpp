// nexigen::tools::probe — allowlisted selector resolution and identity labels.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <nexigen/core/result.hpp>

#include "nexigen/tools/probe/probe_config.hpp"
#include "nexigen/tools/probe/probe_platform.hpp"

namespace nexigen::tools::probe {

/// @brief Resolved allowed cgroup identity.
struct ProbeCgroupIdentity {
    std::string path{};          ///< Normalized cgroup v2 path label.
    std::uint64_t cgroup_id = 0; ///< Inode-derived cgroup identity.
};

/// @brief Resolved process identity guarded by `pid` + `start_ticks`.
struct ProbeProcessIdentity {
    std::uint32_t pid = 0;         ///< Process id.
    std::uint64_t start_ticks = 0; ///< `/proc/<pid>/stat` start time.
    std::string comm{};            ///< Process comm (cold label).
};

/// @brief Resolved allowed device selector.
struct ProbeDeviceIdentity {
    std::string selector{};    ///< Original selector (`nvme:`, `pci:`, `drm:`).
    std::string sysname{};     ///< Sysfs short name (`nvme0`, `card0`, PCI address).
    std::string pci_address{}; ///< PCI address when known.
};

/// @brief Cold-resolved selector tables consumed read-only by collectors.
struct ProbeResolvedSelectors {
    std::vector<ProbeCgroupIdentity> cgroups{};    ///< Up to 64 allowed cgroups.
    std::vector<ProbeProcessIdentity> processes{}; ///< Up to 64 allowed processes.
    std::vector<ProbeDeviceIdentity> devices{};    ///< Up to 32 allowed devices.
};

/// @brief Resolve configured selectors once at startup via read-only `/proc`/`/sys`.
/// @param platform Read-only syscall facade.
/// @param config Validated configuration.
/// @return Resolved tables; unselected/unresolved entries are absent and reported
///         as diagnostics in `unresolved`.
[[nodiscard]] nexigen::core::Result<ProbeResolvedSelectors, std::string>
resolve_probe_selectors(ProbePlatform& platform, const ProbeConfig& config,
                        std::string& unresolved_diagnostics);

/// @brief Verify that a resolved process still has the same `start_ticks`.
/// @param platform Read-only facade.
/// @param identity Stored identity.
/// @return `true` when the original process instance is still alive.
[[nodiscard]] bool probe_process_identity_alive(ProbePlatform& platform,
                                                const ProbeProcessIdentity& identity);

/// @brief Format the process entity label `pid=<pid>;start_ticks=<n>`.
/// @param identity Process identity.
/// @return Entity label text.
[[nodiscard]] std::string probe_process_entity_label(const ProbeProcessIdentity& identity);

/// @brief Map a cgroup to a suite entity label when the prerequisite contract
///        provides one; otherwise returns `"unknown"` and keeps raw cgroup label.
/// @param cgroup Resolved cgroup identity.
/// @return Entity label.
[[nodiscard]] std::string probe_cgroup_entity_label(const ProbeCgroupIdentity& cgroup);

} // namespace nexigen::tools::probe
