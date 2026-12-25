// nexigen::observe — thin adapter over nexigen::tools::host
// (change host-facts-layer; design D4).
#include "nexigen/observe/host_collector.hpp"

#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nexigen/tools/host/host_fact_types.hpp>
#include <nexigen/tools/host/host_facts_collector.hpp>
#include <nexigen/tools/host/host_source_registry.hpp>

namespace nexigen::observe {

namespace {

namespace host = nexigen::tools::host;

host::HostFactsOptions to_facts_options(const HostCollectorOptions& options) {
    host::HostFactsOptions facts{};
    facts.proc_root = options.proc_root;
    facts.sys_root = options.sys_root;
    facts.irq_per_cpu_rate = options.irq_per_cpu_rate;
    facts.irq_total_rate = options.irq_total_rate;
    facts.softirq_per_cpu_rate = options.softirq_per_cpu_rate;
    facts.imbalance_factor = options.imbalance_factor;
    facts.imbalance_min_rate = options.imbalance_min_rate;
    facts.rt_cpus = options.rt_cpus;
    facts.enable_observe_rich = true;
    facts.evaluate_warnings = true;
    return facts;
}

std::uint64_t current_mono_ns() noexcept {
    timespec now{};
    static_cast<void>(::clock_gettime(CLOCK_MONOTONIC_RAW, &now));
    return static_cast<std::uint64_t>(now.tv_sec) * 1000000000ULL +
           static_cast<std::uint64_t>(now.tv_nsec);
}

template <typename List> nlohmann::json kv_to_json(const List& list) {
    nlohmann::json out = nlohmann::json::object();
    for (std::uint16_t i = 0U; i < list.count; ++i) {
        out[std::string(list.entries[i].key.view())] = std::string(list.entries[i].value.view());
    }
    return out;
}

nlohmann::json rows_to_json(const host::HostInterruptRows& rows) {
    nlohmann::json out = nlohmann::json::object();
    for (std::uint16_t r = 0U; r < rows.count; ++r) {
        const host::HostInterruptRow& row = rows.rows[r];
        nlohmann::json counts = nlohmann::json::array();
        nlohmann::json rates = nlohmann::json::array();
        for (std::uint16_t c = 0U; c < row.cpu_count && c < host::HostFactCaps::interrupt_cpus;
             ++c) {
            counts.push_back(row.counts[c]);
            rates.push_back(row.rates[c]);
        }
        nlohmann::json entry = nlohmann::json::object();
        entry["counts"] = std::move(counts);
        entry["rates_per_s"] = std::move(rates);
        out[std::string(row.key.view())] = std::move(entry);
    }
    return out;
}

nlohmann::json cpu_processor_to_json(const host::HostCpuinfoProcessor& proc) {
    nlohmann::json item = nlohmann::json::object();
    if (proc.has_id) {
        item["id"] = proc.id;
    }
    if (proc.has_vendor) {
        item["vendor"] = std::string(proc.vendor.view());
    }
    if (proc.has_mhz) {
        item["mhz"] = proc.mhz;
    }
    return item;
}

nlohmann::json cpu_entry_to_json(const host::HostCpuEntry& entry) {
    nlohmann::json info = nlohmann::json::object();
    for (std::uint16_t a = 0U; a < entry.topology.count; ++a) {
        info[std::string(entry.topology.entries[a].key.view())] =
            std::string(entry.topology.entries[a].value.view());
    }
    if (entry.has_caches) {
        nlohmann::json caches = nlohmann::json::array();
        for (std::uint16_t c = 0U; c < entry.cache_count; ++c) {
            caches.push_back(kv_to_json(entry.caches[c].attrs));
        }
        info["caches"] = std::move(caches);
    }
    if (entry.cpufreq.count > 0U) {
        info["cpufreq"] = kv_to_json(entry.cpufreq);
    }
    if (entry.has_cpuidle) {
        nlohmann::json states = nlohmann::json::array();
        for (std::uint16_t s = 0U; s < entry.cpuidle_count; ++s) {
            states.push_back(kv_to_json(entry.cpuidle[s].attrs));
        }
        info["cpuidle"] = std::move(states);
    }
    if (entry.has_microcode) {
        info["microcode"] = std::string(entry.microcode.view());
    }
    return info;
}

nlohmann::json cpu_to_json(const host::HostCpuSection& cpu) {
    nlohmann::json section = nlohmann::json::object();
    if (!cpu.has_cpuinfo) {
        return section;
    }
    section["model"] = std::string(cpu.model.view());
    nlohmann::json processors = nlohmann::json::array();
    for (std::uint16_t i = 0U; i < cpu.processor_count; ++i) {
        processors.push_back(cpu_processor_to_json(cpu.processors[i]));
    }
    section["processors"] = std::move(processors);
    if (cpu.has_cpus) {
        nlohmann::json cpus = nlohmann::json::object();
        for (std::uint16_t i = 0U; i < cpu.cpu_count; ++i) {
            const host::HostCpuEntry& entry = cpu.cpus[i];
            cpus[std::string(entry.name.view())] = cpu_entry_to_json(entry);
        }
        section["cpus"] = std::move(cpus);
    }
    for (std::uint16_t a = 0U; a < cpu.direct_attrs.count; ++a) {
        section[std::string(cpu.direct_attrs.entries[a].key.view())] =
            std::string(cpu.direct_attrs.entries[a].value.view());
    }
    if (cpu.has_vulnerabilities) {
        section["vulnerabilities"] = kv_to_json(cpu.vulnerabilities);
    }
    if (cpu.has_numa) {
        nlohmann::json numa = nlohmann::json::array();
        for (std::uint16_t i = 0U; i < cpu.numa_count; ++i) {
            nlohmann::json item = nlohmann::json::object();
            item["node"] = std::string(cpu.numa[i].node.view());
            item["cpulist"] = std::string(cpu.numa[i].cpulist.view());
            numa.push_back(std::move(item));
        }
        section["numa"] = std::move(numa);
    }
    return section;
}

nlohmann::json interrupts_to_json(const host::HostInterruptSection& interrupts) {
    nlohmann::json section = nlohmann::json::object();
    section["interrupts"] = rows_to_json(interrupts.interrupts);
    section["softirqs"] = rows_to_json(interrupts.softirqs);
    nlohmann::json affinity = nlohmann::json::object();
    for (std::uint16_t i = 0U; i < interrupts.affinity_count; ++i) {
        const host::HostIrqAffinityEntry& entry = interrupts.affinity[i];
        affinity[std::string(entry.irq.view())] = kv_to_json(entry.attrs);
    }
    section["irq_affinity"] = std::move(affinity);
    nlohmann::json pcie = nlohmann::json::array();
    for (std::uint16_t i = 0U; i < interrupts.pcie_count; ++i) {
        const host::HostPcieEntry& entry = interrupts.pcie[i];
        nlohmann::json item = nlohmann::json::object();
        item["device"] = std::string(entry.device.view());
        for (std::uint16_t a = 0U; a < entry.attrs.count; ++a) {
            item[std::string(entry.attrs.entries[a].key.view())] =
                std::string(entry.attrs.entries[a].value.view());
        }
        pcie.push_back(std::move(item));
    }
    section["pcie"] = std::move(pcie);
    return section;
}

nlohmann::json sensors_to_json(const host::HostSensorSection& sensors) {
    nlohmann::json section = nlohmann::json::object();
    nlohmann::json thermal = nlohmann::json::array();
    for (std::uint16_t i = 0U; i < sensors.thermal_count; ++i) {
        const host::HostThermalZoneEntry& zone = sensors.thermal[i];
        nlohmann::json entry = nlohmann::json::object();
        entry["name"] = std::string(zone.name.view());
        for (std::uint16_t a = 0U; a < zone.attrs.count; ++a) {
            const std::string key(zone.attrs.entries[a].key.view());
            const std::string value(zone.attrs.entries[a].value.view());
            if (key == "temp") {
                entry["temp_millicelsius"] = std::strtoll(value.c_str(), nullptr, 10);
            }
            entry[key] = value;
        }
        thermal.push_back(std::move(entry));
    }
    section["thermal"] = std::move(thermal);
    nlohmann::json hwmon = nlohmann::json::array();
    for (std::uint16_t i = 0U; i < sensors.hwmon_count; ++i) {
        const host::HostHwmonEntry& entry = sensors.hwmon[i];
        nlohmann::json item = nlohmann::json::object();
        item["name"] = std::string(entry.name.view());
        for (std::uint16_t a = 0U; a < entry.attrs.count; ++a) {
            item[std::string(entry.attrs.entries[a].key.view())] =
                std::string(entry.attrs.entries[a].value.view());
        }
        hwmon.push_back(std::move(item));
    }
    section["hwmon"] = std::move(hwmon);
    nlohmann::json rapl = nlohmann::json::array();
    for (std::uint16_t i = 0U; i < sensors.rapl_count; ++i) {
        const host::HostRaplEntry& entry = sensors.rapl[i];
        nlohmann::json item = nlohmann::json::object();
        item["name"] = std::string(entry.name.view());
        for (std::uint16_t a = 0U; a < entry.attrs.count; ++a) {
            item[std::string(entry.attrs.entries[a].key.view())] =
                std::string(entry.attrs.entries[a].value.view());
        }
        rapl.push_back(std::move(item));
    }
    section["rapl"] = std::move(rapl);
    nlohmann::json supplies = nlohmann::json::array();
    for (std::uint16_t i = 0U; i < sensors.power_supply_count; ++i) {
        const host::HostPowerSupplyEntry& entry = sensors.power_supply[i];
        nlohmann::json item = nlohmann::json::object();
        item["name"] = std::string(entry.name.view());
        for (std::uint16_t a = 0U; a < entry.attrs.count; ++a) {
            item[std::string(entry.attrs.entries[a].key.view())] =
                std::string(entry.attrs.entries[a].value.view());
        }
        supplies.push_back(std::move(item));
    }
    section["power_supply"] = std::move(supplies);
    static constexpr const char* kEdacAttrs[] = {"ce_count", "ue_count", "ce_noinfo_count",
                                                 "ue_noinfo_count"};
    nlohmann::json edac = nlohmann::json::array();
    for (std::uint16_t i = 0U; i < sensors.edac_count; ++i) {
        const host::HostEdacEntry& entry = sensors.edac[i];
        nlohmann::json item = nlohmann::json::object();
        item["name"] = std::string(entry.name.view());
        for (std::size_t a = 0U; a < 4U; ++a) {
            if (entry.has[a]) {
                item[kEdacAttrs[a]] = entry.values[a];
            }
        }
        edac.push_back(std::move(item));
    }
    section["edac"] = std::move(edac);
    nlohmann::json aer = nlohmann::json::array();
    for (std::uint16_t i = 0U; i < sensors.aer_count; ++i) {
        const host::HostAerEntry& entry = sensors.aer[i];
        nlohmann::json item = nlohmann::json::object();
        item["device"] = std::string(entry.device.view());
        for (std::uint16_t a = 0U; a < entry.attrs.count; ++a) {
            item[std::string(entry.attrs.entries[a].key.view())] =
                std::string(entry.attrs.entries[a].value.view());
        }
        aer.push_back(std::move(item));
    }
    section["pci_aer"] = std::move(aer);
    return section;
}

nlohmann::json inventory_to_json(const host::HostInventorySection& inventory) {
    nlohmann::json section = nlohmann::json::object();
    nlohmann::json iommu = nlohmann::json::array();
    for (std::uint16_t i = 0U; i < inventory.iommu_count; ++i) {
        const host::HostIommuGroup& group = inventory.iommu[i];
        nlohmann::json item = nlohmann::json::object();
        item["group"] = std::string(group.group.view());
        nlohmann::json devices = nlohmann::json::array();
        for (std::uint16_t d = 0U; d < group.device_count; ++d) {
            devices.push_back(std::string(group.devices[d].view()));
        }
        item["devices"] = std::move(devices);
        iommu.push_back(std::move(item));
    }
    section["iommu"] = std::move(iommu);
    auto add_entries = [&](const char* key, const host::HostInventoryEntry* entries,
                           std::uint16_t count) {
        nlohmann::json array = nlohmann::json::array();
        for (std::uint16_t i = 0U; i < count; ++i) {
            nlohmann::json item = nlohmann::json::object();
            item["name"] = std::string(entries[i].name.view());
            for (std::uint16_t a = 0U; a < entries[i].attrs.count; ++a) {
                item[std::string(entries[i].attrs.entries[a].key.view())] =
                    std::string(entries[i].attrs.entries[a].value.view());
            }
            array.push_back(std::move(item));
        }
        section[key] = std::move(array);
    };
    add_entries("nvme", inventory.nvme.data(), inventory.nvme_count);
    add_entries("iio", inventory.iio.data(), inventory.iio_count);
    add_entries("ptp", inventory.ptp.data(), inventory.ptp_count);
    add_entries("usb", inventory.usb.data(), inventory.usb_count);
    add_entries("block", inventory.block.data(), inventory.block_count);
    add_entries("net", inventory.net.data(), inventory.net_count);
    section["dmi"] = kv_to_json(inventory.dmi);
    return section;
}

HostWarningKind warning_kind(host::HostWarningKind kind) noexcept {
    switch (kind) {
        case host::HostWarningKind::IrqRate:         return HostWarningKind::IrqRate;
        case host::HostWarningKind::IrqImbalance:    return HostWarningKind::IrqImbalance;
        case host::HostWarningKind::SoftirqRate:     return HostWarningKind::SoftirqRate;
        case host::HostWarningKind::RtCoreOverlap:   return HostWarningKind::RtCoreOverlap;
        case host::HostWarningKind::SensorThreshold: return HostWarningKind::SensorThreshold;
    }
    return HostWarningKind::IrqRate;
}

void add_status(HostSnapshot& snapshot, std::string_view id, std::string_view path, bool ok,
                std::string_view error_class, std::uint64_t now_mono_ns) {
    HostSourceStatus status{};
    status.id = std::string(id);
    status.path = std::string(path);
    status.available = ok;
    status.error_class = ok ? "none" : std::string(error_class);
    status.detail.clear();
    status.last_update_mono_ns = ok ? now_mono_ns : 0U;
    snapshot.sources.push_back(std::move(status));
}

const host::HostSourceStatus& source_status(const host::HostFactsSnapshot& facts,
                                            host::HostSourceId id) noexcept {
    return facts.sources[host::host_source_index(id)];
}

void add_file_status(HostSnapshot& snapshot, std::string_view status_id,
                     const host::HostFactsSnapshot& facts, host::HostSourceId source,
                     std::uint64_t now_mono_ns) {
    const host::HostSourceStatus& status = source_status(facts, source);
    add_status(snapshot, status_id, status.path.view(), status.available,
               host::to_string(status.error), now_mono_ns);
}

void add_dir_status(HostSnapshot& snapshot, std::string_view status_id,
                    const host::HostFactsSnapshot& facts, host::HostSourceId source,
                    std::uint64_t now_mono_ns) {
    const host::HostSourceStatus& status = source_status(facts, source);
    add_status(snapshot, status_id, status.path.view(), status.available,
               status.available ? std::string_view("none") : std::string_view("missing"),
               now_mono_ns);
}

} // namespace

struct HostCollector::Impl {
    HostCollectorOptions options{};
    host::HostFactsCollector shared;

    explicit Impl(HostCollectorOptions opts)
        : options(std::move(opts)), shared(to_facts_options(options)) {}
};

HostCollector::HostCollector(HostCollectorOptions options)
    : impl_(std::make_unique<Impl>(std::move(options))) {}

HostCollector::~HostCollector() = default;
HostCollector::HostCollector(HostCollector&&) noexcept = default;
HostCollector& HostCollector::operator=(HostCollector&&) noexcept = default;

const HostCollectorOptions& HostCollector::options() const noexcept {
    return impl_->options;
}

HostSnapshot HostCollector::collect(std::uint64_t now_mono_ns) {
    const std::uint64_t now = now_mono_ns == 0U ? current_mono_ns() : now_mono_ns;
    HostSnapshot snapshot{};
    snapshot.generated_mono_ns = now;
    const host::HostFactsSnapshot& facts = impl_->shared.collect(now);

    if (facts.cpu_refreshed) {
        add_file_status(snapshot, "cpu", facts, host::HostSourceId::ProcCpuinfo, now);
    } else {
        const host::HostSourceStatus& status =
            source_status(facts, host::HostSourceId::ProcCpuinfo);
        add_status(snapshot, "cpu", status.path.view(), true, "none", now);
    }
    add_file_status(snapshot, "interrupts", facts, host::HostSourceId::ProcInterrupts, now);
    add_file_status(snapshot, "softirqs", facts, host::HostSourceId::ProcSoftirqs, now);
    add_dir_status(snapshot, "irq_affinity", facts, host::HostSourceId::ProcIrq, now);

    if (facts.sensors_refreshed) {
        add_dir_status(snapshot, "thermal", facts, host::HostSourceId::SysThermal, now);
        add_dir_status(snapshot, "hwmon", facts, host::HostSourceId::SysHwmon, now);
        add_dir_status(snapshot, "rapl", facts, host::HostSourceId::SysPowercap, now);
        add_dir_status(snapshot, "power_supply", facts, host::HostSourceId::SysPowerSupply, now);
        add_dir_status(snapshot, "edac", facts, host::HostSourceId::SysEdac, now);
        add_dir_status(snapshot, "pci_aer", facts, host::HostSourceId::SysPciAer, now);
    }
    if (facts.inventory_refreshed) {
        add_dir_status(snapshot, "iommu", facts, host::HostSourceId::SysIommu, now);
        add_dir_status(snapshot, "nvme", facts, host::HostSourceId::SysNvme, now);
        add_dir_status(snapshot, "iio", facts, host::HostSourceId::SysIio, now);
        add_dir_status(snapshot, "ptp", facts, host::HostSourceId::SysPtp, now);
        add_dir_status(snapshot, "usb", facts, host::HostSourceId::SysUsb, now);
        add_dir_status(snapshot, "block", facts, host::HostSourceId::SysBlock, now);
        add_dir_status(snapshot, "net", facts, host::HostSourceId::SysNet, now);
        add_dir_status(snapshot, "dmi", facts, host::HostSourceId::SysDmi, now);
    }

    snapshot.warnings.reserve(facts.warning_count);
    for (std::uint16_t i = 0U; i < facts.warning_count; ++i) {
        const host::HostWarning& source = facts.warnings[i];
        HostWarning warning{};
        warning.kind = warning_kind(source.kind);
        warning.subject = std::string(source.subject.view());
        warning.detail = std::string(source.detail.view());
        warning.cpu = source.cpu;
        warning.value = source.value;
        warning.threshold = source.threshold;
        warning.mono_ns = source.mono_ns;
        snapshot.warnings.push_back(std::move(warning));
    }
    snapshot.cpu = cpu_to_json(facts.cpu);
    snapshot.interrupts = interrupts_to_json(facts.interrupts);
    snapshot.sensors = sensors_to_json(facts.sensors);
    snapshot.inventory = inventory_to_json(facts.inventory);
    return snapshot;
}

} // namespace nexigen::observe
