// nexigen::observe — live model implementation (liveness, sources, API views).
#include "nexigen/observe/live_model.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <nexigen/contracts/metric_labels.hpp>
#include <nexigen/metrics/descriptive_statistics.hpp>
#include <nexigen/observe/history.hpp>
#include <nexigen/observe/json_helpers.hpp>

namespace nexigen::observe {

namespace {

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

std::string canonical_cpu_list(std::string_view text) {
    std::vector<int> cpus;
    std::size_t pos = 0U;
    while (pos < text.size()) {
        std::size_t comma = text.find(',', pos);
        if (comma == std::string_view::npos) comma = text.size();
        std::string token(text.substr(pos, comma - pos));
        while (!token.empty() && token.front() == ' ')
            token.erase(token.begin());
        while (!token.empty() && token.back() == ' ')
            token.pop_back();
        const std::size_t dash = token.find('-');
        if (dash == std::string::npos) {
            if (!token.empty()) cpus.push_back(std::atoi(token.c_str()));
        } else {
            const int first = std::atoi(token.substr(0, dash).c_str());
            const int last = std::atoi(token.substr(dash + 1).c_str());
            for (int cpu = first; cpu <= last && cpus.size() < 4096U; ++cpu)
                cpus.push_back(cpu);
        }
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

nlohmann::json build_scheduling_row(const std::string& proc_root, const std::string& cgroup_root,
                                    const exec::SuiteStatusSnapshot& em,
                                    const nlohmann::json& metadata, const nlohmann::json& app) {
    const std::string name = file_text_field(app, "name");
    if (name.empty()) {
        const std::string* app_name = json_string(app, "app");
        if (app_name != nullptr) {
            return nlohmann::json();
        }
    }
    const std::string label = name.empty() ? file_text_field(app, "app") : name;
    const nlohmann::json desired = desired_scheduling_json(app, metadata);
    const std::uint32_t pid = resolve_app_pid(em, app, label);
    nlohmann::json actual = actual_scheduling_json(proc_root, cgroup_root, pid);
    if (app.contains("thread_apply_report") && app["thread_apply_report"].is_object()) {
        actual["thread_apply_report"] = app["thread_apply_report"];
    }
    if (app.contains("service_flags") && app["service_flags"].is_object()) {
        actual["service_flags"] = app["service_flags"];
    }
    const std::string desired_cpus =
        desired.contains("cpus") ? desired["cpus"].get<std::string>() : "";
    const std::string actual_cpus =
        actual["cpus"].is_string() ? actual["cpus"].get<std::string>() : "";
    const bool mismatch = scheduling_mismatch(desired, actual, desired_cpus, actual_cpus, app);
    return nlohmann::json{
        {"name", label},
        {"desired", desired},
        {"actual", actual},
        {"mismatch", mismatch},
        {"available", !actual_cpus.empty()},
        {"status", !actual_cpus.empty() ? (mismatch ? "mismatch" : "match") : "unavailable"},
        {"sources", nlohmann::json{{"desired", "suite.json"},
                                   {"actual", actual_cpus.empty() ? "unavailable" : "/proc"}}}};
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

} // namespace

std::uint64_t observe_mono_now_ns() noexcept {
    return now_mono_raw();
}

namespace {

void load_offline_apps(const nlohmann::json& doc, exec::SuiteStatusSnapshot& em) {
    if (!doc.is_object()) return;
    const auto apps = doc.find("apps");
    if (apps == doc.end() || !apps->is_array()) return;
    std::uint16_t count = 0U;
    for (const auto& app : *apps) {
        if (!app.is_object() || count >= exec::kMaxSuiteStatusApps) continue;
        const std::string* name = json_string(app, "name");
        if (name == nullptr) name = json_string(app, "app");
        if (name == nullptr || name->empty()) continue;
        exec::SuiteStatusApp& row = em.apps[count];
        row = exec::SuiteStatusApp{};
        row.set_app(*name);
        const std::string* instance = json_string(app, "instance");
        row.set_instance(instance == nullptr ? *name : *instance);
        const auto pid = app.find("pid");
        if (pid != app.end() && pid->is_number_unsigned()) {
            row.pid = static_cast<std::uint32_t>(pid->get<std::uint64_t>());
        }
        row.state = nexigen::contracts::AppState::Unknown;
        row.set_phase_reported(false);
        ++count;
    }
    em.app_count = count;
}

} // namespace

LiveModel::LiveModel(const ObserveConfig& config) : config_(config) {
    LiveRingConfig ring_config{};
    ring_config.sample_interval_ms = config.sample_interval_ms;
    ring_config.window_minutes = config.live_window_minutes;
    ring_config.max_series = config.max_series;
    ring_ = std::make_unique<LiveRing>(ring_config);
    series_.resize(config.max_series);
    for (std::uint32_t i = 0; i < config.max_series; ++i) {
        series_[i].id = i;
    }
    refresh(observe_mono_now_ns());
}

LiveModel::~LiveModel() = default;

void LiveModel::configure_context(std::string run_id, std::string suite_id, std::string run_dir,
                                  std::string session_path, std::string mode) {
    std::lock_guard lock(model_mutex_);
    run_id_ = std::move(run_id);
    suite_id_ = std::move(suite_id);
    run_dir_ = std::move(run_dir);
    session_path_ = std::move(session_path);
    mode_ = std::move(mode);
    load_context_files();
    if (mode_ != "live") {
        em_ = exec::SuiteStatusSnapshot{};
        em_.version = exec::kSuiteStatusVersion;
        em_.set_run_id(run_id_);
        em_.suite_state = exec::SuiteState::Unknown;
        em_present_ = false;
        em_state_ = "offline";
        const nlohmann::json doc =
            read_json_file((run_dir_.empty() ? session_path_ : run_dir_) + "/suite.json");
        load_offline_apps(doc, em_);
        if (run_id_.empty()) run_id_ = file_text_field(doc, "run_id");
        if (suite_id_.empty()) suite_id_ = file_text_field(doc, "suite_id");
        load_offline_metrics();
    }
}

namespace {

std::uint64_t offline_metric_stamp(const nlohmann::json& item) {
    for (const char* key : {"mono_ns", "t_mono_ns", "commit_mono_ns"}) {
        const auto it = item.find(key);
        if (it != item.end() && it->is_number_unsigned()) return it->get<std::uint64_t>();
        if (it != item.end() && it->is_number_integer() && it->get<std::int64_t>() >= 0) {
            return static_cast<std::uint64_t>(it->get<std::int64_t>());
        }
    }
    return 0U;
}

nlohmann::json offline_metric_labels(const nlohmann::json& item) {
    const auto labels = item.find("labels");
    if (labels == item.end()) return nlohmann::json::array();
    if (labels->is_array()) return *labels;
    nlohmann::json out = nlohmann::json::array();
    if (labels->is_object()) {
        for (const auto& [key, value] : labels->items()) {
            out.push_back(nlohmann::json{
                {"key", key},
                {"value", value.is_string() ? value.get<std::string>() : value.dump()}});
        }
    }
    return out;
}

double offline_metric_value(const nlohmann::json& item) {
    const auto value = item.find("value");
    if (value != item.end() && value->is_number()) return value->get<double>();
    const auto last = item.find("last_value");
    if (last != item.end() && last->is_number()) return last->get<double>();
    return 0.0;
}

bool offline_metric_has_stats(const nlohmann::json& item) {
    for (const char* key : {"min", "max", "stddev", "count"}) {
        const auto it = item.find(key);
        if (it == item.end() || !it->is_number()) return false;
    }
    return true;
}

} // namespace

void LiveModel::load_offline_metrics() {
    for (const std::string& base : {run_dir_, session_path_}) {
        if (base.empty()) continue;
        for (const nlohmann::json& wrapper : read_artifact_records(base, "metricsd", 200U)) {
            if (wrapper.is_object() && wrapper.contains("record") &&
                wrapper["record"].is_object()) {
                ingest_offline_metric_record(wrapper["record"]);
            } else if (wrapper.is_object()) {
                ingest_offline_metric_record(wrapper);
            }
        }
    }
}

void LiveModel::ingest_offline_metric_record(const nlohmann::json& item) {
    if (!item.is_object()) return;
    const std::string* metric = json_string(item, "metric");
    if (metric == nullptr) metric = json_string(item, "name");
    if (metric == nullptr || metric->empty()) return;
    const std::string* app_id = json_string(item, "app_id");
    if (app_id == nullptr) app_id = json_string(item, "app");
    const std::string app = app_id == nullptr ? std::string{} : *app_id;
    const nlohmann::json labels = offline_metric_labels(item);
    const std::string labels_text = labels.dump();
    const std::int32_t admitted =
        ensure_offline_metric_view(item, *metric, app, labels, labels_text);
    if (admitted >= 0) {
        append_offline_metric_sample(static_cast<std::uint32_t>(admitted), item);
    }
}

std::int32_t LiveModel::ensure_offline_metric_view(const nlohmann::json& item,
                                                   const std::string& metric,
                                                   const std::string& app,
                                                   const nlohmann::json& labels,
                                                   const std::string& labels_text) {
    const std::string key = "metricsd/" + metric + "/" + app + "/" + labels_text;
    const auto found = series_index_.find(key);
    if (found != series_index_.end()) return static_cast<std::int32_t>(found->second);
    const std::int32_t admitted = ring_->admit_series(key, labels_text);
    if (admitted < 0) {
        ++series_overflow_count_;
        return -1;
    }
    series_index_[key] = static_cast<std::uint32_t>(admitted);
    LiveSeriesView& view = series_[static_cast<std::size_t>(admitted)];
    view.key = key;
    view.metric = metric;
    const std::string* meter = json_string(item, "meter");
    view.meter = meter == nullptr ? "metricsd" : *meter;
    const std::string* unit = json_string(item, "unit");
    view.unit = unit == nullptr ? "" : *unit;
    const std::string* kind = json_string(item, "kind");
    view.kind = kind == nullptr ? "offline" : *kind;
    view.app_id = app;
    view.labels_text = labels_text;
    view.labels = labels;
    return admitted;
}

void LiveModel::append_offline_metric_sample(std::uint32_t id, const nlohmann::json& item) {
    if (id >= series_.size()) return;
    LiveSeriesView& view = series_[id];
    LiveSample sample{};
    const std::uint64_t stamp = offline_metric_stamp(item);
    sample.t_mono_ns = static_cast<std::int64_t>(stamp);
    sample.t_utc_ns = utc_from_mono(stamp);
    sample.value = offline_metric_value(item);
    if (offline_metric_has_stats(item)) {
        sample.has_stats = true;
        sample.min_value = item["min"].get<double>();
        sample.max_value = item["max"].get<double>();
        sample.stddev = item["stddev"].get<double>();
        sample.count = item["count"].get<std::uint64_t>();
        view.has_statistics = true;
        view.min_value = sample.min_value;
        view.max_value = sample.max_value;
        view.stddev = sample.stddev;
        view.count = sample.count;
    }
    ring_->append_point(id, sample);
    view.last_value = sample.value;
    view.last_update_mono_ns = stamp;
    view.last_update_utc_ns = sample.t_utc_ns;
    view.state = "offline";
}

void LiveModel::load_context_files() {
    std::uint64_t publish_ms = 0U;
    for (const std::string& base : {run_dir_, session_path_}) {
        if (base.empty()) {
            continue;
        }
        const nlohmann::json doc = read_json_file(base + "/suite.json");
        if (run_id_.empty()) {
            run_id_ = file_text_field(doc, "run_id");
        }
        if (suite_id_.empty()) {
            suite_id_ = file_text_field(doc, "suite_id");
        }
        const auto bridge = doc.find("metrics_bridge");
        if (bridge != doc.end() && bridge->is_object()) {
            const auto interval = bridge->find("publish_interval_ms");
            if (interval != bridge->end() && interval->is_number_unsigned()) {
                publish_ms = std::max(publish_ms, interval->get<std::uint64_t>());
            }
        }
    }
    if (publish_ms == 0U) {
        bridge_ttl_ns_ = 15000000000ULL;
    } else {
        const std::uint64_t derived = std::uint64_t{3} * publish_ms * std::uint64_t{1000000};
        bridge_ttl_ns_ = std::max(derived, std::uint64_t{5000000000});
    }
}

void LiveModel::set_time_base_info(const TimeBaseInfo& info) noexcept {
    std::lock_guard lock(model_mutex_);
    time_base_ = info;
}

double LiveModel::time_base_offset_ns() const noexcept {
    if (time_base_.resolved && time_base_.utc_offset_ns.has_value()) {
        return static_cast<double>(*time_base_.utc_offset_ns);
    }
    return 0.0;
}

std::int64_t LiveModel::utc_from_mono(std::uint64_t mono_ns) const noexcept {
    std::lock_guard lock(model_mutex_);
    return saturating_utc(mono_ns, time_base_.resolved,
                          time_base_.utc_offset_ns.has_value() ? *time_base_.utc_offset_ns : 0);
}

void LiveModel::ingest_em(const exec::SuiteStatusSnapshot& snapshot, std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    em_ = snapshot;
    em_present_ = true;
    em_state_ = std::string(exec::to_string(snapshot.suite_state));
    em_last_mono_ = snapshot.mono_ns != 0U ? snapshot.mono_ns : now_mono_ns;
    if (run_id_.empty()) {
        run_id_ = std::string(snapshot.run_id_text());
    }
}

void LiveModel::ingest_phm(const phm::PhmStatusSnapshot& snapshot, std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    phm_ = snapshot;
    phm_present_ = true;
    phm_state_ = "ok";
    phm_last_mono_ = snapshot.mono_ns != 0U ? snapshot.mono_ns : now_mono_ns;
}

void LiveModel::ingest_sm(const contracts::SmStatusSnapshot& snapshot, std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    sm_ = snapshot;
    sm_present_ = true;
    sm_state_ = "ok";
    sm_last_mono_ = snapshot.mono_ns != 0U ? snapshot.mono_ns : now_mono_ns;
}

void LiveModel::ingest_recorder(const recorder::RecorderStatus& status, std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    recorder_ = status;
    recorder_present_ = true;
    recorder_state_ = std::string(recorder::to_string(status.state));
    recorder_last_mono_ = now_mono_ns;
}

void LiveModel::ingest_time_base(const chrono::TimeBaseBlock* block, bool available,
                                 std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    time_base_available_ = available && block != nullptr;
    time_base_last_mono_ = now_mono_ns;
    if (!time_base_available_) {
        time_base_.resolved = false;
        time_base_.utc_offset_ns.reset();
        time_base_.status = "unavailable";
        time_base_.sync_mode = "standalone";
        time_base_.generation = 0U;
        return;
    }
    bool fresh = block->status == chrono::TimeBaseStatus::Ready;
    if (fresh && block->heartbeat_ns != 0U && now_mono_ns > block->heartbeat_ns &&
        now_mono_ns - block->heartbeat_ns > 3000000000ULL) {
        fresh = false;
    }
    time_base_.resolved = fresh;
    time_base_.utc_offset_ns =
        fresh ? std::optional<std::int64_t>(block->utc_offset_ns) : std::nullopt;
    time_base_.status = std::string(chrono::to_string(block->status));
    time_base_.sync_mode = std::string(chrono::to_string(block->sync_mode));
    time_base_.generation = block->generation;
}

void LiveModel::ingest_host(const HostSnapshot& snapshot, std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    host_ = snapshot;
    host_present_ = true;
    host_last_mono_ = now_mono_ns;
}

std::int32_t LiveModel::ensure_series(const metrics::MetricFrame& frame, const std::string& key,
                                      const std::string& app_id) {
    const auto found = series_index_.find(key);
    if (found != series_index_.end()) {
        return static_cast<std::int32_t>(found->second);
    }
    const std::string labels_text = frame.record.identity.labels.to_string();
    const std::int32_t admitted = ring_->admit_series(key, labels_text);
    if (admitted < 0) {
        ++series_overflow_count_;
        return -1;
    }
    series_index_[key] = static_cast<std::uint32_t>(admitted);
    LiveSeriesView& view = series_[static_cast<std::size_t>(admitted)];
    view.key = key;
    view.meter = std::string(metrics::detail::view_name(frame.record.identity.meter_name));
    view.metric = std::string(metrics::detail::view_name(frame.record.identity.metric_name));
    view.unit = std::string(metrics::detail::view_name(frame.record.identity.unit));
    view.app_id = app_id;
    view.kind = std::string(metrics::to_string(frame.record.kind));
    view.labels_text = labels_text;
    view.labels = labels_to_json(frame.record.identity.labels);
    return admitted;
}

void LiveModel::apply_metric_state(LiveSeriesView& view, const metrics::MetricRecord& record,
                                   std::uint64_t stamp) {
    const std::string state(record.state_value().value);
    if (view.metric.find("lifecycle") != std::string::npos) {
        probe_lifecycle_ = state;
        probe_last_mono_ = stamp;
    }
    if (view.metric.find("source.state") != std::string::npos) {
        probe_source_state_ = state;
        probe_last_mono_ = stamp;
    }
    view.last_value = 0.0;
    view.state = "fresh";
}

void LiveModel::apply_metric_gap(std::uint32_t id, LiveSeriesView& view,
                                 const metrics::MetricRecord& record, std::uint64_t stamp) {
    if (record.validity == metrics::MetricValidity::Unavailable) {
        ring_->append_gap(id, GapReason::MetricSourceUnavailable, static_cast<std::int64_t>(stamp),
                          static_cast<std::int64_t>(stamp));
        view.state = "unavailable";
        return;
    }
    const std::int64_t start = record.gap_start_ns != 0U
                                   ? static_cast<std::int64_t>(record.gap_start_ns)
                                   : static_cast<std::int64_t>(stamp);
    const std::int64_t end = record.gap_end_ns != 0U ? static_cast<std::int64_t>(record.gap_end_ns)
                                                     : static_cast<std::int64_t>(stamp);
    ring_->append_gap(id, map_metric_gap(record.gap_reason), start, end);
    view.state = "gap";
}

void LiveModel::apply_metric_sample(std::uint32_t id, LiveSeriesView& view,
                                    const metrics::MetricRecord& record, std::uint64_t stamp) {
    LiveSample sample{};
    sample.t_mono_ns = static_cast<std::int64_t>(stamp);
    sample.t_utc_ns = utc_from_mono(stamp);
    if (record.kind == metrics::MetricKind::DescriptiveStatistics) {
        const metrics::StatisticsSnapshot& stats = record.statistics_value();
        sample.value = stats.last_value;
        sample.has_stats = true;
        sample.min_value = stats.min;
        sample.max_value = stats.max;
        sample.stddev = stats.stddev;
        sample.count = stats.count;
        view.last_value = stats.last_value;
        view.has_statistics = true;
        view.min_value = stats.min;
        view.max_value = stats.max;
        view.mean = stats.mean;
        view.stddev = stats.stddev;
        view.count = stats.count;
    } else {
        const metrics::ScalarValue& scalar = record.scalar_value();
        const bool counter = record.kind == metrics::MetricKind::Counter ||
                             record.kind == metrics::MetricKind::ObservableCounter;
        if (counter) {
            sample.value =
                scalar.is_double ? scalar.gauge_double : static_cast<double>(scalar.counter);
        } else {
            sample.value =
                scalar.is_double ? scalar.gauge_double : static_cast<double>(scalar.gauge_int);
        }
        view.last_value = sample.value;
    }
    ring_->append_point(id, sample);
    view.state = "fresh";
    record_checkpoint_rejections(view, sample.value);
}

void LiveModel::record_checkpoint_rejections(const LiveSeriesView& view, double value) {
    if (view.metric.find("checkpoint_rejections_total") == std::string::npos) return;
    const std::uint64_t count = value >= 0.0 ? static_cast<std::uint64_t>(value) : 0U;
    bool process_scoped = false;
    if (view.labels.is_array()) {
        for (const auto& label : view.labels) {
            if (!label.is_object()) continue;
            const std::string* key = json_string(label, "key");
            const std::string* name = json_string(label, "value");
            if (key == nullptr || name == nullptr) continue;
            if (*key == "process" || *key == "app" || *key == "app_name" || *key == "app_id" ||
                *key == "name") {
                phm_process_checkpoint_rejections_[*name] = count;
                process_scoped = true;
            }
        }
    }
    if (!process_scoped) phm_checkpoint_rejections_total_ = count;
}

void LiveModel::ingest_metric_frame(const metrics::MetricFrame& frame, std::uint64_t now_mono_ns) {
    const std::uint64_t stamp =
        frame.timestamp_ns > 0 ? static_cast<std::uint64_t>(frame.timestamp_ns) : now_mono_ns;
    metrics_present_ = true;
    metrics_last_mono_ = stamp;
    const std::string app_id(frame.app_id_text());
    if (app_id == "BRIDGE" || app_id == "bridge") {
        bridge_present_ = true;
        bridge_last_mono_ = stamp;
    }
    const std::string key = metric_key(frame);
    const std::int32_t admitted = ensure_series(frame, key, app_id);
    if (admitted < 0) {
        return;
    }
    const std::uint32_t id = static_cast<std::uint32_t>(admitted);
    LiveSeriesView& view = series_[id];
    view.last_update_mono_ns = stamp;
    view.last_update_utc_ns = utc_from_mono(stamp);
    const metrics::MetricRecord& record = frame.record;
    if (record.kind == metrics::MetricKind::State) {
        apply_metric_state(view, record, stamp);
        return;
    }
    if (record.validity != metrics::MetricValidity::Valid) {
        apply_metric_gap(id, view, record, stamp);
        return;
    }
    apply_metric_sample(id, view, record, stamp);
}

void LiveModel::mark_source_unavailable(std::string_view source_id, std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    if (source_id == "EM") {
        em_state_ = "unavailable";
    } else if (source_id == "PHM") {
        phm_state_ = "unavailable";
    } else if (source_id == "SM") {
        sm_state_ = "unavailable";
    } else if (source_id == "Recorder") {
        recorder_state_ = "unavailable";
    } else if (source_id == "TimeBase") {
        time_base_available_ = false;
        time_base_.resolved = false;
        time_base_.utc_offset_ns.reset();
        time_base_.status = "unavailable";
    }
    static_cast<void>(now_mono_ns);
}

bool LiveModel::proc_has_identity(const std::string& proc_root, std::uint32_t pid,
                                  std::uint64_t start_ticks) noexcept {
    if (pid == 0U) {
        return false;
    }
    std::string text;
    if (!read_small(proc_root + "/" + std::to_string(pid) + "/stat", text)) {
        return false;
    }
    const std::size_t close = text.rfind(')');
    if (close == std::string::npos) {
        return false;
    }
    std::istringstream stream(text.substr(close + 1U));
    std::vector<std::string> fields;
    std::string token;
    while (stream >> token) {
        fields.push_back(token);
    }
    if (fields.size() <= 19U) {
        return false;
    }
    const std::uint64_t actual = std::strtoull(fields[19].c_str(), nullptr, 10);
    return start_ticks == 0U || actual == start_ticks;
}

std::string LiveModel::source_state(bool present, bool fresh) const noexcept {
    if (!present) {
        return "unavailable";
    }
    return fresh ? "fresh" : "stale";
}

const phm::PhmProcessStatus*
LiveModel::find_phm_process(const exec::SuiteStatusApp& app) const noexcept {
    if (!phm_present_) {
        return nullptr;
    }
    const std::uint16_t processes = std::min<std::uint16_t>(phm_.process_count, 256U);
    for (std::uint16_t p = 0; p < processes; ++p) {
        if (phm_.processes[p].name_text() == app.app_text() ||
            phm_.processes[p].name_text() == app.instance_text()) {
            return &phm_.processes[p];
        }
    }
    return nullptr;
}

void add_presence_degradation(std::vector<ObserveDegradation>& out, bool present, bool fresh,
                              ObserveDegradation unavailable, ObserveDegradation stale) {
    if (!present) {
        out.push_back(unavailable);
    } else if (!fresh) {
        out.push_back(stale);
    }
}

void LiveModel::recompute_degradations(std::uint64_t now_mono_ns, bool em_fresh, bool phm_fresh,
                                       bool sm_fresh, bool recorder_fresh) {
    degradations_.clear();
    if (mode_ != "live") {
        return;
    }
    add_presence_degradation(degradations_, em_present_, em_fresh,
                             ObserveDegradation::EmUnavailable, ObserveDegradation::EmStale);
    if (!phm_present_ || !phm_fresh) {
        degradations_.push_back(ObserveDegradation::PhmUnavailable);
    }
    add_presence_degradation(degradations_, sm_present_, sm_fresh,
                             ObserveDegradation::SmUnavailable, ObserveDegradation::SmStale);
    if (!recorder_present_ || !recorder_fresh) {
        degradations_.push_back(ObserveDegradation::RecorderUnavailable);
    }
    if (!time_base_.resolved) {
        degradations_.push_back(ObserveDegradation::TimeBaseLost);
        degradations_.push_back(ObserveDegradation::UtcUnresolved);
    }
    const bool probe_fresh = probe_last_mono_ != 0U && now_mono_ns >= probe_last_mono_ &&
                             now_mono_ns - probe_last_mono_ <= bridge_ttl_ns_;
    if (!probe_fresh || probe_lifecycle_ == "unavailable" || probe_lifecycle_ == "absent") {
        degradations_.push_back(ObserveDegradation::ProbeUnavailable);
    }
}

std::uint64_t LiveModel::checkpoint_rejections_for(const std::string& subject,
                                                   bool claim_verified) const {
    const auto rejected = phm_process_checkpoint_rejections_.find(subject);
    if (rejected != phm_process_checkpoint_rejections_.end()) return rejected->second;
    return claim_verified ? 0U : phm_checkpoint_rejections_total_;
}

LivenessAssessment LiveModel::build_app_assessment(const exec::SuiteStatusApp& app, bool em_fresh,
                                                   bool phm_fresh,
                                                   std::uint64_t now_mono_ns) const {
    LivenessAssessment a{};
    a.subject = std::string(app.app_text());
    const bool offline = mode_ != "live";
    a.em_present = offline ? false : em_present_;
    a.em_fresh = offline ? false : em_fresh;
    a.em_state = offline ? "offline" : std::string(contracts::to_string(app.state));
    a.em_terminal = !offline && (app.state == contracts::AppState::Exited ||
                                 app.state == contracts::AppState::Stopped ||
                                 app.state == contracts::AppState::Failed);
    a.pid = app.pid;
    a.start_ticks = app.start_ticks;
    a.proc_readable = offline ? false : ::access(proc_root_.c_str(), R_OK) == 0;
    a.proc_present = offline ? false : proc_has_identity(proc_root_, app.pid, app.start_ticks);
    a.application_phase =
        !offline && app.phase_reported() ? std::string(contracts::to_string(app.phase)) : "unknown";
    a.phm_present = phm_present_;
    a.phm_fresh = phm_fresh;
    a.phm_state = !phm_present_ ? "unavailable" : (phm_fresh ? "ok" : "stale");
    a.supervision = "not_supervised";
    a.health = "unavailable";
    const phm::PhmProcessStatus* process = find_phm_process(app);
    if (process != nullptr && phm_fresh) {
        a.phm_supervised = true;
        a.supervision = std::string(phm::to_string(process->supervision));
        a.health = std::string(phm::to_string(process->health));
        a.health_reported = process->health_reported != 0U;
        a.claim_required = process->claim_required != 0U;
        a.claim_verified = process->claim_verified != 0U;
        a.checkpoint_rejections_total = checkpoint_rejections_for(a.subject, a.claim_verified);
        a.has_checkpoint = process->has_checkpoint != 0U;
        a.suspended = process->suspended != 0U;
        a.checkpoints_accepted_total = process->checkpoints_accepted_total;
        a.last_checkpoint_id = process->last_checkpoint_id;
        a.last_checkpoint_mono_ns = process->last_checkpoint_mono_ns;
        a.phm_state = "supervised";
    }
    a.degradations = degradations_;
    return derive_liveness(std::move(a), now_mono_ns);
}

void LiveModel::append_daemon_assessment(std::string subject, bool present, bool fresh,
                                         std::string state_text, std::uint32_t pid,
                                         std::uint64_t ticks, std::uint64_t now_mono_ns) {
    LivenessAssessment d{};
    d.subject = std::move(subject);
    d.em_state = std::move(state_text);
    d.em_present = present;
    d.em_fresh = fresh;
    d.pid = pid;
    d.start_ticks = ticks;
    d.proc_readable = true;
    d.proc_present = pid != 0U ? proc_has_identity(proc_root_, pid, ticks) : (present && fresh);
    d.phm_state = phm_present_ ? (phm_last_fresh_ ? "ok" : "stale") : "unavailable";
    d.degradations = degradations_;
    d.application_phase = "unknown";
    daemons_.push_back(derive_liveness(std::move(d), now_mono_ns));
}

void LiveModel::append_recorder_assessment(bool recorder_fresh) {
    LivenessAssessment d{};
    d.subject = "recd";
    d.em_state = recorder_state_;
    d.em_present = recorder_present_;
    d.em_fresh = recorder_fresh;
    d.em_terminal = recorder_present_ && recorder_.state == recorder::RecorderState::Stopped;
    d.proc_readable = false;
    d.proc_present = recorder_fresh;
    d.phm_state = "not_supervised";
    d.supervision = "not_supervised";
    d.health = "unavailable";
    d.degradations = degradations_;
    d.state = recorder_fresh && recorder_.state == recorder::RecorderState::Recording
                  ? LivenessState::Alive
                  : (recorder_present_ ? LivenessState::Stale : LivenessState::Absent);
    d.derived_reason = recorder_present_ ? (recorder_fresh ? "status fresh" : "status stale")
                                         : "optional recorder absent";
    daemons_.push_back(std::move(d));
}

void LiveModel::recompute_apps(std::uint64_t now_mono_ns) {
    assessments_.clear();
    daemons_.clear();
    const auto fresh_within = [&](bool present, std::uint64_t last, std::uint64_t ttl) {
        return present && now_mono_ns >= last && now_mono_ns - last <= ttl;
    };
    const bool em_fresh = fresh_within(em_present_, em_last_mono_, 3000000000ULL);
    const bool phm_fresh = fresh_within(phm_present_, phm_last_mono_, 3000000000ULL);
    const bool sm_fresh = fresh_within(sm_present_, sm_last_mono_, 3000000000ULL);
    const bool recorder_fresh = fresh_within(recorder_present_, recorder_last_mono_, 2000000000ULL);
    phm_last_fresh_ = phm_fresh;
    sm_fresh_ = sm_fresh;
    recompute_degradations(now_mono_ns, em_fresh, phm_fresh, sm_fresh, recorder_fresh);
    const std::uint32_t count = std::min<std::uint32_t>(em_.app_count, 256U);
    for (std::uint32_t i = 0; i < count; ++i) {
        assessments_.push_back(build_app_assessment(em_.apps[i], em_fresh, phm_fresh, now_mono_ns));
    }
    append_daemon_assessment("em", em_present_, em_fresh, em_state_, em_.pid, em_.start_ticks,
                             now_mono_ns);
    append_daemon_assessment("phmd", phm_present_, phm_fresh, phm_state_, 0U, 0U, now_mono_ns);
    append_daemon_assessment("sm", sm_present_, sm_fresh, sm_state_, 0U, 0U, now_mono_ns);
    append_daemon_assessment("chronod", time_base_available_, time_base_.resolved,
                             time_base_.status, 0U, 0U, now_mono_ns);
    append_recorder_assessment(recorder_fresh);
}

SourceSummary LiveModel::build_source_summary(std::string id, bool present, bool fresh,
                                              std::uint64_t last, std::uint64_t ttl,
                                              std::string degradation, std::uint64_t now_mono_ns,
                                              bool host_any) const {
    SourceSummary s{};
    s.id = std::move(id);
    if (mode_ != "live" && s.id != "HostL1") {
        s.state = "offline";
        s.fresh = false;
        s.last_update_utc_ns = INT64_MIN;
        s.ttl_ns = ttl;
        s.degradation = "offline";
        return s;
    }
    if (mode_ != "live" && s.id == "HostL1" && !host_any) {
        s.state = "unavailable";
        s.fresh = false;
        s.ttl_ns = ttl;
        s.degradation = "offline";
        return s;
    }
    s.state = source_state(present, fresh);
    s.fresh = present && fresh;
    s.last_update_mono_ns = present ? last : 0U;
    s.last_update_utc_ns = present ? utc_from_mono(last) : INT64_MIN;
    s.age_ns = present && now_mono_ns >= last ? now_mono_ns - last : 0U;
    s.ttl_ns = ttl;
    s.degradation = present && fresh ? "" : std::move(degradation);
    return s;
}

SourceSummary LiveModel::build_host_summary(bool host_fresh, bool host_any, bool host_all,
                                            std::uint64_t now_mono_ns) const {
    SourceSummary host_summary{};
    host_summary.id = "HostL1";
    const bool host_ok = host_any && host_fresh;
    if (!host_any) {
        host_summary.state = "unavailable";
    } else if (!host_ok) {
        host_summary.state = "stale";
    } else {
        host_summary.state = host_all ? "fresh" : "degraded";
    }
    host_summary.fresh = host_ok && host_all;
    host_summary.last_update_mono_ns = host_present_ ? host_last_mono_ : 0U;
    host_summary.last_update_utc_ns = host_present_ ? utc_from_mono(host_last_mono_) : INT64_MIN;
    host_summary.age_ns =
        host_present_ && now_mono_ns >= host_last_mono_ ? now_mono_ns - host_last_mono_ : 0U;
    host_summary.ttl_ns = 3000000000ULL;
    if (!host_any) {
        host_summary.degradation = "HostUnavailable";
    }
    return host_summary;
}

void LiveModel::recompute_sources(std::uint64_t now_mono_ns) {
    sources_.clear();
    const auto fresh_within = [&](bool present, std::uint64_t last, std::uint64_t ttl) {
        return present && now_mono_ns >= last && now_mono_ns - last <= ttl;
    };
    const bool em_fresh = fresh_within(em_present_, em_last_mono_, 3000000000ULL);
    const bool phm_fresh = fresh_within(phm_present_, phm_last_mono_, 3000000000ULL);
    const bool sm_fresh = fresh_within(sm_present_, sm_last_mono_, 3000000000ULL);
    const bool recorder_fresh = fresh_within(recorder_present_, recorder_last_mono_, 2000000000ULL);
    const bool metrics_fresh = fresh_within(metrics_present_, metrics_last_mono_, bridge_ttl_ns_);
    const bool bridge_fresh = fresh_within(bridge_present_, bridge_last_mono_, bridge_ttl_ns_);
    const bool probe_fresh = probe_last_mono_ != 0U && now_mono_ns >= probe_last_mono_ &&
                             now_mono_ns - probe_last_mono_ <= bridge_ttl_ns_;
    const bool host_any = !host_.sources.empty();
    const bool host_all =
        host_any && std::all_of(host_.sources.begin(), host_.sources.end(),
                                [](const HostSourceStatus& s) { return s.available; });
    const bool host_fresh = fresh_within(host_present_, host_last_mono_, 3000000000ULL);
    sources_.push_back(build_source_summary("EM", em_present_, em_fresh, em_last_mono_,
                                            3000000000ULL, "EmUnavailable", now_mono_ns, host_any));
    sources_.push_back(build_source_summary("PHM", phm_present_, phm_fresh, phm_last_mono_,
                                            3000000000ULL, "PhmUnavailable", now_mono_ns,
                                            host_any));
    sources_.push_back(build_source_summary("SM", sm_present_, sm_fresh, sm_last_mono_,
                                            3000000000ULL, "SmUnavailable", now_mono_ns, host_any));
    sources_.push_back(build_source_summary("Recorder", recorder_present_, recorder_fresh,
                                            recorder_last_mono_, 2000000000ULL,
                                            "RecorderUnavailable", now_mono_ns, host_any));
    sources_.push_back(build_source_summary("Metrics", metrics_present_, metrics_fresh,
                                            metrics_last_mono_, bridge_ttl_ns_,
                                            "MetricsUnavailable", now_mono_ns, host_any));
    sources_.push_back(build_source_summary("TimeBase", time_base_available_, time_base_.resolved,
                                            time_base_last_mono_, 3000000000ULL, "TimeBaseLost",
                                            now_mono_ns, host_any));
    sources_.push_back(build_host_summary(host_fresh, host_any, host_all, now_mono_ns));
    sources_.push_back(build_source_summary("Bridge", bridge_present_, bridge_fresh,
                                            bridge_last_mono_, bridge_ttl_ns_, "ProbeUnavailable",
                                            now_mono_ns, host_any));
    const bool probe_ok =
        probe_fresh && probe_lifecycle_ != "unavailable" && probe_lifecycle_ != "absent";
    sources_.push_back(build_source_summary("Probe", probe_last_mono_ != 0U, probe_ok,
                                            probe_last_mono_, bridge_ttl_ns_, "ProbeUnavailable",
                                            now_mono_ns, host_any));
}

void LiveModel::refresh(std::uint64_t now_mono_ns) {
    std::lock_guard lock(model_mutex_);
    recompute_apps(now_mono_ns);
    recompute_sources(now_mono_ns);
    for (LiveSeriesView& view : series_) {
        if (view.key.empty()) {
            continue;
        }
        if (view.last_update_mono_ns != 0U && now_mono_ns >= view.last_update_mono_ns &&
            now_mono_ns - view.last_update_mono_ns > bridge_ttl_ns_) {
            if (view.state == "fresh") {
                view.state = "stale";
            }
        }
    }
}

nlohmann::json LiveModel::sources_json() const {
    nlohmann::json array = nlohmann::json::array();
    for (const SourceSummary& source : sources_) {
        array.push_back(source);
    }
    return array;
}

nlohmann::json LiveModel::sm_groups_json() const {
    std::lock_guard lock(model_mutex_);
    nlohmann::json groups = nlohmann::json::array();
    const std::uint16_t count = std::min<std::uint16_t>(sm_.group_count, 256U);
    if (sm_present_) {
        for (std::uint16_t i = 0; i < count; ++i) {
            const contracts::SmGroupStatus& group = sm_.groups[i];
            groups.push_back(nlohmann::json{{"name", std::string(group.name_text())},
                                            {"state", std::string(group.state_text())},
                                            {"last_change_mono_ns", group.last_change_mono_ns},
                                            {"stale", !sm_fresh_}});
        }
    }
    return nlohmann::json{{"state", !sm_present_ ? "unavailable" : (sm_fresh_ ? "fresh" : "stale")},
                          {"fresh", sm_fresh_},
                          {"stale", sm_present_ && !sm_fresh_},
                          {"groups", groups}};
}

nlohmann::json LiveModel::overview_json() const {
    std::lock_guard lock(model_mutex_);
    nlohmann::json suites = nlohmann::json::array();
    for (std::uint32_t i = 0; i < std::min<std::uint32_t>(em_.app_count, 256U); ++i) {
        suites.push_back(nlohmann::json::object());
    }
    nlohmann::json apps = nlohmann::json::array();
    for (const LivenessAssessment& a : assessments_) {
        nlohmann::json item = nlohmann::json::object();
        to_json(item, a);
        apps.push_back(std::move(item));
    }
    nlohmann::json degradations = nlohmann::json::array();
    for (const ObserveDegradation d : degradations_) {
        degradations.push_back(to_string(d));
    }
    nlohmann::json recorder_causes = nlohmann::json::array();
    if (recorder_present_ && recorder_.state != recorder::RecorderState::Recording) {
        recorder_causes.push_back("state=" + recorder_state_);
    }
    if (recorder_present_ && recorder_.io_errors > 0U) recorder_causes.push_back("io_errors");
    if (recorder_present_ && recorder_.gaps_written > 0U) recorder_causes.push_back("gaps_written");
    return nlohmann::json{{"mode", mode_},
                          {"run_id", run_id_},
                          {"suite_id", suite_id_},
                          {"sources", sources_json()},
                          {"degradations", degradations},
                          {"apps", apps},
                          {"suite_state", em_state_},
                          {"phm_state", phm_state_},
                          {"sm_state", sm_state_},
                          {"recorder_state", recorder_state_},
                          {"recorder_causes", recorder_causes},
                          {"sm", sm_groups_json()},
                          {"utc_resolved", time_base_.resolved},
                          {"app_count", std::min<std::uint32_t>(em_.app_count, 256U)},
                          {"series_count", ring_->series_count()},
                          {"series_overflow", series_overflow_count_},
                          {"host_warnings", host_.warnings.size()},
                          {"suites", std::move(suites)}};
}

nlohmann::json LiveModel::health_json() const {
    std::lock_guard lock(model_mutex_);
    bool degraded = false;
    nlohmann::json checks = nlohmann::json::object();
    for (const SourceSummary& source : sources_) {
        checks[source.id] = source.state;
        if (!source.fresh && source.id != "Bridge" && source.id != "Probe") {
            degraded = true;
        }
    }
    return nlohmann::json{{"status", degraded ? "degraded" : "healthy"},
                          {"ready", ready_.load(std::memory_order_acquire)},
                          {"mode", mode_},
                          {"checks", std::move(checks)}};
}

nlohmann::json LiveModel::host_json() const {
    std::lock_guard lock(model_mutex_);
    return nlohmann::json(host_);
}

nlohmann::json LiveModel::suites_json() const {
    std::lock_guard lock(model_mutex_);
    nlohmann::json suites = nlohmann::json::array();
    if (!suite_id_.empty() || !run_id_.empty()) {
        suites.push_back(nlohmann::json{{"id", suite_id_.empty() ? run_id_ : suite_id_},
                                        {"run_id", run_id_},
                                        {"suite_state", em_state_},
                                        {"app_count", std::min<std::uint32_t>(em_.app_count, 256U)},
                                        {"module", "exec"}});
    }
    return nlohmann::json{{"suites", suites}, {"count", suites.size()}};
}

nlohmann::json LiveModel::suite_json(std::string_view id) const {
    std::lock_guard lock(model_mutex_);
    const std::string expected = suite_id_.empty() ? run_id_ : suite_id_;
    if (id != expected && id != run_id_) {
        return nlohmann::json::object();
    }
    nlohmann::json apps = nlohmann::json::array();
    for (std::uint32_t i = 0; i < std::min<std::uint32_t>(em_.app_count, 256U); ++i) {
        const exec::SuiteStatusApp& app = em_.apps[i];
        apps.push_back(nlohmann::json{{"name", std::string(app.app_text())},
                                      {"instance", std::string(app.instance_text())},
                                      {"pid", app.pid},
                                      {"attempt", app.attempt},
                                      {"phase", app.phase_reported()
                                                    ? std::string(contracts::to_string(app.phase))
                                                    : "unknown"},
                                      {"state", std::string(contracts::to_string(app.state))}});
    }
    return nlohmann::json{
        {"id", expected}, {"run_id", run_id_}, {"suite_state", em_state_}, {"apps", apps}};
}

nlohmann::json app_log_event_section(std::string_view app, std::string_view section,
                                     const std::string& base, const nlohmann::json& durable) {
    nlohmann::json filtered = nlohmann::json::array();
    for (const auto& record : durable.value("records", nlohmann::json::array())) {
        const std::string text = record.dump();
        if (app.empty() || text.find(std::string(app)) != std::string::npos) {
            filtered.push_back(record);
        }
    }
    if (section == "logs") return nlohmann::json{{"records", filtered}, {"source", base}};
    nlohmann::json events = nlohmann::json::array();
    for (const auto& record : filtered) {
        const std::string text = record.dump();
        if (text.find("event") != std::string::npos || text.find("state") != std::string::npos) {
            events.push_back(record);
        }
    }
    return nlohmann::json{{"events", events}, {"source", base}};
}

nlohmann::json LiveModel::app_section_json(std::string_view app, std::string_view section,
                                           const exec::SuiteStatusApp& row) const {
    if (section == "resources") {
        return nlohmann::json{{"pid", row.pid},
                              {"attempt", row.attempt},
                              {"restarts_used", row.restarts_used},
                              {"resources", nlohmann::json::object()}};
    }
    if (section == "metrics") {
        nlohmann::json metrics = nlohmann::json::array();
        for (const LiveSeriesView& view : series_) {
            if (!view.key.empty() &&
                (view.app_id == app || view.meter.find(app) != std::string::npos)) {
                TimeSeries time_series = ring_->read_series(view.id);
                metrics.push_back(nlohmann::json{{"key", view.key},
                                                 {"metric", view.metric},
                                                 {"meter", view.meter},
                                                 {"unit", view.unit},
                                                 {"state", view.state},
                                                 {"labels", view.labels},
                                                 {"last_value", view.last_value},
                                                 {"series", time_series}});
            }
        }
        return nlohmann::json{{"series", metrics}};
    }
    if (section == "logs" || section == "events") {
        const std::string base = run_dir_.empty() ? session_path_ : run_dir_;
        return app_log_event_section(app, section, base, logs_json(200, "", ""));
    }
    if (section == "scheduling") {
        return nlohmann::json{{"scheduling", scheduling_json()}};
    }
    if (section == "attempts") {
        return nlohmann::json{
            {"attempts", nlohmann::json::array({nlohmann::json{
                             {"attempt", row.attempt}, {"restarts_used", row.restarts_used}}})}};
    }
    if (section == "manifest") {
        return nlohmann::json{
            {"manifest", nlohmann::json{{"app", std::string(app)},
                                        {"instance", std::string(row.instance_text())}}}};
    }
    return {};
}

nlohmann::json LiveModel::app_json(std::string_view suite, std::string_view app,
                                   std::string_view section) const {
    std::lock_guard lock(model_mutex_);
    const std::string expected = suite_id_.empty() ? run_id_ : suite_id_;
    if (suite != expected && suite != run_id_) {
        return nlohmann::json::object();
    }
    const LivenessAssessment* matched = nullptr;
    for (const LivenessAssessment& candidate : assessments_) {
        if (candidate.subject == app) {
            matched = &candidate;
            break;
        }
    }
    if (matched == nullptr) {
        return nlohmann::json::object();
    }
    nlohmann::json base = nlohmann::json::object();
    to_json(base, *matched);
    base["name"] = std::string(app);
    if (section.empty() || section == "overview") {
        return base;
    }
    const std::uint32_t count = std::min<std::uint32_t>(em_.app_count, 256U);
    const exec::SuiteStatusApp& row = em_.apps[0];
    if (count > 0U) {
        for (std::uint32_t i = 0; i < count; ++i) {
            if (em_.apps[i].app_text() == app) {
                const nlohmann::json extra = app_section_json(app, section, em_.apps[i]);
                if (extra.empty()) {
                    return {};
                }
                for (const auto& [key, value] : extra.items()) {
                    base[key] = value;
                }
                return base;
            }
        }
    }
    static_cast<void>(row);
    return nlohmann::json::object();
}

namespace {

void merge_missing_field(nlohmann::json& app, const nlohmann::json& source, const char* key) {
    if (!app.contains(key) && source.is_object() && source.contains(key)) {
        app[key] = source[key];
    }
}

void merge_app_overrides(nlohmann::json& app, const nlohmann::json& document) {
    if (!document.is_object()) return;
    for (const char* key :
         {"lock_memory", "memory_limit_mb", "memory_max_mb", "memory_limit_bytes", "cpu_quota_us",
          "cpu_period_us", "policy", "priority", "nice", "cpus"}) {
        merge_missing_field(app, document, key);
    }
    const auto threads = document.find("threads");
    if (threads != document.end() && threads->is_object()) {
        const std::pair<const char*, const char*> mappings[] = {{"main", "main_thread"},
                                                                {"main_thread", "main_thread"},
                                                                {"bg", "bg_thread"},
                                                                {"bg_thread", "bg_thread"}};
        for (const auto& [source_key, target_key] : mappings) {
            const auto value = threads->find(source_key);
            if (value != threads->end() && value->is_object() && !app.contains(target_key)) {
                app[target_key] = *value;
            }
        }
    }
    for (const char* key : {"thread_apply_report", "service_flags"}) {
        const auto value = document.find(key);
        if (value != document.end() && value->is_object()) app[key] = *value;
    }
}

std::string daemon_settings_dir(const nlohmann::json& app, const std::string& run_dir) {
    const std::string* explicit_dir = json_string(app, "instance_dir");
    if (explicit_dir != nullptr && !explicit_dir->empty()) {
        return *explicit_dir + "/settings";
    }
    const std::string* name = json_string(app, "name");
    if (name == nullptr) name = json_string(app, "app");
    if (name == nullptr || name->empty() || run_dir.empty()) return {};
    const std::string* instance = json_string(app, "instance");
    const std::string suffix = instance == nullptr || instance->empty() ? "1" : *instance;
    return run_dir + "/" + *name + "/" + suffix + "/settings";
}

void merge_daemon_settings_file(nlohmann::json& app, const std::filesystem::path& path) {
    if (path.extension() != ".json") return;
    merge_app_overrides(app, read_json_file(path.string()));
}

void enrich_app_from_daemon_config(nlohmann::json& app, const std::string& run_dir) {
    const std::string settings = daemon_settings_dir(app, run_dir);
    if (settings.empty()) return;
    std::error_code code;
    std::filesystem::directory_iterator it(settings, code);
    if (code) return;
    int inspected = 0;
    for (const auto& entry : it) {
        if (inspected >= 16) break;
        if (!entry.is_regular_file(code) || code) continue;
        ++inspected;
        merge_daemon_settings_file(app, entry.path());
    }
}

const std::string* report_owner(const nlohmann::json& entry) {
    const std::string* owner = json_string(entry, "app");
    if (owner == nullptr) owner = json_string(entry, "name");
    if (owner == nullptr) owner = json_string(entry, "process");
    return owner;
}

void apply_report_entry(nlohmann::json& app, const nlohmann::json& entry,
                        const std::string& label) {
    if (!entry.is_object()) return;
    const std::string* owner = report_owner(entry);
    if (owner != nullptr && *owner != label) return;
    const auto nested = entry.find("report");
    app["thread_apply_report"] = nested != entry.end() && nested->is_object() ? *nested : entry;
}

std::vector<std::string> session_metadata_files(const std::string& session_path,
                                                const std::string& run_dir) {
    std::vector<std::string> files;
    if (!session_path.empty()) {
        files.push_back(session_path + "/session.json");
        std::error_code code;
        std::filesystem::directory_iterator it(session_path, code);
        if (!code) {
            int seen = 0;
            for (const auto& entry : it) {
                if (seen >= 16) break;
                if (entry.is_directory(code)) {
                    ++seen;
                    files.push_back((entry.path() / "session.json").string());
                }
            }
        }
    }
    if (!run_dir.empty()) files.push_back(run_dir + "/session.json");
    return files;
}

void merge_session_app_entries(nlohmann::json& app, const nlohmann::json& doc,
                               const std::string& label) {
    const auto apps = doc.find("apps");
    if (apps == doc.end() || !apps->is_array()) return;
    for (const auto& entry : *apps) {
        const std::string* entry_name = json_string(entry, "name");
        if (entry_name == nullptr) entry_name = json_string(entry, "app");
        if (entry_name != nullptr && *entry_name == label) {
            merge_app_overrides(app, entry);
            return;
        }
    }
}

void merge_session_reports(nlohmann::json& app, const nlohmann::json& doc,
                           const std::string& label) {
    for (const char* key : {"thread_apply_reports", "apply_reports"}) {
        const auto reports = doc.find(key);
        if (reports == doc.end()) continue;
        if (reports->is_object()) {
            const auto match = reports->find(label);
            if (match != reports->end()) apply_report_entry(app, *match, label);
        } else if (reports->is_array()) {
            for (const auto& entry : *reports)
                apply_report_entry(app, entry, label);
        }
    }
}

void enrich_app_from_session_metadata(nlohmann::json& app, const std::string& session_path,
                                      const std::string& run_dir) {
    const std::string* label_ptr = json_string(app, "name");
    if (label_ptr == nullptr) label_ptr = json_string(app, "app");
    if (label_ptr == nullptr || label_ptr->empty()) return;
    const std::string label = *label_ptr;
    for (const std::string& file : session_metadata_files(session_path, run_dir)) {
        const nlohmann::json doc = read_json_file(file);
        if (!doc.is_object()) continue;
        merge_app_overrides(app, doc);
        merge_session_app_entries(app, doc, label);
        merge_session_reports(app, doc, label);
    }
}

} // namespace

nlohmann::json LiveModel::scheduling_json() const {
    std::lock_guard lock(model_mutex_);
    nlohmann::json rows = nlohmann::json::array();
    const nlohmann::json metadata = read_json_file(run_dir_ + "/suite.json");
    for (const char* key : {"apps", "daemons"}) {
        const auto apps = metadata.find(key);
        if (apps == metadata.end() || !apps->is_array()) continue;
        for (const auto& app : *apps) {
            if (!app.is_object()) continue;
            nlohmann::json enriched = app;
            enrich_app_from_daemon_config(enriched, run_dir_);
            enrich_app_from_session_metadata(enriched, session_path_, run_dir_);
            nlohmann::json row =
                build_scheduling_row(proc_root_, cgroup_root_, em_, metadata, enriched);
            if (!row.is_null()) rows.push_back(std::move(row));
        }
    }
    return nlohmann::json{{"rows", rows},
                          {"cfs_only_label", "cpu.max (CFS only)"},
                          {"rt_accounting_label", "cpu.stat and /proc (RT)"}};
}

namespace {

std::uint64_t plain_mono_stamp(const nlohmann::json& object) {
    for (const char* key : {"mono_ns", "t_mono_ns", "commit_mono_ns"}) {
        const auto it = object.find(key);
        if (it != object.end() && it->is_number_unsigned()) return it->get<std::uint64_t>();
        if (it != object.end() && it->is_number_integer() && it->get<std::int64_t>() >= 0) {
            return static_cast<std::uint64_t>(it->get<std::int64_t>());
        }
    }
    return 0U;
}

std::uint64_t log_record_stamp(const nlohmann::json& record) {
    const std::uint64_t stamp = plain_mono_stamp(record);
    if (stamp != 0U) return stamp;
    if (record.contains("record") && record["record"].is_object()) {
        return plain_mono_stamp(record["record"]);
    }
    return 0U;
}

bool log_record_allowed(const nlohmann::json& record, std::string_view source,
                        std::string_view level, std::uint64_t since_ns, std::uint64_t until_ns) {
    if (!source.empty() && record.dump().find(std::string(source)) == std::string::npos) {
        return false;
    }
    const auto level_it = record.find("level");
    if (!level.empty() && level_it != record.end() && level_it->is_string() &&
        level_it->get<std::string>() < std::string(level)) {
        return false;
    }
    const std::uint64_t stamp = log_record_stamp(record);
    if (since_ns != 0U && (stamp == 0U || stamp < since_ns)) return false;
    if (until_ns != 0U && (stamp == 0U || stamp > until_ns)) return false;
    return true;
}

} // namespace

nlohmann::json LiveModel::logs_json(int limit, std::string_view level, std::string_view source,
                                    std::uint64_t since_ns, std::uint64_t until_ns) const {
    std::lock_guard lock(model_mutex_);
    nlohmann::json records = nlohmann::json::array();
    const std::size_t cap = static_cast<std::size_t>(limit < 0 ? 0 : limit);
    for (const std::string& base : {run_dir_, session_path_}) {
        if (base.empty()) continue;
        for (const nlohmann::json& record :
             read_durable_logs(base, static_cast<std::uint32_t>(cap))) {
            if (records.size() >= cap) break;
            if (log_record_allowed(record, source, level, since_ns, until_ns)) {
                records.push_back(record);
            }
        }
    }
    return nlohmann::json{
        {"records", records}, {"limit", limit}, {"truncated", records.size() >= cap && cap > 0U}};
}

nlohmann::json LiveModel::sessions_json() const {
    std::lock_guard lock(model_mutex_);
    nlohmann::json sessions = nlohmann::json::array();
    const std::string base = session_path_.empty() ? run_dir_ + "/sessions" : session_path_;
    for (const std::string& name : session_directories(base)) {
        sessions.push_back(nlohmann::json{{"id", name}, {"path", base + "/" + name}});
    }
    return nlohmann::json{{"sessions", sessions}, {"offline", mode_ == "offline"}};
}

nlohmann::json LiveModel::session_json(std::string_view id) const {
    std::lock_guard lock(model_mutex_);
    const std::string base = session_path_.empty() ? run_dir_ + "/sessions" : session_path_;
    const std::string dir = base + "/" + std::string(id);
    std::error_code code;
    if (!std::filesystem::is_directory(dir, code)) {
        return nlohmann::json::object();
    }
    return nlohmann::json{{"id", std::string(id)},
                          {"path", dir},
                          {"manifest", read_json_file(dir + "/session.json")}};
}

std::string session_directory(const std::string& session_path, const std::string& run_dir,
                              std::string_view id) {
    const std::string base = session_path.empty() ? run_dir + "/sessions" : session_path;
    return base + "/" + std::string(id);
}

void fallback_session_artifacts(const std::string& dir, nlohmann::json& records,
                                nlohmann::json& gaps) {
    std::error_code code;
    std::vector<std::string> files;
    std::filesystem::directory_iterator it(dir, code);
    if (!code) {
        for (const auto& entry : it) {
            if (entry.is_regular_file(code)) files.push_back(entry.path().filename().string());
        }
    }
    std::sort(files.begin(), files.end());
    for (const std::string& file : files) {
        if (records.size() < 200U) {
            records.push_back(nlohmann::json{{"kind", "artifact"}, {"file", file}});
        }
    }
    if (gaps.empty()) {
        gaps.push_back(
            nlohmann::json{{"reason", "boundary"}, {"detail", "offline session inventory"}});
    }
}

bool collect_session_history(const std::string& dir, nlohmann::json& records, nlohmann::json& gaps,
                             bool& truncated) {
    const auto tailed = tail_session_page(dir, 200U);
    if (tailed.has_value() && (!tailed->records.empty() || !tailed->gaps.empty())) {
        records = tailed->records;
        gaps = tailed->gaps;
        truncated = tailed->truncated;
    } else {
        const auto offline = read_session_offline_page(dir, 200U);
        if (offline.has_value() && (!offline->records.empty() || !offline->gaps.empty())) {
            records = offline->records;
            gaps = offline->gaps;
            truncated = offline->truncated;
        }
    }
    if (records.empty()) {
        fallback_session_artifacts(dir, records, gaps);
        return false;
    }
    return true;
}

nlohmann::json LiveModel::session_history_json(std::string_view id) const {
    std::lock_guard lock(model_mutex_);
    const std::string dir = session_directory(session_path_, run_dir_, id);
    std::error_code code;
    if (!std::filesystem::is_directory(dir, code)) {
        return nlohmann::json::object();
    }
    nlohmann::json records = nlohmann::json::array();
    nlohmann::json gaps = nlohmann::json::array();
    bool truncated = false;
    static_cast<void>(collect_session_history(dir, records, gaps, truncated));
    return nlohmann::json{{"id", std::string(id)},
                          {"path", dir},
                          {"manifest", read_json_file(dir + "/session.json")},
                          {"truncated", truncated},
                          {"records", records},
                          {"gaps", gaps}};
}

nlohmann::json LiveModel::metrics_json() const {
    std::lock_guard lock(model_mutex_);
    nlohmann::json series = nlohmann::json::array();
    for (const LiveSeriesView& view : series_) {
        if (view.key.empty()) {
            continue;
        }
        series.push_back(nlohmann::json{{"key", view.key},
                                        {"meter", view.meter},
                                        {"metric", view.metric},
                                        {"unit", view.unit},
                                        {"app_id", view.app_id},
                                        {"kind", view.kind},
                                        {"state", view.state},
                                        {"labels", view.labels},
                                        {"last_value", view.last_value},
                                        {"has_statistics", view.has_statistics},
                                        {"min", view.min_value},
                                        {"max", view.max_value},
                                        {"mean", view.mean},
                                        {"stddev", view.stddev},
                                        {"count", view.count}});
    }
    return nlohmann::json{{"series", series}, {"overflow", series_overflow_count_}};
}

nlohmann::json LiveModel::metric_series_json(std::string_view name) const {
    std::lock_guard lock(model_mutex_);
    for (const LiveSeriesView& view : series_) {
        if (view.key.empty() || (view.key != name && view.metric != name)) {
            continue;
        }
        nlohmann::json payload =
            nlohmann::json{{"key", view.key},       {"meter", view.meter},
                           {"metric", view.metric}, {"unit", view.unit},
                           {"kind", view.kind},     {"state", view.state},
                           {"labels", view.labels}, {"has_statistics", view.has_statistics},
                           {"min", view.min_value}, {"max", view.max_value},
                           {"mean", view.mean},     {"stddev", view.stddev},
                           {"count", view.count}};
        TimeSeries series = ring_->read_series(view.id);
        payload["series"] = series;
        return payload;
    }
    return nlohmann::json::object();
}

nlohmann::json LiveModel::observe_logs_json(const ObserveLog& log, std::uint64_t after_seq,
                                            core::LogLevel min_level, std::uint32_t limit) const {
    std::lock_guard lock(model_mutex_);
    const ObserveConsoleBatch batch = log.read_after(after_seq, min_level, limit);
    nlohmann::json records = nlohmann::json::array();
    for (const ObserveLogRecord& record : batch.records) {
        records.push_back(record);
    }
    nlohmann::json payload{{"records", records},
                           {"next_seq", batch.next_seq},
                           {"dropped", batch.dropped},
                           {"gap", batch.gap}};
    if (batch.gap) {
        SeriesGap gap{};
        gap.reason = GapReason::ClientResync;
        gap.start_mono_ns = 0;
        gap.end_mono_ns = 0;
        payload["gap_detail"] = gap;
    }
    return payload;
}

} // namespace nexigen::observe
