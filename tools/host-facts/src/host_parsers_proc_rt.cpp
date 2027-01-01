// nexigen::tools::host — RT CPU list, task policy and task status parsers.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

#include "host_facts_internal.hpp"
#include "host_parsers_proc_util.hpp"

namespace nexigen::tools::host::detail {

namespace {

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

} // namespace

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
