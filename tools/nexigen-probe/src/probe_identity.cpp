// nexigen::tools::probe — selector resolution and identity labels.
#include "nexigen/tools/probe/probe_identity.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

namespace nexigen::tools::probe {

namespace {

bool parse_u64(std::string_view text, std::uint64_t& out) noexcept {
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

bool parse_pid(std::string_view text, std::uint32_t& out) noexcept {
    std::uint64_t value = 0;
    if (!parse_u64(text, value) || value == 0 || value > UINT32_MAX) return false;
    out = static_cast<std::uint32_t>(value);
    return true;
}

bool parse_proc_stat(ProbePlatform& platform, std::uint32_t pid, ProbeProcessIdentity& out,
                     std::string* comm_out = nullptr) {
    char path[48]{};
    static_cast<void>(
        std::snprintf(path, sizeof(path), "/proc/%u/stat", static_cast<unsigned>(pid)));
    std::array<char, 4096> buffer{};
    const auto read = platform.read_small_file(path, buffer);
    if (!read || *read == 0) return false;
    const std::string_view content(buffer.data(), *read);
    const std::size_t open = content.find('(');
    const std::size_t close = content.rfind(')');
    if (open == std::string_view::npos || close == std::string_view::npos || close <= open) {
        return false;
    }
    const std::string_view comm = content.substr(open + 1, close - open - 1);
    const std::string_view rest = content.substr(close + 1);
    std::size_t pos = 0;
    std::uint64_t start_ticks = 0;
    for (int index = 0; index < 20; ++index) {
        while (pos < rest.size() && rest[pos] == ' ')
            ++pos;
        const std::size_t end = rest.find(' ', pos);
        const std::string_view token =
            rest.substr(pos, end == std::string_view::npos ? std::string_view::npos : end - pos);
        if (token.empty()) return false;
        if (index == 19) {
            if (!parse_u64(token, start_ticks)) return false;
        }
        pos = end == std::string_view::npos ? rest.size() : end + 1;
    }
    out.pid = pid;
    out.start_ticks = start_ticks;
    out.comm = std::string(comm);
    if (comm_out != nullptr) *comm_out = out.comm;
    return true;
}

} // namespace

void resolve_cgroup_selector(ProbePlatform& platform, const std::string& selector,
                             ProbeResolvedSelectors& resolved,
                             std::string& unresolved_diagnostics) {
    if (resolved.cgroups.size() >= 64U) return;
    const std::string path = selector.substr(7);
    const std::string sysfs_path = "/sys/fs/cgroup" + (path == "/" ? "" : path);
    const auto opened = platform.open_readonly(sysfs_path, true);
    if (!opened) {
        unresolved_diagnostics += "selector=" + selector + " unresolved; ";
        return;
    }
    platform.close_fd(*opened);
    const auto info = platform.lstat_path(sysfs_path);
    if (info) {
        resolved.cgroups.push_back(ProbeCgroupIdentity{path, info->inode});
    } else {
        unresolved_diagnostics += "selector=" + selector + " unresolved; ";
    }
}

void resolve_process_selector(ProbePlatform& platform, const std::string& selector,
                              ProbeResolvedSelectors& resolved,
                              std::string& unresolved_diagnostics) {
    if (resolved.processes.size() >= 64U) return;
    if (selector.starts_with("pid:")) {
        std::uint32_t pid = 0;
        if (!parse_pid(selector.substr(4), pid)) return;
        ProbeProcessIdentity identity{};
        if (parse_proc_stat(platform, pid, identity)) {
            resolved.processes.push_back(std::move(identity));
        } else {
            unresolved_diagnostics += "selector=" + selector + " unresolved; ";
        }
        return;
    }
    if (!selector.starts_with("comm:")) return;
    const std::string wanted = selector.substr(5);
    const auto entries = platform.list_dir("/proc", 4096);
    if (!entries) {
        unresolved_diagnostics += "selector=" + selector + " unresolved; ";
        return;
    }
    for (const auto& entry : *entries) {
        if (resolved.processes.size() >= 64U) break;
        std::uint32_t pid = 0;
        if (!parse_pid(entry, pid)) continue;
        ProbeProcessIdentity identity{};
        std::string comm;
        if (!parse_proc_stat(platform, pid, identity, &comm)) continue;
        if (comm == wanted) resolved.processes.push_back(std::move(identity));
    }
}

ProbeDeviceIdentity make_device_identity(ProbePlatform& platform, const std::string& selector) {
    ProbeDeviceIdentity device{};
    device.selector = selector;
    if (selector.starts_with("nvme:")) {
        device.sysname = selector.substr(5);
        const auto link = platform.read_link("/sys/class/nvme/" + device.sysname + "/device");
        if (link) {
            device.pci_address = *link;
            const std::size_t slash = device.pci_address.rfind('/');
            if (slash != std::string::npos)
                device.pci_address = device.pci_address.substr(slash + 1);
        }
    } else if (selector.starts_with("pci:")) {
        device.sysname = selector.substr(4);
        device.pci_address = device.sysname;
    } else if (selector.starts_with("drm:")) {
        device.sysname = selector.substr(4);
        const auto link = platform.read_link("/sys/class/drm/" + device.sysname + "/device");
        if (link) {
            device.pci_address = *link;
            const std::size_t slash = device.pci_address.rfind('/');
            if (slash != std::string::npos)
                device.pci_address = device.pci_address.substr(slash + 1);
        }
    }
    return device;
}

void resolve_device_selector(ProbePlatform& platform, const std::string& selector,
                             ProbeResolvedSelectors& resolved,
                             std::string& unresolved_diagnostics) {
    if (resolved.devices.size() >= 32U) return;
    std::string check_path;
    if (selector.starts_with("nvme:")) {
        check_path = "/sys/class/nvme/" + selector.substr(5);
    } else if (selector.starts_with("pci:")) {
        check_path = "/sys/bus/pci/devices/" + selector.substr(4);
    } else if (selector.starts_with("drm:")) {
        check_path = "/sys/class/drm/" + selector.substr(4);
    } else {
        return;
    }
    if (!platform.lstat_path(check_path)) {
        unresolved_diagnostics += "selector=" + selector + " unresolved; ";
        return;
    }
    resolved.devices.push_back(make_device_identity(platform, selector));
}

nexigen::core::Result<ProbeResolvedSelectors, std::string>
resolve_probe_selectors(ProbePlatform& platform, const ProbeConfig& config,
                        std::string& unresolved_diagnostics) {
    ProbeResolvedSelectors resolved{};
    for (const auto& selector : config.selectors.allowed_cgroups) {
        resolve_cgroup_selector(platform, selector, resolved, unresolved_diagnostics);
    }
    for (const auto& selector : config.selectors.allowed_processes) {
        resolve_process_selector(platform, selector, resolved, unresolved_diagnostics);
    }
    for (const auto& selector : config.selectors.allowed_devices) {
        resolve_device_selector(platform, selector, resolved, unresolved_diagnostics);
    }
    return resolved;
}

bool probe_process_identity_alive(ProbePlatform& platform, const ProbeProcessIdentity& identity) {
    char path[48]{};
    static_cast<void>(
        std::snprintf(path, sizeof(path), "/proc/%u/stat", static_cast<unsigned>(identity.pid)));
    std::array<char, 4096> buffer{};
    const auto read = platform.read_small_file(path, buffer);
    if (!read || *read == 0) return false;
    const std::string_view content(buffer.data(), *read);
    const std::size_t close = content.rfind(')');
    if (close == std::string_view::npos) return false;
    const std::string_view rest = content.substr(close + 1);
    std::size_t pos = 0;
    for (int index = 0; index < 20; ++index) {
        while (pos < rest.size() && rest[pos] == ' ')
            ++pos;
        const std::size_t end = rest.find(' ', pos);
        const std::string_view token =
            rest.substr(pos, end == std::string_view::npos ? std::string_view::npos : end - pos);
        if (token.empty()) return false;
        if (index == 19) {
            std::uint64_t current = 0;
            return parse_u64(token, current) && current == identity.start_ticks;
        }
        pos = end == std::string_view::npos ? rest.size() : end + 1;
    }
    return false;
}

std::string probe_process_entity_label(const ProbeProcessIdentity& identity) {
    return "pid=" + std::to_string(identity.pid) +
           ";start_ticks=" + std::to_string(identity.start_ticks);
}

std::string probe_cgroup_entity_label(const ProbeCgroupIdentity& /*cgroup*/) {
    // Suite/accounting-cgroup mapping is owned by platform-status-snapshots and
    // run-scoped-platform-channels; until a mapping is available keep raw cgroup
    // path labels and fall back to `unknown` entity.
    return "unknown";
}

} // namespace nexigen::tools::probe
