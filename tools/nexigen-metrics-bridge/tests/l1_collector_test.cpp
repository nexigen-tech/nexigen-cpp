// nexigen::tools::bridge — bounded read-only L1 collector tests.
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

#include <unistd.h>

#include "allocation_trap.hpp"
#include "fixture_paths.hpp"
#include "nexigen/tools/bridge/l1_collector.hpp"

namespace nexigen::tools::bridge::test_support {

std::atomic<bool> g_allocation_trap{false};
std::atomic<std::size_t> g_allocation_count{0};

void note_test_allocation() noexcept {
    if (g_allocation_trap.load(std::memory_order_relaxed)) {
        g_allocation_count.fetch_add(1U, std::memory_order_relaxed);
    }
}

void* test_allocate_or_abort(std::size_t size) noexcept {
    void* pointer = std::malloc(size == 0U ? 1U : size);
    if (pointer == nullptr) {
        std::abort();
    }
    return pointer;
}

void arm_allocation_trap() noexcept {
    g_allocation_count.store(0U, std::memory_order_relaxed);
    g_allocation_trap.store(true, std::memory_order_relaxed);
}

std::size_t disarm_allocation_trap() noexcept {
    g_allocation_trap.store(false, std::memory_order_relaxed);
    return g_allocation_count.load(std::memory_order_relaxed);
}

std::size_t allocation_count() noexcept {
    return g_allocation_count.load(std::memory_order_relaxed);
}

} // namespace nexigen::tools::bridge::test_support

void* operator new(std::size_t size) {
    nexigen::tools::bridge::test_support::note_test_allocation();
    return nexigen::tools::bridge::test_support::test_allocate_or_abort(size);
}

void* operator new[](std::size_t size) {
    nexigen::tools::bridge::test_support::note_test_allocation();
    return nexigen::tools::bridge::test_support::test_allocate_or_abort(size);
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    nexigen::tools::bridge::test_support::note_test_allocation();
    return std::malloc(size == 0U ? 1U : size);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    nexigen::tools::bridge::test_support::note_test_allocation();
    return std::malloc(size == 0U ? 1U : size);
}

void* operator new(std::size_t size, std::align_val_t alignment) {
    nexigen::tools::bridge::test_support::note_test_allocation();
    const std::size_t align = static_cast<std::size_t>(alignment);
    void* pointer = nullptr;
    if (::posix_memalign(&pointer, align < sizeof(void*) ? sizeof(void*) : align,
                         size == 0U ? 1U : size) != 0) {
        std::abort();
    }
    return pointer;
}

void* operator new[](std::size_t size, std::align_val_t alignment) {
    return ::operator new(size, alignment);
}

void operator delete(void* pointer) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer) noexcept {
    std::free(pointer);
}
void operator delete(void* pointer, std::size_t) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::size_t) noexcept {
    std::free(pointer);
}
void operator delete(void* pointer, std::align_val_t) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::align_val_t) noexcept {
    std::free(pointer);
}
void operator delete(void* pointer, std::size_t, std::align_val_t) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::size_t, std::align_val_t) noexcept {
    std::free(pointer);
}

namespace bridge = nexigen::tools::bridge;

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

struct Fixture {
    std::filesystem::path root;
    explicit Fixture(std::string_view name, std::string_view source = "full") {
        root = std::filesystem::temp_directory_path() /
               ("nexigen-bridge-l1-" + std::string(name) + "-" + std::to_string(::getpid()));
        std::filesystem::remove_all(root);
        nexigen::tools::host::test_support::copy_fixture_into(source, root);
    }
    ~Fixture() { std::filesystem::remove_all(root); }
    void write(const std::filesystem::path& relative, std::string_view content) {
        std::filesystem::create_directories((root / relative).parent_path());
        std::ofstream out(root / relative, std::ios::binary);
        out << content;
    }
    [[nodiscard]] std::string proc() const { return (root / "proc").string(); }
    [[nodiscard]] std::string sys() const { return (root / "sys").string(); }
};

const bridge::L1MetricSample* find_sample(const bridge::L1SampleBatch& batch,
                                          std::string_view metric, std::string_view device = {}) {
    for (std::size_t i = 0U; i < batch.count; ++i) {
        const bridge::L1MetricSample& sample = batch.samples[i];
        const std::string_view sample_metric(sample.metric.data());
        const std::string_view sample_device(sample.device.data());
        if (sample_metric == metric && sample_device == device) {
            return &sample;
        }
    }
    return nullptr;
}

void check_full_base_headers(const bridge::L1SampleBatch& batch) {
    NX_CHECK(batch.count > 0U);
    NX_CHECK(batch.errors == 0U);
    NX_CHECK(batch.malformed_mask == 0U);
    NX_CHECK(batch.missing_mask == 0U);
    NX_CHECK((batch.available_mask & 0x3FU) == 0x3FU);
    const auto* usage = find_sample(batch, "cpu.usage_percent");
    NX_CHECK(usage != nullptr);
    if (usage != nullptr) {
        NX_CHECK(std::fabs(usage->value - 12.5) < 0.0001);
    }
    NX_CHECK(find_sample(batch, "cpu.load1") != nullptr);
    const auto* total = find_sample(batch, "memory.total_bytes");
    NX_CHECK(total != nullptr && std::fabs(total->value - 1024000.0) < 0.1);
    const auto* available = find_sample(batch, "memory.available_bytes");
    NX_CHECK(available != nullptr && std::fabs(available->value - 409600.0) < 0.1);
    const auto* used = find_sample(batch, "memory.used_bytes");
    NX_CHECK(used != nullptr && std::fabs(used->value - 614400.0) < 0.1);
    const auto* swap_used = find_sample(batch, "memory.swap_used_bytes");
    NX_CHECK(swap_used != nullptr && std::fabs(swap_used->value - 307200.0) < 0.1);
}

void check_full_base_io_power(const bridge::L1SampleBatch& batch) {
    const auto* disk_read = find_sample(batch, "disk.read_bytes");
    NX_CHECK(disk_read != nullptr && std::fabs(disk_read->value - 51200.0) < 0.1);
    const auto* disk_write = find_sample(batch, "disk.write_bytes");
    NX_CHECK(disk_write != nullptr && std::fabs(disk_write->value - 102400.0) < 0.1);
    const auto* rx = find_sample(batch, "net.rx_bytes");
    NX_CHECK(rx != nullptr && std::fabs(rx->value - 4000.0) < 0.1);
    const auto* tx = find_sample(batch, "net.tx_bytes");
    NX_CHECK(tx != nullptr && std::fabs(tx->value - 6000.0) < 0.1);
    const auto* rx_err = find_sample(batch, "net.rx_errors");
    NX_CHECK(rx_err != nullptr && std::fabs(rx_err->value - 6.0) < 0.1);
    const auto* tx_drop = find_sample(batch, "net.tx_dropped");
    NX_CHECK(tx_drop != nullptr && std::fabs(tx_drop->value - 12.0) < 0.1);
    const auto* thermal = find_sample(batch, "thermal.max_celsius");
    NX_CHECK(thermal != nullptr && std::fabs(thermal->value - 45.0) < 0.001);
    const auto* watts = find_sample(batch, "power.package_watts");
    NX_CHECK(watts != nullptr && std::fabs(watts->value - 12.5) < 0.001);
    const auto* battery = find_sample(batch, "power.battery_percent");
    NX_CHECK(battery != nullptr && std::fabs(battery->value - 80.0) < 0.001);
    NX_CHECK(find_sample(batch, "disk.read_bytes", "sda") == nullptr);
    NX_CHECK(find_sample(batch, "disk.io_millis", "sda") == nullptr);
    NX_CHECK(find_sample(batch, "net.rx_bytes", "eth0") == nullptr);
    NX_CHECK(find_sample(batch, "thermal.temp_celsius", "thermal_zone1") == nullptr);
    NX_CHECK(find_sample(batch, "irq.interrupts_total") == nullptr);
    NX_CHECK(find_sample(batch, "cpu.user_percent") == nullptr);
    NX_CHECK(find_sample(batch, "power.rapl_energy_uj", "intel-rapl:0") == nullptr);
    NX_CHECK(find_sample(batch, "inventory.cpu_count") == nullptr);
}

bool has_cpu1_detail(const bridge::L1SampleBatch& detailed) {
    for (std::size_t i = 0U; i < detailed.count; ++i) {
        if (std::string_view(detailed.samples[i].metric.data()) == "cpu.usage_percent" &&
            std::string_view(detailed.samples[i].entity.data()) == "cpu1") {
            return true;
        }
    }
    return false;
}

void test_full_fixture_base() {
    // @scenario tools/host-facts#Bridge availability masks stay identical
    // @scenario tools/host-facts#Shared fixture corpus drives all three suites
    Fixture fixture("full");
    bridge::L1Collector base(fixture.proc(), fixture.sys(), false);
    const bridge::L1SampleBatch batch = base.sample();
    check_full_base_headers(batch);
    check_full_base_io_power(batch);

    // Read-only collection leaves fixture contents untouched.
    std::ifstream input(fixture.root / "proc/stat", std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    NX_CHECK(text.starts_with("cpu  100 0 50"));
}

void test_full_fixture_detail() {
    // @scenario tools/host-facts#Bridge L1 golden samples stay identical
    Fixture fixture("full_detail");
    bridge::L1Collector detail(fixture.proc(), fixture.sys(), true);
    const bridge::L1SampleBatch detailed = detail.sample();
    NX_CHECK(find_sample(detailed, "disk.read_bytes", "sda") != nullptr);
    NX_CHECK(find_sample(detailed, "net.rx_bytes", "eth0") != nullptr);
    NX_CHECK(find_sample(detailed, "thermal.temp_celsius", "thermal_zone1") != nullptr);
    NX_CHECK(has_cpu1_detail(detailed));
    NX_CHECK(find_sample(detailed, "power.hwmon_watts", "hwmon0") != nullptr);
    const auto* user = find_sample(detailed, "cpu.user_percent");
    NX_CHECK(user != nullptr && std::fabs(user->value - (100.0 / 12.0)) < 0.01);
    const auto* time_seconds = find_sample(detailed, "cpu.time_seconds");
    NX_CHECK(time_seconds != nullptr && std::fabs(time_seconds->value - 12.0) < 0.001);
    const auto* irq = find_sample(detailed, "irq.interrupts_total");
    NX_CHECK(irq != nullptr && std::fabs(irq->value - 1000.0) < 0.001);
    const auto* softirq = find_sample(detailed, "softirq.count_total");
    NX_CHECK(softirq != nullptr && std::fabs(softirq->value - 500.0) < 0.001);
    const auto* io_millis = find_sample(detailed, "disk.io_millis", "sda");
    NX_CHECK(io_millis != nullptr && std::fabs(io_millis->value - 35.0) < 0.001);
    const auto* rapl = find_sample(detailed, "power.rapl_energy_uj", "intel-rapl:0");
    NX_CHECK(rapl != nullptr && std::fabs(rapl->value - 12345678.0) < 0.1);
    const auto* cpu_count = find_sample(detailed, "inventory.cpu_count");
    NX_CHECK(cpu_count != nullptr && std::fabs(cpu_count->value - 2.0) < 0.001);
    const auto* disk_count = find_sample(detailed, "inventory.disk_count");
    NX_CHECK(disk_count != nullptr && std::fabs(disk_count->value - 1.0) < 0.001);
    const auto* net_count = find_sample(detailed, "inventory.net_interface_count");
    NX_CHECK(net_count != nullptr && std::fabs(net_count->value - 2.0) < 0.001);
    const auto* thermal_count = find_sample(detailed, "inventory.thermal_zone_count");
    NX_CHECK(thermal_count != nullptr && std::fabs(thermal_count->value - 2.0) < 0.001);
    const auto* power_count = find_sample(detailed, "inventory.power_sensor_count");
    NX_CHECK(power_count != nullptr && std::fabs(power_count->value - 3.0) < 0.001);
}

void fill_capped_fixture(Fixture& fixture) {
    std::string stat = "cpu 100 0 50 1000 50 0 0 0 0 0\n";
    for (std::size_t i = 0; i < bridge::kDetailFamilyCaps.cpus + 4U; ++i) {
        stat += "cpu" + std::to_string(i) + " 100 0 50 1000 50 0 0 0 0 0\n";
    }
    stat += "intr 1000 0 500\nsoftirq 500 0 0\n";
    fixture.write("proc/stat", stat);
    fixture.write("proc/loadavg", "0.50 0.40 0.30 1/100 1234\n");
    fixture.write("proc/meminfo", "MemTotal: 1000 kB\nMemAvailable: 400 kB\n");
    std::string disk;
    for (std::size_t i = 0; i < bridge::kDetailFamilyCaps.disks + 4U; ++i) {
        disk += "   8 " + std::to_string(i) + " sd" + std::to_string(i) +
                " 10 0 100 0 20 0 200 0 0 35 0 0 0 0\n";
    }
    fixture.write("proc/diskstats", disk);
    std::string net = "Inter-| Receive | Transmit\n"
                      " face |bytes packets errs drop fifo frame compressed multicast|"
                      "bytes packets errs drop fifo colls carrier compressed\n";
    for (std::size_t i = 0; i < bridge::kDetailFamilyCaps.net_interfaces + 4U; ++i) {
        net += "  eth" + std::to_string(i) + ": 1000 10 1 2 0 0 0 0 2000 20 3 4 0 0 0 0\n";
    }
    fixture.write("proc/net/dev", net);
    for (std::size_t i = 0; i < bridge::kDetailFamilyCaps.thermal_zones + 4U; ++i) {
        const std::string rel = "sys/class/thermal/thermal_zone" + std::to_string(i) + "/temp";
        std::filesystem::create_directories((fixture.root / rel).parent_path());
        fixture.write(rel, "35000\n");
    }
    for (std::size_t i = 0; i < bridge::kDetailFamilyCaps.power_sensors + 4U; ++i) {
        const std::string rel = "sys/class/power_supply/BAT" + std::to_string(i) + "/capacity";
        std::filesystem::create_directories((fixture.root / rel).parent_path());
        fixture.write(rel, "80\n");
        const std::string hwrel = "sys/class/hwmon/hwmon" + std::to_string(i) + "/power1_input";
        std::filesystem::create_directories((fixture.root / hwrel).parent_path());
        fixture.write(hwrel, "12500000\n");
    }
}

std::size_t count_detail(const bridge::L1SampleBatch& batch, std::string_view metric,
                         bool entity_prefix = false) {
    std::size_t count = 0U;
    for (std::size_t i = 0U; i < batch.count; ++i) {
        const bridge::L1MetricSample& sample = batch.samples[i];
        if (std::string_view(sample.metric.data()) != metric) {
            continue;
        }
        if (entity_prefix) {
            if (std::string_view(sample.entity.data()).starts_with("cpu")) {
                ++count;
            }
        } else if (sample.device[0] != '\0' || sample.entity[0] != '\0') {
            if (sample.device[0] != '\0') {
                ++count;
            }
        }
    }
    return count;
}

void check_detail_caps(const bridge::L1SampleBatch& batch) {
    NX_CHECK(batch.errors == 0U);
    NX_CHECK(batch.malformed_mask == 0U);
    NX_CHECK(batch.missing_mask == 0U);
    NX_CHECK(count_detail(batch, "cpu.time_seconds", true) == bridge::kDetailFamilyCaps.cpus);
    NX_CHECK(count_detail(batch, "disk.io_millis") == bridge::kDetailFamilyCaps.disks);
    NX_CHECK(count_detail(batch, "net.rx_bytes") == bridge::kDetailFamilyCaps.net_interfaces);
    NX_CHECK(count_detail(batch, "thermal.temp_celsius") ==
             bridge::kDetailFamilyCaps.thermal_zones);
    const std::size_t power_details =
        count_detail(batch, "power.hwmon_watts") + count_detail(batch, "power.battery_percent");
    NX_CHECK(power_details == bridge::kDetailFamilyCaps.power_sensors);
    NX_CHECK(batch.count < bridge::L1SampleBatch::kMaxSamples);
    NX_CHECK((batch.available_mask & 0x3FU) == 0x3FU);
    NX_CHECK((batch.available_mask & bridge::l1_source_bit(bridge::L1Source::Inventory)) != 0U);
    const auto* cpu_count = find_sample(batch, "inventory.cpu_count");
    NX_CHECK(cpu_count != nullptr &&
             std::fabs(cpu_count->value - static_cast<double>(bridge::kDetailFamilyCaps.cpus)) <
                 0.001);
    const auto* disk_count = find_sample(batch, "inventory.disk_count");
    NX_CHECK(disk_count != nullptr &&
             std::fabs(disk_count->value - static_cast<double>(bridge::kDetailFamilyCaps.disks)) <
                 0.001);
    const auto* net_count = find_sample(batch, "inventory.net_interface_count");
    NX_CHECK(net_count != nullptr &&
             std::fabs(net_count->value -
                       static_cast<double>(bridge::kDetailFamilyCaps.net_interfaces)) < 0.001);
    const auto* thermal_count = find_sample(batch, "inventory.thermal_zone_count");
    NX_CHECK(thermal_count != nullptr &&
             std::fabs(thermal_count->value -
                       static_cast<double>(bridge::kDetailFamilyCaps.thermal_zones)) < 0.001);
    const auto* power_count = find_sample(batch, "inventory.power_sensor_count");
    NX_CHECK(power_count != nullptr &&
             std::fabs(power_count->value -
                       static_cast<double>(bridge::kDetailFamilyCaps.power_sensors)) < 0.001);
}

void test_detail_caps_bounded() {
    Fixture fixture("caps");
    fill_capped_fixture(fixture);
    bridge::L1Collector collector(fixture.proc(), fixture.sys(), true);
    check_detail_caps(collector.sample());
}

void test_sample_allocation_free() {
    Fixture fixture("alloc");
    bridge::L1Collector collector(fixture.proc(), fixture.sys(), true);
    const bridge::L1SampleBatch warmup = collector.sample();
    NX_CHECK(warmup.count > 0U);
    bridge::test_support::arm_allocation_trap();
    const bridge::L1SampleBatch batch = collector.sample();
    const std::size_t allocations = bridge::test_support::disarm_allocation_trap();
    NX_CHECK(allocations == 0U);
    NX_CHECK(batch.count > 0U);
    NX_CHECK(find_sample(batch, "inventory.cpu_count") != nullptr);
}

void test_rapl_detail_cap() {
    Fixture fixture("rapl_caps");
    std::filesystem::remove_all(fixture.root / "sys/class/thermal");
    std::filesystem::remove_all(fixture.root / "sys/class/hwmon");
    std::filesystem::remove_all(fixture.root / "sys/class/power_supply");
    for (std::size_t i = 0; i < bridge::kDetailFamilyCaps.power_sensors + 4U; ++i) {
        fixture.write("sys/class/powercap/intel-rapl:" + std::to_string(i) + "/energy_uj",
                      "1000\n");
    }
    bridge::L1Collector collector(fixture.proc(), fixture.sys(), true);
    const bridge::L1SampleBatch batch = collector.sample();
    NX_CHECK(batch.errors == 0U);
    NX_CHECK(batch.malformed_mask == 0U);
    NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Power)) == 0U);
    NX_CHECK(count_detail(batch, "power.rapl_energy_uj") ==
             bridge::kDetailFamilyCaps.power_sensors);
    const auto* power_count = find_sample(batch, "inventory.power_sensor_count");
    NX_CHECK(power_count != nullptr &&
             std::fabs(power_count->value -
                       static_cast<double>(bridge::kDetailFamilyCaps.power_sensors)) < 0.001);
}

void test_partial_and_malformed_degrade() {
    Fixture fixture("partial", "malformed");
    std::filesystem::remove_all(fixture.root / "sys/class/thermal");
    std::filesystem::remove_all(fixture.root / "sys/class/power_supply");
    std::filesystem::remove_all(fixture.root / "sys/class/hwmon");
    fixture.write("proc/stat", "cpu not numbers here\n");
    fixture.write("proc/meminfo", "MemTotal: 1000 kB\n"
                                  "MemAvailable: broken\n");
    // loadavg, diskstats, net/dev and sysfs entries are absent.
    bridge::L1Collector collector(fixture.proc(), fixture.sys(), true);
    const bridge::L1SampleBatch batch = collector.sample();
    NX_CHECK(batch.errors > 0U);
    NX_CHECK((batch.malformed_mask & bridge::l1_source_bit(bridge::L1Source::Cpu)) != 0U);
    NX_CHECK((batch.malformed_mask & bridge::l1_source_bit(bridge::L1Source::Memory)) != 0U);
    NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Disk)) != 0U);
    NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Net)) != 0U);
    NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Thermal)) != 0U);
    NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Power)) != 0U);
    // Malformed memory did not zero-fill the available/used gauges.
    NX_CHECK(find_sample(batch, "memory.available_bytes") == nullptr);
    NX_CHECK(find_sample(batch, "memory.used_bytes") == nullptr);
    NX_CHECK(find_sample(batch, "cpu.usage_percent") == nullptr);
    const auto* total = find_sample(batch, "memory.total_bytes");
    NX_CHECK(total != nullptr && std::fabs(total->value - 1024000.0) < 0.1);
}

void test_malformed_cpu_memory_disk_net() {
    namespace fs = std::filesystem;
    {
        Fixture fixture("bad_proc_lines");
        fixture.write("proc/stat", "cpu 1 2 3 4 5 6 7 8\nintr bad\nsoftirq bad\n");
        fixture.write("proc/loadavg", "bad\n");
        fixture.write("proc/meminfo",
                      "MemTotal: 1000 kB\nMemFree: 100 kB\nBuffers: 50 kB\nCached: 150 kB\n"
                      "SwapTotal: 200 kB\nSwapFree: 800 kB\n");
        fixture.write("proc/diskstats", "bad line\n");
        fixture.write("proc/net/dev", "eth0: 1 2\n");
        bridge::L1Collector collector(fixture.proc(), fixture.sys(), true);
        const bridge::L1SampleBatch batch = collector.sample();
        NX_CHECK(batch.errors > 0U);
        NX_CHECK((batch.malformed_mask & bridge::l1_source_bit(bridge::L1Source::Cpu)) != 0U);
        NX_CHECK((batch.malformed_mask & bridge::l1_source_bit(bridge::L1Source::Disk)) != 0U);
        NX_CHECK((batch.malformed_mask & bridge::l1_source_bit(bridge::L1Source::Net)) != 0U);
        const auto* available = find_sample(batch, "memory.available_bytes");
        NX_CHECK(available != nullptr && std::fabs(available->value - 307200.0) < 0.1);
        const auto* used = find_sample(batch, "memory.used_bytes");
        NX_CHECK(used != nullptr && std::fabs(used->value - 716800.0) < 0.1);
        const auto* swap = find_sample(batch, "memory.swap_used_bytes");
        NX_CHECK(swap != nullptr && swap->value == 0.0);
    }
    {
        Fixture fixture("empty_optional");
        fs::remove_all(fixture.root / "proc/loadavg");
        fs::remove_all(fixture.root / "proc/diskstats");
        fs::remove_all(fixture.root / "proc/net/dev");
        fs::remove_all(fixture.root / "proc/meminfo");
        bridge::L1Collector collector(fixture.proc(), fixture.sys(), false);
        const bridge::L1SampleBatch batch = collector.sample();
        NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Memory)) != 0U);
        NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Disk)) != 0U);
        NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Net)) != 0U);
        NX_CHECK(batch.errors == 0U);
    }
    {
        Fixture fixture("header_only");
        fixture.write("proc/diskstats", "\n");
        fixture.write("proc/net/dev", "\n");
        bridge::L1Collector collector(fixture.proc(), fixture.sys(), false);
        const bridge::L1SampleBatch batch = collector.sample();
        NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Disk)) != 0U);
        NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Net)) != 0U);
    }
    {
        Fixture fixture("source_errors");
        fs::remove_all(fixture.root / "proc/stat");
        fs::create_directories(fixture.root / "proc/stat");
        fs::remove_all(fixture.root / "proc/meminfo");
        fs::create_directories(fixture.root / "proc/meminfo");
        fs::remove_all(fixture.root / "proc/diskstats");
        fs::create_directories(fixture.root / "proc/diskstats");
        fs::remove_all(fixture.root / "proc/net/dev");
        fs::create_directories(fixture.root / "proc/net/dev");
        bridge::L1Collector collector(fixture.proc(), fixture.sys(), true);
        const bridge::L1SampleBatch batch = collector.sample();
        NX_CHECK(batch.errors > 0U);
        NX_CHECK((batch.malformed_mask & bridge::l1_source_bit(bridge::L1Source::Memory)) != 0U ||
                 (batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Memory)) != 0U);
    }
    {
        Fixture fixture("thermal_power_bad");
        fs::remove_all(fixture.root / "sys/class/thermal");
        fs::remove_all(fixture.root / "sys/class/power_supply");
        fs::remove_all(fixture.root / "sys/class/hwmon");
        fs::remove_all(fixture.root / "sys/class/powercap");
        fixture.write("sys/class/thermal/thermal_zone0/temp", "bad\n");
        fixture.write("sys/class/power_supply/BAT0/capacity", "bad\n");
        fixture.write("sys/class/hwmon/not_hwmon/power1_input", "1000\n");
        fixture.write("sys/class/hwmon/hwmon0/power1_input", "bad\n");
        fs::create_directories(fixture.root / "sys/class/hwmon/hwmon1/power1_input");
        fixture.write("sys/class/powercap/intel-rapl:0/energy_uj", "bad\n");
        fs::create_directories(fixture.root / "sys/class/powercap/intel-rapl:1/energy_uj");
        bridge::L1Collector collector(fixture.proc(), fixture.sys(), true);
        const bridge::L1SampleBatch batch = collector.sample();
        NX_CHECK(batch.errors > 0U);
        NX_CHECK((batch.malformed_mask & bridge::l1_source_bit(bridge::L1Source::Thermal)) != 0U);
        NX_CHECK((batch.malformed_mask & bridge::l1_source_bit(bridge::L1Source::Power)) != 0U);
        NX_CHECK(collector.to_string().find("detail=true") != std::string::npos);
    }
    {
        Fixture fixture("source_missing_unreadable");
        fs::remove_all(fixture.root / "proc/stat");
        fs::remove_all(fixture.root / "proc/meminfo");
        fs::remove_all(fixture.root / "proc/diskstats");
        fs::remove_all(fixture.root / "proc/net/dev");
        fs::remove_all(fixture.root / "sys/class/thermal");
        fs::remove_all(fixture.root / "sys/class/power_supply");
        fs::remove_all(fixture.root / "sys/class/hwmon");
        fs::remove_all(fixture.root / "sys/class/powercap");
        bridge::L1Collector collector(fixture.proc(), fixture.sys(), true);
        const bridge::L1SampleBatch batch = collector.sample();
        NX_CHECK(batch.errors == 0U);
        NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Cpu)) != 0U);
        NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Memory)) != 0U);
        NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Disk)) != 0U);
        NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Net)) != 0U);
        NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Thermal)) != 0U);
        NX_CHECK((batch.missing_mask & bridge::l1_source_bit(bridge::L1Source::Power)) != 0U);
    }
}

} // namespace

int main() {
    test_full_fixture_base();
    test_full_fixture_detail();
    test_detail_caps_bounded();
    test_sample_allocation_free();
    test_rapl_detail_cap();
    test_partial_and_malformed_degrade();
    test_malformed_cpu_memory_disk_net();
    std::printf("l1_collector_test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
