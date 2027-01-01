// nexigen::tools::host — procfs loadavg, meminfo, diskstats and net/dev parsers.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "host_facts_internal.hpp"

namespace nexigen::tools::host::detail {

namespace {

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

bool parse_disk_identity(const char*& p, const char* end, std::string_view& name) noexcept {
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
    return !name.empty();
}

bool parse_disk_fields(const char*& p, const char* end, std::uint64_t (&fields)[10]) noexcept {
    for (std::uint64_t& field : fields) {
        if (p >= end || !parse_u64(p, field)) {
            return false;
        }
    }
    return true;
}

bool parse_disk_line(std::string_view line, std::string_view& name, std::uint64_t& read_bytes,
                     std::uint64_t& write_bytes, std::uint64_t& io_millis) noexcept {
    const char* p = line.data();
    const char* const end = line.data() + line.size();
    if (!parse_disk_identity(p, end, name)) {
        return false;
    }
    std::uint64_t fields[10]{};
    if (!parse_disk_fields(p, end, fields)) {
        return false;
    }
    read_bytes = fields[2] * 512ULL;
    write_bytes = fields[6] * 512ULL;
    io_millis = fields[9];
    return true;
}

void store_meminfo_field(HostBridgeMemoryFacts& memory, std::size_t index,
                         std::uint64_t value) noexcept {
    switch (index) {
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
}

void process_meminfo_line(HostBridgeMemoryFacts& memory, std::string_view line,
                          const char* const (&keys)[7]) noexcept {
    if (line.empty()) {
        return;
    }
    for (std::size_t i = 0U; i < 7U; ++i) {
        if (!line.starts_with(keys[i])) {
            continue;
        }
        std::uint64_t value = 0U;
        if (!parse_meminfo_value(line, keys[i], value)) {
            memory.malformed = true;
            return;
        }
        store_meminfo_field(memory, i, value);
        return;
    }
}
} // namespace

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
        process_meminfo_line(memory, line, kKeys);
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

} // namespace nexigen::tools::host::detail
