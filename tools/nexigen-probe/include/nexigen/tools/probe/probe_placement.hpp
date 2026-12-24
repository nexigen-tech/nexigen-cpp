// nexigen::tools::probe — per-role thread placement resolution and application.
#pragma once

#include <cstdint>
#include <string_view>

#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/tools/probe/protocol/probe_placement_status.hpp>

#include "nexigen/tools/probe/probe_config.hpp"
#include "nexigen/tools/probe/probe_platform.hpp"

namespace nexigen::tools::probe {

/// @brief Probe thread role bit positions in `ProbePlacementStatus`.
enum class ProbeThreadRole : std::uint8_t {
    Main = 0,          ///< Main/startup role.
    Dispatcher = 1,    ///< Dispatcher thread.
    Endpoint = 2,      ///< IPC endpoint event loop.
    OfflineWriter = 3, ///< Offline snapshot writer.
    SourcePmu = 4,     ///< PMU collector.
    SourceResctrl = 5, ///< resctrl collector.
    SourceEbpf = 6,    ///< eBPF collector.
    SourceNvme = 7,    ///< NVMe collector.
    SourceGpu = 8      ///< GPU collector.
};

/// @brief Role bit mask for status reporting.
/// @param role Thread role.
/// @return Bit corresponding to `role`.
[[nodiscard]] constexpr std::uint16_t probe_role_bit(ProbeThreadRole role) noexcept {
    return static_cast<std::uint16_t>(1U << static_cast<std::uint8_t>(role));
}

/// @brief Resolve the effective placement object for one role.
/// @param config Placement configuration.
/// @param role Thread role.
/// @return Effective placement (role override when non-empty, otherwise default).
[[nodiscard]] const ProbeThreadPlacement&
resolve_thread_placement(const ProbePlacementConfig& config, ProbeThreadRole role) noexcept;

/// @brief Build the `ThreadSpec` applied by a role thread before its body.
/// @param config Placement configuration.
/// @param role Thread role.
/// @param name Thread name (<=15 bytes).
/// @return Thread spec with resolved CPUs, `Other`/priority 0 scheduler and apply mode.
[[nodiscard]] runtime::ThreadSpec build_role_thread_spec(const ProbePlacementConfig& config,
                                                         ProbeThreadRole role,
                                                         std::string_view name) noexcept;

/// @brief Apply one role's placement and update applied/failed role masks.
/// @param platform Syscall facade.
/// @param config Placement configuration.
/// @param role Thread role.
/// @param name Thread name.
/// @param status Placement status updated on success/failure.
/// @return `Ok` for success or best-effort failure; the apply error for required failure.
[[nodiscard]] nexigen::core::Status apply_role_placement(ProbePlatform& platform,
                                                         const ProbePlacementConfig& config,
                                                         ProbeThreadRole role,
                                                         std::string_view name,
                                                         protocol::ProbePlacementStatus& status);

/// @brief Name of one source role for diagnostics.
/// @param role Source role (SourcePmu..SourceGpu).
/// @return Short role name.
[[nodiscard]] std::string_view probe_role_name(ProbeThreadRole role) noexcept;

} // namespace nexigen::tools::probe
