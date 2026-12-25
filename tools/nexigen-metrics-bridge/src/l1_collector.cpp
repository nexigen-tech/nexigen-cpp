// nexigen::tools::bridge — bounded read-only L1 collector implementation.
#include "nexigen/tools/bridge/l1_collector.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

namespace nexigen::tools::bridge {

namespace {

enum class ReadStatus : std::uint8_t { Ok, Missing, Error };

/// @brief Bounded read-only file load without heap allocation.
[[nodiscard]] ReadStatus read_file_text(const char* path, char* buffer, std::size_t capacity,
                                        std::size_t& length) noexcept {
    length = 0U;
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return (errno == ENOENT || errno == ENOTDIR) ? ReadStatus::Missing : ReadStatus::Error;
    }
    if (capacity < 2U) {
        static_cast<void>(::close(fd));
        return ReadStatus::Error;
    }
    while (length + 1U < capacity) {
        const ssize_t got = ::read(fd, buffer + length, capacity - 1U - length);
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            static_cast<void>(::close(fd));
            return ReadStatus::Error;
        }
        if (got == 0) {
            break;
        }
        length += static_cast<std::size_t>(got);
    }
    static_cast<void>(::close(fd));
    buffer[length] = '\0';
    return ReadStatus::Ok;
}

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

[[nodiscard]] bool parse_u64(const char*& cursor, std::uint64_t& out) noexcept {
    while (*cursor == ' ' || *cursor == '\t') {
        ++cursor;
    }
    if (*cursor == '\0' || *cursor == '\n' || *cursor == ':') {
        return false;
    }
    char* end = nullptr;
    errno = 0;
    const unsigned long long value = std::strtoull(cursor, &end, 10);
    if (end == cursor || errno == ERANGE) {
        return false;
    }
    cursor = end;
    out = value;
    return true;
}

[[nodiscard]] bool parse_double(const char*& cursor, double& out) noexcept {
    while (*cursor == ' ' || *cursor == '\t') {
        ++cursor;
    }
    char* end = nullptr;
    errno = 0;
    const double value = std::strtod(cursor, &end);
    if (end == cursor || errno == ERANGE || !std::isfinite(value)) {
        return false;
    }
    cursor = end;
    out = value;
    return true;
}

[[nodiscard]] bool next_line(const char*& cursor, std::string_view& line) noexcept {
    if (*cursor == '\0') {
        return false;
    }
    const char* start = cursor;
    while (*cursor != '\0' && *cursor != '\n') {
        ++cursor;
    }
    const std::size_t size = static_cast<std::size_t>(cursor - start);
    line = std::string_view(start, size);
    if (*cursor == '\n') {
        ++cursor;
    }
    return true;
}

[[nodiscard]] std::string_view trim(std::string_view text) noexcept {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\r')) {
        text.remove_prefix(1);
    }
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) {
        text.remove_suffix(1);
    }
    return text;
}

[[nodiscard]] bool parse_meminfo_value(std::string_view line, std::string_view key,
                                       std::uint64_t& out) noexcept {
    if (!line.starts_with(key) || line.size() <= key.size() || line[key.size()] != ':') {
        return false;
    }
    const char* cursor = line.data() + key.size() + 1U;
    const char* const end = line.data() + line.size();
    while (cursor < end && (*cursor == ' ' || *cursor == '\t')) {
        ++cursor;
    }
    if (cursor >= end) {
        return false;
    }
    char* parsed_end = nullptr;
    const unsigned long long value = std::strtoull(cursor, &parsed_end, 10);
    if (parsed_end == cursor || parsed_end > end) {
        return false;
    }
    out = static_cast<std::uint64_t>(value);
    return true;
}

[[nodiscard]] bool parse_long_value(const char* text, long& out) noexcept {
    char* end = nullptr;
    errno = 0;
    const long value = std::strtol(text, &end, 10);
    if (end == text || errno == ERANGE) {
        return false;
    }
    out = value;
    return true;
}

enum class CpuLineKind : std::uint8_t { Ignored, Aggregate, PerCpu, Malformed };

[[nodiscard]] CpuLineKind parse_cpu_index(const char*& cursor, const char* end,
                                          int& cpu_number) noexcept {
    if (cursor < end && *cursor >= '0' && *cursor <= '9') {
        int number = 0;
        while (cursor < end && *cursor >= '0' && *cursor <= '9') {
            number = number * 10 + (*cursor - '0');
            if (number > 65'535) {
                return CpuLineKind::Ignored;
            }
            ++cursor;
        }
        cpu_number = number;
        return CpuLineKind::PerCpu;
    }
    if (cursor < end && *cursor != ' ' && *cursor != '\t') {
        return CpuLineKind::Ignored;
    }
    return CpuLineKind::Aggregate;
}

[[nodiscard]] bool parse_cpu_fields(const char*& cursor,
                                    std::array<std::uint64_t, 8>& values) noexcept {
    for (std::uint64_t& value : values) {
        if (!parse_u64(cursor, value)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] CpuLineKind parse_cpu_line(std::string_view line, int& cpu_index,
                                         std::array<std::uint64_t, 8>& values) noexcept {
    if (!line.starts_with("cpu")) {
        return CpuLineKind::Ignored;
    }
    const char* cursor = line.data() + 3U;
    const char* const end = line.data() + line.size();
    int cpu_number = -1;
    const CpuLineKind index_kind = parse_cpu_index(cursor, end, cpu_number);
    if (index_kind == CpuLineKind::Malformed || index_kind == CpuLineKind::Ignored) {
        return index_kind;
    }
    if (cursor >= end || (*cursor != ' ' && *cursor != '\t')) {
        return CpuLineKind::Ignored;
    }
    if (!parse_cpu_fields(cursor, values)) {
        return CpuLineKind::Malformed;
    }
    cpu_index = cpu_number + 1;
    return cpu_number < 0 ? CpuLineKind::Aggregate : CpuLineKind::PerCpu;
}

[[nodiscard]] double component_usage(bool previous_valid, std::uint64_t previous_total,
                                     std::uint64_t previous_value, std::uint64_t total,
                                     std::uint64_t value) noexcept {
    if (previous_valid && total > previous_total) {
        const std::uint64_t delta_total = total - previous_total;
        const std::uint64_t delta = value >= previous_value ? value - previous_value : 0U;
        return 100.0 * static_cast<double>(delta) / static_cast<double>(delta_total);
    }
    return total > 0U ? 100.0 * static_cast<double>(value) / static_cast<double>(total) : 0.0;
}

[[nodiscard]] double compute_cpu_usage(bool previous_valid, std::uint64_t previous_total,
                                       std::uint64_t previous_idle, std::uint64_t total,
                                       std::uint64_t idle_total) noexcept {
    if (previous_valid && total > previous_total) {
        const std::uint64_t delta_total = total - previous_total;
        const std::uint64_t delta_idle =
            idle_total >= previous_idle ? idle_total - previous_idle : 0U;
        return delta_total > delta_idle ? 100.0 * static_cast<double>(delta_total - delta_idle) /
                                              static_cast<double>(delta_total)
                                        : 0.0;
    }
    if (total > 0U) {
        return 100.0 * static_cast<double>(total - idle_total) / static_cast<double>(total);
    }
    return 0.0;
}

struct MemoryValues {
    bool have_total{false};
    bool have_available{false};
    bool have_free{false};
    bool have_buffers{false};
    bool have_cached{false};
    bool have_swap_total{false};
    bool have_swap_free{false};
    bool have_mem_available_key{false};
    std::uint64_t total{0};
    std::uint64_t available{0};
    std::uint64_t free_mem{0};
    std::uint64_t buffers{0};
    std::uint64_t cached{0};
    std::uint64_t swap_total{0};
    std::uint64_t swap_free{0};
};

void parse_meminfo(char* text, MemoryValues& values, bool& malformed) noexcept {
    static constexpr const char* kKeys[] = {"MemTotal", "MemAvailable", "MemFree", "Buffers",
                                            "Cached",   "SwapTotal",    "SwapFree"};
    const char* cursor = text;
    std::string_view line{};
    while (next_line(cursor, line)) {
        if (line.empty()) {
            continue;
        }
        for (std::size_t i = 0; i < std::size(kKeys); ++i) {
            if (!line.starts_with(kKeys[i])) {
                continue;
            }
            std::uint64_t value = 0;
            if (!parse_meminfo_value(line, kKeys[i], value)) {
                malformed = true;
                break;
            }
            if (i == 0U) {
                values.total = value;
                values.have_total = true;
            } else if (i == 1U) {
                values.available = value;
                values.have_mem_available_key = true;
            } else if (i == 2U) {
                values.free_mem = value;
                values.have_free = true;
            } else if (i == 3U) {
                values.buffers = value;
                values.have_buffers = true;
            } else if (i == 4U) {
                values.cached = value;
                values.have_cached = true;
            } else if (i == 5U) {
                values.swap_total = value;
                values.have_swap_total = true;
            } else {
                values.swap_free = value;
                values.have_swap_free = true;
            }
            break;
        }
    }
}

void append_memory_gauges(L1SampleBatch& batch, const MemoryValues& resolved) noexcept {
    constexpr std::uint64_t kKib = 1024ULL;
    if (resolved.have_total) {
        append_sample(batch, L1Source::Memory, "host", {}, "memory.total_bytes",
                      static_cast<double>(resolved.total * kKib));
    }
    if (resolved.have_available) {
        append_sample(batch, L1Source::Memory, "host", {}, "memory.available_bytes",
                      static_cast<double>(resolved.available * kKib));
    }
    if (resolved.have_total && resolved.have_available) {
        const std::uint64_t used =
            resolved.total >= resolved.available ? resolved.total - resolved.available : 0U;
        append_sample(batch, L1Source::Memory, "host", {}, "memory.used_bytes",
                      static_cast<double>(used * kKib));
    }
    if (resolved.have_cached) {
        append_sample(batch, L1Source::Memory, "host", {}, "memory.cached_bytes",
                      static_cast<double>(resolved.cached * kKib));
    }
    if (resolved.have_buffers) {
        append_sample(batch, L1Source::Memory, "host", {}, "memory.buffers_bytes",
                      static_cast<double>(resolved.buffers * kKib));
    }
}

void append_memory_samples(L1SampleBatch& batch, const MemoryValues& values) noexcept {
    constexpr std::uint64_t kKib = 1024ULL;
    MemoryValues resolved = values;
    if (!resolved.have_mem_available_key && resolved.have_free && resolved.have_buffers &&
        resolved.have_cached) {
        resolved.available = resolved.free_mem + resolved.buffers + resolved.cached;
        resolved.have_available = true;
    } else if (resolved.have_mem_available_key) {
        resolved.have_available = true;
    }
    append_memory_gauges(batch, resolved);
    if (!resolved.have_swap_total || !resolved.have_swap_free) {
        return;
    }
    const std::uint64_t swap_used =
        resolved.swap_total >= resolved.swap_free ? resolved.swap_total - resolved.swap_free : 0U;
    append_sample(batch, L1Source::Memory, "host", {}, "memory.swap_used_bytes",
                  static_cast<double>(swap_used * kKib));
}

[[nodiscard]] bool parse_disk_line(std::string_view line, std::string_view& name,
                                   std::uint64_t& read_bytes, std::uint64_t& write_bytes,
                                   std::uint64_t& io_millis) noexcept {
    const char* p = line.data();
    const char* const end = line.data() + line.size();
    std::uint64_t major = 0, minor = 0;
    if (!parse_u64(p, major) || !parse_u64(p, minor)) {
        return false;
    }
    while (p < end && (*p == ' ' || *p == '\t')) {
        ++p;
    }
    const char* const name_start = p;
    while (p < end && *p != ' ' && *p != '\t') {
        ++p;
    }
    name = std::string_view(name_start, static_cast<std::size_t>(p - name_start));
    if (name.empty()) {
        return false;
    }
    std::uint64_t fields[10]{};
    for (std::uint64_t& field : fields) {
        if (!parse_u64(p, field)) {
            return false;
        }
    }
    read_bytes = fields[2] * 512ULL;
    write_bytes = fields[6] * 512ULL;
    io_millis = fields[9];
    return true;
}

bool collect_power_supply(const std::string& sys_root, bool detail, L1SampleBatch& batch, bool& any,
                          bool& malformed, std::size_t& detail_count) noexcept {
    char power_supply[512];
    std::snprintf(power_supply, sizeof(power_supply), "%s/class/power_supply", sys_root.c_str());
    DIR* const dir = ::opendir(power_supply);
    if (dir == nullptr) {
        return false;
    }
    std::size_t sensor_count = 0U;
    while (struct dirent* const entry = ::readdir(dir)) {
        const std::string_view name(entry->d_name);
        if (name == "." || name == "..") {
            continue;
        }
        if (sensor_count >= kDetailFamilyCaps.power_sensors) {
            continue;
        }
        ++sensor_count;
        char path[1024];
        std::snprintf(path, sizeof(path), "%s/%s/capacity", power_supply, entry->d_name);
        char buffer[128]{};
        std::size_t length = 0U;
        if (read_file_text(path, buffer, sizeof(buffer), length) != ReadStatus::Ok) {
            continue;
        }
        long percent = 0;
        if (!parse_long_value(buffer, percent)) {
            malformed = true;
            ++batch.errors;
            continue;
        }
        append_sample(batch, L1Source::Power, "host",
                      detail && detail_count < kDetailFamilyCaps.power_sensors ? name
                                                                               : std::string_view{},
                      "power.battery_percent", static_cast<double>(percent));
        if (detail && detail_count < kDetailFamilyCaps.power_sensors) {
            ++detail_count;
        }
        any = true;
    }
    ::closedir(dir);
    return true;
}

bool collect_hwmon(const std::string& sys_root, bool detail, L1SampleBatch& batch, bool& any,
                   bool& malformed, std::size_t& detail_count) noexcept {
    char hwmon[512];
    std::snprintf(hwmon, sizeof(hwmon), "%s/class/hwmon", sys_root.c_str());
    DIR* const dir = ::opendir(hwmon);
    if (dir == nullptr) {
        return false;
    }
    std::size_t hwmon_count = 0U;
    while (struct dirent* const entry = ::readdir(dir)) {
        const std::string_view name(entry->d_name);
        if (!name.starts_with("hwmon")) {
            continue;
        }
        if (hwmon_count >= kDetailFamilyCaps.power_sensors) {
            continue;
        }
        ++hwmon_count;
        char path[1024];
        std::snprintf(path, sizeof(path), "%s/%s/power1_input", hwmon, entry->d_name);
        char buffer[128]{};
        std::size_t length = 0U;
        const ReadStatus status = read_file_text(path, buffer, sizeof(buffer), length);
        if (status == ReadStatus::Missing) {
            continue;
        }
        if (status != ReadStatus::Ok) {
            malformed = true;
            ++batch.errors;
            continue;
        }
        long microwatts = 0;
        if (!parse_long_value(buffer, microwatts)) {
            malformed = true;
            ++batch.errors;
            continue;
        }
        const double watts = static_cast<double>(microwatts) / 1'000'000.0;
        append_sample(batch, L1Source::Power, "host", {}, "power.package_watts", watts);
        if (detail && detail_count < kDetailFamilyCaps.power_sensors) {
            append_sample(batch, L1Source::Power, "host", name, "power.hwmon_watts", watts);
            ++detail_count;
        }
        any = true;
    }
    ::closedir(dir);
    return true;
}

bool collect_rapl(const std::string& sys_root, bool detail, L1SampleBatch& batch, bool& any,
                  bool& malformed, std::size_t& detail_count) noexcept {
    char powercap[512];
    std::snprintf(powercap, sizeof(powercap), "%s/class/powercap", sys_root.c_str());
    DIR* const dir = ::opendir(powercap);
    if (dir == nullptr) {
        return false;
    }
    std::size_t sensor_count = 0U;
    while (struct dirent* const entry = ::readdir(dir)) {
        const std::string_view name(entry->d_name);
        if (!name.starts_with("intel-rapl")) {
            continue;
        }
        if (sensor_count >= kDetailFamilyCaps.power_sensors) {
            continue;
        }
        ++sensor_count;
        char path[1024];
        std::snprintf(path, sizeof(path), "%s/%s/energy_uj", powercap, entry->d_name);
        char buffer[128]{};
        std::size_t length = 0U;
        const ReadStatus status = read_file_text(path, buffer, sizeof(buffer), length);
        if (status == ReadStatus::Missing) {
            continue;
        }
        if (status != ReadStatus::Ok) {
            malformed = true;
            ++batch.errors;
            continue;
        }
        const char* cursor = buffer;
        std::uint64_t microjoules = 0U;
        if (!parse_u64(cursor, microjoules)) {
            malformed = true;
            ++batch.errors;
            continue;
        }
        any = true;
        if (detail && detail_count < kDetailFamilyCaps.power_sensors) {
            append_sample(batch, L1Source::Power, "host", name, "power.rapl_energy_uj",
                          static_cast<double>(microjoules));
            ++detail_count;
        }
    }
    ::closedir(dir);
    return true;
}

} // namespace

L1Collector::L1Collector(std::string proc_root, std::string sys_root, bool detail)
    : proc_root_(std::move(proc_root)), sys_root_(std::move(sys_root)), detail_(detail) {}

std::string L1Collector::to_string() const {
    return "L1Collector(proc_root=" + proc_root_ + ", sys_root=" + sys_root_ +
           ", detail=" + (detail_ ? "true" : "false") + ")";
}

L1SampleBatch L1Collector::sample() noexcept {
    L1SampleBatch batch{};
    inventory_cpu_count_ = 0U;
    inventory_disk_count_ = 0U;
    inventory_net_count_ = 0U;
    inventory_thermal_count_ = 0U;
    inventory_power_count_ = 0U;
    collect_cpu(batch);
    collect_memory(batch);
    collect_disk(batch);
    collect_net(batch);
    collect_thermal(batch);
    collect_power(batch);
    append_inventory(batch);
    return batch;
}

void L1Collector::append_cpu_detail(L1SampleBatch& batch, std::string_view entity,
                                    const CpuCounters& previous,
                                    const CpuCounters& current) noexcept {
    const auto usage = [&](std::uint64_t CpuCounters::* field) noexcept {
        return component_usage(previous.valid, previous.total, previous.*field, current.total,
                               current.*field);
    };
    append_sample(batch, L1Source::Cpu, entity, {}, "cpu.user_percent", usage(&CpuCounters::user));
    append_sample(batch, L1Source::Cpu, entity, {}, "cpu.system_percent",
                  usage(&CpuCounters::system));
    append_sample(batch, L1Source::Cpu, entity, {}, "cpu.iowait_percent",
                  usage(&CpuCounters::iowait));
    append_sample(batch, L1Source::Cpu, entity, {}, "cpu.steal_percent",
                  usage(&CpuCounters::steal));
    append_sample(batch, L1Source::Cpu, entity, {}, "cpu.time_seconds",
                  static_cast<double>(current.total) / 100.0);
}

[[nodiscard]] bool L1Collector::handle_cpu_aux_line(L1SampleBatch& batch,
                                                    std::string_view line) noexcept {
    if (!detail_) {
        return true;
    }
    const bool irq = line.starts_with("intr ");
    const bool softirq = line.starts_with("softirq ");
    if (!irq && !softirq) {
        return true;
    }
    const char* cursor = line.data() + (irq ? 5U : 8U);
    std::uint64_t total = 0U;
    if (!parse_u64(cursor, total)) {
        return false;
    }
    append_sample(batch, L1Source::Cpu, "host", {},
                  irq ? "irq.interrupts_total" : "softirq.count_total", static_cast<double>(total));
    return true;
}

void L1Collector::handle_cpu_line(L1SampleBatch& batch, std::string_view line, bool& aggregate_seen,
                                  bool& malformed) noexcept {
    int cpu_index = 0;
    std::array<std::uint64_t, 8> values{};
    const CpuLineKind kind = parse_cpu_line(line, cpu_index, values);
    if (kind == CpuLineKind::Ignored) {
        return;
    }
    if (kind == CpuLineKind::Malformed) {
        malformed = true;
        ++batch.errors;
        return;
    }
    if (kind == CpuLineKind::PerCpu &&
        static_cast<std::size_t>(cpu_index - 1) >= DetailFamilyCaps::cpus) {
        return;
    }
    CpuCounters current{};
    current.valid = true;
    current.user = values[0];
    current.nice = values[1];
    current.system = values[2];
    current.idle = values[3];
    current.iowait = values[4];
    current.irq = values[5];
    current.softirq = values[6];
    current.steal = values[7];
    current.total = current.user + current.nice + current.system + current.idle + current.iowait +
                    current.irq + current.softirq + current.steal;
    const std::uint64_t idle_total = current.idle + current.iowait;
    const CpuCounters previous = previous_cpu_[static_cast<std::size_t>(cpu_index)];
    const double usage = compute_cpu_usage(
        previous.valid, previous.total, previous.idle + previous.iowait, current.total, idle_total);
    previous_cpu_[static_cast<std::size_t>(cpu_index)] = current;
    if (cpu_index == 0) {
        aggregate_seen = true;
        append_sample(batch, L1Source::Cpu, "host", {}, "cpu.usage_percent", usage);
        return;
    }
    if (!detail_) {
        return;
    }
    char entity[16];
    std::snprintf(entity, sizeof(entity), "cpu%d", cpu_index - 1);
    const std::string_view entity_view(entity);
    ++inventory_cpu_count_;
    append_sample(batch, L1Source::Cpu, entity_view, {}, "cpu.usage_percent", usage);
    append_cpu_detail(batch, entity_view, previous, current);
}

void L1Collector::collect_loadavg(L1SampleBatch& batch) noexcept {
    char path[512];
    std::snprintf(path, sizeof(path), "%s/loadavg", proc_root_.c_str());
    std::array<char, 32768> text{};
    std::size_t length = 0U;
    if (read_file_text(path, text.data(), text.size(), length) != ReadStatus::Ok) {
        return;
    }
    const char* cursor = text.data();
    double loads[3]{};
    for (double& load : loads) {
        if (!parse_double(cursor, load)) {
            batch.malformed_mask |= l1_source_bit(L1Source::Cpu);
            ++batch.errors;
            return;
        }
    }
    append_sample(batch, L1Source::Cpu, "host", {}, "cpu.load1", loads[0]);
    append_sample(batch, L1Source::Cpu, "host", {}, "cpu.load5", loads[1]);
    append_sample(batch, L1Source::Cpu, "host", {}, "cpu.load15", loads[2]);
}

void L1Collector::collect_cpu(L1SampleBatch& batch) noexcept {
    char path[512];
    std::snprintf(path, sizeof(path), "%s/stat", proc_root_.c_str());
    std::array<char, 32768> text{};
    std::size_t length = 0U;
    const ReadStatus status = read_file_text(path, text.data(), text.size(), length);
    bool aggregate_seen = false;
    bool malformed = false;
    if (status != ReadStatus::Ok) {
        batch.missing_mask |= l1_source_bit(L1Source::Cpu);
        if (status == ReadStatus::Error) {
            ++batch.errors;
        }
    } else {
        const char* cursor = text.data();
        std::string_view line{};
        while (next_line(cursor, line)) {
            handle_cpu_line(batch, line, aggregate_seen, malformed);
            if (!handle_cpu_aux_line(batch, line)) {
                malformed = true;
                ++batch.errors;
            }
        }
        if (!aggregate_seen) {
            malformed = true;
            ++batch.errors;
        }
    }
    if (malformed) {
        batch.malformed_mask |= l1_source_bit(L1Source::Cpu);
    }
    collect_loadavg(batch);
}

void L1Collector::collect_memory(L1SampleBatch& batch) noexcept {
    char path[512];
    std::snprintf(path, sizeof(path), "%s/meminfo", proc_root_.c_str());
    std::array<char, 16384> text{};
    std::size_t length = 0U;
    const ReadStatus status = read_file_text(path, text.data(), text.size(), length);
    if (status != ReadStatus::Ok) {
        batch.missing_mask |= l1_source_bit(L1Source::Memory);
        if (status == ReadStatus::Error) {
            ++batch.errors;
        }
        return;
    }
    MemoryValues values{};
    bool malformed = false;
    parse_meminfo(text.data(), values, malformed);
    if (malformed) {
        ++batch.errors;
        batch.malformed_mask |= l1_source_bit(L1Source::Memory);
    }
    append_memory_samples(batch, values);
}

void L1Collector::collect_disk(L1SampleBatch& batch) noexcept {
    char path[512];
    std::snprintf(path, sizeof(path), "%s/diskstats", proc_root_.c_str());
    std::array<char, 32768> text{};
    std::size_t length = 0U;
    const ReadStatus status = read_file_text(path, text.data(), text.size(), length);
    if (status != ReadStatus::Ok) {
        batch.missing_mask |= l1_source_bit(L1Source::Disk);
        if (status == ReadStatus::Error) {
            ++batch.errors;
        }
        return;
    }
    std::uint64_t total_read_sectors = 0U;
    std::uint64_t total_write_sectors = 0U;
    bool any = false;
    bool malformed = false;
    std::size_t detail_count = 0U;
    const char* cursor = text.data();
    std::string_view line{};
    while (next_line(cursor, line)) {
        if (line.empty()) {
            continue;
        }
        std::string_view name{};
        std::uint64_t read_bytes = 0U;
        std::uint64_t write_bytes = 0U;
        std::uint64_t io_millis = 0U;
        if (!parse_disk_line(line, name, read_bytes, write_bytes, io_millis)) {
            malformed = true;
            ++batch.errors;
            continue;
        }
        total_read_sectors += read_bytes;
        total_write_sectors += write_bytes;
        any = true;
        if (detail_ && detail_count < kDetailFamilyCaps.disks) {
            append_sample(batch, L1Source::Disk, "host", name, "disk.read_bytes",
                          static_cast<double>(read_bytes));
            append_sample(batch, L1Source::Disk, "host", name, "disk.write_bytes",
                          static_cast<double>(write_bytes));
            append_sample(batch, L1Source::Disk, "host", name, "disk.io_millis",
                          static_cast<double>(io_millis));
            ++detail_count;
            ++inventory_disk_count_;
        }
    }
    if (any) {
        append_sample(batch, L1Source::Disk, "host", {}, "disk.read_bytes",
                      static_cast<double>(total_read_sectors));
        append_sample(batch, L1Source::Disk, "host", {}, "disk.write_bytes",
                      static_cast<double>(total_write_sectors));
    } else if (!malformed) {
        batch.missing_mask |= l1_source_bit(L1Source::Disk);
    }
    if (malformed) {
        batch.malformed_mask |= l1_source_bit(L1Source::Disk);
    }
}

void L1Collector::collect_net(L1SampleBatch& batch) noexcept {
    char path[512];
    std::snprintf(path, sizeof(path), "%s/net/dev", proc_root_.c_str());
    std::array<char, 16384> text{};
    std::size_t length = 0U;
    const ReadStatus status = read_file_text(path, text.data(), text.size(), length);
    if (status != ReadStatus::Ok) {
        batch.missing_mask |= l1_source_bit(L1Source::Net);
        if (status == ReadStatus::Error) {
            ++batch.errors;
        }
        return;
    }
    std::uint64_t rx_bytes = 0, tx_bytes = 0, rx_errors = 0, tx_errors = 0, rx_dropped = 0,
                  tx_dropped = 0;
    bool any = false;
    bool malformed = false;
    std::size_t detail_count = 0U;
    const char* cursor = text.data();
    std::string_view line{};
    while (next_line(cursor, line)) {
        const std::size_t colon = line.find(':');
        if (colon == std::string_view::npos) {
            continue;
        }
        const std::string_view iface = trim(line.substr(0U, colon));
        if (iface.empty()) {
            continue;
        }
        const char* p = line.data() + colon + 1U;
        const char* const end = line.data() + line.size();
        std::uint64_t fields[16]{};
        bool ok = true;
        for (std::uint64_t& field : fields) {
            if (p >= end || !parse_u64(p, field)) {
                ok = false;
                break;
            }
        }
        if (!ok) {
            malformed = true;
            ++batch.errors;
            continue;
        }
        const std::uint64_t i_rx_bytes = fields[0];
        const std::uint64_t i_rx_err = fields[2];
        const std::uint64_t i_rx_drop = fields[3];
        const std::uint64_t i_tx_bytes = fields[8];
        const std::uint64_t i_tx_err = fields[10];
        const std::uint64_t i_tx_drop = fields[11];
        rx_bytes += i_rx_bytes;
        tx_bytes += i_tx_bytes;
        rx_errors += i_rx_err;
        tx_errors += i_tx_err;
        rx_dropped += i_rx_drop;
        tx_dropped += i_tx_drop;
        any = true;
        if (detail_ && detail_count < kDetailFamilyCaps.net_interfaces) {
            append_sample(batch, L1Source::Net, "host", iface, "net.rx_bytes",
                          static_cast<double>(i_rx_bytes));
            append_sample(batch, L1Source::Net, "host", iface, "net.tx_bytes",
                          static_cast<double>(i_tx_bytes));
            append_sample(batch, L1Source::Net, "host", iface, "net.rx_errors",
                          static_cast<double>(i_rx_err));
            append_sample(batch, L1Source::Net, "host", iface, "net.tx_errors",
                          static_cast<double>(i_tx_err));
            append_sample(batch, L1Source::Net, "host", iface, "net.rx_dropped",
                          static_cast<double>(i_rx_drop));
            append_sample(batch, L1Source::Net, "host", iface, "net.tx_dropped",
                          static_cast<double>(i_tx_drop));
            ++detail_count;
            ++inventory_net_count_;
        }
    }
    if (any) {
        append_sample(batch, L1Source::Net, "host", {}, "net.rx_bytes",
                      static_cast<double>(rx_bytes));
        append_sample(batch, L1Source::Net, "host", {}, "net.tx_bytes",
                      static_cast<double>(tx_bytes));
        append_sample(batch, L1Source::Net, "host", {}, "net.rx_errors",
                      static_cast<double>(rx_errors));
        append_sample(batch, L1Source::Net, "host", {}, "net.tx_errors",
                      static_cast<double>(tx_errors));
        append_sample(batch, L1Source::Net, "host", {}, "net.rx_dropped",
                      static_cast<double>(rx_dropped));
        append_sample(batch, L1Source::Net, "host", {}, "net.tx_dropped",
                      static_cast<double>(tx_dropped));
    } else if (!malformed) {
        batch.missing_mask |= l1_source_bit(L1Source::Net);
    }
    if (malformed) {
        batch.malformed_mask |= l1_source_bit(L1Source::Net);
    }
}

void L1Collector::collect_thermal(L1SampleBatch& batch) noexcept {
    char directory[512];
    std::snprintf(directory, sizeof(directory), "%s/class/thermal", sys_root_.c_str());
    DIR* const dir = ::opendir(directory);
    if (dir == nullptr) {
        batch.missing_mask |= l1_source_bit(L1Source::Thermal);
        if (errno != ENOENT && errno != ENOTDIR) {
            ++batch.errors;
        }
        return;
    }
    bool any = false;
    bool malformed = false;
    std::size_t detail_count = 0U;
    double max_celsius = 0.0;
    while (struct dirent* const entry = ::readdir(dir)) {
        const std::string_view name(entry->d_name);
        if (!name.starts_with("thermal_zone")) {
            continue;
        }
        char path[1024];
        std::snprintf(path, sizeof(path), "%s/%s/temp", directory, entry->d_name);
        char buffer[128]{};
        std::size_t length = 0U;
        if (read_file_text(path, buffer, sizeof(buffer), length) != ReadStatus::Ok) {
            malformed = true;
            ++batch.errors;
            continue;
        }
        long millidegrees = 0;
        if (!parse_long_value(buffer, millidegrees)) {
            malformed = true;
            ++batch.errors;
            continue;
        }
        const double celsius = static_cast<double>(millidegrees) / 1000.0;
        max_celsius = any ? std::max(max_celsius, celsius) : celsius;
        any = true;
        if (detail_ && detail_count < kDetailFamilyCaps.thermal_zones) {
            append_sample(batch, L1Source::Thermal, "host", name, "thermal.temp_celsius", celsius);
            ++detail_count;
            ++inventory_thermal_count_;
        }
    }
    ::closedir(dir);
    if (any) {
        append_sample(batch, L1Source::Thermal, "host", {}, "thermal.max_celsius", max_celsius);
    } else if (!malformed) {
        batch.missing_mask |= l1_source_bit(L1Source::Thermal);
    }
    if (malformed) {
        batch.malformed_mask |= l1_source_bit(L1Source::Thermal);
    }
}

void L1Collector::collect_power(L1SampleBatch& batch) noexcept {
    bool any = false;
    bool malformed = false;
    std::size_t detail_count = 0U;
    const bool power_seen =
        collect_power_supply(sys_root_, detail_, batch, any, malformed, detail_count);
    const bool hwmon_seen = collect_hwmon(sys_root_, detail_, batch, any, malformed, detail_count);
    const bool rapl_seen =
        detail_ ? collect_rapl(sys_root_, detail_, batch, any, malformed, detail_count) : false;
    inventory_power_count_ = detail_count;
    const bool directory_seen = power_seen || hwmon_seen || rapl_seen;
    if (!directory_seen || (!any && !malformed)) {
        batch.missing_mask |= l1_source_bit(L1Source::Power);
    }
    if (malformed) {
        batch.malformed_mask |= l1_source_bit(L1Source::Power);
    }
}

void L1Collector::append_inventory(L1SampleBatch& batch) noexcept {
    if (!detail_) {
        return;
    }
    append_sample(batch, L1Source::Inventory, "host", {}, "inventory.cpu_count",
                  static_cast<double>(inventory_cpu_count_));
    append_sample(batch, L1Source::Inventory, "host", {}, "inventory.disk_count",
                  static_cast<double>(inventory_disk_count_));
    append_sample(batch, L1Source::Inventory, "host", {}, "inventory.net_interface_count",
                  static_cast<double>(inventory_net_count_));
    append_sample(batch, L1Source::Inventory, "host", {}, "inventory.thermal_zone_count",
                  static_cast<double>(inventory_thermal_count_));
    append_sample(batch, L1Source::Inventory, "host", {}, "inventory.power_sensor_count",
                  static_cast<double>(inventory_power_count_));
}

} // namespace nexigen::tools::bridge
