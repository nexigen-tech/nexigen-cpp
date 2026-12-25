// nexigen::tools::host — bounded procfs parsers (change host-facts-layer).
#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "host_facts_internal.hpp"

namespace nexigen::tools::host::detail {

namespace {

enum class CpuLineKind : std::uint8_t { Ignored, Aggregate, PerCpu, Malformed };

CpuLineKind parse_cpu_index(const char*& cursor, const char* end, int& cpu_number) noexcept {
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

bool parse_cpu_fields(const char*& cursor, const char* end,
                      std::array<std::uint64_t, 8>& values) noexcept {
    for (std::uint64_t& value : values) {
        if (cursor >= end) {
            return false;
        }
        const char* before = cursor;
        if (!parse_u64(cursor, value)) {
            return false;
        }
        if (cursor > end || cursor == before) {
            return false;
        }
    }
    return true;
}

CpuLineKind parse_cpu_line(std::string_view line, int& cpu_index,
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
    if (!parse_cpu_fields(cursor, end, values)) {
        return CpuLineKind::Malformed;
    }
    cpu_index = cpu_number + 1;
    return cpu_number < 0 ? CpuLineKind::Aggregate : CpuLineKind::PerCpu;
}

double component_usage(bool previous_valid, std::uint64_t previous_total,
                       std::uint64_t previous_value, std::uint64_t total,
                       std::uint64_t value) noexcept {
    if (previous_valid && total > previous_total) {
        const std::uint64_t delta_total = total - previous_total;
        const std::uint64_t delta = value >= previous_value ? value - previous_value : 0U;
        return 100.0 * static_cast<double>(delta) / static_cast<double>(delta_total);
    }
    return total > 0U ? 100.0 * static_cast<double>(value) / static_cast<double>(total) : 0.0;
}

double compute_cpu_usage(bool previous_valid, std::uint64_t previous_total,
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

HostCpuUsage usage_from(const HostCpuCounters& previous, const HostCpuCounters& current) noexcept {
    HostCpuUsage usage{};
    usage.usage_percent =
        compute_cpu_usage(previous.valid, previous.total, previous.idle + previous.iowait,
                          current.total, current.idle + current.iowait);
    usage.user_percent =
        component_usage(previous.valid, previous.total, previous.user, current.total, current.user);
    usage.system_percent = component_usage(previous.valid, previous.total, previous.system,
                                           current.total, current.system);
    usage.iowait_percent = component_usage(previous.valid, previous.total, previous.iowait,
                                           current.total, current.iowait);
    usage.steal_percent = component_usage(previous.valid, previous.total, previous.steal,
                                          current.total, current.steal);
    usage.time_seconds = static_cast<double>(current.total) / 100.0;
    return usage;
}

bool parse_meminfo_value(std::string_view line, std::string_view key, std::uint64_t& out) noexcept {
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

bool parse_disk_line(std::string_view line, std::string_view& name, std::uint64_t& read_bytes,
                     std::uint64_t& write_bytes, std::uint64_t& io_millis) noexcept {
    const char* p = line.data();
    const char* const end = line.data() + line.size();
    std::uint64_t major = 0;
    std::uint64_t minor = 0;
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
        if (p >= end || !parse_u64(p, field)) {
            return false;
        }
    }
    read_bytes = fields[2] * 512ULL;
    write_bytes = fields[6] * 512ULL;
    io_millis = fields[9];
    return true;
}

} // namespace

void collect_proc_stat(CollectorState& state, std::uint64_t now_mono_ns) noexcept {
    HostBridgeCpuFacts& cpu = state.snapshot.bridge_cpu;
    cpu = HostBridgeCpuFacts{};
    const PathBuf path = make_path(state.options.proc_root, "stat");
    std::array<char, 32768> text{};
    const ReadResult read =
        read_file_text(path.c_str(), text.data(), text.size(), text.size() - 1U);
    mark_status(state, HostSourceId::ProcStat, path.view(), read.ok(), read.error(), now_mono_ns);
    cpu.stat_available = read.ok();
    cpu.stat_error = read.error();
    if (!read.ok()) {
        return;
    }
    const char* cursor = text.data();
    std::string_view line{};
    bool aggregate_seen = false;
    while (next_line(cursor, line)) {
        int cpu_index = 0;
        std::array<std::uint64_t, 8> values{};
        const CpuLineKind kind = parse_cpu_line(line, cpu_index, values);
        if (kind == CpuLineKind::Malformed) {
            cpu.stat_malformed = true;
            ++cpu.stat_parse_errors;
        } else if (kind != CpuLineKind::Ignored) {
            if (!(kind == CpuLineKind::PerCpu &&
                  static_cast<std::size_t>(cpu_index - 1) >= HostFactCaps::bridge_cpu_details)) {
                HostCpuCounters current{};
                current.valid = true;
                current.user = values[0];
                current.nice = values[1];
                current.system = values[2];
                current.idle = values[3];
                current.iowait = values[4];
                current.irq = values[5];
                current.softirq = values[6];
                current.steal = values[7];
                current.total = current.user + current.nice + current.system + current.idle +
                                current.iowait + current.irq + current.softirq + current.steal;
                const HostCpuCounters previous =
                    state.previous_cpu[static_cast<std::size_t>(cpu_index)];
                const HostCpuUsage usage = usage_from(previous, current);
                state.previous_cpu[static_cast<std::size_t>(cpu_index)] = current;
                if (cpu_index == 0) {
                    aggregate_seen = true;
                    cpu.aggregate_present = true;
                    cpu.aggregate = usage;
                } else if (cpu.cpu_detail_count < HostFactCaps::bridge_cpu_details) {
                    HostBridgeCpuSample& sample = cpu.cpu_details[cpu.cpu_detail_count];
                    char entity[16];
                    std::snprintf(entity, sizeof(entity), "cpu%d", cpu_index - 1);
                    sample.entity.assign(entity);
                    sample.usage = usage;
                    ++cpu.cpu_detail_count;
                }
            }
        }
        if (line.starts_with("intr ")) {
            const char* aux = line.data() + 5U;
            std::uint64_t total = 0U;
            cpu.intr_line_present = true;
            if (parse_u64(aux, total)) {
                cpu.intr_line_parse_ok = true;
                cpu.intr_total = total;
            } else {
                cpu.intr_line_parse_ok = false;
            }
        } else if (line.starts_with("softirq ")) {
            const char* aux = line.data() + 8U;
            std::uint64_t total = 0U;
            cpu.softirq_line_present = true;
            if (parse_u64(aux, total)) {
                cpu.softirq_line_parse_ok = true;
                cpu.softirq_total = total;
            } else {
                cpu.softirq_line_parse_ok = false;
            }
        }
    }
    if (!aggregate_seen) {
        cpu.stat_malformed = true;
        ++cpu.stat_parse_errors;
    }
}

void collect_proc_loadavg(CollectorState& state, std::uint64_t now_mono_ns) noexcept {
    HostBridgeCpuFacts& cpu = state.snapshot.bridge_cpu;
    cpu.loadavg_available = false;
    cpu.loadavg_parse_ok = true;
    const PathBuf path = make_path(state.options.proc_root, "loadavg");
    std::array<char, 32768> text{};
    const ReadResult read =
        read_file_text(path.c_str(), text.data(), text.size(), text.size() - 1U);
    mark_status(state, HostSourceId::ProcLoadavg, path.view(), read.ok(), read.error(),
                now_mono_ns);
    if (!read.ok()) {
        return;
    }
    cpu.loadavg_available = true;
    const char* cursor = text.data();
    double loads[3]{};
    for (double& load : loads) {
        if (!parse_double(cursor, load)) {
            cpu.loadavg_parse_ok = false;
            return;
        }
    }
    cpu.load1 = loads[0];
    cpu.load5 = loads[1];
    cpu.load15 = loads[2];
}

void collect_proc_meminfo(CollectorState& state, std::uint64_t now_mono_ns) noexcept {
    HostBridgeMemoryFacts& memory = state.snapshot.bridge_memory;
    memory = HostBridgeMemoryFacts{};
    const PathBuf path = make_path(state.options.proc_root, "meminfo");
    std::array<char, 16384> text{};
    const ReadResult read =
        read_file_text(path.c_str(), text.data(), text.size(), text.size() - 1U);
    mark_status(state, HostSourceId::ProcMeminfo, path.view(), read.ok(), read.error(),
                now_mono_ns);
    if (!read.ok()) {
        return;
    }
    static constexpr const char* kKeys[] = {"MemTotal", "MemAvailable", "MemFree", "Buffers",
                                            "Cached",   "SwapTotal",    "SwapFree"};
    const char* cursor = text.data();
    std::string_view line{};
    while (next_line(cursor, line)) {
        if (line.empty()) {
            continue;
        }
        for (std::size_t i = 0U; i < std::size(kKeys); ++i) {
            if (!line.starts_with(kKeys[i])) {
                continue;
            }
            std::uint64_t value = 0U;
            if (!parse_meminfo_value(line, kKeys[i], value)) {
                memory.malformed = true;
                break;
            }
            switch (i) {
                case 0U:
                    memory.total_kib = value;
                    memory.have_total = true;
                    break;
                case 1U:
                    memory.available_kib = value;
                    memory.have_mem_available_key = true;
                    break;
                case 2U:
                    memory.free_kib = value;
                    memory.have_free = true;
                    break;
                case 3U:
                    memory.buffers_kib = value;
                    memory.have_buffers = true;
                    break;
                case 4U:
                    memory.cached_kib = value;
                    memory.have_cached = true;
                    break;
                case 5U:
                    memory.swap_total_kib = value;
                    memory.have_swap_total = true;
                    break;
                default:
                    memory.swap_free_kib = value;
                    memory.have_swap_free = true;
                    break;
            }
            break;
        }
    }
}

void collect_proc_diskstats(CollectorState& state, std::uint64_t now_mono_ns) noexcept {
    HostBridgeDiskFacts& disk = state.snapshot.bridge_disk;
    disk = HostBridgeDiskFacts{};
    const PathBuf path = make_path(state.options.proc_root, "diskstats");
    std::array<char, 32768> text{};
    const ReadResult read =
        read_file_text(path.c_str(), text.data(), text.size(), text.size() - 1U);
    mark_status(state, HostSourceId::ProcDiskstats, path.view(), read.ok(), read.error(),
                now_mono_ns);
    if (!read.ok()) {
        return;
    }
    disk.available = true;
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
            disk.malformed = true;
            ++disk.parse_errors;
            continue;
        }
        disk.total_read_bytes += read_bytes;
        disk.total_write_bytes += write_bytes;
        disk.any = true;
        if (disk.detail_count < 16U) {
            HostBridgeDiskEntry& entry = disk.detail[disk.detail_count++];
            entry.name.assign(name);
            entry.read_bytes = read_bytes;
            entry.write_bytes = write_bytes;
            entry.io_millis = io_millis;
        }
    }
}

void collect_proc_net_dev(CollectorState& state, std::uint64_t now_mono_ns) noexcept {
    HostBridgeNetFacts& net = state.snapshot.bridge_net;
    net = HostBridgeNetFacts{};
    const PathBuf path = make_path(state.options.proc_root, "net/dev");
    std::array<char, 16384> text{};
    const ReadResult read =
        read_file_text(path.c_str(), text.data(), text.size(), text.size() - 1U);
    mark_status(state, HostSourceId::ProcNetDev, path.view(), read.ok(), read.error(), now_mono_ns);
    if (!read.ok()) {
        return;
    }
    net.available = true;
    const char* cursor = text.data();
    std::string_view line{};
    while (next_line(cursor, line)) {
        const std::size_t colon = line.find(':');
        if (colon == std::string_view::npos) {
            continue;
        }
        const std::string_view iface = trim_view(line.substr(0U, colon));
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
            net.malformed = true;
            ++net.parse_errors;
            continue;
        }
        const std::uint64_t i_rx_bytes = fields[0];
        const std::uint64_t i_rx_err = fields[2];
        const std::uint64_t i_rx_drop = fields[3];
        const std::uint64_t i_tx_bytes = fields[8];
        const std::uint64_t i_tx_err = fields[10];
        const std::uint64_t i_tx_drop = fields[11];
        net.rx_bytes += i_rx_bytes;
        net.tx_bytes += i_tx_bytes;
        net.rx_errors += i_rx_err;
        net.tx_errors += i_tx_err;
        net.rx_dropped += i_rx_drop;
        net.tx_dropped += i_tx_drop;
        net.any = true;
        if (net.detail_count < 16U) {
            HostBridgeNetEntry& entry = net.detail[net.detail_count++];
            entry.name.assign(iface);
            entry.rx_bytes = i_rx_bytes;
            entry.tx_bytes = i_tx_bytes;
            entry.rx_errors = i_rx_err;
            entry.tx_errors = i_tx_err;
            entry.rx_dropped = i_rx_drop;
            entry.tx_dropped = i_tx_drop;
        }
    }
}

// --- observe CPU and interrupt/inventory proc parsing ----------------------

namespace {

bool is_digits(std::string_view text) noexcept {
    if (text.empty()) {
        return false;
    }
    for (const char character : text) {
        if (character < '0' || character > '9') {
            return false;
        }
    }
    return true;
}

bool is_space_char(char character) noexcept {
    return std::isspace(static_cast<unsigned char>(character)) != 0;
}

bool next_token(std::string_view& rest, std::string_view& token) noexcept {
    while (!rest.empty() && is_space_char(rest.front())) {
        rest.remove_prefix(1U);
    }
    if (rest.empty()) {
        return false;
    }
    std::size_t length = 0U;
    while (length < rest.size() && !is_space_char(rest[length])) {
        ++length;
    }
    token = rest.substr(0U, length);
    rest.remove_prefix(length);
    return true;
}

template <typename List>
void read_attr_list(const PathBuf& base, std::initializer_list<const char*> attrs, List& out,
                    std::size_t max_bytes = 4096U) noexcept {
    for (const char* attr : attrs) {
        FixedText<256> value{};
        if (read_trimmed_file(join_path(base, attr), value, max_bytes)) {
            out.add(attr, value.view());
        }
    }
}

void collect_cpu_caches(const PathBuf& base, HostCpuEntry& entry) noexcept {
    const PathBuf cache_base = join_path(base, "cache");
    const DirListing dirs = list_directory(cache_base.c_str());
    if (!dirs.ok) {
        return;
    }
    for (std::uint16_t i = 0U; i < dirs.count; ++i) {
        if (entry.cache_count >= HostFactCaps::caches_per_cpu) {
            continue;
        }
        HostAttrGroup group{};
        read_attr_list(join_path(cache_base, dirs.names[i].view()),
                       {"level", "type", "size", "ways_of_associativity", "coherency_line_size"},
                       group.attrs);
        if (!group.empty()) {
            entry.caches[entry.cache_count++] = group;
            entry.has_caches = true;
        }
    }
}

void collect_cpu_cpuidle(const PathBuf& base, HostCpuEntry& entry) noexcept {
    const PathBuf cpuidle_base = join_path(base, "cpuidle");
    const DirListing idle_dirs = list_directory(cpuidle_base.c_str());
    if (!idle_dirs.ok) {
        return;
    }
    for (std::uint16_t i = 0U; i < idle_dirs.count; ++i) {
        if (!idle_dirs.names[i].starts_with("state")) {
            continue;
        }
        if (entry.cpuidle_count >= HostFactCaps::cpuidle_states) {
            continue;
        }
        HostAttrGroup group{};
        read_attr_list(join_path(cpuidle_base, idle_dirs.names[i].view()),
                       {"name", "latency", "usage", "time", "disable"}, group.attrs);
        if (!group.empty()) {
            entry.cpuidle[entry.cpuidle_count++] = group;
            entry.has_cpuidle = true;
        }
    }
}

void collect_one_cpu(const PathBuf& base, HostCpuEntry& entry) noexcept {
    read_attr_list(join_path(base, "topology"),
                   {"core_id", "physical_package_id", "thread_siblings_list", "core_siblings_list"},
                   entry.topology);
    collect_cpu_caches(base, entry);
    read_attr_list(join_path(base, "cpufreq"),
                   {"scaling_cur_freq", "scaling_min_freq", "scaling_max_freq", "cpuinfo_min_freq",
                    "cpuinfo_max_freq", "scaling_governor"},
                   entry.cpufreq);
    collect_cpu_cpuidle(base, entry);
    FixedText<256> microcode{};
    if (read_trimmed_file(join_path(join_path(base, "microcode"), "version"), microcode, 1024U)) {
        entry.microcode.assign(microcode.view());
        entry.has_microcode = true;
    }
    entry.emitted = entry.topology.count > 0U || entry.has_caches || entry.cpufreq.count > 0U ||
                    entry.has_cpuidle || entry.has_microcode;
}

void parse_cpuinfo_observe(HostCpuSection& section, std::string_view content) noexcept {
    std::string_view current_model{};
    HostCpuinfoProcessor current{};
    bool has_current = false;
    auto push_current = [&]() noexcept {
        if (has_current && section.processor_count < HostFactCaps::processors) {
            section.processors[section.processor_count++] = current;
        }
        current = HostCpuinfoProcessor{};
        has_current = false;
    };
    std::size_t position = 0U;
    while (position < content.size()) {
        std::size_t end = content.find('\n', position);
        if (end == std::string_view::npos) {
            end = content.size();
        }
        std::string_view line = content.substr(position, end - position);
        position = end < content.size() ? end + 1U : content.size();
        const std::size_t colon = line.find(':');
        if (colon == std::string_view::npos) {
            push_current();
            continue;
        }
        const std::string_view key = trim_view(line.substr(0U, colon));
        const std::string_view value = trim_view(line.substr(colon + 1U));
        if (key == "processor") {
            push_current();
            current.present = true;
            current.has_id = true;
            has_current = true;
            current.id = parse_atoi(value);
        } else if (key == "model name" && current_model.empty()) {
            section.model.assign(value);
            current_model = section.model.view();
        } else if (key == "vendor_id") {
            current.present = true;
            has_current = true;
            current.has_vendor = true;
            current.vendor.assign(value);
        } else if (key == "cpu MHz") {
            current.present = true;
            has_current = true;
            current.has_mhz = true;
            current.mhz = parse_atof(value);
        }
    }
    push_current();
}

struct ParsedInterruptTable {
    std::uint16_t cpu_count{0};
    HostInterruptRows rows{};
};

void row_insert_or_replace(HostInterruptRows& rows, std::string_view key,
                           const std::uint64_t* counts, std::uint16_t cpu_count) noexcept {
    for (std::uint16_t i = 0U; i < rows.count; ++i) {
        if (rows.rows[i].key.equals(key)) {
            rows.rows[i].cpu_count = cpu_count;
            for (std::uint16_t c = 0U; c < HostFactCaps::interrupt_cpus; ++c) {
                rows.rows[i].counts[c] = c < cpu_count ? counts[c] : 0U;
                rows.rows[i].rates[c] = 0.0;
            }
            return;
        }
    }
    if (rows.count >= HostFactCaps::interrupt_rows) {
        return;
    }
    std::uint16_t position = rows.count;
    while (position > 0U && std::string_view(key) < rows.rows[position - 1U].key.view()) {
        rows.rows[position] = rows.rows[position - 1U];
        --position;
    }
    HostInterruptRow& row = rows.rows[position];
    row = HostInterruptRow{};
    row.key.assign(key);
    row.cpu_count = cpu_count;
    for (std::uint16_t c = 0U; c < cpu_count && c < HostFactCaps::interrupt_cpus; ++c) {
        row.counts[c] = counts[c];
    }
    ++rows.count;
}

std::uint16_t parse_header_cpus(std::string_view line) noexcept {
    std::string_view rest = line;
    std::string_view token{};
    std::uint16_t count = 0U;
    while (next_token(rest, token)) {
        if (token.starts_with("CPU") && count < HostFactCaps::interrupt_cpus) {
            ++count;
        }
    }
    return count;
}

void parse_interrupts_table(std::string_view content, HostInterruptRows& rows) noexcept {
    bool header = true;
    std::uint16_t cpu_count = 0U;
    std::size_t position = 0U;
    while (position < content.size()) {
        std::size_t end = content.find('\n', position);
        if (end == std::string_view::npos) {
            end = content.size();
        }
        const std::string_view line = content.substr(position, end - position);
        position = end < content.size() ? end + 1U : content.size();
        if (header) {
            header = false;
            cpu_count = parse_header_cpus(line);
            continue;
        }
        const std::size_t colon = line.find(':');
        if (colon == std::string_view::npos || cpu_count == 0U) {
            continue;
        }
        const std::string_view irq = trim_view(line.substr(0U, colon));
        std::string_view rest = line.substr(colon + 1U);
        std::uint64_t counts[HostFactCaps::interrupt_cpus]{};
        std::string_view token{};
        std::uint16_t parsed = 0U;
        while (parsed < cpu_count && next_token(rest, token)) {
            std::uint64_t value = 0U;
            static_cast<void>(parse_u64_token(token, value));
            if (parsed < HostFactCaps::interrupt_cpus) {
                counts[parsed] = value;
            }
            ++parsed;
        }
        FixedText<384> key{};
        key.assign(irq);
        key.append(" ");
        bool first = true;
        while (next_token(rest, token)) {
            if (!first) {
                key.append(" ");
            }
            first = false;
            key.append(token);
        }
        row_insert_or_replace(rows, key.view(), counts, cpu_count);
    }
}

void parse_softirqs_table(std::string_view content, HostInterruptRows& rows) noexcept {
    bool header = true;
    std::uint16_t cpu_count = 0U;
    std::size_t position = 0U;
    while (position < content.size()) {
        std::size_t end = content.find('\n', position);
        if (end == std::string_view::npos) {
            end = content.size();
        }
        const std::string_view line = content.substr(position, end - position);
        position = end < content.size() ? end + 1U : content.size();
        if (header) {
            header = false;
            cpu_count = parse_header_cpus(line);
            continue;
        }
        std::string_view rest = line;
        std::string_view name{};
        if (!next_token(rest, name) || cpu_count == 0U) {
            continue;
        }
        std::uint64_t counts[HostFactCaps::interrupt_cpus]{};
        std::uint16_t i = 0U;
        bool failed = false;
        std::string_view token{};
        while (i < cpu_count && next_token(rest, token)) {
            std::uint64_t value = 0U;
            if (!failed && parse_u64_token(token, value)) {
                if (i < HostFactCaps::interrupt_cpus) {
                    counts[i] = value;
                }
            } else {
                failed = true;
            }
            ++i;
        }
        row_insert_or_replace(rows, name, counts, cpu_count);
    }
}

void compute_rates(HostInterruptRows& rows, const PreviousInterruptRows& previous, bool have_prev,
                   std::uint64_t previous_timestamp, std::uint64_t now) noexcept {
    double elapsed = 0.0;
    if (have_prev && now > previous_timestamp) {
        elapsed = static_cast<double>(now - previous_timestamp) / 1e9;
    }
    for (std::uint16_t i = 0U; i < rows.count; ++i) {
        HostInterruptRow& row = rows.rows[i];
        const PreviousInterruptRow* old_row = nullptr;
        for (std::uint16_t j = 0U; j < previous.count; ++j) {
            if (previous.rows[j].key.equals(row.key.view())) {
                old_row = &previous.rows[j];
                break;
            }
        }
        for (std::uint16_t c = 0U; c < HostFactCaps::interrupt_cpus; ++c) {
            if (c >= row.cpu_count) {
                row.rates[c] = 0.0;
                continue;
            }
            const std::uint64_t old_value =
                old_row != nullptr && c < old_row->cpu_count ? old_row->counts[c] : 0U;
            const std::uint64_t delta =
                elapsed > 0.0 && row.counts[c] >= old_value ? row.counts[c] - old_value : 0U;
            row.rates[c] = static_cast<double>(delta) / (elapsed > 0.0 ? elapsed : 1.0);
        }
    }
}

void update_previous(const HostInterruptRows& rows, PreviousInterruptRows& previous) noexcept {
    previous.count = rows.count < HostFactCaps::interrupt_rows
                         ? rows.count
                         : static_cast<std::uint16_t>(HostFactCaps::interrupt_rows);
    for (std::uint16_t i = 0U; i < previous.count; ++i) {
        previous.rows[i].key = rows.rows[i].key;
        previous.rows[i].cpu_count = rows.rows[i].cpu_count;
        for (std::uint16_t c = 0U; c < HostFactCaps::interrupt_cpus; ++c) {
            previous.rows[i].counts[c] = rows.rows[i].counts[c];
        }
    }
}

} // namespace

void collect_cpu_sysfs_entries(HostCpuSection& section, const PathBuf& sys_cpu) noexcept {
    const DirListing cpu_dirs = list_directory(sys_cpu.c_str());
    if (!cpu_dirs.ok) {
        return;
    }
    for (std::uint16_t i = 0U; i < cpu_dirs.count; ++i) {
        const std::string_view name = cpu_dirs.names[i].view();
        if (!name.starts_with("cpu") || !is_digits(name.substr(3U))) {
            continue;
        }
        if (section.cpu_count >= HostFactCaps::cpus) {
            continue;
        }
        HostCpuEntry entry{};
        entry.name.assign(name);
        collect_one_cpu(join_path(sys_cpu, name), entry);
        if (entry.emitted) {
            section.cpus[section.cpu_count++] = entry;
            section.has_cpus = true;
        }
    }
}

void collect_cpu_direct_attrs(HostCpuSection& section, const PathBuf& sys_cpu) noexcept {
    for (const char* attr : {"online", "present", "possible"}) {
        FixedText<256> value{};
        if (read_trimmed_file(join_path(sys_cpu, attr), value)) {
            section.direct_attrs.add(attr, value.view());
        }
    }
}

void collect_cpu_vulnerabilities(HostCpuSection& section, const PathBuf& sys_cpu) noexcept {
    const PathBuf vuln_base = join_path(sys_cpu, "vulnerabilities");
    const DirListing entries = list_directory(vuln_base.c_str());
    if (!entries.ok) {
        return;
    }
    for (std::uint16_t i = 0U; i < entries.count; ++i) {
        FixedText<256> value{};
        if (read_trimmed_file(join_path(vuln_base, entries.names[i].view()), value, 1024U)) {
            if (section.vulnerabilities.add(entries.names[i].view(), value.view())) {
                section.has_vulnerabilities = true;
            }
        }
    }
}

void collect_cpu_numa(HostCpuSection& section, CollectorState& state, const PathBuf& numa_base,
                      std::uint64_t now) noexcept {
    const DirListing nodes = list_directory(numa_base.c_str());
    mark_status(state, HostSourceId::SysNuma, numa_base.view(), nodes.ok, nodes.error, now);
    if (!nodes.ok) {
        return;
    }
    for (std::uint16_t i = 0U; i < nodes.count; ++i) {
        const std::string_view node = nodes.names[i].view();
        if (!node.starts_with("node") || section.numa_count >= HostFactCaps::numa_nodes) {
            continue;
        }
        FixedText<256> cpulist{};
        if (read_trimmed_file(join_path(join_path(numa_base, node), "cpulist"), cpulist)) {
            HostNumaNode& entry = section.numa[section.numa_count++];
            entry.node.assign(node);
            entry.cpulist.assign(cpulist.view());
            section.has_numa = true;
        }
    }
}

void collect_cpu_observe(CollectorState& state, std::uint64_t now_mono_ns) noexcept {
    HostCpuSection& section = state.snapshot.cpu;
    section = HostCpuSection{};
    const PathBuf cpuinfo_path = make_path(state.options.proc_root, "cpuinfo");
    const ReadResult read =
        read_file_text(cpuinfo_path.c_str(), state.scratch.data(), state.scratch.size(), 1U << 20);
    mark_status(state, HostSourceId::ProcCpuinfo, cpuinfo_path.view(), read.ok(), read.error(),
                now_mono_ns);
    section.has_cpuinfo = read.ok();
    if (!read.ok()) {
        return;
    }
    parse_cpuinfo_observe(section, std::string_view(state.scratch.data(), read.length));
    const PathBuf sys_cpu = make_path(state.options.sys_root, "devices/system/cpu");
    collect_cpu_sysfs_entries(section, sys_cpu);
    collect_cpu_direct_attrs(section, sys_cpu);
    collect_cpu_vulnerabilities(section, sys_cpu);
    collect_cpu_numa(section, state, make_path(state.options.sys_root, "devices/system/node"),
                     now_mono_ns);
}

void collect_irq_affinity(CollectorState& state, HostInterruptSection& section,
                          std::uint64_t now) noexcept {
    const PathBuf irq_base = make_path(state.options.proc_root, "irq");
    const DirListing irq_dirs = list_directory(irq_base.c_str());
    mark_status(state, HostSourceId::ProcIrq, irq_base.view(), irq_dirs.ok, irq_dirs.error, now);
    for (std::uint16_t i = 0U; i < irq_dirs.count; ++i) {
        const std::string_view irq_dir = irq_dirs.names[i].view();
        if (!is_digits(irq_dir) || section.affinity_count >= HostFactCaps::irq_affinity) {
            continue;
        }
        HostIrqAffinityEntry entry{};
        entry.irq.assign(irq_dir);
        read_attr_list(join_path(irq_base, irq_dir),
                       {"smp_affinity_list", "effective_affinity_list", "affinity_hint"},
                       entry.attrs, 1024U);
        if (entry.attrs.count > 0U) {
            section.affinity[section.affinity_count++] = entry;
        }
    }
}

void collect_pcie_interrupts(CollectorState& state, HostInterruptSection& section,
                             std::uint64_t now) noexcept {
    const PathBuf pci_base = make_path(state.options.sys_root, "bus/pci/devices");
    const DirListing devices = list_directory(pci_base.c_str());
    mark_status(state, HostSourceId::SysPci, pci_base.view(), devices.ok, devices.error, now);
    if (!devices.ok) {
        return;
    }
    for (std::uint16_t i = 0U; i < devices.count && section.pcie_count < HostFactCaps::pcie_devices;
         ++i) {
        HostPcieEntry entry{};
        entry.device.assign(devices.names[i].view());
        read_attr_list(
            join_path(pci_base, devices.names[i].view()),
            {"irq", "link/current_speed", "link/current_width", "link/max_speed", "link/max_width"},
            entry.attrs, 1024U);
        if (entry.attrs.count > 0U) {
            section.pcie[section.pcie_count++] = entry;
        }
    }
}

bool parse_interrupt_sources(CollectorState& state, HostInterruptSection& section,
                             std::uint64_t now) noexcept {
    const PathBuf interrupts_path = make_path(state.options.proc_root, "interrupts");
    ReadResult interrupts = read_file_text(interrupts_path.c_str(), state.scratch.data(),
                                           state.scratch.size(), 2U << 20);
    mark_status(state, HostSourceId::ProcInterrupts, interrupts_path.view(), interrupts.ok(),
                interrupts.error(), now);
    if (interrupts.ok()) {
        parse_interrupts_table(std::string_view(state.scratch.data(), interrupts.length),
                               section.interrupts);
    }
    const PathBuf softirqs_path = make_path(state.options.proc_root, "softirqs");
    ReadResult softirqs =
        read_file_text(softirqs_path.c_str(), state.scratch.data(), state.scratch.size(), 1U << 20);
    mark_status(state, HostSourceId::ProcSoftirqs, softirqs_path.view(), softirqs.ok(),
                softirqs.error(), now);
    if (softirqs.ok()) {
        parse_softirqs_table(std::string_view(state.scratch.data(), softirqs.length),
                             section.softirqs);
    }
    const bool irq_elapsed = state.irq_have_prev && now > state.irq_timestamp_ns;
    compute_rates(section.interrupts, state.previous_irq, state.irq_have_prev,
                  state.irq_timestamp_ns, now);
    compute_rates(section.softirqs, state.previous_soft, state.soft_have_prev,
                  state.soft_timestamp_ns, now);
    state.irq_have_prev = true;
    state.irq_timestamp_ns = now;
    update_previous(section.interrupts, state.previous_irq);
    state.soft_have_prev = true;
    state.soft_timestamp_ns = now;
    update_previous(section.softirqs, state.previous_soft);
    return irq_elapsed;
}

bool collect_interrupts_observe(CollectorState& state, std::uint64_t now_mono_ns) noexcept {
    HostInterruptSection& section = state.snapshot.interrupts;
    section = HostInterruptSection{};
    const bool elapsed = parse_interrupt_sources(state, section, now_mono_ns);
    collect_irq_affinity(state, section, now_mono_ns);
    collect_pcie_interrupts(state, section, now_mono_ns);
    return elapsed;
}

void append_unique_cpu(int* out, std::size_t capacity, std::size_t& count, int cpu) noexcept {
    for (std::size_t i = 0U; i < count; ++i) {
        if (out[i] == cpu) {
            return;
        }
    }
    if (count < capacity) {
        out[count++] = cpu;
    }
}

void append_option_rt_cpus(const CollectorState& state, int* out, std::size_t capacity,
                           std::size_t& count) noexcept {
    for (std::uint32_t cpu = 0U; cpu <= runtime::CpuSet::max_cpu_id; ++cpu) {
        if (state.options.rt_cpus.contains(cpu)) {
            append_unique_cpu(out, capacity, count, static_cast<int>(cpu));
        }
    }
}

long task_policy(const PathBuf& task_path) noexcept {
    std::array<char, 4097> stat_text{};
    const ReadResult read = read_file_text(join_path(task_path, "stat").c_str(), stat_text.data(),
                                           stat_text.size(), 4096U);
    if (!read.ok()) {
        return -1;
    }
    const std::string_view stat(stat_text.data(), read.length);
    const std::size_t close = stat.rfind(')');
    if (close == std::string_view::npos) {
        return -1;
    }
    std::string_view rest = stat.substr(close + 1U);
    std::string_view token{};
    int field_index = 0;
    while (next_token(rest, token)) {
        if (field_index == 38) {
            return std::strtol(token.data(), nullptr, 10);
        }
        ++field_index;
    }
    return -1;
}

void append_task_status_cpus(const PathBuf& task_path, int* out, std::size_t capacity,
                             std::size_t& count) noexcept {
    std::array<char, 65537> status_text{};
    const ReadResult read = read_file_text(join_path(task_path, "status").c_str(),
                                           status_text.data(), status_text.size(), 65536U);
    if (!read.ok()) {
        return;
    }
    const std::string_view status(status_text.data(), read.length);
    std::size_t position = 0U;
    while (position < status.size()) {
        std::size_t end = status.find('\n', position);
        if (end == std::string_view::npos) {
            end = status.size();
        }
        const std::string_view line = status.substr(position, end - position);
        position = end < status.size() ? end + 1U : status.size();
        if (!line.starts_with("Cpus_allowed_list:")) {
            continue;
        }
        std::array<int, HostFactCaps::rt_cpus> parsed{};
        const std::uint16_t parsed_count =
            parse_cpu_list(line.substr(18U), parsed.data(), parsed.size());
        for (std::uint16_t i = 0U; i < parsed_count; ++i) {
            append_unique_cpu(out, capacity, count, parsed[i]);
        }
        return;
    }
}

void scan_proc_rt_cpus(const PathBuf& proc_root, int* out, std::size_t capacity,
                       std::size_t& count) noexcept {
    const DirListing processes = list_directory(proc_root.c_str());
    for (std::uint16_t p = 0U; p < processes.count; ++p) {
        const std::string_view pid = processes.names[p].view();
        if (!is_digits(pid)) {
            continue;
        }
        const PathBuf tasks_path = join_path(join_path(proc_root, pid), "task");
        const DirListing tasks = list_directory(tasks_path.c_str());
        for (std::uint16_t t = 0U; t < tasks.count; ++t) {
            const std::string_view tid = tasks.names[t].view();
            if (!is_digits(tid)) {
                continue;
            }
            const PathBuf task_path = join_path(tasks_path, tid);
            const long policy = task_policy(task_path);
            if (policy != 1L && policy != 2L) {
                continue;
            }
            append_task_status_cpus(task_path, out, capacity, count);
        }
    }
}

std::uint16_t collect_rt_cpus(const CollectorState& state, int* out,
                              std::size_t capacity) noexcept {
    std::size_t count = 0U;
    append_option_rt_cpus(state, out, capacity, count);
    scan_proc_rt_cpus(make_path(state.options.proc_root, ""), out, capacity, count);
    if (count > 1U) {
        std::sort(out, out + count);
    }
    return static_cast<std::uint16_t>(count);
}

} // namespace nexigen::tools::host::detail
