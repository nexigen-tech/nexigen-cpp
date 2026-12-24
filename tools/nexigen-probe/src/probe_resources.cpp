// nexigen::tools::probe — resource-limit plan, validation and cgroup verification.
#include "nexigen/tools/probe/probe_resources.hpp"

#include <algorithm>
#include <sys/resource.h>

#include "nexigen/tools/probe/probe_config_parse.hpp"

namespace nexigen::tools::probe {

namespace {

std::uint64_t align_up(std::uint64_t value, std::uint64_t alignment) noexcept {
    return (value + alignment - 1ULL) / alignment * alignment;
}

std::uint64_t latest_value_capacity(const ProbeConfig& config) noexcept {
    const auto& selectors = config.selectors;
    std::uint64_t estimate = 0;
    const bool pmu = config.sources[0].enabled;
    const bool resctrl = config.sources[1].enabled;
    const bool ebpf = config.sources[2].enabled;
    const bool nvme = config.sources[3].enabled;
    const bool gpu = config.sources[4].enabled;
    if (pmu) {
        estimate += 256ULL * 8ULL;
    }
    if (resctrl) {
        estimate += 256ULL * 3ULL;
    }
    if (ebpf) {
        estimate += selectors.allowed_cgroups.size() * 5ULL;
    }
    if (nvme) {
        estimate += selectors.allowed_devices.size() * 8ULL;
    }
    if (gpu) {
        estimate += selectors.allowed_devices.size() * 5ULL;
    }
    estimate = std::max<std::uint64_t>(estimate, config.selectors.allowed_cgroups.size() * 5ULL);
    return std::min<std::uint64_t>(estimate, 8192ULL);
}

bool parse_uint64(std::string_view text, std::uint64_t& out) noexcept {
    if (text.empty()) return false;
    std::uint64_t value = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        const auto digit = static_cast<std::uint64_t>(c - '0');
        if (value > (UINT64_MAX - digit) / 10ULL) return false;
        value = value * 10ULL + digit;
    }
    out = value;
    return true;
}

std::string trim_line(std::string_view text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) {
        text.remove_suffix(1);
    }
    while (!text.empty() && text.front() == ' ') {
        text.remove_prefix(1);
    }
    return std::string(text);
}

std::string normalize_cgroup_path(std::string path) {
    while (path.size() > 1 && path.back() == '/') {
        path.pop_back();
    }
    if (path.empty()) {
        return "/";
    }
    return path;
}

core::Result<std::string, std::string> read_self_cgroup_path(ProbePlatform& platform) {
    const auto content = platform.read_file("/proc/self/cgroup", 65536);
    if (!content) {
        return std::unexpected("resources.cgroup: cannot read /proc/self/cgroup");
    }
    std::size_t start = 0;
    while (start < content->size()) {
        const std::size_t end = content->find('\n', start);
        const std::string_view line = std::string_view(*content).substr(
            start, end == std::string::npos ? std::string_view::npos : end - start);
        if (line.starts_with("0::")) {
            return normalize_cgroup_path(std::string(line.substr(3)));
        }
        start = end == std::string::npos ? content->size() : end + 1;
    }
    return std::unexpected("resources.cgroup: missing cgroup v2 entry in /proc/self/cgroup");
}

core::Result<void, std::string> verify_cpu_max(ProbePlatform& platform,
                                               const std::string& cgroup_path,
                                               const ProbeCgroupLimitsConfig& config,
                                               protocol::ProbeResourceLimitsStatus& status) {
    if (config.cpu_quota_us == 0ULL) {
        return {};
    }
    const std::string path =
        "/sys/fs/cgroup" + (cgroup_path == "/" ? "" : cgroup_path) + "/cpu.max";
    const auto content = platform.read_file(path, 256);
    if (!content) {
        return std::unexpected("resources.cgroup.cpu.max: missing or unreadable");
    }
    std::size_t first = content->find(' ');
    if (first == std::string::npos) {
        return std::unexpected("resources.cgroup.cpu.max: malformed");
    }
    const std::string quota_text(content->substr(0, first));
    const std::string period_text = trim_line(content->substr(first + 1));
    if (quota_text == "max") {
        return std::unexpected("resources.cgroup.cpu.max: quota is max");
    }
    std::uint64_t quota = 0;
    std::uint64_t period = 0;
    if (!parse_uint64(quota_text, quota) || !parse_uint64(period_text, period) || period == 0) {
        return std::unexpected("resources.cgroup.cpu.max: malformed numeric values");
    }
    const long double effective_ratio =
        static_cast<long double>(quota) / static_cast<long double>(period);
    const long double allowed_ratio = static_cast<long double>(config.cpu_quota_us) /
                                      static_cast<long double>(config.cpu_period_us);
    if (effective_ratio > allowed_ratio) {
        return std::unexpected("resources.cgroup.cpu.max: effective quota exceeds configured");
    }
    status.cgroup_cpu_quota_us = quota;
    status.cgroup_cpu_period_us = period;
    return {};
}

core::Result<void, std::string> verify_cgroup_numeric(ProbePlatform& platform,
                                                      const std::string& cgroup_path,
                                                      const char* file, std::uint64_t configured,
                                                      std::uint64_t& actual_out) {
    if (configured == 0ULL) {
        return {};
    }
    const std::string path =
        "/sys/fs/cgroup" + (cgroup_path == "/" ? "" : cgroup_path) + "/" + file;
    const auto content = platform.read_file(path, 256);
    if (!content) {
        return std::unexpected(std::string("resources.cgroup.") + file + ": missing or unreadable");
    }
    const std::string text = trim_line(*content);
    if (text == "max") {
        return std::unexpected(std::string("resources.cgroup.") + file + ": value is max");
    }
    std::uint64_t value = 0;
    if (!parse_uint64(text, value)) {
        return std::unexpected(std::string("resources.cgroup.") + file + ": malformed");
    }
    if (value > configured) {
        return std::unexpected(std::string("resources.cgroup.") + file +
                               ": inherited limit exceeds configured");
    }
    actual_out = value;
    return {};
}

core::Result<void, std::string>
verify_cgroup_constraints(ProbePlatform& platform, const ProbeCgroupLimitsConfig& config,
                          protocol::ProbeResourceLimitsStatus& status) {
    const bool checks_path = !config.expected_path.empty();
    const bool checks_limits =
        config.cpu_quota_us != 0ULL || config.memory_max_bytes != 0ULL || config.pids_max != 0ULL;
    if (!checks_path && !checks_limits) {
        return {};
    }
    const auto cgroup_path = read_self_cgroup_path(platform);
    if (!cgroup_path) {
        return std::unexpected(cgroup_path.error());
    }
    if (checks_path && normalize_cgroup_path(config.expected_path) != *cgroup_path) {
        return std::unexpected("resources.cgroup.expected_path: does not match inherited cgroup");
    }
    if (const auto cpu = verify_cpu_max(platform, *cgroup_path, config, status); !cpu) {
        return cpu;
    }
    if (const auto memory =
            verify_cgroup_numeric(platform, *cgroup_path, "memory.max", config.memory_max_bytes,
                                  status.cgroup_memory_max_bytes);
        !memory) {
        return memory;
    }
    if (const auto pids = verify_cgroup_numeric(platform, *cgroup_path, "pids.max", config.pids_max,
                                                status.cgroup_pids_max);
        !pids) {
        return pids;
    }
    status.flags |= 4U;
    return {};
}

core::Result<void, std::string> validate_rlimit(ProbePlatform& platform, int resource,
                                                const char* name, std::uint64_t requested,
                                                std::uint64_t minimum) {
    if (requested == 0ULL) {
        return {};
    }
    if (requested < minimum) {
        return std::unexpected(std::string("resources.") + name + ": below computed startup plan");
    }
    const auto current = platform.get_rlimit(resource);
    if (!current) {
        return std::unexpected(std::string("resources.") + name + ": getrlimit failed");
    }
    if (current->second != UINT64_MAX && requested > current->second) {
        return std::unexpected(std::string("resources.") + name + ": above inherited hard limit");
    }
    return {};
}

} // namespace

ProbeResourcePlan compute_probe_resource_plan(const ProbeConfig& config) noexcept {
    ProbeResourcePlan plan{};
    for (std::uint32_t i = 0; i < 5U; ++i) {
        if (config.sources[i].enabled) {
            plan.memory_bytes += config.sources[i].ring_bytes;
            plan.open_fds += 16U;
        }
    }
    const std::uint64_t stride = align_up(32ULL + config.ipc.max_payload_bytes, 64ULL);
    plan.memory_bytes +=
        static_cast<std::uint64_t>(config.ipc.max_clients) * config.ipc.max_queued_batches * stride;
    plan.memory_bytes += 16ULL * stride; // offline queue preallocation bound
    plan.latest_values_entries = latest_value_capacity(config);
    plan.memory_bytes += plan.latest_values_entries * 360ULL;
    if (config.sources[2].enabled) {
        plan.memory_bytes += 256ULL * 64ULL * 56ULL + 64ULL * 16ULL;
        plan.open_fds += 4U + 4U * 64U + 8U; // maps, programs, perf tracepoint fds, links
    }
    plan.memory_bytes += 128ULL * 1024ULL; // fixed tables and diagnostics headroom
    plan.open_fds += 16ULL + config.ipc.max_clients + config.ipc.allowed_peer_uids.size() +
                     config.selectors.allowed_cgroups.size() +
                     config.selectors.allowed_processes.size() +
                     config.selectors.allowed_devices.size() * 2ULL;
    return plan;
}

core::Result<void, std::string>
verify_and_apply_resource_limits(ProbePlatform& platform, const ProbeConfig& config,
                                 const ProbeResourcePlan& plan,
                                 protocol::ProbeResourceLimitsStatus& status) {
    const auto& resources = config.resources;
    if (const auto valid = validate_rlimit(platform, RLIMIT_AS, "memory_limit_bytes",
                                           resources.memory_limit_bytes, plan.memory_bytes);
        !valid) {
        return valid;
    }
    if (const auto valid = validate_rlimit(platform, RLIMIT_NOFILE, "max_open_files",
                                           resources.max_open_files, plan.open_fds);
        !valid) {
        return valid;
    }
    protocol::ProbeResourceLimitsStatus verified{};
    if (const auto cgroup = verify_cgroup_constraints(platform, resources.cgroup, verified);
        !cgroup) {
        return cgroup;
    }
    if (resources.memory_limit_bytes != 0ULL) {
        const auto applied = platform.set_rlimit(RLIMIT_AS, resources.memory_limit_bytes);
        if (!applied) {
            return std::unexpected("resources.memory_limit_bytes: setrlimit failed");
        }
        status.memory_limit_bytes = resources.memory_limit_bytes;
        status.flags |= 1U;
    } else {
        const auto inherited = platform.get_rlimit(RLIMIT_AS);
        if (inherited && inherited->first != UINT64_MAX) {
            status.memory_limit_bytes = inherited->first;
        }
    }
    if (resources.max_open_files != 0ULL) {
        const auto applied = platform.set_rlimit(RLIMIT_NOFILE, resources.max_open_files);
        if (!applied) {
            return std::unexpected("resources.max_open_files: setrlimit failed");
        }
        status.max_open_files = resources.max_open_files;
        status.flags |= 2U;
    } else {
        const auto inherited = platform.get_rlimit(RLIMIT_NOFILE);
        if (inherited && inherited->first != UINT64_MAX) {
            status.max_open_files = inherited->first;
        }
    }
    status.cgroup_cpu_quota_us = verified.cgroup_cpu_quota_us;
    status.cgroup_cpu_period_us = verified.cgroup_cpu_period_us;
    status.cgroup_memory_max_bytes = verified.cgroup_memory_max_bytes;
    status.cgroup_pids_max = verified.cgroup_pids_max;
    status.flags |= verified.flags;
    return {};
}

} // namespace nexigen::tools::probe
