// nexigen::tools::host — bounded sysfs parsers (change host-facts-layer).
#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>

#include "host_facts_internal.hpp"

namespace nexigen::tools::host::detail {

namespace {

bool starts_with_prefix(const FixedText<128>& name, std::string_view prefix) noexcept {
    return prefix.empty() || name.starts_with(prefix);
}

void read_small_result(const PathBuf& path, char* buffer, std::size_t capacity, ReadResult& result,
                       std::string_view& trimmed) noexcept {
    result = read_file_text(path.c_str(), buffer, capacity, capacity - 1U);
    trimmed = result.ok() ? trim_view(std::string_view(buffer, result.length)) : std::string_view{};
}

} // namespace

void collect_thermal(CollectorState& state, bool rich, std::uint64_t now_mono_ns) noexcept {
    HostSensorSection& sensors = state.snapshot.sensors;
    sensors.thermal_count = 0;
    const PathBuf base = make_path(state.options.sys_root, "class/thermal");
    const DirListing dirs = list_directory(base.c_str());
    mark_status(state, HostSourceId::SysThermal, base.view(), dirs.ok, dirs.error, now_mono_ns);
    if (!dirs.ok) {
        return;
    }
    for (std::uint16_t i = 0U; i < dirs.count; ++i) {
        const FixedText<128>& name = dirs.names[i];
        if (!name.starts_with("thermal_zone") ||
            sensors.thermal_count >= HostFactCaps::thermal_zones) {
            continue;
        }
        HostThermalZoneEntry& entry = sensors.thermal[sensors.thermal_count];
        entry = HostThermalZoneEntry{};
        entry.name.assign(name.view());
        const PathBuf zone = join_path(base, name.view());
        char temp_buffer[4097]{};
        ReadResult temp_read{};
        std::string_view temp_trimmed{};
        read_small_result(join_path(zone, "temp"), temp_buffer, sizeof(temp_buffer), temp_read,
                          temp_trimmed);
        entry.temp_read_ok = temp_read.ok();
        entry.temp_error = temp_read.ok() ? HostSourceError::None : temp_read.error();
        if (temp_read.ok()) {
            long parsed = 0;
            entry.temp_parse_ok = parse_long_value(temp_buffer, parsed);
            entry.temp_parsed = parsed;
            if (rich) {
                entry.attrs.add("temp", temp_trimmed);
                entry.has_temp_attr = true;
            }
        }
        if (rich) {
            for (const char* attr : {"type", "trip_point_0_temp", "trip_point_0_type"}) {
                FixedText<128> value{};
                if (read_trimmed_file(join_path(zone, attr), value)) {
                    entry.attrs.add(attr, value.view());
                    if (std::string_view(attr) == "trip_point_0_temp") {
                        entry.has_trip_temp_attr = true;
                    }
                }
            }
        }
        ++sensors.thermal_count;
    }
}

void collect_hwmon(CollectorState& state, bool rich, std::uint64_t now_mono_ns) noexcept {
    HostSensorSection& sensors = state.snapshot.sensors;
    sensors.hwmon_count = 0;
    const PathBuf base = make_path(state.options.sys_root, "class/hwmon");
    const DirListing dirs = list_directory(base.c_str());
    mark_status(state, HostSourceId::SysHwmon, base.view(), dirs.ok, dirs.error, now_mono_ns);
    if (!dirs.ok) {
        return;
    }
    for (std::uint16_t i = 0U; i < dirs.count && sensors.hwmon_count < HostFactCaps::hwmon_devices;
         ++i) {
        HostHwmonEntry& entry = sensors.hwmon[sensors.hwmon_count++];
        entry = HostHwmonEntry{};
        entry.name.assign(dirs.names[i].view());
        const PathBuf hw = join_path(base, dirs.names[i].view());
        if (rich) {
            const DirListing attrs = list_directory(hw.c_str());
            entry.power1_error = attrs.ok ? HostSourceError::Missing : attrs.error;
            if (attrs.ok) {
                for (std::uint16_t a = 0U; a < attrs.count; ++a) {
                    const std::string_view attr = attrs.names[a].view();
                    char buffer[4097]{};
                    ReadResult read{};
                    std::string_view trimmed{};
                    read_small_result(join_path(hw, attr), buffer, sizeof(buffer), read, trimmed);
                    if (std::string_view(attr) == "power1_input") {
                        entry.power1_read_ok = read.ok();
                        entry.power1_error = read.ok() ? HostSourceError::None : read.error();
                        if (read.ok()) {
                            long parsed = 0;
                            entry.power1_parse_ok = parse_long_value(buffer, parsed);
                            entry.power1_value = parsed;
                        }
                    }
                    if (read.ok() && entry.attrs.count < HostFactCaps::hwmon_attrs) {
                        entry.attrs.add(attr, trimmed);
                    }
                }
            }
        } else {
            char buffer[4097]{};
            ReadResult read{};
            std::string_view trimmed{};
            read_small_result(join_path(hw, "power1_input"), buffer, sizeof(buffer), read, trimmed);
            entry.power1_read_ok = read.ok();
            entry.power1_error = read.ok() ? HostSourceError::None : read.error();
            if (read.ok()) {
                long parsed = 0;
                entry.power1_parse_ok = parse_long_value(buffer, parsed);
                entry.power1_value = parsed;
            }
        }
    }
}

void collect_power_supply(CollectorState& state, bool rich, std::uint64_t now_mono_ns) noexcept {
    HostSensorSection& sensors = state.snapshot.sensors;
    sensors.power_supply_count = 0;
    const PathBuf base = make_path(state.options.sys_root, "class/power_supply");
    const DirListing dirs = list_directory(base.c_str());
    mark_status(state, HostSourceId::SysPowerSupply, base.view(), dirs.ok, dirs.error, now_mono_ns);
    if (!dirs.ok) {
        return;
    }
    for (std::uint16_t i = 0U;
         i < dirs.count && sensors.power_supply_count < HostFactCaps::power_supplies; ++i) {
        HostPowerSupplyEntry& entry = sensors.power_supply[sensors.power_supply_count++];
        entry = HostPowerSupplyEntry{};
        entry.name.assign(dirs.names[i].view());
        const PathBuf supply = join_path(base, dirs.names[i].view());
        char buffer[4097]{};
        ReadResult read{};
        std::string_view trimmed{};
        read_small_result(join_path(supply, "capacity"), buffer, sizeof(buffer), read, trimmed);
        entry.capacity_read_ok = read.ok();
        if (read.ok()) {
            long parsed = 0;
            entry.capacity_parse_ok = parse_long_value(buffer, parsed);
            entry.capacity_value = parsed;
            if (rich) {
                entry.attrs.add("capacity", trimmed);
            }
        }
        if (rich) {
            for (const char* attr : {"type", "status", "online", "present"}) {
                FixedText<128> value{};
                if (read_trimmed_file(join_path(supply, attr), value)) {
                    entry.attrs.add(attr, value.view());
                }
            }
        }
    }
}

void collect_rapl(CollectorState& state, bool rich, std::uint64_t now_mono_ns) noexcept {
    HostSensorSection& sensors = state.snapshot.sensors;
    sensors.rapl_count = 0;
    const PathBuf base = make_path(state.options.sys_root, "class/powercap");
    const DirListing dirs = list_directory(base.c_str());
    mark_status(state, HostSourceId::SysPowercap, base.view(), dirs.ok, dirs.error, now_mono_ns);
    if (!dirs.ok) {
        return;
    }
    for (std::uint16_t i = 0U; i < dirs.count && sensors.rapl_count < HostFactCaps::rapl_zones;
         ++i) {
        if (!dirs.names[i].starts_with("intel-rapl")) {
            continue;
        }
        HostRaplEntry& entry = sensors.rapl[sensors.rapl_count++];
        entry = HostRaplEntry{};
        entry.name.assign(dirs.names[i].view());
        const PathBuf cap = join_path(base, dirs.names[i].view());
        char buffer[4097]{};
        ReadResult read{};
        std::string_view trimmed{};
        read_small_result(join_path(cap, "energy_uj"), buffer, sizeof(buffer), read, trimmed);
        entry.energy_read_ok = read.ok();
        entry.energy_error = read.ok() ? HostSourceError::None : read.error();
        if (read.ok()) {
            std::uint64_t value = 0U;
            entry.energy_parse_ok = parse_u64_token(trimmed, value);
            entry.energy_uj = value;
            if (rich) {
                entry.attrs.add("energy_uj", trimmed);
            }
        }
        if (rich) {
            for (const char* attr : {"name", "power_uw"}) {
                FixedText<128> value{};
                if (read_trimmed_file(join_path(cap, attr), value)) {
                    entry.attrs.add(attr, value.view());
                }
            }
        }
    }
}

void collect_edac(CollectorState& state, std::uint64_t now_mono_ns) noexcept {
    HostSensorSection& sensors = state.snapshot.sensors;
    sensors.edac_count = 0;
    const PathBuf base = make_path(state.options.sys_root, "devices/system/edac");
    const PathBuf mc_base = join_path(base, "mc");
    const DirListing dirs = list_directory(mc_base.c_str());
    mark_status(state, HostSourceId::SysEdac, base.view(), dirs.ok, dirs.error, now_mono_ns);
    if (!dirs.ok) {
        return;
    }
    static constexpr const char* kAttrs[] = {"ce_count", "ue_count", "ce_noinfo_count",
                                             "ue_noinfo_count"};
    for (std::uint16_t i = 0U;
         i < dirs.count && sensors.edac_count < HostFactCaps::edac_controllers; ++i) {
        if (!dirs.names[i].starts_with("mc")) {
            continue;
        }
        HostEdacEntry& entry = sensors.edac[sensors.edac_count++];
        entry = HostEdacEntry{};
        entry.name.assign(dirs.names[i].view());
        const PathBuf mc = join_path(mc_base, dirs.names[i].view());
        for (std::size_t a = 0U; a < 4U; ++a) {
            FixedText<128> value{};
            if (read_trimmed_file(join_path(mc, kAttrs[a]), value)) {
                entry.has[a] = true;
                entry.values[a] = parse_atoll(value.view());
            }
        }
    }
}

void collect_pci_aer(CollectorState& state, std::uint64_t now_mono_ns) noexcept {
    HostSensorSection& sensors = state.snapshot.sensors;
    sensors.aer_count = 0;
    const PathBuf base = make_path(state.options.sys_root, "bus/pci/devices");
    const DirListing dirs = list_directory(base.c_str());
    mark_status(state, HostSourceId::SysPciAer, base.view(), dirs.ok, dirs.error, now_mono_ns);
    if (!dirs.ok) {
        return;
    }
    for (std::uint16_t i = 0U; i < dirs.count && sensors.aer_count < HostFactCaps::aer_devices;
         ++i) {
        const PathBuf dev = join_path(base, dirs.names[i].view());
        HostAerEntry entry{};
        entry.device.assign(dirs.names[i].view());
        bool found = false;
        for (const char* attr : {"aer_dev_correctable", "aer_dev_nonfatal", "aer_dev_fatal"}) {
            FixedText<512> value{};
            if (read_trimmed_file(join_path(dev, attr), value)) {
                found = true;
                entry.attrs.add(attr, value.view());
            }
        }
        if (found) {
            sensors.aer[sensors.aer_count++] = entry;
        }
    }
}

namespace {

void collect_dev_entries(CollectorState& state, HostSourceId source_id, const char* relative,
                         std::string_view prefix, std::initializer_list<const char*> attrs,
                         bool label_attr, HostInventoryEntry* entries, std::uint16_t& count,
                         std::uint64_t now_mono_ns) noexcept {
    count = 0;
    const PathBuf base = make_path(state.options.sys_root, relative);
    const DirListing dirs = list_directory(base.c_str());
    mark_status(state, source_id, base.view(), dirs.ok, dirs.error, now_mono_ns);
    if (!dirs.ok) {
        return;
    }
    for (std::uint16_t i = 0U; i < dirs.count && count < HostFactCaps::inventory_entries; ++i) {
        if (!starts_with_prefix(dirs.names[i], prefix)) {
            continue;
        }
        HostInventoryEntry& entry = entries[count++];
        entry = HostInventoryEntry{};
        entry.name.assign(dirs.names[i].view());
        const PathBuf dev = join_path(base, dirs.names[i].view());
        for (const char* attr : attrs) {
            FixedText<128> value{};
            if (read_trimmed_file(join_path(dev, attr), value)) {
                entry.attrs.add(label_attr ? "label" : attr, value.view());
            }
        }
    }
}

} // namespace

void collect_inventory_observe(CollectorState& state, std::uint64_t now_mono_ns) noexcept {
    HostInventorySection& inventory = state.snapshot.inventory;
    inventory = HostInventorySection{};
    const std::string_view sys_root = state.options.sys_root;

    const PathBuf iommu_base = make_path(sys_root, "kernel/iommu_groups");
    const DirListing iommu_dirs = list_directory(iommu_base.c_str());
    mark_status(state, HostSourceId::SysIommu, iommu_base.view(), iommu_dirs.ok, iommu_dirs.error,
                now_mono_ns);
    if (iommu_dirs.ok) {
        for (std::uint16_t i = 0U;
             i < iommu_dirs.count && inventory.iommu_count < HostFactCaps::iommu_groups; ++i) {
            HostIommuGroup& group = inventory.iommu[inventory.iommu_count++];
            group = HostIommuGroup{};
            group.group.assign(iommu_dirs.names[i].view());
            const PathBuf devices_base =
                join_path(join_path(iommu_base, iommu_dirs.names[i].view()), "devices");
            const DirListing devices = list_directory(devices_base.c_str());
            if (devices.ok) {
                for (std::uint16_t d = 0U;
                     d < devices.count && group.device_count < HostFactCaps::iommu_devices; ++d) {
                    group.devices[group.device_count++].assign(devices.names[d].view());
                }
            }
        }
    }

    collect_dev_entries(state, HostSourceId::SysNvme, "class/nvme", "nvme",
                        {"model", "serial", "state", "firmware_rev"}, false, inventory.nvme.data(),
                        inventory.nvme_count, now_mono_ns);
    collect_dev_entries(state, HostSourceId::SysIio, "bus/iio/devices", "", {"name"}, true,
                        inventory.iio.data(), inventory.iio_count, now_mono_ns);
    collect_dev_entries(state, HostSourceId::SysPtp, "class/ptp", "", {"clock_name"}, false,
                        inventory.ptp.data(), inventory.ptp_count, now_mono_ns);
    collect_dev_entries(state, HostSourceId::SysUsb, "bus/usb/devices", "",
                        {"idVendor", "idProduct", "product", "manufacturer"}, false,
                        inventory.usb.data(), inventory.usb_count, now_mono_ns);
    collect_dev_entries(state, HostSourceId::SysBlock, "block", "",
                        {"size", "device/model", "queue/rotational"}, false, inventory.block.data(),
                        inventory.block_count, now_mono_ns);
    collect_dev_entries(state, HostSourceId::SysNet, "class/net", "",
                        {"address", "operstate", "mtu", "speed"}, false, inventory.net.data(),
                        inventory.net_count, now_mono_ns);

    const PathBuf dmi_first = make_path(sys_root, "class/dmi/id");
    const PathBuf dmi_second = make_path(sys_root, "devices/virtual/dmi/id");
    PathBuf dmi_base = dmi_first;
    DirListing dmi_attrs = list_directory(dmi_first.c_str());
    HostSourceError dmi_error = dmi_attrs.error;
    if (!dmi_attrs.ok) {
        dmi_base = dmi_second;
        dmi_attrs = list_directory(dmi_second.c_str());
        dmi_error = dmi_attrs.error;
    }
    mark_status(state, HostSourceId::SysDmi, dmi_base.view(), dmi_attrs.ok, dmi_error, now_mono_ns);
    if (dmi_attrs.ok) {
        inventory.dmi.clear();
        for (std::uint16_t i = 0U;
             i < dmi_attrs.count && inventory.dmi.count < HostFactCaps::dmi_attrs; ++i) {
            FixedText<256> value{};
            if (read_trimmed_file(join_path(dmi_base, dmi_attrs.names[i].view()), value)) {
                inventory.dmi.add(dmi_attrs.names[i].view(), value.view());
            }
        }
    }
}

} // namespace nexigen::tools::host::detail
