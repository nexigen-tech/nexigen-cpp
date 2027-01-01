// nexigen::observe — private live-model proc/cgroup/rlimit/scheduling helpers.
#include "live_model_proc.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/contracts/metric_labels.hpp>
#include <nexigen/metrics/descriptive_statistics.hpp>
#include <nexigen/observe/history.hpp>
#include <nexigen/observe/json_helpers.hpp>

namespace nexigen::observe::detail {

std::uint64_t now_mono_raw() noexcept {
    timespec now{};
    static_cast<void>(::clock_gettime(CLOCK_MONOTONIC_RAW, &now));
    return static_cast<std::uint64_t>(now.tv_sec) * 1000000000ULL +
           static_cast<std::uint64_t>(now.tv_nsec);
}

bool read_small(const std::string& path, std::string& out) {
    std::ifstream file(path, std::ios::in | std::ios::binary);
    if (!file) {
        return false;
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    out = buffer.str();
    return true;
}

nlohmann::json labels_to_json(const contracts::MetricLabels& labels) {
    nlohmann::json out = nlohmann::json::array();
    for (std::size_t i = 0; i < labels.count; ++i) {
        out.push_back(nlohmann::json{{"key", std::string(labels.key(i))},
                                     {"value", std::string(labels.value(i))}});
    }
    return out;
}

GapReason map_metric_gap(metrics::MetricGapReason reason) noexcept {
    switch (reason) {
        case metrics::MetricGapReason::None:              return GapReason::Unknown;
        case metrics::MetricGapReason::BufferOverflow:    return GapReason::MetricBufferOverflow;
        case metrics::MetricGapReason::SourceUnavailable: return GapReason::MetricSourceUnavailable;
        case metrics::MetricGapReason::CounterReset:      return GapReason::MetricCounterReset;
        case metrics::MetricGapReason::Backpressure:      return GapReason::MetricBackpressure;
        case metrics::MetricGapReason::Resync:            return GapReason::MetricResync;
        case metrics::MetricGapReason::InvalidSample:     return GapReason::MetricInvalidSample;
        case metrics::MetricGapReason::Overflow:          return GapReason::MetricOverflow;
        case metrics::MetricGapReason::InternalError:     return GapReason::MetricInternalError;
    }
    return GapReason::Unknown;
}

std::string metric_key(const metrics::MetricFrame& frame) {
    const metrics::MetricRecord& record = frame.record;
    std::string key = std::string(metrics::detail::view_name(record.identity.meter_name)) + "/" +
                      std::string(metrics::detail::view_name(record.identity.metric_name)) + "/" +
                      std::string(frame.app_id_text()) + "/" + record.identity.labels.to_string();
    return key;
}

std::string file_text_field(const nlohmann::json& object, std::string_view key) {
    if (!object.is_object()) {
        return {};
    }
    const auto found = object.find(std::string(key));
    if (found == object.end() || !found->is_string()) {
        return {};
    }
    return found->get<std::string>();
}

nlohmann::json read_json_file(const std::string& path) {
    std::string text;
    if (!read_small(path, text)) {
        return nlohmann::json::object();
    }
    const nlohmann::json parsed = nlohmann::json::parse(text, nullptr, false);
    return parsed.is_object() ? parsed : nlohmann::json::object();
}

std::vector<std::string> session_directories(const std::string& base) {
    std::vector<std::string> dirs;
    if (base.empty()) {
        return dirs;
    }
    std::error_code code;
    std::filesystem::directory_iterator it(base, code);
    if (code) {
        return dirs;
    }
    for (const auto& entry : it) {
        if (entry.is_directory(code)) {
            dirs.push_back(entry.path().filename().string());
        }
    }
    std::sort(dirs.begin(), dirs.end());
    return dirs;
}
std::string trim_cpu_token(std::string token) {
    while (!token.empty() && token.front() == ' ')
        token.erase(token.begin());
    while (!token.empty() && token.back() == ' ')
        token.pop_back();
    return token;
}

void append_cpu_token(const std::string& token, std::vector<int>& cpus) {
    const std::size_t dash = token.find('-');
    if (dash == std::string::npos) {
        if (!token.empty()) cpus.push_back(std::atoi(token.c_str()));
        return;
    }
    const int first = std::atoi(token.substr(0, dash).c_str());
    const int last = std::atoi(token.substr(dash + 1).c_str());
    for (int cpu = first; cpu <= last && cpus.size() < 4096U; ++cpu)
        cpus.push_back(cpu);
}

std::string canonical_cpu_list(std::string_view text) {
    std::vector<int> cpus;
    std::size_t pos = 0U;
    while (pos < text.size()) {
        std::size_t comma = text.find(',', pos);
        if (comma == std::string_view::npos) comma = text.size();
        append_cpu_token(trim_cpu_token(std::string(text.substr(pos, comma - pos))), cpus);
        if (comma == text.size()) break;
        pos = comma + 1U;
    }
    std::sort(cpus.begin(), cpus.end());
    cpus.erase(std::unique(cpus.begin(), cpus.end()), cpus.end());
    std::string out;
    for (std::size_t i = 0; i < cpus.size(); ++i) {
        if (i != 0U) out += ",";
        out += std::to_string(cpus[i]);
    }
    return out;
}
std::string desired_cpus_text(const nlohmann::json& app) {
    const auto it = app.find("cpus");
    if (it == app.end()) {
        return {};
    }
    if (it->is_array()) {
        std::vector<int> cpus;
        for (const auto& item : *it) {
            if (item.is_number_unsigned()) {
                cpus.push_back(static_cast<int>(item.get<std::uint64_t>()));
            }
        }
        std::sort(cpus.begin(), cpus.end());
        std::string out;
        for (std::size_t i = 0; i < cpus.size(); ++i) {
            if (i != 0U) out += ",";
            out += std::to_string(cpus[i]);
        }
        return out;
    }
    if (it->is_string()) {
        return canonical_cpu_list(it->get<std::string>());
    }
    return {};
}

std::string proc_task_status_value(const std::string& proc_root, std::uint32_t pid,
                                   std::string_view field) {
    std::string text;
    if (pid == 0U || !read_small(proc_root + "/" + std::to_string(pid) + "/task/" +
                                     std::to_string(pid) + "/status",
                                 text)) {
        return {};
    }
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        if (line.rfind(std::string(field) + ":", 0U) == 0U) {
            return line.substr(field.size() + 1U);
        }
    }
    return {};
}

std::string trimmed_copy(std::string text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t'))
        text.erase(text.begin());
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r' ||
                             text.back() == '\n'))
        text.pop_back();
    return text;
}

nlohmann::json read_proc_limits(const std::string& proc_root, std::uint32_t pid) {
    nlohmann::json out = nlohmann::json::object();
    std::string text;
    if (pid == 0U || !read_small(proc_root + "/" + std::to_string(pid) + "/limits", text)) {
        return out;
    }
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        if (line.rfind("Max address space", 0U) == 0U) {
            const std::size_t pos = line.find("soft");
            out["rlimit_as"] =
                pos == std::string::npos ? trimmed_copy(line) : trimmed_copy(line.substr(pos));
        } else if (line.rfind("Max locked memory", 0U) == 0U) {
            const std::size_t pos = line.find("soft");
            out["rlimit_memlock"] =
                pos == std::string::npos ? trimmed_copy(line) : trimmed_copy(line.substr(pos));
        }
    }
    return out;
}

bool find_json_number(const nlohmann::json& object, std::string_view key, nlohmann::json& out) {
    if (!object.is_object()) return false;
    const auto it = object.find(std::string(key));
    if (it == object.end() || !it->is_number()) return false;
    out = *it;
    return true;
}

const nlohmann::json* resource_group_for(const nlohmann::json& app,
                                         const nlohmann::json& metadata) {
    const std::string* name = json_string(app, "resource_group");
    if (name == nullptr || name->empty() || !metadata.is_object()) return nullptr;
    const auto groups = metadata.find("resource_groups");
    if (groups == metadata.end() || !groups->is_array()) return nullptr;
    for (const auto& group : *groups) {
        if (group.is_object()) {
            const std::string* gname = json_string(group, "name");
            if (gname != nullptr && *gname == *name) return &group;
        }
    }
    return nullptr;
}

void append_desired_policy(const nlohmann::json& app, const nlohmann::json* group,
                           nlohmann::json& desired) {
    const std::string* policy = json_string(app, "policy");
    if (policy == nullptr && group != nullptr) policy = json_string(*group, "policy");
    if (policy != nullptr) desired["policy"] = *policy;
}

void append_desired_numbers(const nlohmann::json& app, const nlohmann::json* group,
                            nlohmann::json& desired) {
    nlohmann::json numbers = nlohmann::json::object();
    for (const char* key : {"priority", "nice", "cpu_quota_us", "cpu_period_us", "memory_limit_mb",
                            "memory_max_mb", "memory_limit_bytes"}) {
        nlohmann::json value;
        if (find_json_number(app, key, value) ||
            (group != nullptr && find_json_number(*group, key, value))) {
            numbers[key] = std::move(value);
        }
    }
    if (!numbers.empty()) desired["limits"] = std::move(numbers);
}

void append_main_thread_fields(const nlohmann::json& thread, nlohmann::json& desired) {
    if (!desired.contains("policy")) {
        const std::string* policy = json_string(thread, "policy");
        if (policy != nullptr) desired["policy"] = *policy;
    }
    if (!desired.contains("cpus")) {
        const std::string cpus = desired_cpus_text(thread);
        if (!cpus.empty()) desired["cpus"] = cpus;
    }
    nlohmann::json priority;
    if (!desired.contains("limits") && find_json_number(thread, "priority", priority)) {
        desired["limits"] = nlohmann::json{{"priority", priority}};
    } else if (desired.contains("limits") && desired["limits"].is_object() &&
               !desired["limits"].contains("priority") &&
               find_json_number(thread, "priority", priority)) {
        desired["limits"]["priority"] = priority;
    }
}

void append_desired_threads(const nlohmann::json& app, nlohmann::json& desired) {
    for (const char* thread_key : {"main_thread", "bg_thread"}) {
        const auto thread = app.find(thread_key);
        if (thread == app.end() || !thread->is_object()) continue;
        if (!desired.contains("threads")) desired["threads"] = nlohmann::json::object();
        desired["threads"][thread_key] = *thread;
        if (std::string(thread_key) == "main_thread") append_main_thread_fields(*thread, desired);
    }
}

void append_desired_flags(const nlohmann::json& app, nlohmann::json& desired) {
    const auto lock_memory = app.find("lock_memory");
    if (lock_memory != app.end() && lock_memory->is_boolean()) {
        desired["lock_memory"] = *lock_memory;
    }
}

nlohmann::json desired_scheduling_json(const nlohmann::json& app, const nlohmann::json& metadata) {
    nlohmann::json desired = nlohmann::json::object();
    const nlohmann::json* group = resource_group_for(app, metadata);
    std::string desired_cpus = desired_cpus_text(app);
    if (desired_cpus.empty() && group != nullptr) desired_cpus = desired_cpus_text(*group);
    if (!desired_cpus.empty()) desired["cpus"] = desired_cpus;
    append_desired_policy(app, group, desired);
    append_desired_numbers(app, group, desired);
    append_desired_threads(app, desired);
    append_desired_flags(app, desired);
    return desired;
}

nlohmann::json actual_cgroup_json(const std::string& proc_root, const std::string& cgroup_root,
                                  std::uint32_t pid) {
    std::string cg;
    if (pid == 0U || !read_small(proc_root + "/" + std::to_string(pid) + "/cgroup", cg)) {
        return nlohmann::json::object();
    }
    std::string path;
    std::istringstream stream(cg);
    std::string line;
    while (std::getline(stream, line)) {
        if (line.rfind("0::", 0U) == 0U) {
            path = line.substr(3U);
            break;
        }
    }
    if (path.empty()) return nlohmann::json::object();
    nlohmann::json out = nlohmann::json::object();
    for (const char* name : {"cpu.max", "memory.max", "cpu.stat"}) {
        std::string value;
        if (read_small(cgroup_root + path + "/" + name, value)) out[name] = value;
    }
    return out;
}

void add_proc_scheduler_fields(const std::string& proc_root, std::uint32_t pid,
                               nlohmann::json& actual) {
    std::string text;
    if (pid == 0U || !read_small(proc_root + "/" + std::to_string(pid) + "/task/" +
                                     std::to_string(pid) + "/stat",
                                 text)) {
        return;
    }
    const std::size_t close = text.rfind(')');
    if (close == std::string::npos) return;
    std::istringstream stream(text.substr(close + 1U));
    std::vector<std::string> fields;
    std::string token;
    while (stream >> token)
        fields.push_back(token);
    if (fields.size() <= 38U) return;
    actual["priority"] = std::atol(fields[15].c_str());
    actual["nice"] = std::atol(fields[16].c_str());
    actual["rt_priority"] = std::atol(fields[37].c_str());
    const long policy = std::atol(fields[38].c_str());
    actual["policy"] = policy == 1 ? "fifo" : (policy == 2 ? "rr" : "other");
}

nlohmann::json actual_scheduling_json(const std::string& proc_root, const std::string& cgroup_root,
                                      std::uint32_t pid) {
    nlohmann::json actual = nlohmann::json::object();
    const std::string actual_cpus =
        canonical_cpu_list(proc_task_status_value(proc_root, pid, "Cpus_allowed_list"));
    actual["cpus"] = actual_cpus.empty() ? nlohmann::json(nullptr) : nlohmann::json(actual_cpus);
    const std::string vmlck = trimmed_copy(proc_task_status_value(proc_root, pid, "VmLck"));
    if (!vmlck.empty()) actual["vmlck"] = vmlck;
    const nlohmann::json limits = read_proc_limits(proc_root, pid);
    if (!limits.empty()) actual["limits"] = limits;
    const nlohmann::json cgroup = actual_cgroup_json(proc_root, cgroup_root, pid);
    if (!cgroup.empty()) actual["cgroup"] = cgroup;
    add_proc_scheduler_fields(proc_root, pid, actual);
    return actual;
}

std::uint32_t resolve_app_pid(const exec::SuiteStatusSnapshot& em, const nlohmann::json& app,
                              const std::string& name) {
    std::uint32_t pid = 0U;
    const std::uint32_t count = std::min<std::uint32_t>(em.app_count, 256U);
    for (std::uint32_t i = 0; i < count; ++i) {
        if (em.apps[i].app_text() == name) {
            pid = em.apps[i].pid;
            break;
        }
    }
    const auto it = app.find("pid");
    if (it != app.end() && it->is_number_unsigned())
        pid = static_cast<std::uint32_t>(it->get<std::uint64_t>());
    return pid;
}

bool policy_mismatch(const nlohmann::json& desired, const nlohmann::json& actual) {
    return desired.contains("policy") && desired["policy"].is_string() &&
           actual.contains("policy") && actual["policy"].is_string() &&
           desired["policy"].get<std::string>() != actual["policy"].get<std::string>();
}

long long actual_priority_value(const nlohmann::json& actual, const std::string& policy) {
    if ((policy == "fifo" || policy == "rr") && actual.contains("rt_priority")) {
        return actual["rt_priority"].get<long long>();
    }
    if (actual.contains("priority")) return actual["priority"].get<long long>();
    return -1;
}

bool priority_value_mismatch(const nlohmann::json& limits, const nlohmann::json& actual) {
    if (!limits.contains("priority") || !limits["priority"].is_number()) return false;
    if (!actual.contains("policy") || !actual["policy"].is_string()) return true;
    const std::string policy = actual["policy"].get<std::string>();
    return limits["priority"].get<long long>() != actual_priority_value(actual, policy);
}

bool nice_value_mismatch(const nlohmann::json& limits, const nlohmann::json& actual) {
    return limits.contains("nice") && limits["nice"].is_number() && actual.contains("nice") &&
           limits["nice"].get<long long>() != actual["nice"].get<long long>();
}

bool priority_mismatch(const nlohmann::json& desired, const nlohmann::json& actual) {
    if (!desired.contains("limits") || !desired["limits"].is_object()) return false;
    const nlohmann::json& limits = desired["limits"];
    if (priority_value_mismatch(limits, actual)) return true;
    return nice_value_mismatch(limits, actual);
}

bool parse_u64_value(std::string_view text, std::uint64_t& out) noexcept {
    if (text.empty()) return false;
    std::uint64_t value = 0U;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        value = value * 10U + static_cast<std::uint64_t>(c - '0');
    }
    out = value;
    return true;
}

std::string rlimit_soft_value(const nlohmann::json& actual) {
    if (!actual.contains("limits") || !actual["limits"].is_object() ||
        !actual["limits"].contains("rlimit_as") || !actual["limits"]["rlimit_as"].is_string()) {
        return {};
    }
    const std::string text = actual["limits"]["rlimit_as"].get<std::string>();
    std::istringstream stream(text);
    std::string token;
    while (stream >> token) {
        if (token == "unlimited") return token;
        std::uint64_t parsed = 0U;
        if (parse_u64_value(token, parsed)) return token;
    }
    return {};
}

std::uint64_t desired_rlimit_bytes(const nlohmann::json& limits) {
    if (limits.contains("memory_limit_bytes") && limits["memory_limit_bytes"].is_number()) {
        return limits["memory_limit_bytes"].get<std::uint64_t>();
    }
    if (limits.contains("memory_limit_mb") && limits["memory_limit_mb"].is_number()) {
        return limits["memory_limit_mb"].get<std::uint64_t>() * 1024ULL * 1024ULL;
    }
    return 0U;
}

bool rlimit_matches(const nlohmann::json& limits, const nlohmann::json& actual) {
    const std::uint64_t expected = desired_rlimit_bytes(limits);
    if (expected == 0U) return false;
    const std::string soft = rlimit_soft_value(actual);
    if (soft.empty() || soft == "unlimited") return true;
    std::uint64_t actual_bytes = 0U;
    return !parse_u64_value(soft, actual_bytes) || actual_bytes != expected;
}

bool cgroup_string_present(const nlohmann::json& actual, const char* key) {
    return actual.contains("cgroup") && actual["cgroup"].is_object() &&
           actual["cgroup"].contains(key) && actual["cgroup"][key].is_string();
}

bool cgroup_memory_matches(const nlohmann::json& limits, const nlohmann::json& actual) {
    if (!limits.contains("memory_max_mb") || !limits["memory_max_mb"].is_number()) return false;
    if (!cgroup_string_present(actual, "memory.max")) return true;
    const std::string raw = actual["cgroup"]["memory.max"].get<std::string>();
    std::uint64_t actual_max = 0U;
    const std::uint64_t expected = limits["memory_max_mb"].get<std::uint64_t>() * 1024ULL * 1024ULL;
    return trimmed_copy(raw) == "max" || !parse_u64_value(trimmed_copy(raw), actual_max) ||
           actual_max != expected;
}

bool cgroup_cpu_matches(const nlohmann::json& limits, const nlohmann::json& actual) {
    if (!limits.contains("cpu_quota_us") || !limits["cpu_quota_us"].is_number()) return false;
    if (!cgroup_string_present(actual, "cpu.max")) return true;
    std::istringstream stream(actual["cgroup"]["cpu.max"].get<std::string>());
    std::string quota_text;
    std::string period_text;
    if (!(stream >> quota_text >> period_text)) return true;
    quota_text = trimmed_copy(quota_text);
    period_text = trimmed_copy(period_text);
    const std::uint64_t desired_quota = limits["cpu_quota_us"].get<std::uint64_t>();
    const std::uint64_t desired_period =
        limits.contains("cpu_period_us") && limits["cpu_period_us"].is_number()
            ? limits["cpu_period_us"].get<std::uint64_t>()
            : 0U;
    if (desired_quota == 0U) {
        if (quota_text != "max") return true;
    } else if (quota_text == "max" || quota_text != std::to_string(desired_quota)) {
        return true;
    }
    return desired_period != 0U && period_text != std::to_string(desired_period);
}

bool lock_memory_matches(const nlohmann::json& desired, const nlohmann::json& actual) {
    if (!desired.contains("lock_memory") || !desired["lock_memory"].is_boolean() ||
        !desired["lock_memory"].get<bool>()) {
        return false;
    }
    if (!actual.contains("vmlck") || !actual["vmlck"].is_string()) return true;
    const std::string text = actual["vmlck"].get<std::string>();
    std::uint64_t kb = 0U;
    return !parse_u64_value(text.substr(0U, text.find(' ')), kb) || kb == 0U;
}

bool memory_mismatch(const nlohmann::json& desired, const nlohmann::json& actual) {
    if (lock_memory_matches(desired, actual)) return true;
    if (!desired.contains("limits") || !desired["limits"].is_object()) return false;
    const nlohmann::json& limits = desired["limits"];
    return rlimit_matches(limits, actual) || cgroup_memory_matches(limits, actual) ||
           cgroup_cpu_matches(limits, actual);
}

bool scheduling_mismatch(const nlohmann::json& desired, const nlohmann::json& actual,
                         const std::string& desired_cpus, const std::string& actual_cpus,
                         const nlohmann::json& app) {
    if (!desired_cpus.empty() && !actual_cpus.empty() && desired_cpus != actual_cpus) {
        return true;
    }
    if (app.contains("thread_apply_report") && app["thread_apply_report"].is_object()) {
        const nlohmann::json& report = app["thread_apply_report"];
        if (report.contains("failed") && report["failed"].is_number() &&
            report["failed"].get<long long>() != 0) {
            return true;
        }
    }
    return policy_mismatch(desired, actual) || priority_mismatch(desired, actual) ||
           memory_mismatch(desired, actual);
}
bool scheduling_row_label(const nlohmann::json& app, std::string& label) {
    const std::string name = file_text_field(app, "name");
    if (name.empty()) {
        const std::string* app_name = json_string(app, "app");
        if (app_name != nullptr) {
            return false;
        }
    }
    label = name.empty() ? file_text_field(app, "app") : name;
    return true;
}

void attach_scheduling_metadata(const nlohmann::json& app, nlohmann::json& actual) {
    if (app.contains("thread_apply_report") && app["thread_apply_report"].is_object()) {
        actual["thread_apply_report"] = app["thread_apply_report"];
    }
    if (app.contains("service_flags") && app["service_flags"].is_object()) {
        actual["service_flags"] = app["service_flags"];
    }
}

nlohmann::json scheduling_row_json(const std::string& label, nlohmann::json desired,
                                   nlohmann::json actual, bool mismatch, bool available) {
    return nlohmann::json{
        {"name", label},
        {"desired", std::move(desired)},
        {"actual", std::move(actual)},
        {"mismatch", mismatch},
        {"available", available},
        {"status", available ? (mismatch ? "mismatch" : "match") : "unavailable"},
        {"sources", nlohmann::json{{"desired", "suite.json"},
                                   {"actual", available ? "/proc" : "unavailable"}}}};
}

nlohmann::json build_scheduling_row(const std::string& proc_root, const std::string& cgroup_root,
                                    const exec::SuiteStatusSnapshot& em,
                                    const nlohmann::json& metadata, const nlohmann::json& app) {
    std::string label;
    if (!scheduling_row_label(app, label)) {
        return nlohmann::json();
    }
    const nlohmann::json desired = desired_scheduling_json(app, metadata);
    const std::uint32_t pid = resolve_app_pid(em, app, label);
    nlohmann::json actual = actual_scheduling_json(proc_root, cgroup_root, pid);
    attach_scheduling_metadata(app, actual);
    const std::string desired_cpus =
        desired.contains("cpus") ? desired["cpus"].get<std::string>() : "";
    const std::string actual_cpus =
        actual["cpus"].is_string() ? actual["cpus"].get<std::string>() : "";
    const bool mismatch = scheduling_mismatch(desired, actual, desired_cpus, actual_cpus, app);
    const bool available = !actual_cpus.empty();
    return scheduling_row_json(label, desired, actual, mismatch, available);
}
std::int64_t saturating_utc(std::uint64_t mono_ns, bool resolved, std::int64_t offset_ns) {
    if (!resolved) {
        return INT64_MIN;
    }
    if (mono_ns > static_cast<std::uint64_t>(INT64_MAX)) {
        return INT64_MAX;
    }
    return static_cast<std::int64_t>(mono_ns) + offset_ns;
}

} // namespace nexigen::observe::detail
