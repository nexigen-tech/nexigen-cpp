// nexigen::tools::host — shared host-facts layer fixture tests
// (change host-facts-layer).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

#include <unistd.h>

#include "fixture_paths.hpp"
#include "nexigen/tools/host/host_fact_types.hpp"
#include "nexigen/tools/host/host_facts_collector.hpp"
#include "nexigen/tools/host/host_source_registry.hpp"

namespace host = nexigen::tools::host;
namespace support = nexigen::tools::host::test_support;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
            ++g_failures;                                                                          \
        }                                                                                          \
    } while (false)

class TempFixture {
public:
    TempFixture(std::string_view name, std::string_view source)
        : root_(std::filesystem::temp_directory_path() /
                ("nexigen-host-facts-" + std::string(name) + "-" + std::to_string(::getpid()))) {
        std::filesystem::remove_all(root_);
        support::copy_fixture_into(source, root_);
    }
    ~TempFixture() { std::filesystem::remove_all(root_); }
    [[nodiscard]] const std::filesystem::path& root() const { return root_; }
    [[nodiscard]] std::string proc() const { return (root_ / "proc").string(); }
    [[nodiscard]] std::string sys() const { return (root_ / "sys").string(); }

    void write(const std::filesystem::path& relative, std::string_view content) {
        std::filesystem::create_directories((root_ / relative).parent_path());
        std::ofstream out(root_ / relative, std::ios::binary | std::ios::trunc);
        out << content;
    }

private:
    std::filesystem::path root_;
};

host::HostFactsOptions bridge_options(const std::string& proc_root, const std::string& sys_root) {
    host::HostFactsOptions options{};
    options.proc_root = proc_root;
    options.sys_root = sys_root;
    options.enable_observe_rich = false;
    options.evaluate_warnings = false;
    return options;
}

host::HostFactsOptions observe_options(const std::string& proc_root, const std::string& sys_root) {
    host::HostFactsOptions options{};
    options.proc_root = proc_root;
    options.sys_root = sys_root;
    return options;
}

void test_shared_target_and_namespace() {
    // @scenario tools/host-facts#Shared layer target and namespace resolve
    NX_CHECK(host::kHostSourceCount == 28U);
    for (std::size_t i = 0U; i < host::kHostSourceCount; ++i) {
        NX_CHECK(host::kHostSources[i].read_only);
        NX_CHECK(host::kHostSources[i].id != nullptr);
    }
    TempFixture fixture("target", "full");
    host::HostFactsCollector collector(bridge_options(fixture.proc(), fixture.sys()));
    const host::HostFactsSnapshot& facts = collector.collect(1000000000ULL);
    NX_CHECK(facts.bridge_cpu.aggregate_present);
    NX_CHECK(std::fabs(facts.bridge_cpu.aggregate.usage_percent - 12.5) < 0.001);
    NX_CHECK(collector.to_string().find("HostFactsCollector") != std::string::npos);
}

void test_bridge_and_observe_parsing() {
    TempFixture fixture("parse", "full");
    host::HostFactsCollector bridge(bridge_options(fixture.proc(), fixture.sys()));
    const host::HostFactsSnapshot& b = bridge.collect(1000000000ULL);
    NX_CHECK(b.bridge_cpu.cpu_detail_count == 2U);
    NX_CHECK(std::fabs(b.bridge_cpu.load1 - 0.5) < 0.001);
    NX_CHECK(b.bridge_memory.have_total && b.bridge_memory.total_kib == 1000U);
    NX_CHECK(b.bridge_disk.any && b.bridge_disk.detail_count == 1U);
    NX_CHECK(b.bridge_disk.total_read_bytes == 51200U);
    NX_CHECK(b.bridge_net.any && b.bridge_net.rx_bytes == 4000U);
    NX_CHECK(b.sensors.thermal_count == 2U);
    NX_CHECK(b.sensors.hwmon_count == 1U);
    NX_CHECK(b.sensors.power_supply_count == 2U);
    NX_CHECK(b.sensors.rapl_count == 1U);
    NX_CHECK(b.sources[host::host_source_index(host::HostSourceId::ProcStat)].available);
    NX_CHECK(std::fabs(b.sensors.thermal[1].temp_parsed - 45000) < 0.1);

    host::HostFactsCollector observe(observe_options(fixture.proc(), fixture.sys()));
    const host::HostFactsSnapshot& o = observe.collect(1000000000ULL);
    NX_CHECK(o.cpu.has_cpuinfo && o.cpu.has_cpus);
    NX_CHECK(o.cpu.model.equals("Test CPU"));
    NX_CHECK(o.cpu.processor_count == 2U);
    NX_CHECK(o.cpu.cpu_count >= 1U);
    NX_CHECK(o.cpu.has_vulnerabilities && o.cpu.has_numa);
    NX_CHECK(o.interrupts.interrupts.count == 1U);
    NX_CHECK(o.interrupts.softirqs.count == 1U);
    NX_CHECK(o.interrupts.interrupts.rows[0].cpu_count == 4U);
    NX_CHECK(o.interrupts.affinity_count == 1U);
    NX_CHECK(o.interrupts.pcie_count == 1U);
    NX_CHECK(o.sensors.edac_count == 1U);
    NX_CHECK(o.sensors.aer_count == 1U);
    NX_CHECK(o.inventory.iommu_count == 1U);
    NX_CHECK(o.inventory.nvme_count == 1U);
    NX_CHECK(o.inventory.iio_count == 1U);
    NX_CHECK(o.inventory.ptp_count == 1U);
    NX_CHECK(o.inventory.usb_count == 1U);
    NX_CHECK(o.inventory.block_count == 1U);
    NX_CHECK(o.inventory.net_count == 1U);
    NX_CHECK(o.inventory.dmi.count >= 1U);
}

void test_partial_source_degradation() {
    // @scenario tools/host-facts#Partial source degradation is isolated
    TempFixture fixture("degrade", "full");
    std::filesystem::remove(fixture.root() / "proc/meminfo");
    host::HostFactsCollector collector(bridge_options(fixture.proc(), fixture.sys()));
    const host::HostFactsSnapshot& facts = collector.collect(1000000000ULL);
    const host::HostSourceStatus& memory =
        facts.sources[host::host_source_index(host::HostSourceId::ProcMeminfo)];
    const host::HostSourceStatus& stat =
        facts.sources[host::host_source_index(host::HostSourceId::ProcStat)];
    NX_CHECK(!memory.available);
    NX_CHECK(memory.error == host::HostSourceError::Missing);
    NX_CHECK(stat.available);
    NX_CHECK(facts.bridge_cpu.aggregate_present);
    NX_CHECK(facts.bridge_disk.any);
    NX_CHECK(!facts.bridge_memory.have_total);

    TempFixture permission("permission", "permission");
    const auto stat_file = permission.root() / "proc/stat";
    std::filesystem::permissions(stat_file, std::filesystem::perms::none,
                                 std::filesystem::perm_options::replace);
    host::HostFactsCollector denied(bridge_options(permission.proc(), permission.sys()));
    const host::HostFactsSnapshot& d = denied.collect(1000000000ULL);
    const host::HostSourceStatus& denied_stat =
        d.sources[host::host_source_index(host::HostSourceId::ProcStat)];
    NX_CHECK(!denied_stat.available);
    NX_CHECK(denied_stat.error == host::HostSourceError::Permission);
    NX_CHECK(d.bridge_memory.have_total);
    NX_CHECK(d.sensors.thermal_count == 1U);
    std::filesystem::permissions(stat_file, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace);

    TempFixture malformed("malformed", "malformed");
    host::HostFactsCollector bad(bridge_options(malformed.proc(), malformed.sys()));
    const host::HostFactsSnapshot& m = bad.collect(1000000000ULL);
    NX_CHECK(m.bridge_cpu.stat_malformed);
    NX_CHECK(m.bridge_memory.malformed);
    NX_CHECK(m.bridge_memory.have_total);
    NX_CHECK(!m.sources[host::host_source_index(host::HostSourceId::ProcDiskstats)].available);
    NX_CHECK(!m.sources[host::host_source_index(host::HostSourceId::SysThermal)].available);
}

void test_shared_read_only_access() {
    TempFixture fixture("readonly", "full");
    const auto stat_path = fixture.root() / "proc/stat";
    std::ifstream before_in(stat_path, std::ios::binary);
    const std::string before((std::istreambuf_iterator<char>(before_in)),
                             std::istreambuf_iterator<char>());
    const auto before_time = std::filesystem::last_write_time(stat_path);
    host::HostFactsCollector collector(observe_options(fixture.proc(), fixture.sys()));
    static_cast<void>(collector.collect(1000000000ULL));
    static_cast<void>(collector.collect(2000000000ULL));
    std::ifstream after_in(stat_path, std::ios::binary);
    const std::string after((std::istreambuf_iterator<char>(after_in)),
                            std::istreambuf_iterator<char>());
    NX_CHECK(before == after);
    NX_CHECK(std::filesystem::last_write_time(stat_path) == before_time);
}

void test_warning_thresholds_and_kinds() {
    // @scenario tools/host-facts#Warning kinds and thresholds are preserved
    TempFixture fixture("warnings", "full");
    host::HostFactsOptions options = observe_options(fixture.proc(), fixture.sys());
    options.irq_per_cpu_rate = 500.0;
    options.irq_total_rate = 500.0;
    options.softirq_per_cpu_rate = 500.0;
    options.imbalance_factor = 4.0;
    options.imbalance_min_rate = 100.0;
    NX_CHECK(options.rt_cpus.add(1).has_value());
    host::HostFactsCollector collector(options);
    const host::HostFactsSnapshot& first = collector.collect(1000000000ULL);
    bool first_sensor = false;
    for (std::uint16_t i = 0U; i < first.warning_count; ++i) {
        if (first.warnings[i].kind == host::HostWarningKind::SensorThreshold) {
            first_sensor = true;
        }
    }
    NX_CHECK(first_sensor);

    fixture.write("proc/interrupts", "           CPU0       CPU1       CPU2       CPU3\n"
                                     "  1:       1000        100        100        100  "
                                     "IO-APIC   1-edge  i8042\n");
    fixture.write("proc/softirqs", "                    CPU0       CPU1       CPU2       CPU3\n"
                                   "          NET_RX:   1000        100        100        100\n");
    const host::HostFactsSnapshot& second = collector.collect(2000000000ULL);
    bool irq_rate = false;
    bool soft_rate = false;
    bool imbalance = false;
    bool overlap = false;
    bool sensor = false;
    bool irq_value_ok = false;
    for (std::uint16_t i = 0U; i < second.warning_count; ++i) {
        const host::HostWarning& warning = second.warnings[i];
        switch (warning.kind) {
            case host::HostWarningKind::IrqRate:
                irq_rate = true;
                if (warning.subject.equals("interrupts") && warning.cpu == 0 &&
                    std::fabs(warning.value - 900.0) < 0.01 &&
                    std::fabs(warning.threshold - 500.0) < 0.01) {
                    irq_value_ok = true;
                }
                break;
            case host::HostWarningKind::SoftirqRate:     soft_rate = true; break;
            case host::HostWarningKind::IrqImbalance:    imbalance = true; break;
            case host::HostWarningKind::RtCoreOverlap:   overlap = true; break;
            case host::HostWarningKind::SensorThreshold: sensor = true; break;
        }
    }
    NX_CHECK(irq_rate && irq_value_ok);
    NX_CHECK(soft_rate);
    NX_CHECK(imbalance);
    NX_CHECK(overlap);
    NX_CHECK(sensor);
}

void test_slow_source_caching() {
    // @scenario tools/host-facts#Slow sources are cached across samples
    TempFixture fixture("cache", "full");
    host::HostFactsCollector collector(observe_options(fixture.proc(), fixture.sys()));
    const host::HostFactsSnapshot& first = collector.collect(1000000000ULL);
    NX_CHECK(first.cpu_refreshed);
    NX_CHECK(first.sensors_refreshed);
    NX_CHECK(first.inventory_refreshed);
    const std::uint16_t cpu_processors = first.cpu.processor_count;
    const std::uint16_t thermal_count = first.sensors.thermal_count;
    const std::uint16_t dmi_count = first.inventory.dmi.count;

    fixture.write("sys/class/thermal/thermal_zone0/temp", "99000\n");
    const host::HostFactsSnapshot& cached = collector.collect(1500000000ULL);
    NX_CHECK(!cached.cpu_refreshed);
    NX_CHECK(!cached.sensors_refreshed);
    NX_CHECK(!cached.inventory_refreshed);
    NX_CHECK(cached.cpu.processor_count == cpu_processors);
    NX_CHECK(cached.sensors.thermal_count == thermal_count);
    NX_CHECK(cached.inventory.dmi.count == dmi_count);
    NX_CHECK(cached.sensors.thermal_count > 0U &&
             std::fabs(cached.sensors.thermal[0].temp_parsed - 25000) < 0.1);

    const host::HostFactsSnapshot& cpu_due = collector.collect(2100000000ULL);
    NX_CHECK(cpu_due.cpu_refreshed);
    NX_CHECK(!cpu_due.sensors_refreshed);
    NX_CHECK(!cpu_due.inventory_refreshed);

    const host::HostFactsSnapshot& sensor_due = collector.collect(6100000000ULL);
    NX_CHECK(sensor_due.sensors_refreshed);
    NX_CHECK(!sensor_due.inventory_refreshed);
    NX_CHECK(std::fabs(sensor_due.sensors.thermal[0].temp_parsed - 99000) < 0.1);

    const host::HostFactsSnapshot& inventory_due = collector.collect(62000000000ULL);
    NX_CHECK(inventory_due.inventory_refreshed);
}

void test_source_recovery_clears_unavailable() {
    TempFixture fixture("recover", "missing");
    host::HostFactsCollector collector(observe_options(fixture.proc(), fixture.sys()));
    const host::HostFactsSnapshot& missing = collector.collect(1000000000ULL);
    NX_CHECK(!missing.sources[host::host_source_index(host::HostSourceId::ProcCpuinfo)].available);
    NX_CHECK(!missing.sources[host::host_source_index(host::HostSourceId::SysThermal)].available);
    support::copy_fixture_into("full", fixture.root());
    const host::HostFactsSnapshot& recovered = collector.collect(8000000000ULL);
    NX_CHECK(recovered.sources[host::host_source_index(host::HostSourceId::ProcCpuinfo)].available);
    NX_CHECK(recovered.sources[host::host_source_index(host::HostSourceId::SysThermal)].available);
    NX_CHECK(recovered.cpu.has_cpuinfo);
    NX_CHECK(recovered.sensors.thermal_count > 0U);
}

void test_host_facts_edges() {
    // Error vocabulary, source registry and bounded key/value lists.
    NX_CHECK(host::to_string(host::HostSourceError::Permission) == "permission");
    NX_CHECK(host::to_string(host::HostSourceError::Malformed) == "malformed");
    NX_CHECK(host::to_string(host::HostSourceError::Transient) == "transient");
    NX_CHECK(host::to_string(static_cast<host::HostSourceError>(99)) == "missing");
    host::HostSourceError parsed{};
    NX_CHECK(host::from_string("permission", parsed));
    NX_CHECK(parsed == host::HostSourceError::Permission);
    NX_CHECK(!host::from_string("bogus", parsed));
    NX_CHECK(host::host_source(host::HostSourceId::ProcStat).id != nullptr);
    NX_CHECK(host::host_source(static_cast<host::HostSourceId>(255U)).id != nullptr);
    host::HostKeyValueList<1> list{};
    NX_CHECK(list.add("a", "b"));
    NX_CHECK(!list.add("c", "d"));

    // Collector moves, cache due in the past and rich warnings disabled.
    TempFixture fixture("edges", "full");
    host::HostFactsOptions rich = observe_options(fixture.proc(), fixture.sys());
    rich.evaluate_warnings = false;
    host::HostFactsCollector collector(rich);
    NX_CHECK(collector.options().proc_root == fixture.proc());
    host::HostFactsCollector moved(std::move(collector));
    const host::HostFactsOptions assigned_options = observe_options(fixture.proc(), fixture.sys());
    host::HostFactsCollector assigned(assigned_options);
    assigned = std::move(moved);
    const auto& first = assigned.collect(1000000000ULL);
    NX_CHECK(first.cpu_refreshed);
    const auto& backwards = assigned.collect(500000000ULL);
    NX_CHECK(backwards.cpu_refreshed);

    // Malformed proc parsers: CPU index/field errors, meminfo/disk/net errors,
    // duplicate interrupt rows, malformed softirq tokens and missing cpu sysfs.
    TempFixture malformed("proc_edges", "full");
    malformed.write("proc/stat", "cpu 0 0 0 0 0 0 0 0\n"
                                 "cpuX 1 2 3 4 5 6 7 8\n"
                                 "cpu99999 1 2 3 4 5 6 7 8\n"
                                 "cpu 1\n"
                                 "cpu\n"
                                 "cpu \n");
    malformed.write("proc/loadavg", " \n");
    malformed.write("proc/meminfo", "MemTotal 1000 kB\nMemTotal:\nMemUnknown: 5\n");
    malformed.write("proc/diskstats", "8 0 \n8 0 sda 1 2\n");
    malformed.write("proc/net/dev", "badline\n: 1 2\neth0: 1 2 3\n");
    malformed.write("proc/cpuinfo", "processor : 1\nmodel name : NoNewline");
    malformed.write("proc/interrupts", " CPU0 CPU1\n 1: 10 20 extra\n 1: 15 25 extra\n");
    malformed.write("proc/softirqs", " CPU0 CPU1\n TIMER: 1 bad\n TIMER: 2 3\n");
    std::filesystem::remove_all(malformed.root() / "sys/devices/system/cpu");
    host::HostFactsCollector observe(observe_options(malformed.proc(), malformed.sys()));
    const host::HostFactsSnapshot& facts = observe.collect(1000000000ULL);
    NX_CHECK(facts.bridge_cpu.stat_malformed);
    NX_CHECK(facts.bridge_memory.malformed);
    NX_CHECK(facts.bridge_disk.malformed);
    NX_CHECK(facts.bridge_net.malformed);
    NX_CHECK(facts.cpu.has_cpuinfo);
    NX_CHECK(facts.interrupts.interrupts.count == 1U);
    NX_CHECK(facts.interrupts.softirqs.count == 1U);

    // Interrupt table capacity overflow and empty per-CPU imbalance.
    TempFixture interrupts("interrupt_edges", "full");
    std::string table = "CPU0 CPU1\n";
    for (int i = 0; i < 300; ++i) {
        table += " " + std::to_string(i) + ": 1 2\n";
    }
    interrupts.write("proc/interrupts", table);
    interrupts.write("proc/softirqs", "CPU0 CPU1\n\n   : 1 2\n");
    host::HostFactsCollector irq(observe_options(interrupts.proc(), interrupts.sys()));
    const host::HostFactsSnapshot& irq_facts = irq.collect(1000000000ULL);
    NX_CHECK(irq_facts.interrupts.interrupts.count >= 1U);
    host::HostFactsCollector irq_second(observe_options(interrupts.proc(), interrupts.sys()));
    static_cast<void>(irq_second.collect(1000000000ULL));
    static_cast<void>(irq_second.collect(2000000000ULL));
}

} // namespace

int main() {
    test_shared_target_and_namespace();
    test_bridge_and_observe_parsing();
    test_partial_source_degradation();
    test_shared_read_only_access();
    test_warning_thresholds_and_kinds();
    test_slow_source_caching();
    test_source_recovery_clears_unavailable();
    test_host_facts_edges();
    std::printf("host_facts_test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
