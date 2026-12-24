// nexigen::tools::probe — L2 metric enum JSON, names and units.
#include <algorithm>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

#include "nexigen/tools/probe/pmu_metric.hpp"
#include "nexigen/tools/probe/pmu_scope.hpp"
#include "nexigen/tools/probe/resctrl_metric.hpp"
#include "nexigen/tools/probe/ebpf_metric.hpp"
#include "nexigen/tools/probe/nvme_metric.hpp"
#include "nexigen/tools/probe/gpu_metric.hpp"

namespace nexigen::tools::probe {

void to_json(nlohmann::json& j, PmuMetric value) {
    core::mandate::enum_to_json(j, value);
}
void from_json(const nlohmann::json& j, PmuMetric& value) noexcept {
    core::mandate::enum_from_json(j, value);
}
std::string_view metric_name(PmuMetric value) noexcept {
    switch (value) {
        case PmuMetric::L1dReferences:      return "pmu.l1d_references";
        case PmuMetric::L1dMisses:          return "pmu.l1d_misses";
        case PmuMetric::LlcReferences:      return "pmu.llc_references";
        case PmuMetric::LlcMisses:          return "pmu.llc_misses";
        case PmuMetric::BranchInstructions: return "pmu.branch_instructions";
        case PmuMetric::BranchMisses:       return "pmu.branch_misses";
        case PmuMetric::Cycles:             return "pmu.cycles";
        case PmuMetric::Instructions:       return "pmu.instructions";
    }
    return "unknown";
}
std::string_view metric_unit(PmuMetric value) noexcept {
    switch (value) {
        case PmuMetric::L1dReferences:      return "count";
        case PmuMetric::L1dMisses:          return "count";
        case PmuMetric::LlcReferences:      return "count";
        case PmuMetric::LlcMisses:          return "count";
        case PmuMetric::BranchInstructions: return "count";
        case PmuMetric::BranchMisses:       return "count";
        case PmuMetric::Cycles:             return "count";
        case PmuMetric::Instructions:       return "count";
    }
    return "";
}

void to_json(nlohmann::json& j, PmuScope value) {
    core::mandate::enum_to_json(j, value);
}
void from_json(const nlohmann::json& j, PmuScope& value) noexcept {
    core::mandate::enum_from_json(j, value);
}
std::string_view metric_name(PmuScope value) noexcept {
    switch (value) {
        case PmuScope::Cpu:     return "cpu";
        case PmuScope::Cgroup:  return "cgroup";
        case PmuScope::Process: return "process";
    }
    return "unknown";
}
std::string_view metric_unit(PmuScope value) noexcept {
    switch (value) {
        case PmuScope::Cpu:     return "";
        case PmuScope::Cgroup:  return "";
        case PmuScope::Process: return "";
    }
    return "";
}

void to_json(nlohmann::json& j, ResctrlMetric value) {
    core::mandate::enum_to_json(j, value);
}
void from_json(const nlohmann::json& j, ResctrlMetric& value) noexcept {
    core::mandate::enum_from_json(j, value);
}
std::string_view metric_name(ResctrlMetric value) noexcept {
    switch (value) {
        case ResctrlMetric::LlcOccupancyBytes: return "resctrl.llc_occupancy_bytes";
        case ResctrlMetric::MbmTotalBytes:     return "resctrl.mbm_total_bytes";
        case ResctrlMetric::MbmLocalBytes:     return "resctrl.mbm_local_bytes";
    }
    return "unknown";
}
std::string_view metric_unit(ResctrlMetric value) noexcept {
    switch (value) {
        case ResctrlMetric::LlcOccupancyBytes: return "bytes";
        case ResctrlMetric::MbmTotalBytes:     return "bytes";
        case ResctrlMetric::MbmLocalBytes:     return "bytes";
    }
    return "";
}

void to_json(nlohmann::json& j, EbpfMetric value) {
    core::mandate::enum_to_json(j, value);
}
void from_json(const nlohmann::json& j, EbpfMetric& value) noexcept {
    core::mandate::enum_from_json(j, value);
}
std::string_view metric_name(EbpfMetric value) noexcept {
    switch (value) {
        case EbpfMetric::NetworkRxBytes:  return "ebpf.network_rx_bytes";
        case EbpfMetric::NetworkTxBytes:  return "ebpf.network_tx_bytes";
        case EbpfMetric::BlockReadBytes:  return "ebpf.block_read_bytes";
        case EbpfMetric::BlockWriteBytes: return "ebpf.block_write_bytes";
        case EbpfMetric::OffCpuNs:        return "ebpf.off_cpu_ns";
    }
    return "unknown";
}
std::string_view metric_unit(EbpfMetric value) noexcept {
    switch (value) {
        case EbpfMetric::NetworkRxBytes:  return "bytes";
        case EbpfMetric::NetworkTxBytes:  return "bytes";
        case EbpfMetric::BlockReadBytes:  return "bytes";
        case EbpfMetric::BlockWriteBytes: return "bytes";
        case EbpfMetric::OffCpuNs:        return "ns";
    }
    return "";
}

void to_json(nlohmann::json& j, NvmeMetric value) {
    core::mandate::enum_to_json(j, value);
}
void from_json(const nlohmann::json& j, NvmeMetric& value) noexcept {
    core::mandate::enum_from_json(j, value);
}
std::string_view metric_name(NvmeMetric value) noexcept {
    switch (value) {
        case NvmeMetric::DataUnitsRead:      return "nvme.data_units_read";
        case NvmeMetric::DataUnitsWritten:   return "nvme.data_units_written";
        case NvmeMetric::HostReadCommands:   return "nvme.host_read_commands";
        case NvmeMetric::HostWriteCommands:  return "nvme.host_write_commands";
        case NvmeMetric::TemperatureCelsius: return "nvme.temperature_celsius";
        case NvmeMetric::PercentageUsed:     return "nvme.percentage_used";
        case NvmeMetric::MediaErrors:        return "nvme.media_errors";
        case NvmeMetric::CriticalWarning:    return "nvme.critical_warning";
    }
    return "unknown";
}
std::string_view metric_unit(NvmeMetric value) noexcept {
    switch (value) {
        case NvmeMetric::DataUnitsRead:      return "units";
        case NvmeMetric::DataUnitsWritten:   return "units";
        case NvmeMetric::HostReadCommands:   return "count";
        case NvmeMetric::HostWriteCommands:  return "count";
        case NvmeMetric::TemperatureCelsius: return "celsius";
        case NvmeMetric::PercentageUsed:     return "percent";
        case NvmeMetric::MediaErrors:        return "count";
        case NvmeMetric::CriticalWarning:    return "bitmask";
    }
    return "";
}

void to_json(nlohmann::json& j, GpuMetric value) {
    core::mandate::enum_to_json(j, value);
}
void from_json(const nlohmann::json& j, GpuMetric& value) noexcept {
    core::mandate::enum_from_json(j, value);
}
std::string_view metric_name(GpuMetric value) noexcept {
    switch (value) {
        case GpuMetric::UtilizationPercent: return "gpu.utilization_percent";
        case GpuMetric::MemoryUsedBytes:    return "gpu.memory_used_bytes";
        case GpuMetric::MemoryTotalBytes:   return "gpu.memory_total_bytes";
        case GpuMetric::TemperatureCelsius: return "gpu.temperature_celsius";
        case GpuMetric::PowerWatts:         return "gpu.power_watts";
    }
    return "unknown";
}
std::string_view metric_unit(GpuMetric value) noexcept {
    switch (value) {
        case GpuMetric::UtilizationPercent: return "percent";
        case GpuMetric::MemoryUsedBytes:    return "bytes";
        case GpuMetric::MemoryTotalBytes:   return "bytes";
        case GpuMetric::TemperatureCelsius: return "celsius";
        case GpuMetric::PowerWatts:         return "watts";
    }
    return "";
}

} // namespace nexigen::tools::probe
