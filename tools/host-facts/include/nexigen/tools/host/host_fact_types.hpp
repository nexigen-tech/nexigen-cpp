// nexigen::tools::host — bounded host fact/source/warning/snapshot types
// (change host-facts-layer; design D1/D3).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace nexigen::tools::host {

/// @brief Bounded fixed-capacity text without heap allocation.
template <std::size_t N> struct FixedText {
    static_assert(N >= 2U, "FixedText needs room for a terminator");
    std::array<char, N> data{};
    std::uint16_t size{0};

    constexpr void clear() noexcept {
        data[0] = '\0';
        size = 0;
    }

    void assign(std::string_view text) noexcept {
        const std::size_t take = text.size() < (N - 1U) ? text.size() : (N - 1U);
        if (take > 0U) {
            std::memcpy(data.data(), text.data(), take);
        }
        data[take] = '\0';
        size = static_cast<std::uint16_t>(take);
    }

    void append(std::string_view text) noexcept {
        const std::size_t room = (N - 1U) - size;
        const std::size_t take = text.size() < room ? text.size() : room;
        if (take > 0U) {
            std::memcpy(data.data() + size, text.data(), take);
            size = static_cast<std::uint16_t>(size + take);
            data[size] = '\0';
        }
    }

    [[nodiscard]] constexpr std::string_view view() const noexcept {
        return std::string_view(data.data(), size);
    }
    [[nodiscard]] constexpr const char* c_str() const noexcept { return data.data(); }
    [[nodiscard]] constexpr bool empty() const noexcept { return size == 0U; }
    [[nodiscard]] constexpr bool equals(std::string_view text) const noexcept {
        return view() == text;
    }
    [[nodiscard]] constexpr bool starts_with(std::string_view prefix) const noexcept {
        return view().starts_with(prefix);
    }
    [[nodiscard]] constexpr bool ends_with(std::string_view suffix) const noexcept {
        return view().ends_with(suffix);
    }
};

/// @brief Error classification for one host source.
enum class HostSourceError : std::uint8_t {
    None,
    Missing,
    Permission,
    Malformed,
    Transient,
};

/// @brief Canonical name of a host source error class.
[[nodiscard]] constexpr std::string_view to_string(HostSourceError error) noexcept {
    switch (error) {
        case HostSourceError::None:       return "none";
        case HostSourceError::Missing:    return "missing";
        case HostSourceError::Permission: return "permission";
        case HostSourceError::Malformed:  return "malformed";
        case HostSourceError::Transient:  return "transient";
    }
    return "missing";
}

/// @brief Parse a source error class name.
[[nodiscard]] constexpr bool from_string(std::string_view name, HostSourceError& out) noexcept {
    for (const HostSourceError value :
         {HostSourceError::None, HostSourceError::Missing, HostSourceError::Permission,
          HostSourceError::Malformed, HostSourceError::Transient}) {
        if (to_string(value) == name) {
            out = value;
            return true;
        }
    }
    return false;
}

/// @brief Warning classification emitted by the shared host-facts layer.
enum class HostWarningKind : std::uint8_t {
    IrqRate,
    IrqImbalance,
    SoftirqRate,
    RtCoreOverlap,
    SensorThreshold,
};

/// @brief Canonical name of a host warning kind.
[[nodiscard]] constexpr std::string_view to_string(HostWarningKind kind) noexcept {
    switch (kind) {
        case HostWarningKind::IrqRate:         return "IrqRate";
        case HostWarningKind::IrqImbalance:    return "IrqImbalance";
        case HostWarningKind::SoftirqRate:     return "SoftirqRate";
        case HostWarningKind::RtCoreOverlap:   return "RtCoreOverlap";
        case HostWarningKind::SensorThreshold: return "SensorThreshold";
    }
    return "Unknown";
}

/// @brief Parse a host warning kind name.
[[nodiscard]] constexpr bool from_string(std::string_view name, HostWarningKind& out) noexcept {
    for (const HostWarningKind value :
         {HostWarningKind::IrqRate, HostWarningKind::IrqImbalance, HostWarningKind::SoftirqRate,
          HostWarningKind::RtCoreOverlap, HostWarningKind::SensorThreshold}) {
        if (to_string(value) == name) {
            out = value;
            return true;
        }
    }
    return false;
}

/// @brief Bounded per-source availability and error classification.
struct HostSourceStatus {
    FixedText<40> id{};
    FixedText<512> path{};
    bool available{false};
    HostSourceError error{HostSourceError::Missing};
    FixedText<128> detail{};
    std::uint64_t last_update_mono_ns{0};
};

/// @brief Bounded host warning entry.
struct HostWarning {
    HostWarningKind kind{HostWarningKind::IrqRate};
    FixedText<160> subject{};
    FixedText<192> detail{};
    std::int32_t cpu{-1};
    double value{0.0};
    double threshold{0.0};
    std::uint64_t mono_ns{0};
};

/// @brief One named string attribute.
template <std::size_t KeyN, std::size_t ValueN> struct HostKeyValueEntry {
    FixedText<KeyN> key{};
    FixedText<ValueN> value{};
};

/// @brief Bounded ordered list of named string attributes.
template <std::size_t MaxEntries, std::size_t KeyN = 48, std::size_t ValueN = 512>
struct HostKeyValueList {
    using Entry = HostKeyValueEntry<KeyN, ValueN>;
    std::uint16_t count{0};
    std::array<Entry, MaxEntries> entries{};

    constexpr void clear() noexcept { count = 0; }

    bool add(std::string_view key, std::string_view value) noexcept {
        if (count >= MaxEntries) {
            return false;
        }
        entries[count].key.assign(key);
        entries[count].value.assign(value);
        ++count;
        return true;
    }

    [[nodiscard]] const FixedText<ValueN>* find(std::string_view key) const noexcept {
        for (std::uint16_t i = 0U; i < count; ++i) {
            if (entries[i].key.equals(key)) {
                return &entries[i].value;
            }
        }
        return nullptr;
    }
};

/// @brief Fixed property caps matching the union of bridge and observe bounds.
struct HostFactCaps {
    static constexpr std::size_t processors = 128U;
    static constexpr std::size_t cpus = 128U;
    static constexpr std::size_t caches_per_cpu = 8U;
    static constexpr std::size_t cpuidle_states = 8U;
    static constexpr std::size_t vulnerabilities = 64U;
    static constexpr std::size_t numa_nodes = 64U;
    static constexpr std::size_t interrupt_rows = 256U;
    static constexpr std::size_t interrupt_cpus = 128U;
    static constexpr std::size_t irq_affinity = 256U;
    static constexpr std::size_t pcie_devices = 128U;
    static constexpr std::size_t thermal_zones = 128U;
    static constexpr std::size_t hwmon_devices = 64U;
    static constexpr std::size_t hwmon_attrs = 64U;
    static constexpr std::size_t power_supplies = 64U;
    static constexpr std::size_t rapl_zones = 64U;
    static constexpr std::size_t edac_controllers = 64U;
    static constexpr std::size_t aer_devices = 128U;
    static constexpr std::size_t iommu_groups = 64U;
    static constexpr std::size_t iommu_devices = 16U;
    static constexpr std::size_t inventory_entries = 64U;
    static constexpr std::size_t dmi_attrs = 32U;
    static constexpr std::size_t warnings = 512U;
    static constexpr std::size_t source_statuses = 32U;
    static constexpr std::size_t bridge_cpu_details = 64U;
    static constexpr std::size_t rt_cpus = 1024U;
};

/// @brief One CPU-info processor entry.
struct HostCpuinfoProcessor {
    bool present{false};
    bool has_id{false};
    int id{0};
    bool has_vendor{false};
    FixedText<128> vendor{};
    bool has_mhz{false};
    double mhz{0.0};
};

/// @brief One cache or cpuidle attribute group.
struct HostAttrGroup {
    HostKeyValueList<8, 32, 128> attrs{};
    [[nodiscard]] bool empty() const noexcept { return attrs.count == 0U; }
    void clear() noexcept { attrs.clear(); }
};

/// @brief One sysfs CPU entry.
struct HostCpuEntry {
    FixedText<32> name{};
    bool emitted{false};
    HostKeyValueList<8, 32, 256> topology{};
    bool has_caches{false};
    std::uint16_t cache_count{0};
    std::array<HostAttrGroup, HostFactCaps::caches_per_cpu> caches{};
    HostKeyValueList<8, 32, 256> cpufreq{};
    bool has_cpuidle{false};
    std::uint16_t cpuidle_count{0};
    std::array<HostAttrGroup, HostFactCaps::cpuidle_states> cpuidle{};
    bool has_microcode{false};
    FixedText<128> microcode{};
};

/// @brief One NUMA node entry.
struct HostNumaNode {
    FixedText<64> node{};
    FixedText<256> cpulist{};
};

/// @brief Observe CPU section data.
struct HostCpuSection {
    bool has_cpuinfo{false};
    FixedText<256> model{};
    std::uint16_t processor_count{0};
    std::array<HostCpuinfoProcessor, HostFactCaps::processors> processors{};
    bool has_cpus{false};
    std::uint16_t cpu_count{0};
    std::array<HostCpuEntry, HostFactCaps::cpus> cpus{};
    HostKeyValueList<4, 32, 128> direct_attrs{};
    bool has_vulnerabilities{false};
    HostKeyValueList<HostFactCaps::vulnerabilities, 64, 128> vulnerabilities{};
    bool has_numa{false};
    std::uint16_t numa_count{0};
    std::array<HostNumaNode, HostFactCaps::numa_nodes> numa{};
};

/// @brief One parsed interrupt/softirq row with rates.
struct HostInterruptRow {
    FixedText<384> key{};
    std::uint16_t cpu_count{0};
    std::array<std::uint64_t, HostFactCaps::interrupt_cpus> counts{};
    std::array<double, HostFactCaps::interrupt_cpus> rates{};
};

/// @brief Bounded interrupt or softirq row table.
struct HostInterruptRows {
    std::uint16_t count{0};
    std::array<HostInterruptRow, HostFactCaps::interrupt_rows> rows{};
};

/// @brief One IRQ affinity entry.
struct HostIrqAffinityEntry {
    FixedText<32> irq{};
    HostKeyValueList<3, 32, 128> attrs{};
};

/// @brief One PCI device entry.
struct HostPcieEntry {
    FixedText<64> device{};
    HostKeyValueList<5, 48, 128> attrs{};
};

/// @brief Observe interrupts section data.
struct HostInterruptSection {
    HostInterruptRows interrupts{};
    HostInterruptRows softirqs{};
    std::uint16_t affinity_count{0};
    std::array<HostIrqAffinityEntry, HostFactCaps::irq_affinity> affinity{};
    std::uint16_t pcie_count{0};
    std::array<HostPcieEntry, HostFactCaps::pcie_devices> pcie{};
};

/// @brief One thermal zone entry.
struct HostThermalZoneEntry {
    FixedText<64> name{};
    HostKeyValueList<4, 32, 128> attrs{};
    bool temp_read_ok{false};
    HostSourceError temp_error{HostSourceError::None};
    bool temp_parse_ok{false};
    long temp_parsed{0};
    bool has_temp_attr{false};
    bool has_trip_temp_attr{false};
};

/// @brief One hwmon device entry.
struct HostHwmonEntry {
    FixedText<64> name{};
    HostKeyValueList<HostFactCaps::hwmon_attrs, 48, 128> attrs{};
    bool power1_read_ok{false};
    HostSourceError power1_error{HostSourceError::None};
    bool power1_parse_ok{false};
    long power1_value{0};
};

/// @brief One power-supply entry.
struct HostPowerSupplyEntry {
    FixedText<64> name{};
    HostKeyValueList<5, 32, 128> attrs{};
    bool capacity_read_ok{false};
    bool capacity_parse_ok{false};
    long capacity_value{0};
};

/// @brief One RAPL powercap entry.
struct HostRaplEntry {
    FixedText<64> name{};
    HostKeyValueList<3, 32, 128> attrs{};
    bool energy_read_ok{false};
    HostSourceError energy_error{HostSourceError::None};
    bool energy_parse_ok{false};
    std::uint64_t energy_uj{0};
};

/// @brief One EDAC memory controller entry.
struct HostEdacEntry {
    FixedText<64> name{};
    std::array<bool, 4> has{};
    std::array<long long, 4> values{};
};

/// @brief One PCIe AER device entry.
struct HostAerEntry {
    FixedText<64> device{};
    HostKeyValueList<3, 48, 512> attrs{};
};

/// @brief Observe sensors section data.
struct HostSensorSection {
    std::uint16_t thermal_count{0};
    std::array<HostThermalZoneEntry, HostFactCaps::thermal_zones> thermal{};
    std::uint16_t hwmon_count{0};
    std::array<HostHwmonEntry, HostFactCaps::hwmon_devices> hwmon{};
    std::uint16_t rapl_count{0};
    std::array<HostRaplEntry, HostFactCaps::rapl_zones> rapl{};
    std::uint16_t power_supply_count{0};
    std::array<HostPowerSupplyEntry, HostFactCaps::power_supplies> power_supply{};
    std::uint16_t edac_count{0};
    std::array<HostEdacEntry, HostFactCaps::edac_controllers> edac{};
    std::uint16_t aer_count{0};
    std::array<HostAerEntry, HostFactCaps::aer_devices> aer{};
};

/// @brief One named inventory entry.
struct HostInventoryEntry {
    FixedText<64> name{};
    HostKeyValueList<8, 48, 128> attrs{};
};

/// @brief One IOMMU group entry.
struct HostIommuGroup {
    FixedText<64> group{};
    std::uint16_t device_count{0};
    std::array<FixedText<64>, HostFactCaps::iommu_devices> devices{};
};

/// @brief Observe inventory section data.
struct HostInventorySection {
    std::uint16_t iommu_count{0};
    std::array<HostIommuGroup, HostFactCaps::iommu_groups> iommu{};
    std::uint16_t nvme_count{0};
    std::array<HostInventoryEntry, HostFactCaps::inventory_entries> nvme{};
    std::uint16_t iio_count{0};
    std::array<HostInventoryEntry, HostFactCaps::inventory_entries> iio{};
    std::uint16_t ptp_count{0};
    std::array<HostInventoryEntry, HostFactCaps::inventory_entries> ptp{};
    std::uint16_t usb_count{0};
    std::array<HostInventoryEntry, HostFactCaps::inventory_entries> usb{};
    std::uint16_t block_count{0};
    std::array<HostInventoryEntry, HostFactCaps::inventory_entries> block{};
    std::uint16_t net_count{0};
    std::array<HostInventoryEntry, HostFactCaps::inventory_entries> net{};
    HostKeyValueList<HostFactCaps::dmi_attrs, 48, 256> dmi{};
};

/// @brief One computed CPU usage sample for bridge emission.
struct HostCpuUsage {
    double usage_percent{0.0};
    double user_percent{0.0};
    double system_percent{0.0};
    double iowait_percent{0.0};
    double steal_percent{0.0};
    double time_seconds{0.0};
};

/// @brief One per-CPU detail sample.
struct HostBridgeCpuSample {
    FixedText<16> entity{};
    HostCpuUsage usage{};
};

/// @brief Bridge CPU facts.
struct HostBridgeCpuFacts {
    bool stat_available{false};
    HostSourceError stat_error{HostSourceError::Missing};
    std::uint32_t stat_parse_errors{0};
    bool stat_malformed{false};
    bool aggregate_present{false};
    HostCpuUsage aggregate{};
    std::uint16_t cpu_detail_count{0};
    std::array<HostBridgeCpuSample, HostFactCaps::bridge_cpu_details> cpu_details{};
    bool intr_line_present{false};
    bool intr_line_parse_ok{false};
    std::uint64_t intr_total{0};
    bool softirq_line_present{false};
    bool softirq_line_parse_ok{false};
    std::uint64_t softirq_total{0};
    bool loadavg_available{false};
    bool loadavg_parse_ok{true};
    double load1{0.0};
    double load5{0.0};
    double load15{0.0};
};

/// @brief Bridge memory facts.
struct HostBridgeMemoryFacts {
    bool malformed{false};
    bool have_total{false};
    bool have_available{false};
    bool have_mem_available_key{false};
    bool have_free{false};
    bool have_buffers{false};
    bool have_cached{false};
    bool have_swap_total{false};
    bool have_swap_free{false};
    std::uint64_t total_kib{0};
    std::uint64_t available_kib{0};
    std::uint64_t free_kib{0};
    std::uint64_t buffers_kib{0};
    std::uint64_t cached_kib{0};
    std::uint64_t swap_total_kib{0};
    std::uint64_t swap_free_kib{0};
};

/// @brief One bridge disk detail entry.
struct HostBridgeDiskEntry {
    FixedText<64> name{};
    std::uint64_t read_bytes{0};
    std::uint64_t write_bytes{0};
    std::uint64_t io_millis{0};
};

/// @brief Bridge disk facts.
struct HostBridgeDiskFacts {
    bool available{false};
    bool malformed{false};
    std::uint32_t parse_errors{0};
    bool any{false};
    std::uint64_t total_read_bytes{0};
    std::uint64_t total_write_bytes{0};
    std::uint16_t detail_count{0};
    std::array<HostBridgeDiskEntry, 16> detail{};
};

/// @brief One bridge net detail entry.
struct HostBridgeNetEntry {
    FixedText<64> name{};
    std::uint64_t rx_bytes{0};
    std::uint64_t tx_bytes{0};
    std::uint64_t rx_errors{0};
    std::uint64_t tx_errors{0};
    std::uint64_t rx_dropped{0};
    std::uint64_t tx_dropped{0};
};

/// @brief Bridge net facts.
struct HostBridgeNetFacts {
    bool available{false};
    bool malformed{false};
    std::uint32_t parse_errors{0};
    bool any{false};
    std::uint64_t rx_bytes{0};
    std::uint64_t tx_bytes{0};
    std::uint64_t rx_errors{0};
    std::uint64_t tx_errors{0};
    std::uint64_t rx_dropped{0};
    std::uint64_t tx_dropped{0};
    std::uint16_t detail_count{0};
    std::array<HostBridgeNetEntry, 16> detail{};
};

/// @brief All shared host-fact snapshot sections.
struct HostFactsSnapshot {
    std::uint64_t generated_mono_ns{0};
    HostCpuSection cpu{};
    HostInterruptSection interrupts{};
    HostSensorSection sensors{};
    HostInventorySection inventory{};
    HostBridgeCpuFacts bridge_cpu{};
    HostBridgeMemoryFacts bridge_memory{};
    HostBridgeDiskFacts bridge_disk{};
    HostBridgeNetFacts bridge_net{};
    std::array<HostSourceStatus, HostFactCaps::source_statuses> sources{};
    std::uint16_t warning_count{0};
    std::array<HostWarning, HostFactCaps::warnings> warnings{};
    bool cpu_refreshed{false};
    bool sensors_refreshed{false};
    bool inventory_refreshed{false};
};

} // namespace nexigen::tools::host
