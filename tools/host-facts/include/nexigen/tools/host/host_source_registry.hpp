// nexigen::tools::host — explicit read-only procfs/sysfs source registry
// (change host-facts-layer; design D2).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "nexigen/tools/host/host_fact_types.hpp"

namespace nexigen::tools::host {

/// @brief Stable ids for every procfs/sysfs source the shared layer reads.
enum class HostSourceId : std::uint8_t {
    ProcStat = 0,
    ProcLoadavg,
    ProcMeminfo,
    ProcDiskstats,
    ProcNetDev,
    ProcInterrupts,
    ProcSoftirqs,
    ProcIrq,
    ProcCpuinfo,
    SysCpuCache,
    SysCpufreq,
    SysCpuidle,
    SysNuma,
    SysThermal,
    SysPowerSupply,
    SysHwmon,
    SysPowercap,
    SysEdac,
    SysPci,
    SysPciAer,
    SysDmi,
    SysUsb,
    SysBlock,
    SysNet,
    SysNvme,
    SysIommu,
    SysIio,
    SysPtp,
    Count,
};

/// @brief One read-only source descriptor.
struct HostSourceDescriptor {
    const char* id;
    const char* root;
    const char* path;
    bool read_only;
};

inline constexpr std::size_t kHostSourceCount = static_cast<std::size_t>(HostSourceId::Count);

static_assert(kHostSourceCount == 28U, "host source registry count drift");

/// @brief Single descriptor table defined in host_source_registry.cpp.
extern const HostSourceDescriptor kHostSources[kHostSourceCount];

/// @brief Descriptor for one source id.
[[nodiscard]] const HostSourceDescriptor& host_source(HostSourceId id) noexcept;

/// @brief Index into the source id enum.
[[nodiscard]] constexpr std::size_t host_source_index(HostSourceId id) noexcept {
    return static_cast<std::size_t>(id);
}

} // namespace nexigen::tools::host
