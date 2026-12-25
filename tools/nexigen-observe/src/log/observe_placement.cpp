// nexigen::observe — startup memory/fd plan, rlimits, cgroup audit, main spec.
#include "nexigen/observe/observe_placement.hpp"

#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/resource.h>

#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::observe {

namespace {

constexpr std::uint64_t kFixedModelBytes = 64ULL + 2048ULL * 1024ULL + 8ULL * 16448ULL + 65600ULL +
                                           2097664ULL + 8ULL * 524544ULL + 32ULL * 65536ULL +
                                           2097152ULL;

std::uint64_t window_samples_for(const ObserveConfig& config) noexcept {
    const std::uint64_t minutes = config.live_window_minutes;
    const std::uint64_t per_minute =
        60000ULL / (config.sample_interval_ms == 0U ? 1U : config.sample_interval_ms);
    const std::uint64_t samples = minutes * (per_minute == 0U ? 1U : per_minute);
    return samples == 0U ? 1U : samples;
}

bool read_text(const std::string& path, std::string& out) noexcept {
    std::ifstream file(path, std::ios::in | std::ios::binary);
    if (!file) {
        return false;
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    out = buffer.str();
    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.back())) != 0) {
        out.pop_back();
    }
    return true;
}

bool parse_u64_or_max(const std::string& text, std::uint64_t& out, bool& is_max) noexcept {
    if (text == "max") {
        is_max = true;
        out = 0U;
        return true;
    }
    is_max = false;
    if (text.empty()) {
        return false;
    }
    std::uint64_t value = 0U;
    for (const char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
        value = value * 10U + static_cast<std::uint64_t>(c - '0');
    }
    out = value;
    return true;
}

bool parse_cpu_max_text(const std::string& text, std::uint64_t& quota, std::uint64_t& period,
                        bool& quota_is_max) noexcept {
    std::istringstream stream(text);
    std::string quota_text;
    std::string period_text;
    if (!(stream >> quota_text >> period_text)) {
        return false;
    }
    if (!parse_u64_or_max(quota_text, quota, quota_is_max)) {
        return false;
    }
    bool period_max = false;
    return parse_u64_or_max(period_text, period, period_max) && !period_max;
}

bool read_cgroup_path(const std::string& proc_root, std::string& path, std::string& error) {
    std::string content;
    if (!read_text(proc_root + "/self/cgroup", content)) {
        error = "cannot read inherited cgroup path";
        return false;
    }
    std::istringstream stream(content);
    std::string line;
    while (std::getline(stream, line)) {
        if (line.rfind("0::", 0U) == 0U) {
            path = line.substr(3U);
            return true;
        }
    }
    error = "inherited cgroup v2 path not found";
    return false;
}

bool read_cgroup_file(const std::string& proc_root, const std::string& cgroup_root,
                      std::string_view name, std::string& content, std::string& error) {
    std::string path;
    if (!read_cgroup_path(proc_root, path, error)) {
        return false;
    }
    const std::string full = cgroup_root + path + "/" + std::string(name);
    if (!read_text(full, content)) {
        error = "cannot read cgroup " + std::string(name);
        return false;
    }
    return true;
}

} // namespace

std::uint64_t startup_memory_plan_bytes(const ObserveConfig& config) noexcept {
    const std::uint64_t series = config.max_series;
    const std::uint64_t samples = window_samples_for(config);
    const std::uint64_t per_series =
        samples * 64ULL + 64ULL + 32ULL * 24ULL + 32ULL * sizeof(std::uint64_t);
    return kFixedModelBytes + series * per_series;
}

std::uint32_t startup_fd_plan(const ObserveConfig& config) noexcept {
    return 64U + config.max_series * 2U;
}

bool read_cpu_max(const std::string& proc_root, const std::string& cgroup_root,
                  std::uint64_t& quota_us, std::uint64_t& period_us, std::string& error) noexcept {
    std::string text;
    if (!read_cgroup_file(proc_root, cgroup_root, "cpu.max", text, error)) {
        return false;
    }
    bool quota_is_max = false;
    if (!parse_cpu_max_text(text, quota_us, period_us, quota_is_max)) {
        error = "malformed cgroup cpu.max";
        return false;
    }
    if (quota_is_max) {
        quota_us = 0U;
    }
    return true;
}

bool audit_limit_file(const std::string& proc_root, const std::string& cgroup_root,
                      std::string_view name, std::uint64_t expected, std::string& error) noexcept {
    if (expected == 0U) {
        return true;
    }
    std::string text;
    if (!read_cgroup_file(proc_root, cgroup_root, name, text, error)) {
        return false;
    }
    std::uint64_t value = 0U;
    bool is_max = false;
    if (!parse_u64_or_max(text, value, is_max) || value != expected) {
        error = "inherited cgroup " + std::string(name) + " does not match configured audit";
        return false;
    }
    return true;
}

bool audit_cpu_max_file(const ObserveConfig& config, const std::string& proc_root,
                        const std::string& cgroup_root, std::string& error) noexcept {
    const ObserveCgroupAuditConfig& audit = config.resources.cgroup;
    if (audit.cpu_quota_us == 0U && audit.cpu_period_us == 0U) {
        return true;
    }
    std::uint64_t quota = 0U;
    std::uint64_t period = 0U;
    if (!read_cpu_max(proc_root, cgroup_root, quota, period, error)) {
        return false;
    }
    if (quota != audit.cpu_quota_us ||
        (audit.cpu_period_us != 0U && period != audit.cpu_period_us)) {
        error = "inherited cgroup cpu.max does not match configured audit";
        return false;
    }
    return true;
}

core::Status audit_inherited_cgroup(const ObserveConfig& config, const std::string& proc_root,
                                    const std::string& cgroup_root, std::string& error) noexcept {
    const ObserveCgroupAuditConfig& audit = config.resources.cgroup;
    const bool any = !audit.expected_path.empty() || audit.cpu_quota_us != 0U ||
                     audit.memory_max_bytes != 0U || audit.pids_max != 0U;
    if (!any && !config.threads.requests_rt()) {
        return {};
    }
    std::string actual_path;
    if (!read_cgroup_path(proc_root, actual_path, error)) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    if (!audit.expected_path.empty() && actual_path != audit.expected_path) {
        error = "inherited cgroup path does not match expected_path";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!audit_cpu_max_file(config, proc_root, cgroup_root, error) ||
        !audit_limit_file(proc_root, cgroup_root, "memory.max", audit.memory_max_bytes, error) ||
        !audit_limit_file(proc_root, cgroup_root, "pids.max", audit.pids_max, error)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

core::Status validate_rt_cgroup(const ObserveConfig& config, const std::string& proc_root,
                                const std::string& cgroup_root, std::string& error) noexcept {
    if (!config.threads.requests_rt()) {
        return {};
    }
    if (!config.resources.allow_rt_priority) {
        error = "real-time thread policy requires allow_rt_priority";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    std::uint64_t quota = 0U;
    std::uint64_t period = 0U;
    if (!read_cpu_max(proc_root, cgroup_root, quota, period, error)) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    if (quota != 0U) {
        error = "real-time thread policy is rejected with finite inherited cpu.max";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

core::Status validate_limit_plans(const ObserveConfig& config, std::string& error) noexcept {
    if (config.resources.memory_limit_bytes != 0U &&
        config.resources.memory_limit_bytes < startup_memory_plan_bytes(config)) {
        error = "memory_limit_bytes is below the startup memory plan";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (config.resources.max_open_files != 0U &&
        config.resources.max_open_files < startup_fd_plan(config)) {
        error = "max_open_files is below the startup fd plan";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

core::Status lower_rlimit(int resource, std::uint64_t requested_value, const char* label,
                          std::string& error) noexcept {
    if (requested_value == 0U) {
        return {};
    }
    rlimit current{};
    if (::getrlimit(resource, &current) != 0) {
        error = std::string("cannot read inherited ") + label;
        return std::unexpected(core::ErrorCode::SystemError);
    }
    const rlim_t requested = static_cast<rlim_t>(requested_value);
    if (current.rlim_max != RLIM_INFINITY && requested > current.rlim_max) {
        error = std::string(label) + " exceeds inherited hard limit";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (current.rlim_cur != RLIM_INFINITY && requested > current.rlim_cur) {
        error = std::string(label) + " would raise inherited limit";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    rlimit next = current;
    next.rlim_cur = requested;
    if (::setrlimit(resource, &next) != 0) {
        error = std::string("setrlimit ") + label + " failed";
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

core::Status apply_resource_limits(const ObserveConfig& config, std::string& error) noexcept {
    if (const core::Status plans = validate_limit_plans(config, error); !plans) {
        return plans;
    }
    if (const core::Status address_space =
            lower_rlimit(RLIMIT_AS, config.resources.memory_limit_bytes, "RLIMIT_AS", error);
        !address_space) {
        return address_space;
    }
    return lower_rlimit(RLIMIT_NOFILE, config.resources.max_open_files, "RLIMIT_NOFILE", error);
}

std::string thread_report_warning(std::string_view role, const runtime::ThreadApplyReport& report) {
    std::string out = "role=";
    out += role;
    out += " requested=" + std::to_string(report.requested()) +
           " applied=" + std::to_string(report.applied()) +
           " failed=" + std::to_string(report.failed()) +
           " rollback_failed=" + std::to_string(report.rollback_failed()) +
           " first_error=" + std::string(core::to_string(report.first_error()));
    return out;
}

core::Status apply_main_thread_spec(const ObserveConfig& config, std::string& warning,
                                    std::string& error) {
    const runtime::ThreadSpec& spec = config.threads.main;
    if (!spec.has_requests() && !spec.scheduler_configured()) {
        return {};
    }
    runtime::ThreadApplyReport report{};
    const core::Status applied = runtime::apply_thread_spec_self(spec, report);
    const bool failed = !applied || !report.complete();
    if (!failed) {
        return {};
    }
    if (spec.apply_mode() == runtime::ThreadApplyMode::Required) {
        error = "required main thread placement failed";
        return applied ? std::unexpected(core::ErrorCode::SystemError) : applied;
    }
    warning = thread_report_warning("main", report);
    return {};
}

} // namespace nexigen::observe
