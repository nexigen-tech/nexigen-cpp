// nexigen::tools::probe — read-only GPU sysfs/procfs/hwmon collector.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include <nexigen/tools/probe/protocol/probe_degradation_reason.hpp>
#include <nexigen/tools/probe/protocol/probe_source_state.hpp>

#include "nexigen/tools/probe/probe_config.hpp"
#include "nexigen/tools/probe/probe_identity.hpp"
#include "nexigen/tools/probe/probe_l2_source.hpp"
#include "nexigen/tools/probe/probe_platform.hpp"

namespace nexigen::tools::probe {

/// @brief Maximum allowed GPU devices (selector cap 32).
inline constexpr std::size_t probe_gpu_max_devices = 32;

/// @brief One discovered read-only GPU device.
struct ProbeGpuDevice {
    char card[32]{};            ///< DRM card name (`card0`).
    char util_path[256]{};      ///< Utilization attribute path.
    char mem_used_path[256]{};  ///< VRAM used path.
    char mem_total_path[256]{}; ///< VRAM total path.
    char temp_path[256]{};      ///< hwmon temperature path.
    char power_path[256]{};     ///< hwmon power path.
    bool has_util = false;
    bool has_mem_used = false;
    bool has_mem_total = false;
    bool has_temp = false;
    bool has_power = false;
    bool supported = false;
};

/// @brief GPU collector state.
struct ProbeGpuCollector {
    ProbeGpuDevice devices[probe_gpu_max_devices]{};
    std::size_t device_count = 0;
    protocol::ProbeSourceState state = protocol::ProbeSourceState::Disabled;
    protocol::ProbeDegradationReason reason = protocol::ProbeDegradationReason::DisabledByConfig;
    std::string diagnostic{};
};

/// @brief Discover allowed GPU devices and readable attributes (no vendor SDK).
/// @param collector Collector state.
/// @param platform Read-only facade.
/// @param config Probe configuration.
/// @param selectors Resolved selector tables.
/// @return `Ok` or `InvalidArgument`.
[[nodiscard]] nexigen::core::Status
gpu_collector_initialize(ProbeGpuCollector& collector, ProbePlatform& platform,
                         const ProbeConfig& config, const ProbeResolvedSelectors& selectors);

/// @brief Read available GPU attributes and emit metrics or gaps (no ioctls).
/// @param collector Collector state.
/// @param platform Read-only facade.
/// @param t_mono_ns Monotonic timestamp.
/// @param t_utc_ns UTC timestamp.
/// @param utc_valid Whether UTC is valid.
/// @param sequence Per-source sequence counter.
/// @param emit Sample emitter.
/// @param emit_context Emitter context.
/// @return `Ok` on tick completion.
[[nodiscard]] nexigen::core::Status
gpu_collector_sample(ProbeGpuCollector& collector, ProbePlatform& platform, std::int64_t t_mono_ns,
                     std::uint64_t t_utc_ns, bool utc_valid, std::uint64_t& sequence,
                     ProbeSampleEmitter emit, void* emit_context) noexcept;

} // namespace nexigen::tools::probe
