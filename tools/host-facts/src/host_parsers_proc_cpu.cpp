// nexigen::tools::host — procfs CPU stat, sysfs, cpuidle, caches, cpuinfo and NUMA parsers.
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>

#include "host_facts_internal.hpp"
#include "host_parsers_proc_util.hpp"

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

void apply_stat_cpu_sample(CollectorState& state, HostBridgeCpuFacts& cpu, CpuLineKind kind,
                           int cpu_index, const std::array<std::uint64_t, 8>& values,
                           bool& aggregate_seen) noexcept {
    if (kind == CpuLineKind::PerCpu &&
        static_cast<std::size_t>(cpu_index - 1) >= HostFactCaps::bridge_cpu_details) {
        return;
    }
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
    current.total = current.user + current.nice + current.system + current.idle + current.iowait +
                    current.irq + current.softirq + current.steal;
    const HostCpuCounters previous = state.previous_cpu[static_cast<std::size_t>(cpu_index)];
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

void apply_stat_aux_line(HostBridgeCpuFacts& cpu, std::string_view line) noexcept {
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
            apply_stat_cpu_sample(state, cpu, kind, cpu_index, values, aggregate_seen);
        }
        apply_stat_aux_line(cpu, line);
    }
    if (!aggregate_seen) {
        cpu.stat_malformed = true;
        ++cpu.stat_parse_errors;
    }
}

namespace {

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

} // namespace nexigen::tools::host::detail
