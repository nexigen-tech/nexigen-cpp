// nexigen-observe — L1 host collector fixture and warning tests.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/observe/host_collector.hpp>
#include <nexigen/observe/json_helpers.hpp>

namespace observe = nexigen::observe;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void write_file(const std::filesystem::path& path, std::string_view content) {
    std::error_code code;
    std::filesystem::create_directories(path.parent_path(), code);
    std::ofstream file(path, std::ios::out | std::ios::binary | std::ios::trunc);
    file.write(content.data(), static_cast<std::streamsize>(content.size()));
}

bool has_warning(const observe::HostSnapshot& snapshot, observe::HostWarningKind kind) {
    for (const observe::HostWarning& warning : snapshot.warnings) {
        if (warning.kind == kind) {
            return true;
        }
    }
    return false;
}

void build_fixture(const std::filesystem::path& root) {
    write_file(root / "proc/cpuinfo",
               "processor\t: 0\nvendor_id\t: GenuineIntel\nmodel name\t: Test CPU\ncpu MHz\t\t: "
               "2400.000\n\nprocessor\t: 1\nvendor_id\t: GenuineIntel\nmodel name\t: Test CPU\n");
    write_file(root / "proc/interrupts",
               "           CPU0       CPU1       CPU2       CPU3\n"
               "  1:        100        100        100        100  IO-APIC   1-edge  i8042\n");
    write_file(root / "proc/softirqs",
               "                    CPU0       CPU1       CPU2       CPU3\n"
               "          NET_RX:    100        100        100        100\n");
    write_file(root / "proc/irq/1/smp_affinity_list", "0-1\n");
    write_file(root / "proc/irq/1/effective_affinity_list", "1\n");
    write_file(root / "proc/irq/1/affinity_hint", "1\n");
    write_file(root / "sys/devices/system/cpu/online", "0-3\n");
    write_file(root / "sys/devices/system/cpu/present", "0-3\n");
    write_file(root / "sys/devices/system/cpu/possible", "0-3\n");
    write_file(root / "sys/devices/system/cpu/cpu0/topology/core_id", "0\n");
    write_file(root / "sys/devices/system/cpu/cpu0/topology/physical_package_id", "0\n");
    write_file(root / "sys/devices/system/cpu/cpu0/topology/thread_siblings_list", "0\n");
    write_file(root / "sys/devices/system/cpu/cpu0/cache/index0/level", "1\n");
    write_file(root / "sys/devices/system/cpu/cpu0/cache/index0/type", "Data\n");
    write_file(root / "sys/devices/system/cpu/cpu0/cache/index0/size", "32K\n");
    write_file(root / "sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", "2400000\n");
    write_file(root / "sys/devices/system/cpu/cpu0/cpufreq/scaling_governor", "performance\n");
    write_file(root / "sys/devices/system/cpu/cpu0/cpuidle/state0/name", "POLL\n");
    write_file(root / "sys/devices/system/cpu/cpu0/cpuidle/state0/latency", "0\n");
    write_file(root / "sys/devices/system/cpu/cpu0/microcode/version", "0xdeadbeef\n");
    write_file(root / "sys/devices/system/cpu/vulnerabilities/meltdown", "Not affected\n");
    write_file(root / "sys/devices/system/node/node0/cpulist", "0-3\n");
    write_file(root / "sys/bus/pci/devices/0000:00:1f.2/irq", "1\n");
    write_file(root / "sys/bus/pci/devices/0000:00:1f.2/link/current_speed", "8.0 GT/s PCIe\n");
    write_file(root / "sys/bus/pci/devices/0000:00:1f.2/link/current_width", "x4\n");
    write_file(root / "sys/bus/pci/devices/0000:00:1f.2/aer_dev_correctable",
               "RxErr 0\nBadTLP 2\n");
    write_file(root / "sys/class/thermal/thermal_zone0/type", "x86_pkg_temp\n");
    write_file(root / "sys/class/thermal/thermal_zone0/temp", "90000\n");
    write_file(root / "sys/class/thermal/thermal_zone0/trip_point_0_temp", "80000\n");
    write_file(root / "sys/class/hwmon/hwmon0/name", "coretemp\n");
    write_file(root / "sys/class/hwmon/hwmon0/temp1_input", "70000\n");
    write_file(root / "sys/class/hwmon/hwmon0/temp1_max", "65000\n");
    write_file(root / "sys/class/powercap/intel-rapl:0/name", "package-0\n");
    write_file(root / "sys/class/powercap/intel-rapl:0/energy_uj", "123456\n");
    write_file(root / "sys/class/power_supply/AC/type", "Mains\n");
    write_file(root / "sys/class/power_supply/AC/online", "1\n");
    write_file(root / "sys/devices/system/edac/mc/mc0/ce_count", "3\n");
    write_file(root / "sys/devices/system/edac/mc/mc0/ue_count", "0\n");
    write_file(root / "sys/kernel/iommu_groups/0/devices/0000:00:01.0", "");
    write_file(root / "sys/class/nvme/nvme0/model", "Test NVMe\n");
    write_file(root / "sys/bus/iio/devices/iio:device0/name", "test-adc\n");
    write_file(root / "sys/class/ptp/ptp0/clock_name", "ptp0\n");
    write_file(root / "sys/bus/usb/devices/1-1/idVendor", "1234\n");
    write_file(root / "sys/block/sda/device/model", "TestDisk\n");
    write_file(root / "sys/block/sda/size", "1000\n");
    write_file(root / "sys/class/net/eth0/address", "00:11:22:33:44:55\n");
    write_file(root / "sys/class/net/eth0/operstate", "up\n");
    write_file(root / "sys/class/dmi/id/product_name", "Fixture Host\n");
}

void test_fixture_collection_and_warnings() {
    // @scenario observe/host-hardware#Cache and CPU attribute sections are collected
    // @scenario observe/host-hardware#Microcode and vulnerabilities are reported
    // @scenario observe/host-hardware#NUMA topology is reported
    // @scenario observe/host-hardware#Per-CPU interrupt rows are parsed
    // @scenario observe/host-hardware#IRQ affinity lists are parsed
    // @scenario observe/host-hardware#High interrupt rate warning is emitted
    // @scenario observe/host-hardware#IRQ imbalance warning is emitted
    // @scenario observe/host-hardware#RT-core IRQ overlap warning is emitted
    // @scenario observe/host-hardware#Thermal and hwmon thresholds are evaluated
    // @scenario observe/host-hardware#RAPL and power supply data are reported
    // @scenario observe/host-hardware#EDAC and PCIe error counters are reported
    // @scenario observe/host-hardware#NVMe, IOMMU, IIO, and PTP sources are reported
    // @scenario observe/host-hardware#Inventory includes USB, block, NIC, and DMI
    const std::filesystem::path root =
        std::filesystem::temp_directory_path() / "nexigen-observe-host-fixture";
    std::error_code code;
    std::filesystem::remove_all(root, code);
    build_fixture(root);
    observe::HostCollectorOptions options{};
    options.proc_root = (root / "proc").string();
    options.sys_root = (root / "sys").string();
    options.irq_per_cpu_rate = 500.0;
    options.irq_total_rate = 500.0;
    options.softirq_per_cpu_rate = 500.0;
    options.imbalance_factor = 4.0;
    options.imbalance_min_rate = 100.0;
    NX_CHECK(options.rt_cpus.add(1).has_value());
    observe::HostCollector collector(options);
    const auto before_time = std::filesystem::last_write_time(root / "proc/interrupts");
    const observe::HostSnapshot first = collector.collect(1000000000ULL);
    NX_CHECK(std::filesystem::last_write_time(root / "proc/interrupts") == before_time);
    NX_CHECK(first.sources.size() > 10U);
    NX_CHECK(first.cpu.contains("model"));
    NX_CHECK(first.cpu.contains("cpus"));
    NX_CHECK(first.cpu.contains("vulnerabilities"));
    NX_CHECK(first.cpu.contains("numa"));
    NX_CHECK(first.interrupts.contains("interrupts"));
    NX_CHECK(first.interrupts.contains("softirqs"));
    NX_CHECK(first.interrupts.contains("irq_affinity"));
    NX_CHECK(first.interrupts.contains("pcie"));
    NX_CHECK(first.sensors.contains("thermal"));
    NX_CHECK(first.sensors.contains("hwmon"));
    NX_CHECK(first.sensors.contains("rapl"));
    NX_CHECK(first.sensors.contains("power_supply"));
    NX_CHECK(first.sensors.contains("edac"));
    NX_CHECK(first.sensors.contains("pci_aer"));
    NX_CHECK(first.inventory.contains("iommu"));
    NX_CHECK(first.inventory.contains("nvme"));
    NX_CHECK(first.inventory.contains("iio"));
    NX_CHECK(first.inventory.contains("ptp"));
    NX_CHECK(first.inventory.contains("usb"));
    NX_CHECK(first.inventory.contains("block"));
    NX_CHECK(first.inventory.contains("net"));
    NX_CHECK(first.inventory.contains("dmi"));
    NX_CHECK(has_warning(first, observe::HostWarningKind::SensorThreshold));
    write_file(root / "proc/interrupts",
               "           CPU0       CPU1       CPU2       CPU3\n"
               "  1:       1000        100        100        100  IO-APIC   1-edge  i8042\n");
    write_file(root / "proc/softirqs",
               "                    CPU0       CPU1       CPU2       CPU3\n"
               "          NET_RX:   1000        100        100        100\n");
    const auto second_before = std::filesystem::last_write_time(root / "proc/interrupts");
    const observe::HostSnapshot second = collector.collect(2000000000ULL);
    NX_CHECK(has_warning(second, observe::HostWarningKind::IrqRate));
    NX_CHECK(has_warning(second, observe::HostWarningKind::SoftirqRate));
    NX_CHECK(has_warning(second, observe::HostWarningKind::IrqImbalance));
    NX_CHECK(has_warning(second, observe::HostWarningKind::RtCoreOverlap));
    NX_CHECK(has_warning(second, observe::HostWarningKind::SensorThreshold));
    NX_CHECK(std::filesystem::last_write_time(root / "proc/interrupts") == second_before);
    const observe::HostSnapshot* found = nullptr;
    static_cast<void>(found);
    nlohmann::json json;
    observe::to_json(json, second);
    observe::HostSnapshot round{};
    observe::from_json(json, round);
    NX_CHECK(round.sources.size() == second.sources.size());
    NX_CHECK(observe::to_string(round) == round.to_string());
    std::filesystem::remove_all(root, code);
}

void test_missing_sources_degrade() {
    // @scenario observe/host-hardware#Unreadable source degrades partially
    // @scenario observe/host-hardware#Missing sensor subsystem is graceful
    // @scenario observe/host-hardware#Source recovery clears unavailable
    const std::filesystem::path root =
        std::filesystem::temp_directory_path() / "nexigen-observe-host-empty";
    std::error_code code;
    std::filesystem::remove_all(root, code);
    std::filesystem::create_directories(root / "proc", code);
    observe::HostCollectorOptions options{};
    options.proc_root = (root / "proc").string();
    options.sys_root = (root / "sys").string();
    observe::HostCollector collector(options);
    const observe::HostSnapshot snapshot = collector.collect(1000000000ULL);
    const observe::HostSourceStatus* cpu = snapshot.find_source("cpu");
    NX_CHECK(cpu != nullptr);
    NX_CHECK(cpu != nullptr && !cpu->available && cpu->error_class == "missing");
    NX_CHECK(snapshot.find_source("thermal") != nullptr);
    NX_CHECK(snapshot.find_source("thermal") != nullptr &&
             !snapshot.find_source("thermal")->available);
    for (const char* id : {"thermal", "hwmon", "rapl", "power_supply", "edac", "pci_aer", "iio"}) {
        const observe::HostSourceStatus* status = snapshot.find_source(id);
        NX_CHECK(status != nullptr && !status->available);
    }
    NX_CHECK(!has_warning(snapshot, observe::HostWarningKind::SensorThreshold));
    build_fixture(root);
    write_file(root / "sys/class/thermal/thermal_zone0/type", "x86_pkg_temp\n");
    const observe::HostSnapshot recovered = collector.collect(8000000000ULL);
    const observe::HostSourceStatus* cpu_recovered = recovered.find_source("cpu");
    NX_CHECK(cpu_recovered != nullptr && cpu_recovered->available);
    const observe::HostSourceStatus* thermal_recovered = recovered.find_source("thermal");
    NX_CHECK(thermal_recovered != nullptr && thermal_recovered->available);
    std::filesystem::remove_all(root, code);
}

void test_partial_cpu_sysfs_and_conversions() {
    // @scenario observe/host-hardware#Partial CPU sysfs does not fabricate values
    // @scenario observe/host-hardware#Host warning round-trips and renders
    // @scenario observe/host-hardware#Host source status round-trips and renders
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "nexigen-observe-host-partial";
    std::error_code code;
    fs::remove_all(root, code);
    write_file(root / "proc/cpuinfo", "processor\t: 0\nmodel name\t: Partial CPU\n");
    write_file(root / "sys/devices/system/cpu/cpu0/topology/core_id", "0\n");
    write_file(root / "sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", "malformed\n");
    observe::HostCollectorOptions options{};
    options.proc_root = (root / "proc").string();
    options.sys_root = (root / "sys").string();
    observe::HostCollector collector(options);
    const observe::HostSnapshot snapshot = collector.collect(1000000000ULL);
    NX_CHECK(snapshot.cpu.contains("cpus"));
    const nlohmann::json& cpu0 = snapshot.cpu["cpus"]["cpu0"];
    NX_CHECK(cpu0.contains("core_id"));
    NX_CHECK(!cpu0.contains("cpuidle"));
    NX_CHECK(!cpu0.contains("microcode"));
    NX_CHECK(!cpu0.contains("caches"));
    const observe::HostWarning warning{
        observe::HostWarningKind::IrqRate, "interrupts", "rate", 1, 60000.0, 50000.0, 42ULL};
    nlohmann::json warning_json;
    observe::to_json(warning_json, warning);
    observe::HostWarning restored{};
    observe::from_json(warning_json, restored);
    NX_CHECK(restored.subject == "interrupts" &&
             restored.kind == observe::HostWarningKind::IrqRate);
    NX_CHECK(observe::to_string(restored) == restored.to_string());
    NX_CHECK(std::format("{}", restored) == restored.to_string());
    observe::HostSourceStatus status{};
    status.id = "thermal";
    status.path = "/sys/class/thermal";
    status.available = false;
    status.error_class = "missing";
    status.detail = "absent";
    nlohmann::json status_json;
    observe::to_json(status_json, status);
    observe::HostSourceStatus status_restored{};
    observe::from_json(status_json, status_restored);
    NX_CHECK(status_restored.id == "thermal" && !status_restored.available);
    NX_CHECK(observe::to_string(status_restored) == status_restored.to_string());
    NX_CHECK(std::format("{}", status_restored) == status_restored.to_string());
    fs::remove_all(root, code);
}

void test_proc_rt_task_overlap() {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "nexigen-observe-host-rt";
    std::error_code code;
    fs::remove_all(root, code);
    write_file(root / "proc/interrupts",
               "           CPU0       CPU1\n  1:        10         20  IO-APIC   1-edge i8042\n");
    write_file(root / "proc/irq/1/smp_affinity_list", "1\n");
    write_file(root / "proc/irq/1/effective_affinity_list", "1\n");
    write_file(root / "proc/irq/1/affinity_hint", "1\n");
    write_file(root / "proc/4242/task/4242/stat",
               "4242 (app) S 1 1 1 0 -1 4194304 0 0 0 0 0 0 0 0 20 0 1 0 777 0 0\n");
    // Set scheduler policy (field 39 after comm) to FIFO and affinity to CPU1.
    {
        std::ofstream stat(root / "proc/4242/task/4242/stat");
        std::vector<std::string> fields;
        fields.push_back("S");
        for (int i = 1; i < 39; ++i)
            fields.push_back("0");
        fields[37] = "10";
        fields[38] = "1";
        stat << "4242 (app)";
        for (const std::string& field : fields)
            stat << " " << field;
        stat << "\n";
    }
    write_file(root / "proc/4242/task/4242/status", "Cpus_allowed_list:\t1\n");
    const auto before = fs::last_write_time(root / "proc/irq/1/smp_affinity_list");
    observe::HostCollectorOptions options{};
    options.proc_root = (root / "proc").string();
    options.sys_root = (root / "sys").string();
    observe::HostCollector collector(options);
    const observe::HostSnapshot snapshot = collector.collect(1000000000ULL);
    NX_CHECK(has_warning(snapshot, observe::HostWarningKind::RtCoreOverlap));
    NX_CHECK(fs::last_write_time(root / "proc/irq/1/smp_affinity_list") == before);
    fs::remove_all(root, code);
}

} // namespace

int main() {
    test_fixture_collection_and_warnings();
    test_partial_cpu_sysfs_and_conversions();
    test_proc_rt_task_overlap();
    test_missing_sources_degrade();
    if (g_failures != 0) {
        std::fprintf(stderr, "observe_host_tests: %d/%d checks failed\n", g_failures, g_checks);
        return 1;
    }
    std::printf("observe_host_tests: %d checks passed\n", g_checks);
    return 0;
}
