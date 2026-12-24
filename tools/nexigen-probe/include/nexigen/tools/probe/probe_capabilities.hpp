// nexigen::tools::probe — least-privilege capability planning and dropping.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include <nexigen/core/result.hpp>

#include "nexigen/tools/probe/probe_config.hpp"
#include "nexigen/tools/probe/probe_platform.hpp"

namespace nexigen::tools::probe {

/// @brief Linux capability numbers used by the probe.
inline constexpr std::uint32_t probe_cap_setgid = 6;
inline constexpr std::uint32_t probe_cap_setuid = 7;
inline constexpr std::uint32_t probe_cap_setpcap = 8;
inline constexpr std::uint32_t probe_cap_sys_ptrace = 19;
inline constexpr std::uint32_t probe_cap_sys_admin = 21;
inline constexpr std::uint32_t probe_cap_perfmon = 38;
inline constexpr std::uint32_t probe_cap_bpf = 39;

/// @brief Bit mask for one Linux capability number.
/// @param capability Capability number (0..63).
/// @return Single-bit mask or zero out of range.
[[nodiscard]] constexpr std::uint64_t probe_capability_bit(std::uint32_t capability) noexcept {
    return capability < 64U ? (1ULL << capability) : 0ULL;
}

/// @brief Canonical spelling of a capability used in diagnostics.
/// @param capability Capability number.
/// @return Static name (`CAP_PERFMON`, `CAP_BPF`, `CAP_SYS_ADMIN`, `CAP_SYS_PTRACE`, ...).
[[nodiscard]] std::string_view probe_capability_name(std::uint32_t capability) noexcept;

/// @brief Capability assessment derived from enabled sources and effective caps.
struct ProbeCapabilityAssessment {
    std::uint64_t effective_caps = 0;      ///< Effective capability bits.
    std::uint64_t permitted_caps = 0;      ///< Permitted capability bits.
    std::uint64_t required_caps = 0;       ///< Capabilities required before initialization.
    std::uint64_t missing_caps = 0;        ///< Required capabilities not effective.
    std::uint8_t blocked_sources_mask = 0; ///< Source bits lacking required caps.
    bool root_euid = false;                ///< Effective uid is 0.
    bool has_all_required = true;          ///< No required capability is missing.
    std::string diagnostic;                ///< Typed least-privilege diagnostic.

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror.
[[nodiscard]] std::string to_string(const ProbeCapabilityAssessment& value);

/// @brief Probe effective capabilities and map them to enabled sources.
/// @param platform Syscall facade.
/// @param config Probe configuration.
/// @return Assessment or `SystemError` when capability probing fails.
[[nodiscard]] nexigen::core::Result<ProbeCapabilityAssessment, nexigen::core::ErrorCode>
assess_capabilities(ProbePlatform& platform, const ProbeConfig& config);

/// @brief Clear capabilities not needed for ongoing work, drop bounding caps,
///        set `no_new_privs`, and apply optional uid/gid drop.
/// @param platform Syscall facade.
/// @param config Probe configuration.
/// @param retain_admin Retain `CAP_SYS_ADMIN` for ongoing NVMe admin ioctls.
/// @return `Ok` on success or typed failure.
[[nodiscard]] nexigen::core::Status
drop_capabilities_after_init(ProbePlatform& platform, const ProbeConfig& config, bool retain_admin);

/// @brief Whether any enabled source needs an ongoing capability after init.
/// @param config Probe configuration.
/// @return `true` only when NVMe admin path retains `CAP_SYS_ADMIN`.
[[nodiscard]] bool config_retains_capability_after_init(const ProbeConfig& config) noexcept;

} // namespace nexigen::tools::probe
