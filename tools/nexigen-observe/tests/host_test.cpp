// nexigen-observe — L1 host collector fixture and warning tests.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/observe/host_collector.hpp>
#include <nexigen/observe/json_helpers.hpp>

#include "fixture_paths.hpp"
#include "../../../tests/support/schema_example.hpp"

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

using nexigen::test_support::load_schema_example;
using nexigen::test_support::schema_shape_matches;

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

void test_fixture_collection_and_warnings() {
    // @scenario tools/host-facts#Observe host snapshot golden JSON stays identical
    // @scenario tools/host-facts#Observe API and UI see unchanged data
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
    nexigen::tools::host::test_support::copy_fixture_into("full", root);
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
    // @scenario quality/json-schema-contracts#Host snapshot JSON matches schema
    const nlohmann::json golden_full = load_schema_example("observe-host-snapshot/valid/full.json");
    const nlohmann::json golden_partial =
        load_schema_example("observe-host-snapshot/valid/partial.json");
    NX_CHECK(!golden_full.is_discarded() && !golden_partial.is_discarded());
    NX_CHECK(schema_shape_matches(json, golden_full));
    observe::HostSnapshot minimal{};
    nlohmann::json minimal_json;
    observe::to_json(minimal_json, minimal);
    NX_CHECK(schema_shape_matches(minimal_json, golden_partial));
    observe::HostSnapshot round{};
    observe::from_json(json, round);
    NX_CHECK(round.sources.size() == second.sources.size());
    NX_CHECK(observe::to_string(round) == round.to_string());
    std::filesystem::remove_all(root, code);
}

void test_missing_sources_degrade() {
    // @scenario tools/host-facts#Source recovery clears unavailable state
    // @scenario observe/host-hardware#Unreadable source degrades partially
    // @scenario observe/host-hardware#Missing sensor subsystem is graceful
    // @scenario observe/host-hardware#Source recovery clears unavailable
    const std::filesystem::path root =
        std::filesystem::temp_directory_path() / "nexigen-observe-host-empty";
    std::error_code code;
    std::filesystem::remove_all(root, code);
    nexigen::tools::host::test_support::copy_fixture_into("missing", root);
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
    nexigen::tools::host::test_support::copy_fixture_into("full", root);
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
    nexigen::tools::host::test_support::copy_fixture_into("cpu_partial", root);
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
    nexigen::tools::host::test_support::copy_fixture_into("rt_overlap", root);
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
