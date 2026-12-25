// nexigen::tools::bridge — thin adapter over nexigen::tools::host
// (change host-facts-layer; design D4).
#include "nexigen/tools/bridge/l1_collector.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>

#include <nexigen/tools/host/host_fact_types.hpp>
#include <nexigen/tools/host/host_facts_collector.hpp>
#include <nexigen/tools/host/host_source_registry.hpp>

namespace nexigen::tools::bridge {

namespace {

namespace host = nexigen::tools::host;

template <std::size_t N>
void assign_text(std::array<char, N>& dst, std::string_view text) noexcept {
    dst.fill('\0');
    const std::size_t take = std::min(text.size(), N - 1U);
    if (take > 0U) {
        std::memcpy(dst.data(), text.data(), take);
    }
}

void append_sample(L1SampleBatch& batch, L1Source source, std::string_view entity,
                   std::string_view device, std::string_view metric, double value) noexcept {
    if (batch.count >= L1SampleBatch::kMaxSamples || !std::isfinite(value)) {
        return;
    }
    L1MetricSample& sample = batch.samples[batch.count++];
    static constexpr const char* kSourceNames[] = {"cpu",     "memory", "disk",     "net",
                                                   "thermal", "power",  "inventory"};
    assign_text(sample.source, kSourceNames[static_cast<std::size_t>(source)]);
    assign_text(sample.entity, entity);
    assign_text(sample.device, device);
    assign_text(sample.metric, metric);
    sample.value = value;
    batch.available_mask |= l1_source_bit(source);
}

host::HostFactsOptions bridge_options(const std::string& proc_root, const std::string& sys_root) {
    host::HostFactsOptions options{};
    options.proc_root = proc_root;
    options.sys_root = sys_root;
    options.enable_observe_rich = false;
    options.evaluate_warnings = false;
    return options;
}

const host::HostSourceStatus& source_status(const host::HostFactsSnapshot& facts,
                                            host::HostSourceId id) noexcept {
    return facts.sources[host::host_source_index(id)];
}

void emit_cpu(L1SampleBatch& batch, const host::HostFactsSnapshot& facts, bool detail) noexcept {
    const host::HostBridgeCpuFacts& cpu = facts.bridge_cpu;
    const host::HostSourceStatus& status = source_status(facts, host::HostSourceId::ProcStat);
    bool malformed = false;
    if (!status.available) {
        batch.missing_mask |= l1_source_bit(L1Source::Cpu);
        if (status.error != host::HostSourceError::Missing) {
            ++batch.errors;
        }
    } else {
        if (cpu.aggregate_present) {
            append_sample(batch, L1Source::Cpu, "host", {}, "cpu.usage_percent",
                          cpu.aggregate.usage_percent);
        }
        if (detail) {
            for (std::uint16_t i = 0U; i < cpu.cpu_detail_count; ++i) {
                const host::HostBridgeCpuSample& sample = cpu.cpu_details[i];
                const std::string_view entity = sample.entity.view();
                append_sample(batch, L1Source::Cpu, entity, {}, "cpu.usage_percent",
                              sample.usage.usage_percent);
                append_sample(batch, L1Source::Cpu, entity, {}, "cpu.user_percent",
                              sample.usage.user_percent);
                append_sample(batch, L1Source::Cpu, entity, {}, "cpu.system_percent",
                              sample.usage.system_percent);
                append_sample(batch, L1Source::Cpu, entity, {}, "cpu.iowait_percent",
                              sample.usage.iowait_percent);
                append_sample(batch, L1Source::Cpu, entity, {}, "cpu.steal_percent",
                              sample.usage.steal_percent);
                append_sample(batch, L1Source::Cpu, entity, {}, "cpu.time_seconds",
                              sample.usage.time_seconds);
            }
            if (cpu.intr_line_present) {
                if (cpu.intr_line_parse_ok) {
                    append_sample(batch, L1Source::Cpu, "host", {}, "irq.interrupts_total",
                                  static_cast<double>(cpu.intr_total));
                } else {
                    malformed = true;
                    ++batch.errors;
                }
            }
            if (cpu.softirq_line_present) {
                if (cpu.softirq_line_parse_ok) {
                    append_sample(batch, L1Source::Cpu, "host", {}, "softirq.count_total",
                                  static_cast<double>(cpu.softirq_total));
                } else {
                    malformed = true;
                    ++batch.errors;
                }
            }
        }
        if (cpu.stat_malformed) {
            malformed = true;
            batch.errors += cpu.stat_parse_errors;
        }
    }
    if (cpu.loadavg_available) {
        if (!cpu.loadavg_parse_ok) {
            malformed = true;
            ++batch.errors;
        } else {
            append_sample(batch, L1Source::Cpu, "host", {}, "cpu.load1", cpu.load1);
            append_sample(batch, L1Source::Cpu, "host", {}, "cpu.load5", cpu.load5);
            append_sample(batch, L1Source::Cpu, "host", {}, "cpu.load15", cpu.load15);
        }
    }
    if (malformed) {
        batch.malformed_mask |= l1_source_bit(L1Source::Cpu);
    }
}

bool resolve_memory_available(const host::HostBridgeMemoryFacts& memory, bool& have_available,
                              std::uint64_t& available) noexcept {
    if (memory.have_mem_available_key) {
        have_available = true;
        available = memory.available_kib;
        return true;
    }
    if (!memory.have_free || !memory.have_buffers || !memory.have_cached) {
        have_available = false;
        return false;
    }
    available = memory.free_kib + memory.buffers_kib + memory.cached_kib;
    have_available = true;
    return true;
}

void emit_memory_gauges(L1SampleBatch& batch, const host::HostBridgeMemoryFacts& memory,
                        bool have_available, std::uint64_t available) noexcept {
    constexpr std::uint64_t kKib = 1024ULL;
    if (memory.have_total) {
        append_sample(batch, L1Source::Memory, "host", {}, "memory.total_bytes",
                      static_cast<double>(memory.total_kib * kKib));
    }
    if (have_available) {
        append_sample(batch, L1Source::Memory, "host", {}, "memory.available_bytes",
                      static_cast<double>(available * kKib));
    }
    if (memory.have_total && have_available) {
        const std::uint64_t used =
            memory.total_kib >= available ? memory.total_kib - available : 0U;
        append_sample(batch, L1Source::Memory, "host", {}, "memory.used_bytes",
                      static_cast<double>(used * kKib));
    }
    if (memory.have_cached) {
        append_sample(batch, L1Source::Memory, "host", {}, "memory.cached_bytes",
                      static_cast<double>(memory.cached_kib * kKib));
    }
    if (memory.have_buffers) {
        append_sample(batch, L1Source::Memory, "host", {}, "memory.buffers_bytes",
                      static_cast<double>(memory.buffers_kib * kKib));
    }
}

void emit_memory_swap(L1SampleBatch& batch, const host::HostBridgeMemoryFacts& memory) noexcept {
    if (!memory.have_swap_total || !memory.have_swap_free) {
        return;
    }
    constexpr std::uint64_t kKib = 1024ULL;
    const std::uint64_t swap_used = memory.swap_total_kib >= memory.swap_free_kib
                                        ? memory.swap_total_kib - memory.swap_free_kib
                                        : 0U;
    append_sample(batch, L1Source::Memory, "host", {}, "memory.swap_used_bytes",
                  static_cast<double>(swap_used * kKib));
}

void emit_memory(L1SampleBatch& batch, const host::HostFactsSnapshot& facts) noexcept {
    const host::HostSourceStatus& status = source_status(facts, host::HostSourceId::ProcMeminfo);
    if (!status.available) {
        batch.missing_mask |= l1_source_bit(L1Source::Memory);
        if (status.error != host::HostSourceError::Missing) {
            ++batch.errors;
        }
        return;
    }
    const host::HostBridgeMemoryFacts& memory = facts.bridge_memory;
    if (memory.malformed) {
        ++batch.errors;
        batch.malformed_mask |= l1_source_bit(L1Source::Memory);
    }
    bool have_available = false;
    std::uint64_t available = 0U;
    static_cast<void>(resolve_memory_available(memory, have_available, available));
    emit_memory_gauges(batch, memory, have_available, available);
    emit_memory_swap(batch, memory);
}

void emit_disk(L1SampleBatch& batch, const host::HostFactsSnapshot& facts, bool detail) noexcept {
    const host::HostSourceStatus& status = source_status(facts, host::HostSourceId::ProcDiskstats);
    if (!status.available) {
        batch.missing_mask |= l1_source_bit(L1Source::Disk);
        if (status.error != host::HostSourceError::Missing) {
            ++batch.errors;
        }
        return;
    }
    const host::HostBridgeDiskFacts& disk = facts.bridge_disk;
    if (detail) {
        for (std::uint16_t i = 0U; i < disk.detail_count; ++i) {
            const host::HostBridgeDiskEntry& entry = disk.detail[i];
            const std::string_view device = entry.name.view();
            append_sample(batch, L1Source::Disk, "host", device, "disk.read_bytes",
                          static_cast<double>(entry.read_bytes));
            append_sample(batch, L1Source::Disk, "host", device, "disk.write_bytes",
                          static_cast<double>(entry.write_bytes));
            append_sample(batch, L1Source::Disk, "host", device, "disk.io_millis",
                          static_cast<double>(entry.io_millis));
        }
    }
    if (disk.any) {
        append_sample(batch, L1Source::Disk, "host", {}, "disk.read_bytes",
                      static_cast<double>(disk.total_read_bytes));
        append_sample(batch, L1Source::Disk, "host", {}, "disk.write_bytes",
                      static_cast<double>(disk.total_write_bytes));
    } else if (!disk.malformed) {
        batch.missing_mask |= l1_source_bit(L1Source::Disk);
    }
    if (disk.malformed) {
        batch.malformed_mask |= l1_source_bit(L1Source::Disk);
        batch.errors += disk.parse_errors;
    }
}

void emit_net(L1SampleBatch& batch, const host::HostFactsSnapshot& facts, bool detail) noexcept {
    const host::HostSourceStatus& status = source_status(facts, host::HostSourceId::ProcNetDev);
    if (!status.available) {
        batch.missing_mask |= l1_source_bit(L1Source::Net);
        if (status.error != host::HostSourceError::Missing) {
            ++batch.errors;
        }
        return;
    }
    const host::HostBridgeNetFacts& net = facts.bridge_net;
    if (detail) {
        for (std::uint16_t i = 0U; i < net.detail_count; ++i) {
            const host::HostBridgeNetEntry& entry = net.detail[i];
            const std::string_view device = entry.name.view();
            append_sample(batch, L1Source::Net, "host", device, "net.rx_bytes",
                          static_cast<double>(entry.rx_bytes));
            append_sample(batch, L1Source::Net, "host", device, "net.tx_bytes",
                          static_cast<double>(entry.tx_bytes));
            append_sample(batch, L1Source::Net, "host", device, "net.rx_errors",
                          static_cast<double>(entry.rx_errors));
            append_sample(batch, L1Source::Net, "host", device, "net.tx_errors",
                          static_cast<double>(entry.tx_errors));
            append_sample(batch, L1Source::Net, "host", device, "net.rx_dropped",
                          static_cast<double>(entry.rx_dropped));
            append_sample(batch, L1Source::Net, "host", device, "net.tx_dropped",
                          static_cast<double>(entry.tx_dropped));
        }
    }
    if (net.any) {
        append_sample(batch, L1Source::Net, "host", {}, "net.rx_bytes",
                      static_cast<double>(net.rx_bytes));
        append_sample(batch, L1Source::Net, "host", {}, "net.tx_bytes",
                      static_cast<double>(net.tx_bytes));
        append_sample(batch, L1Source::Net, "host", {}, "net.rx_errors",
                      static_cast<double>(net.rx_errors));
        append_sample(batch, L1Source::Net, "host", {}, "net.tx_errors",
                      static_cast<double>(net.tx_errors));
        append_sample(batch, L1Source::Net, "host", {}, "net.rx_dropped",
                      static_cast<double>(net.rx_dropped));
        append_sample(batch, L1Source::Net, "host", {}, "net.tx_dropped",
                      static_cast<double>(net.tx_dropped));
    } else if (!net.malformed) {
        batch.missing_mask |= l1_source_bit(L1Source::Net);
    }
    if (net.malformed) {
        batch.malformed_mask |= l1_source_bit(L1Source::Net);
        batch.errors += net.parse_errors;
    }
}

void emit_thermal(L1SampleBatch& batch, const host::HostFactsSnapshot& facts, bool detail,
                  std::size_t& inventory_thermal_count) noexcept {
    const host::HostSourceStatus& status = source_status(facts, host::HostSourceId::SysThermal);
    bool malformed = false;
    bool any = false;
    double max_celsius = 0.0;
    std::size_t detail_count = 0U;
    if (!status.available) {
        batch.missing_mask |= l1_source_bit(L1Source::Thermal);
        if (status.error != host::HostSourceError::Missing) {
            ++batch.errors;
        }
        return;
    }
    const host::HostSensorSection& sensors = facts.sensors;
    for (std::uint16_t i = 0U; i < sensors.thermal_count; ++i) {
        const host::HostThermalZoneEntry& zone = sensors.thermal[i];
        if (!zone.temp_read_ok || !zone.temp_parse_ok) {
            malformed = true;
            ++batch.errors;
            continue;
        }
        const double celsius = static_cast<double>(zone.temp_parsed) / 1000.0;
        max_celsius = any ? std::max(max_celsius, celsius) : celsius;
        any = true;
        if (detail && detail_count < DetailFamilyCaps::thermal_zones) {
            append_sample(batch, L1Source::Thermal, "host", zone.name.view(),
                          "thermal.temp_celsius", celsius);
            ++detail_count;
            ++inventory_thermal_count;
        }
    }
    if (any) {
        append_sample(batch, L1Source::Thermal, "host", {}, "thermal.max_celsius", max_celsius);
    } else if (!malformed) {
        batch.missing_mask |= l1_source_bit(L1Source::Thermal);
    }
    if (malformed) {
        batch.malformed_mask |= l1_source_bit(L1Source::Thermal);
    }
}

struct PowerEmissionState {
    bool any{false};
    bool malformed{false};
    std::size_t detail_count{0U};
};

void emit_power_supply(L1SampleBatch& batch, const host::HostSensorSection& sensors, bool detail,
                       PowerEmissionState& state) noexcept {
    std::size_t supply_seen = 0U;
    for (std::uint16_t i = 0U; i < sensors.power_supply_count; ++i) {
        if (supply_seen >= DetailFamilyCaps::power_sensors) {
            continue;
        }
        ++supply_seen;
        const host::HostPowerSupplyEntry& entry = sensors.power_supply[i];
        if (!entry.capacity_read_ok) {
            continue;
        }
        if (!entry.capacity_parse_ok) {
            state.malformed = true;
            ++batch.errors;
            continue;
        }
        const bool detail_slot = detail && state.detail_count < DetailFamilyCaps::power_sensors;
        append_sample(batch, L1Source::Power, "host",
                      detail_slot ? entry.name.view() : std::string_view{}, "power.battery_percent",
                      static_cast<double>(entry.capacity_value));
        if (detail_slot) {
            ++state.detail_count;
        }
        state.any = true;
    }
}

void emit_power_hwmon(L1SampleBatch& batch, const host::HostSensorSection& sensors, bool detail,
                      PowerEmissionState& state) noexcept {
    std::size_t hwmon_count = 0U;
    for (std::uint16_t i = 0U; i < sensors.hwmon_count; ++i) {
        const host::HostHwmonEntry& entry = sensors.hwmon[i];
        if (!entry.name.starts_with("hwmon")) {
            continue;
        }
        if (hwmon_count >= DetailFamilyCaps::power_sensors) {
            continue;
        }
        ++hwmon_count;
        if (!entry.power1_read_ok) {
            if (entry.power1_error != host::HostSourceError::Missing) {
                state.malformed = true;
                ++batch.errors;
            }
            continue;
        }
        if (!entry.power1_parse_ok) {
            state.malformed = true;
            ++batch.errors;
            continue;
        }
        const double watts = static_cast<double>(entry.power1_value) / 1'000'000.0;
        append_sample(batch, L1Source::Power, "host", {}, "power.package_watts", watts);
        if (detail && state.detail_count < DetailFamilyCaps::power_sensors) {
            append_sample(batch, L1Source::Power, "host", entry.name.view(), "power.hwmon_watts",
                          watts);
            ++state.detail_count;
        }
        state.any = true;
    }
}

void emit_power_rapl(L1SampleBatch& batch, const host::HostSensorSection& sensors,
                     PowerEmissionState& state) noexcept {
    std::size_t rapl_count = 0U;
    for (std::uint16_t i = 0U; i < sensors.rapl_count; ++i) {
        if (rapl_count >= DetailFamilyCaps::power_sensors) {
            continue;
        }
        ++rapl_count;
        const host::HostRaplEntry& entry = sensors.rapl[i];
        if (!entry.energy_read_ok) {
            if (entry.energy_error != host::HostSourceError::Missing) {
                state.malformed = true;
                ++batch.errors;
            }
            continue;
        }
        if (!entry.energy_parse_ok) {
            state.malformed = true;
            ++batch.errors;
            continue;
        }
        state.any = true;
        if (state.detail_count < DetailFamilyCaps::power_sensors) {
            append_sample(batch, L1Source::Power, "host", entry.name.view(), "power.rapl_energy_uj",
                          static_cast<double>(entry.energy_uj));
            ++state.detail_count;
        }
    }
}

void emit_power(L1SampleBatch& batch, const host::HostFactsSnapshot& facts, bool detail,
                std::size_t& inventory_power_count) noexcept {
    PowerEmissionState state{};
    const host::HostSensorSection& sensors = facts.sensors;
    const bool power_seen = source_status(facts, host::HostSourceId::SysPowerSupply).available;
    const bool hwmon_seen = source_status(facts, host::HostSourceId::SysHwmon).available;
    const bool rapl_seen =
        detail && source_status(facts, host::HostSourceId::SysPowercap).available;
    emit_power_supply(batch, sensors, detail, state);
    emit_power_hwmon(batch, sensors, detail, state);
    if (rapl_seen) {
        emit_power_rapl(batch, sensors, state);
    }
    inventory_power_count = state.detail_count;
    const bool directory_seen = power_seen || hwmon_seen || rapl_seen;
    if (!directory_seen || (!state.any && !state.malformed)) {
        batch.missing_mask |= l1_source_bit(L1Source::Power);
    }
    if (state.malformed) {
        batch.malformed_mask |= l1_source_bit(L1Source::Power);
    }
}

} // namespace

L1Collector::L1Collector(std::string proc_root, std::string sys_root, bool detail)
    : proc_root_(std::move(proc_root)), sys_root_(std::move(sys_root)), detail_(detail),
      collector_(bridge_options(proc_root_, sys_root_)) {}

std::string L1Collector::to_string() const {
    return "L1Collector(proc_root=" + proc_root_ + ", sys_root=" + sys_root_ +
           ", detail=" + (detail_ ? "true" : "false") + ")";
}

L1SampleBatch L1Collector::sample() noexcept {
    L1SampleBatch batch{};
    const host::HostFactsSnapshot& facts = collector_.collect(0U);
    std::size_t inventory_thermal_count = 0U;
    std::size_t inventory_power_count = 0U;
    emit_cpu(batch, facts, detail_);
    emit_memory(batch, facts);
    emit_disk(batch, facts, detail_);
    emit_net(batch, facts, detail_);
    emit_thermal(batch, facts, detail_, inventory_thermal_count);
    emit_power(batch, facts, detail_, inventory_power_count);
    if (detail_) {
        append_sample(batch, L1Source::Inventory, "host", {}, "inventory.cpu_count",
                      static_cast<double>(facts.bridge_cpu.cpu_detail_count));
        append_sample(batch, L1Source::Inventory, "host", {}, "inventory.disk_count",
                      static_cast<double>(facts.bridge_disk.detail_count));
        append_sample(batch, L1Source::Inventory, "host", {}, "inventory.net_interface_count",
                      static_cast<double>(facts.bridge_net.detail_count));
        append_sample(batch, L1Source::Inventory, "host", {}, "inventory.thermal_zone_count",
                      static_cast<double>(inventory_thermal_count));
        append_sample(batch, L1Source::Inventory, "host", {}, "inventory.power_sensor_count",
                      static_cast<double>(inventory_power_count));
    }
    return batch;
}

} // namespace nexigen::tools::bridge
