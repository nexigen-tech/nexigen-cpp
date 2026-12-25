// nexigen::tools::host — explicit read-only procfs/sysfs source registry
// (change host-facts-layer; design D2).
#include "nexigen/tools/host/host_source_registry.hpp"

namespace nexigen::tools::host {

const HostSourceDescriptor kHostSources[kHostSourceCount] = {
    {"proc.stat", "proc", "stat", true},
    {"proc.loadavg", "proc", "loadavg", true},
    {"proc.meminfo", "proc", "meminfo", true},
    {"proc.diskstats", "proc", "diskstats", true},
    {"proc.net_dev", "proc", "net/dev", true},
    {"proc.interrupts", "proc", "interrupts", true},
    {"proc.softirqs", "proc", "softirqs", true},
    {"proc.irq", "proc", "irq", true},
    {"proc.cpuinfo", "proc", "cpuinfo", true},
    {"sys.cpu_cache", "sys", "devices/system/cpu", true},
    {"sys.cpufreq", "sys", "devices/system/cpu", true},
    {"sys.cpuidle", "sys", "devices/system/cpu", true},
    {"sys.numa", "sys", "devices/system/node", true},
    {"sys.thermal", "sys", "class/thermal", true},
    {"sys.power_supply", "sys", "class/power_supply", true},
    {"sys.hwmon", "sys", "class/hwmon", true},
    {"sys.powercap", "sys", "class/powercap", true},
    {"sys.edac", "sys", "devices/system/edac", true},
    {"sys.pci", "sys", "bus/pci/devices", true},
    {"sys.pci_aer", "sys", "bus/pci/devices", true},
    {"sys.dmi", "sys", "class/dmi/id", true},
    {"sys.usb", "sys", "bus/usb/devices", true},
    {"sys.block", "sys", "block", true},
    {"sys.net", "sys", "class/net", true},
    {"sys.nvme", "sys", "class/nvme", true},
    {"sys.iommu", "sys", "kernel/iommu_groups", true},
    {"sys.iio", "sys", "bus/iio/devices", true},
    {"sys.ptp", "sys", "class/ptp", true},
};

const HostSourceDescriptor& host_source(HostSourceId id) noexcept {
    const std::size_t index = host_source_index(id);
    if (index >= kHostSourceCount) {
        return kHostSources[0];
    }
    return kHostSources[index];
}

} // namespace nexigen::tools::host
