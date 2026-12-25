// nexigen::observe — read-only L1 host collector implementation.
#include "nexigen/observe/host_collector.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unistd.h>
#include <vector>

#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::observe {

namespace {

struct ReadResult {
    bool ok{false};
    std::string content{};
    std::string error_class{"missing"};
    std::string detail{};
};

std::string trim(std::string_view text) {
    std::size_t start = 0U;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start])) != 0) {
        ++start;
    }
    std::size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1U])) != 0) {
        --end;
    }
    return std::string(text.substr(start, end - start));
}

ReadResult read_file(const std::string& path, std::size_t max_bytes) noexcept {
    ReadResult result{};
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        if (errno == ENOENT) {
            result.error_class = "missing";
        } else if (errno == EACCES || errno == EPERM) {
            result.error_class = "permission";
        } else {
            result.error_class = "transient";
        }
        return result;
    }
    result.ok = true;
    result.error_class = "none";
    char buffer[4096];
    std::string content;
    for (;;) {
        const ssize_t got = ::read(fd, buffer, sizeof(buffer));
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            result.ok = false;
            result.error_class = "transient";
            break;
        }
        if (got == 0) {
            break;
        }
        const std::size_t take =
            std::min(static_cast<std::size_t>(got), max_bytes - content.size());
        content.append(buffer, take);
        if (content.size() >= max_bytes) {
            break;
        }
    }
    ::close(fd);
    result.content = std::move(content);
    return result;
}

bool list_dir(const std::string& path, std::vector<std::string>& names) {
    names.clear();
    std::error_code code;
    std::filesystem::directory_iterator it(path, code);
    if (code) {
        return false;
    }
    for (const auto& entry : it) {
        std::error_code entry_code;
        const std::string name = entry.path().filename().string();
        static_cast<void>(entry_code);
        names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    return true;
}

std::string join_strings(const std::vector<std::string>& values, std::string_view separator) {
    std::string out;
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i != 0U) {
            out += separator;
        }
        out += values[i];
    }
    return out;
}

std::vector<int> parse_cpu_list(std::string_view text) {
    std::vector<int> cpus;
    std::size_t position = 0U;
    while (position < text.size()) {
        std::size_t comma = text.find(',', position);
        if (comma == std::string_view::npos) {
            comma = text.size();
        }
        const std::string token = trim(text.substr(position, comma - position));
        const std::size_t dash = token.find('-');
        if (!token.empty()) {
            if (dash == std::string::npos) {
                cpus.push_back(std::atoi(token.c_str()));
            } else {
                const int first = std::atoi(token.substr(0U, dash).c_str());
                const int last = std::atoi(token.substr(dash + 1U).c_str());
                for (int cpu = first; cpu <= last && cpus.size() < 4096U; ++cpu) {
                    cpus.push_back(cpu);
                }
            }
        }
        position = comma + 1U;
    }
    std::sort(cpus.begin(), cpus.end());
    cpus.erase(std::unique(cpus.begin(), cpus.end()), cpus.end());
    return cpus;
}

void add_status(HostSnapshot& snapshot, const std::string& id, const std::string& path, bool ok,
                const std::string& error_class, const std::string& detail,
                std::uint64_t now_mono_ns) {
    HostSourceStatus status{};
    status.id = id;
    status.path = path;
    status.available = ok;
    status.error_class = ok ? "none" : error_class;
    status.detail = detail;
    status.last_update_mono_ns = ok ? now_mono_ns : 0U;
    snapshot.sources.push_back(std::move(status));
}

struct InterruptState {
    bool have_prev{false};
    std::uint64_t timestamp_ns{0};
    std::vector<int> cpus;
    std::map<std::string, std::vector<std::uint64_t>> rows;
};

struct ParsedInterrupts {
    std::vector<int> cpus;
    std::map<std::string, std::vector<std::uint64_t>> rows;
};

ParsedInterrupts parse_proc_interrupts(const std::string& text) {
    ParsedInterrupts parsed{};
    std::istringstream stream(text);
    std::string line;
    bool header = true;
    while (std::getline(stream, line)) {
        if (header) {
            header = false;
            std::istringstream header_stream(line);
            std::string token;
            header_stream >> token;
            while (header_stream >> token) {
                if (token.rfind("CPU", 0U) == 0U) {
                    parsed.cpus.push_back(std::atoi(token.c_str() + 3U));
                }
            }
            continue;
        }
        const std::size_t colon = line.find(':');
        if (colon == std::string::npos) {
            continue;
        }
        const std::string irq = trim(line.substr(0U, colon));
        std::istringstream row_stream(line.substr(colon + 1U));
        std::vector<std::string> tokens;
        std::string token;
        while (row_stream >> token) {
            tokens.push_back(token);
        }
        if (parsed.cpus.empty()) {
            continue;
        }
        std::vector<std::uint64_t> counts(parsed.cpus.size(), 0U);
        std::size_t index = 0U;
        for (; index < parsed.cpus.size() && index < tokens.size(); ++index) {
            counts[index] = std::strtoull(tokens[index].c_str(), nullptr, 10);
        }
        std::vector<std::string> rest(tokens.begin() + static_cast<std::ptrdiff_t>(index),
                                      tokens.end());
        const std::string key = irq + " " + join_strings(rest, " ");
        parsed.rows[key] = std::move(counts);
    }
    return parsed;
}

ParsedInterrupts parse_proc_softirqs(const std::string& text) {
    ParsedInterrupts parsed{};
    std::istringstream stream(text);
    std::string line;
    bool header = true;
    while (std::getline(stream, line)) {
        if (header) {
            header = false;
            std::istringstream header_stream(line);
            std::string token;
            while (header_stream >> token) {
                if (token.rfind("CPU", 0U) == 0U) {
                    parsed.cpus.push_back(std::atoi(token.c_str() + 3U));
                }
            }
            continue;
        }
        std::istringstream row_stream(line);
        std::string name;
        if (!(row_stream >> name)) {
            continue;
        }
        std::vector<std::uint64_t> counts(parsed.cpus.size(), 0U);
        for (std::size_t i = 0; i < parsed.cpus.size(); ++i) {
            std::uint64_t value = 0U;
            if (row_stream >> value) {
                counts[i] = value;
            }
        }
        parsed.rows[name] = std::move(counts);
    }
    return parsed;
}

std::uint64_t rate_for_delta(std::uint64_t current, std::uint64_t previous, double elapsed_s) {
    if (elapsed_s <= 0.0 || current < previous) {
        return 0U;
    }
    return current - previous;
}

double compute_median(std::vector<double> values) {
    if (values.empty()) {
        return 0.0;
    }
    std::sort(values.begin(), values.end());
    const std::size_t middle = values.size() / 2U;
    if ((values.size() % 2U) == 0U) {
        return (values[middle - 1U] + values[middle]) / 2.0;
    }
    return values[middle];
}

} // namespace

struct HostCollector::Impl {
    HostCollectorOptions options{};
    InterruptState interrupts{};
    InterruptState softirqs{};
    std::uint64_t last_cpu_mono_ns{0};
    std::uint64_t last_sensor_mono_ns{0};
    std::uint64_t last_inventory_mono_ns{0};
    nlohmann::json cpu_cache = nlohmann::json::object();
    nlohmann::json sensor_cache = nlohmann::json::object();
    nlohmann::json inventory_cache = nlohmann::json::object();
    std::vector<HostWarning> sensor_warnings{};
    std::vector<HostWarning> inventory_warnings{};
};

HostCollector::HostCollector(HostCollectorOptions options) : impl_(std::make_unique<Impl>()) {
    impl_->options = std::move(options);
}

HostCollector::~HostCollector() = default;
HostCollector::HostCollector(HostCollector&&) noexcept = default;
HostCollector& HostCollector::operator=(HostCollector&&) noexcept = default;

const HostCollectorOptions& HostCollector::options() const noexcept {
    return impl_->options;
}

namespace {

std::uint64_t current_mono_ns() noexcept {
    timespec now{};
    static_cast<void>(::clock_gettime(CLOCK_MONOTONIC_RAW, &now));
    return static_cast<std::uint64_t>(now.tv_sec) * 1000000000ULL +
           static_cast<std::uint64_t>(now.tv_nsec);
}

nlohmann::json parse_cpuinfo(const std::string& content, std::string& model) {
    nlohmann::json processors = nlohmann::json::array();
    nlohmann::json current = nlohmann::json::object();
    std::istringstream stream(content);
    std::string line;
    while (std::getline(stream, line)) {
        const std::size_t colon = line.find(':');
        if (colon == std::string::npos) {
            if (!current.empty()) {
                processors.push_back(current);
                current = nlohmann::json::object();
            }
            continue;
        }
        const std::string key = trim(line.substr(0U, colon));
        const std::string value = trim(line.substr(colon + 1U));
        if (key == "processor") {
            if (!current.empty()) {
                processors.push_back(current);
                current = nlohmann::json::object();
            }
            current["id"] = std::atoi(value.c_str());
        } else if (key == "model name" && model.empty()) {
            model = value;
        } else if (key == "vendor_id") {
            current["vendor"] = value;
        } else if (key == "cpu MHz") {
            current["mhz"] = std::atof(value.c_str());
        }
    }
    if (!current.empty()) {
        processors.push_back(current);
    }
    return processors;
}

nlohmann::json read_direct_attrs(const std::string& base,
                                 std::initializer_list<const char*> attrs) {
    nlohmann::json out = nlohmann::json::object();
    for (const char* attr : attrs) {
        const ReadResult r = read_file(base + "/" + attr, 4096U);
        if (r.ok) {
            out[attr] = trim(r.content);
        }
    }
    return out;
}

nlohmann::json collect_cpu_caches(const std::string& base) {
    std::vector<std::string> cache_dirs;
    if (!list_dir(base + "/cache", cache_dirs)) {
        return nlohmann::json::array();
    }
    nlohmann::json caches = nlohmann::json::array();
    for (const std::string& cache_dir : cache_dirs) {
        const std::string cb = base + "/cache/" + cache_dir;
        nlohmann::json cache = read_direct_attrs(
            cb, {"level", "type", "size", "ways_of_associativity", "coherency_line_size"});
        if (!cache.empty()) {
            caches.push_back(std::move(cache));
        }
    }
    return caches;
}

nlohmann::json collect_cpu_cpuidle(const std::string& base) {
    std::vector<std::string> idle_dirs;
    if (!list_dir(base + "/cpuidle", idle_dirs)) {
        return nlohmann::json::array();
    }
    nlohmann::json states = nlohmann::json::array();
    for (const std::string& state_dir : idle_dirs) {
        if (state_dir.rfind("state", 0U) != 0U) {
            continue;
        }
        nlohmann::json state = read_direct_attrs(base + "/cpuidle/" + state_dir,
                                                 {"name", "latency", "usage", "time", "disable"});
        if (!state.empty()) {
            states.push_back(std::move(state));
        }
    }
    return states;
}

nlohmann::json collect_one_cpu(const std::string& base) {
    nlohmann::json info = nlohmann::json::object();
    const nlohmann::json topology =
        read_direct_attrs(base + "/topology", {"core_id", "physical_package_id",
                                               "thread_siblings_list", "core_siblings_list"});
    for (const auto& [key, value] : topology.items()) {
        info[key] = value;
    }
    if (const nlohmann::json caches = collect_cpu_caches(base); !caches.empty()) {
        info["caches"] = caches;
    }
    const nlohmann::json freq = read_direct_attrs(
        base + "/cpufreq", {"scaling_cur_freq", "scaling_min_freq", "scaling_max_freq",
                            "cpuinfo_min_freq", "cpuinfo_max_freq", "scaling_governor"});
    if (!freq.empty()) {
        info["cpufreq"] = freq;
    }
    if (nlohmann::json states = collect_cpu_cpuidle(base); !states.empty()) {
        info["cpuidle"] = states;
    }
    const ReadResult microcode = read_file(base + "/microcode/version", 1024U);
    if (microcode.ok) {
        info["microcode"] = trim(microcode.content);
    }
    return info;
}

nlohmann::json collect_cpu_sysfs(const std::string& sys_cpu) {
    std::vector<std::string> cpu_names;
    nlohmann::json cpus = nlohmann::json::object();
    if (!list_dir(sys_cpu, cpu_names)) {
        return cpus;
    }
    for (const std::string& name : cpu_names) {
        if (name.rfind("cpu", 0U) != 0U ||
            name.find_first_not_of("0123456789", 3U) != std::string::npos) {
            continue;
        }
        nlohmann::json info = collect_one_cpu(sys_cpu + "/" + name);
        if (!info.empty()) {
            cpus[name] = std::move(info);
        }
    }
    return cpus;
}

nlohmann::json collect_vulnerabilities(const std::string& sys_cpu) {
    nlohmann::json out = nlohmann::json::object();
    std::vector<std::string> names;
    if (!list_dir(sys_cpu + "/vulnerabilities", names)) {
        return out;
    }
    for (const std::string& name : names) {
        const ReadResult r = read_file(sys_cpu + "/vulnerabilities/" + name, 1024U);
        if (r.ok) {
            out[name] = trim(r.content);
        }
    }
    return out;
}

nlohmann::json collect_numa(const std::string& sys_root) {
    nlohmann::json numa = nlohmann::json::array();
    std::vector<std::string> nodes;
    if (!list_dir(sys_root + "/devices/system/node", nodes)) {
        return numa;
    }
    for (const std::string& node : nodes) {
        if (node.rfind("node", 0U) != 0U) {
            continue;
        }
        const ReadResult r =
            read_file(sys_root + "/devices/system/node/" + node + "/cpulist", 4096U);
        if (r.ok) {
            numa.push_back(nlohmann::json{{"node", node}, {"cpulist", trim(r.content)}});
        }
    }
    return numa;
}

void collect_cpu_section(HostCollector::Impl& impl, HostSnapshot& snapshot, std::uint64_t now) {
    const std::string sys_cpu = impl.options.sys_root + "/devices/system/cpu";
    const ReadResult cpuinfo = read_file(impl.options.proc_root + "/cpuinfo", 1U << 20);
    add_status(snapshot, "cpu", impl.options.proc_root + "/cpuinfo", cpuinfo.ok,
               cpuinfo.error_class, cpuinfo.detail, now);
    nlohmann::json section = nlohmann::json::object();
    if (cpuinfo.ok) {
        std::string model;
        section["model"] = model;
        section["processors"] = parse_cpuinfo(cpuinfo.content, model);
        section["model"] = model;
        if (nlohmann::json cpus = collect_cpu_sysfs(sys_cpu); !cpus.empty()) {
            section["cpus"] = std::move(cpus);
        }
        const nlohmann::json cpu_attrs =
            read_direct_attrs(sys_cpu, {"online", "present", "possible"});
        for (const auto& [key, value] : cpu_attrs.items()) {
            section[key] = value;
        }
        if (nlohmann::json vulns = collect_vulnerabilities(sys_cpu); !vulns.empty()) {
            section["vulnerabilities"] = std::move(vulns);
        }
        if (nlohmann::json numa = collect_numa(impl.options.sys_root); !numa.empty()) {
            section["numa"] = std::move(numa);
        }
    }
    impl.cpu_cache = std::move(section);
    impl.last_cpu_mono_ns = now;
}

void emit_rate_warning(HostSnapshot& snapshot, HostWarningKind kind, const std::string& subject,
                       std::int32_t cpu, double value, double threshold, std::uint64_t now,
                       const std::string& detail) {
    HostWarning warning{};
    warning.kind = kind;
    warning.subject = subject;
    warning.detail = detail;
    warning.cpu = cpu;
    warning.value = value;
    warning.threshold = threshold;
    warning.mono_ns = now;
    snapshot.warnings.push_back(std::move(warning));
}

double elapsed_seconds(const InterruptState& state, std::uint64_t now) noexcept {
    if (!state.have_prev || now <= state.timestamp_ns) {
        return 0.0;
    }
    return static_cast<double>(now - state.timestamp_ns) / 1e9;
}

nlohmann::json build_rate_rows(const ParsedInterrupts& parsed,
                               const std::map<std::string, std::vector<std::uint64_t>>& previous,
                               double elapsed_s,
                               std::map<std::string, std::vector<double>>& rates) {
    nlohmann::json rows = nlohmann::json::object();
    for (const auto& [name, counts] : parsed.rows) {
        std::vector<double> row_rates(counts.size(), 0.0);
        const auto prev = previous.find(name);
        for (std::size_t i = 0; i < counts.size(); ++i) {
            const std::uint64_t old_value =
                prev == previous.end() || i >= prev->second.size() ? 0U : prev->second[i];
            row_rates[i] = static_cast<double>(rate_for_delta(counts[i], old_value, elapsed_s)) /
                           (elapsed_s > 0.0 ? elapsed_s : 1.0);
        }
        if (elapsed_s > 0.0) {
            rates[name] = row_rates;
        }
        rows[name] = nlohmann::json{{"counts", counts}, {"rates_per_s", row_rates}};
    }
    return rows;
}

std::map<int, double> per_cpu_rates(const std::map<std::string, std::vector<double>>& rates) {
    std::map<int, double> per_cpu;
    for (const auto& [name, row] : rates) {
        static_cast<void>(name);
        for (std::size_t i = 0; i < row.size(); ++i) {
            per_cpu[static_cast<int>(i)] += row[i];
        }
    }
    return per_cpu;
}

void emit_imbalance(HostSnapshot& snapshot, const HostCollectorOptions& options, std::uint64_t now,
                    const std::string& subject,
                    const std::map<std::string, std::vector<double>>& rates) {
    const std::map<int, double> per_cpu = per_cpu_rates(rates);
    if (per_cpu.empty()) {
        return;
    }
    std::vector<double> values;
    int busiest = 0;
    int least = 0;
    double busiest_value = -1.0;
    double least_value = 1e300;
    for (const auto& [cpu, value] : per_cpu) {
        values.push_back(value);
        if (value > busiest_value) {
            busiest_value = value;
            busiest = cpu;
        }
        if (value < least_value) {
            least_value = value;
            least = cpu;
        }
    }
    const double median = compute_median(values);
    if (busiest_value > options.imbalance_factor * median &&
        busiest_value > options.imbalance_min_rate) {
        emit_rate_warning(snapshot, HostWarningKind::IrqImbalance, subject, busiest, busiest_value,
                          options.imbalance_factor * median, now,
                          "busiest cpu " + std::to_string(busiest) + " least cpu " +
                              std::to_string(least));
    }
}

void emit_irq_rate_warnings(HostSnapshot& snapshot, const HostCollectorOptions& options,
                            std::uint64_t now,
                            const std::map<std::string, std::vector<double>>& rates) {
    const std::map<int, double> per_cpu = per_cpu_rates(rates);
    double total_rate = 0.0;
    for (const auto& [cpu, value] : per_cpu) {
        total_rate += value;
        if (value > options.irq_per_cpu_rate) {
            emit_rate_warning(snapshot, HostWarningKind::IrqRate, "interrupts", cpu, value,
                              options.irq_per_cpu_rate, now,
                              "per-cpu interrupt rate above threshold");
        }
    }
    if (total_rate > options.irq_total_rate) {
        emit_rate_warning(snapshot, HostWarningKind::IrqRate, "interrupts", -1, total_rate,
                          options.irq_total_rate, now, "total interrupt rate above threshold");
    }
    emit_imbalance(snapshot, options, now, "interrupts", rates);
}

void emit_softirq_warnings(HostSnapshot& snapshot, const HostCollectorOptions& options,
                           std::uint64_t now,
                           const std::map<std::string, std::vector<double>>& rates) {
    for (const auto& [name, row] : rates) {
        static_cast<void>(name);
        for (std::size_t i = 0; i < row.size(); ++i) {
            if (row[i] > options.softirq_per_cpu_rate) {
                emit_rate_warning(snapshot, HostWarningKind::SoftirqRate, "softirqs",
                                  static_cast<int>(i), row[i], options.softirq_per_cpu_rate, now,
                                  "per-cpu softirq rate above threshold");
            }
        }
    }
    emit_imbalance(snapshot, options, now, "softirqs", rates);
}

bool numeric_name(const std::string& name) {
    return !name.empty() && name.find_first_not_of("0123456789") == std::string::npos;
}

bool task_is_rt(const std::filesystem::path& task_path) {
    const ReadResult stat = read_file((task_path / "stat").string(), 4096U);
    if (!stat.ok) return false;
    const std::size_t close = stat.content.rfind(')');
    if (close == std::string::npos) return false;
    std::istringstream fields_stream(stat.content.substr(close + 1U));
    std::vector<std::string> fields;
    std::string token;
    while (fields_stream >> token)
        fields.push_back(token);
    if (fields.size() <= 38U) return false;
    const long policy = std::atol(fields[38].c_str());
    return policy == 1L || policy == 2L;
}

void append_task_status_cpus(const std::filesystem::path& task_path, std::vector<int>& cpus) {
    const ReadResult status = read_file((task_path / "status").string(), 65536U);
    if (!status.ok) return;
    std::istringstream lines(status.content);
    std::string line;
    while (std::getline(lines, line)) {
        if (line.rfind("Cpus_allowed_list:", 0U) != 0U) continue;
        for (const int cpu : parse_cpu_list(line.substr(18U))) {
            if (std::find(cpus.begin(), cpus.end(), cpu) == cpus.end()) cpus.push_back(cpu);
        }
        return;
    }
}

void append_task_rt_cpus(const std::filesystem::path& task_path, std::vector<int>& cpus) {
    if (!task_is_rt(task_path)) return;
    append_task_status_cpus(task_path, cpus);
}

void append_proc_rt_cpus(const std::filesystem::path& proc_path, std::vector<int>& cpus) {
    std::error_code task_code;
    std::filesystem::directory_iterator tasks(proc_path / "task", task_code);
    if (task_code) return;
    for (const auto& task : tasks) {
        if (numeric_name(task.path().filename().string())) {
            append_task_rt_cpus(task.path(), cpus);
        }
    }
}

void add_rt_cpus_from_proc(const std::string& proc_root, std::vector<int>& cpus) {
    std::error_code code;
    std::filesystem::directory_iterator procs(proc_root, code);
    if (code) return;
    for (const auto& proc : procs) {
        if (numeric_name(proc.path().filename().string())) {
            append_proc_rt_cpus(proc.path(), cpus);
        }
    }
    std::sort(cpus.begin(), cpus.end());
}

std::vector<int> collect_rt_cpus(const HostCollectorOptions& options,
                                 const std::string& proc_root) {
    std::vector<int> cpus;
    for (std::uint32_t cpu = 0; cpu <= runtime::CpuSet::max_cpu_id; ++cpu) {
        if (options.rt_cpus.contains(cpu)) {
            cpus.push_back(static_cast<int>(cpu));
        }
    }
    add_rt_cpus_from_proc(proc_root, cpus);
    return cpus;
}

nlohmann::json read_irq_affinity_entry(const std::string& base) {
    nlohmann::json entry = nlohmann::json::object();
    for (const char* attr : {"smp_affinity_list", "effective_affinity_list", "affinity_hint"}) {
        const ReadResult r = read_file(base + "/" + attr, 1024U);
        if (r.ok) {
            entry[attr] = trim(r.content);
        }
    }
    return entry;
}

std::string int_list_text(const std::vector<int>& values) {
    std::vector<std::string> texts;
    texts.reserve(values.size());
    for (const int value : values) {
        texts.push_back(std::to_string(value));
    }
    return join_strings(texts, ",");
}

void emit_rt_overlap(HostSnapshot& snapshot, const std::string& irq_dir,
                     const nlohmann::json& entry, const std::vector<int>& rt_cpus,
                     std::uint64_t now) {
    for (const char* attr : {"smp_affinity_list", "effective_affinity_list"}) {
        if (!entry.contains(attr)) {
            continue;
        }
        const std::vector<int> cpus = parse_cpu_list(entry[attr].get<std::string>());
        std::vector<int> overlap;
        for (const int cpu : cpus) {
            if (std::find(rt_cpus.begin(), rt_cpus.end(), cpu) != rt_cpus.end()) {
                overlap.push_back(cpu);
            }
        }
        if (!overlap.empty()) {
            emit_rate_warning(snapshot, HostWarningKind::RtCoreOverlap, "irq:" + irq_dir,
                              overlap.front(), 0.0, 0.0, now,
                              std::string(attr) + " overlaps RT CPUs " + int_list_text(overlap));
            return;
        }
    }
}

nlohmann::json collect_irq_affinity(const std::string& proc, HostSnapshot& snapshot,
                                    const std::vector<int>& rt_cpus, std::uint64_t now) {
    nlohmann::json affinity = nlohmann::json::object();
    std::vector<std::string> irq_dirs;
    const bool ok = list_dir(proc + "/irq", irq_dirs);
    for (const std::string& irq_dir : irq_dirs) {
        if (irq_dir.empty() || irq_dir.find_first_not_of("0123456789") != std::string::npos) {
            continue;
        }
        nlohmann::json entry = read_irq_affinity_entry(proc + "/irq/" + irq_dir);
        if (entry.empty()) {
            continue;
        }
        emit_rt_overlap(snapshot, irq_dir, entry, rt_cpus, now);
        affinity[irq_dir] = std::move(entry);
    }
    add_status(snapshot, "irq_affinity", proc + "/irq", ok, "missing", "", now);
    return affinity;
}

nlohmann::json collect_pcie(const std::string& sys_root) {
    nlohmann::json pcie = nlohmann::json::array();
    std::vector<std::string> devices;
    if (!list_dir(sys_root + "/bus/pci/devices", devices)) {
        return pcie;
    }
    for (const std::string& device : devices) {
        const std::string base = sys_root + "/bus/pci/devices/" + device;
        nlohmann::json entry = nlohmann::json{{"device", device}};
        for (const char* attr : {"irq", "link/current_speed", "link/current_width",
                                 "link/max_speed", "link/max_width"}) {
            const ReadResult r = read_file(base + "/" + attr, 1024U);
            if (r.ok) {
                entry[attr] = trim(r.content);
            }
        }
        if (entry.size() > 1U) {
            pcie.push_back(std::move(entry));
        }
    }
    return pcie;
}

void collect_interrupts(HostCollector::Impl& impl, HostSnapshot& snapshot, std::uint64_t now) {
    const std::string proc = impl.options.proc_root;
    const ReadResult interrupts = read_file(proc + "/interrupts", 2U << 20);
    add_status(snapshot, "interrupts", proc + "/interrupts", interrupts.ok, interrupts.error_class,
               interrupts.detail, now);
    const ReadResult softirqs = read_file(proc + "/softirqs", 1U << 20);
    add_status(snapshot, "softirqs", proc + "/softirqs", softirqs.ok, softirqs.error_class,
               softirqs.detail, now);
    const ParsedInterrupts parsed_irq =
        interrupts.ok ? parse_proc_interrupts(interrupts.content) : ParsedInterrupts{};
    const ParsedInterrupts parsed_soft =
        softirqs.ok ? parse_proc_softirqs(softirqs.content) : ParsedInterrupts{};
    nlohmann::json section = nlohmann::json::object();
    const double elapsed_s = elapsed_seconds(impl.interrupts, now);
    std::map<std::string, std::vector<double>> irq_rates;
    std::map<std::string, std::vector<double>> soft_rates;
    section["interrupts"] = build_rate_rows(parsed_irq, impl.interrupts.rows, elapsed_s, irq_rates);
    section["softirqs"] = build_rate_rows(parsed_soft, impl.softirqs.rows, elapsed_s, soft_rates);
    impl.interrupts.have_prev = true;
    impl.interrupts.timestamp_ns = now;
    impl.interrupts.cpus = parsed_irq.cpus;
    impl.interrupts.rows = parsed_irq.rows;
    impl.softirqs.have_prev = true;
    impl.softirqs.timestamp_ns = now;
    impl.softirqs.cpus = parsed_soft.cpus;
    impl.softirqs.rows = parsed_soft.rows;
    if (elapsed_s > 0.0) {
        emit_irq_rate_warnings(snapshot, impl.options, now, irq_rates);
        emit_softirq_warnings(snapshot, impl.options, now, soft_rates);
    }
    const std::vector<int> rt_cpus = collect_rt_cpus(impl.options, proc);
    section["irq_affinity"] = collect_irq_affinity(proc, snapshot, rt_cpus, now);
    section["pcie"] = collect_pcie(impl.options.sys_root);
    snapshot.interrupts = std::move(section);
}

void add_sensor_warning(std::vector<HostWarning>& warnings, const std::string& subject,
                        const std::string& detail, double value, double threshold,
                        std::uint64_t now) {
    HostWarning w{};
    w.kind = HostWarningKind::SensorThreshold;
    w.subject = subject;
    w.detail = detail;
    w.value = value;
    w.threshold = threshold;
    w.mono_ns = now;
    warnings.push_back(std::move(w));
}

nlohmann::json collect_thermal(const std::string& sys, HostSnapshot& snapshot,
                               std::vector<HostWarning>& warnings, std::uint64_t now) {
    nlohmann::json thermal = nlohmann::json::array();
    std::vector<std::string> zones;
    const bool ok = list_dir(sys + "/class/thermal", zones);
    for (const std::string& zone : zones) {
        if (zone.rfind("thermal_zone", 0U) != 0U) {
            continue;
        }
        const std::string base = sys + "/class/thermal/" + zone;
        nlohmann::json entry = nlohmann::json{{"name", zone}};
        for (const char* attr : {"type", "temp", "trip_point_0_temp", "trip_point_0_type"}) {
            const ReadResult r = read_file(base + "/" + attr, 4096U);
            if (!r.ok) {
                continue;
            }
            if (std::string_view(attr) == "temp") {
                const long long value = std::atoll(trim(r.content).c_str());
                entry["temp_millicelsius"] = value;
                entry[attr] = trim(r.content);
            } else {
                entry[attr] = trim(r.content);
            }
        }
        if (entry.contains("temp_millicelsius") && entry.contains("trip_point_0_temp")) {
            const double value = static_cast<double>(entry["temp_millicelsius"].get<long long>());
            const double limit = static_cast<double>(
                std::atoll(entry["trip_point_0_temp"].get<std::string>().c_str()));
            if (value >= limit) {
                add_sensor_warning(warnings, zone, "thermal zone at/above trip point", value, limit,
                                   now);
            }
        }
        thermal.push_back(std::move(entry));
    }
    add_status(snapshot, "thermal", sys + "/class/thermal", ok, "missing", "", now);
    return thermal;
}

void evaluate_hwmon_temps(const std::string& base, const std::string& hw,
                          std::vector<HostWarning>& warnings, std::uint64_t now) {
    std::vector<std::string> attrs;
    if (!list_dir(base, attrs)) {
        return;
    }
    for (const std::string& attr : attrs) {
        if (attr.rfind("temp", 0U) != 0U || attr.size() <= 6U ||
            attr.compare(attr.size() - 6U, 6U, "_input") != 0) {
            continue;
        }
        const std::string prefix = attr.substr(0U, attr.size() - 6U);
        const ReadResult input = read_file(base + "/" + attr, 4096U);
        if (!input.ok) {
            continue;
        }
        const double value = std::atof(trim(input.content).c_str());
        double limit = 0.0;
        for (const std::string suffix : {"_max", "_crit"}) {
            const ReadResult lim = read_file(base + "/" + prefix + suffix, 4096U);
            if (lim.ok) {
                limit = std::atof(trim(lim.content).c_str());
                break;
            }
        }
        if (limit > 0.0 && value >= limit) {
            add_sensor_warning(warnings, hw + ":" + prefix, "hwmon temperature above limit", value,
                               limit, now);
        }
    }
}

nlohmann::json collect_hwmon(const std::string& sys, HostSnapshot& snapshot,
                             std::vector<HostWarning>& warnings, std::uint64_t now) {
    nlohmann::json hwmon = nlohmann::json::array();
    std::vector<std::string> hwmons;
    const bool ok = list_dir(sys + "/class/hwmon", hwmons);
    for (const std::string& hw : hwmons) {
        const std::string base = sys + "/class/hwmon/" + hw;
        nlohmann::json entry = nlohmann::json{{"name", hw}};
        std::vector<std::string> attrs;
        if (list_dir(base, attrs)) {
            for (const std::string& attr : attrs) {
                const ReadResult r = read_file(base + "/" + attr, 4096U);
                if (r.ok) {
                    entry[attr] = trim(r.content);
                }
            }
            evaluate_hwmon_temps(base, hw, warnings, now);
        }
        hwmon.push_back(std::move(entry));
    }
    add_status(snapshot, "hwmon", sys + "/class/hwmon", ok, "missing", "", now);
    return hwmon;
}

nlohmann::json collect_rapl(const std::string& sys, HostSnapshot& snapshot, std::uint64_t now) {
    nlohmann::json rapl = nlohmann::json::array();
    std::vector<std::string> caps;
    const bool ok = list_dir(sys + "/class/powercap", caps);
    for (const std::string& cap : caps) {
        if (cap.rfind("intel-rapl", 0U) != 0U) {
            continue;
        }
        nlohmann::json entry = nlohmann::json{{"name", cap}};
        for (const char* attr : {"name", "energy_uj", "power_uw"}) {
            const ReadResult r = read_file(sys + "/class/powercap/" + cap + "/" + attr, 4096U);
            if (r.ok) {
                entry[attr] = trim(r.content);
            }
        }
        rapl.push_back(std::move(entry));
    }
    add_status(snapshot, "rapl", sys + "/class/powercap", ok, "missing", "", now);
    return rapl;
}

nlohmann::json collect_power_supply(const std::string& sys, HostSnapshot& snapshot,
                                    std::uint64_t now) {
    nlohmann::json supplies = nlohmann::json::array();
    std::vector<std::string> dirs;
    const bool ok = list_dir(sys + "/class/power_supply", dirs);
    for (const std::string& supply : dirs) {
        nlohmann::json entry = nlohmann::json{{"name", supply}};
        for (const char* attr : {"type", "status", "online", "capacity", "present"}) {
            const ReadResult r =
                read_file(sys + "/class/power_supply/" + supply + "/" + attr, 4096U);
            if (r.ok) {
                entry[attr] = trim(r.content);
            }
        }
        supplies.push_back(std::move(entry));
    }
    add_status(snapshot, "power_supply", sys + "/class/power_supply", ok, "missing", "", now);
    return supplies;
}

nlohmann::json collect_edac(const std::string& sys, HostSnapshot& snapshot,
                            std::vector<HostWarning>& warnings, std::uint64_t now) {
    nlohmann::json edac = nlohmann::json::array();
    std::vector<std::string> mcs;
    const bool ok = list_dir(sys + "/devices/system/edac/mc", mcs);
    for (const std::string& mc : mcs) {
        if (mc.rfind("mc", 0U) != 0U) {
            continue;
        }
        nlohmann::json entry = nlohmann::json{{"name", mc}};
        for (const char* attr : {"ce_count", "ue_count", "ce_noinfo_count", "ue_noinfo_count"}) {
            const ReadResult r =
                read_file(sys + "/devices/system/edac/mc/" + mc + "/" + attr, 4096U);
            if (!r.ok) {
                continue;
            }
            const long long value = std::atoll(trim(r.content).c_str());
            entry[attr] = value;
            if (value > 0) {
                add_sensor_warning(warnings, mc + ":" + attr, "non-zero EDAC error counter",
                                   static_cast<double>(value), 0.0, now);
            }
        }
        edac.push_back(std::move(entry));
    }
    add_status(snapshot, "edac", sys + "/devices/system/edac", ok, "missing", "", now);
    return edac;
}

long long aer_counter_total(const std::string& content) {
    long long total = 0;
    std::istringstream lines(content);
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream parts(line);
        std::string name;
        long long count = 0;
        if (parts >> name >> count) {
            total += count;
        }
    }
    return total;
}

nlohmann::json collect_pci_aer(const std::string& sys, HostSnapshot& snapshot,
                               std::vector<HostWarning>& warnings, std::uint64_t now) {
    nlohmann::json aer = nlohmann::json::array();
    std::vector<std::string> devices;
    const bool ok = list_dir(sys + "/bus/pci/devices", devices);
    for (const std::string& device : devices) {
        nlohmann::json entry = nlohmann::json{{"device", device}};
        bool found = false;
        for (const char* attr : {"aer_dev_correctable", "aer_dev_nonfatal", "aer_dev_fatal"}) {
            const ReadResult r = read_file(sys + "/bus/pci/devices/" + device + "/" + attr, 4096U);
            if (!r.ok) {
                continue;
            }
            found = true;
            entry[attr] = trim(r.content);
            if (const long long total = aer_counter_total(r.content); total > 0) {
                add_sensor_warning(warnings, device + ":" + attr, "non-zero PCIe AER error counter",
                                   static_cast<double>(total), 0.0, now);
            }
        }
        if (found) {
            aer.push_back(std::move(entry));
        }
    }
    add_status(snapshot, "pci_aer", sys + "/bus/pci/devices", ok, "missing", "", now);
    return aer;
}

void collect_sensors(HostCollector::Impl& impl, HostSnapshot& snapshot, std::uint64_t now) {
    nlohmann::json section = nlohmann::json::object();
    std::vector<HostWarning> warnings;
    const std::string sys = impl.options.sys_root;
    section["thermal"] = collect_thermal(sys, snapshot, warnings, now);
    section["hwmon"] = collect_hwmon(sys, snapshot, warnings, now);
    section["rapl"] = collect_rapl(sys, snapshot, now);
    section["power_supply"] = collect_power_supply(sys, snapshot, now);
    section["edac"] = collect_edac(sys, snapshot, warnings, now);
    section["pci_aer"] = collect_pci_aer(sys, snapshot, warnings, now);
    impl.sensor_cache = std::move(section);
    impl.sensor_warnings = std::move(warnings);
    impl.last_sensor_mono_ns = now;
}

nlohmann::json collect_iommu(const std::string& sys, HostSnapshot& snapshot, std::uint64_t now) {
    nlohmann::json iommu = nlohmann::json::array();
    std::vector<std::string> groups;
    const bool ok = list_dir(sys + "/kernel/iommu_groups", groups);
    for (const std::string& group : groups) {
        nlohmann::json entry =
            nlohmann::json{{"group", group}, {"devices", nlohmann::json::array()}};
        std::vector<std::string> devices;
        if (list_dir(sys + "/kernel/iommu_groups/" + group + "/devices", devices)) {
            entry["devices"] = devices;
        }
        iommu.push_back(std::move(entry));
    }
    add_status(snapshot, "iommu", sys + "/kernel/iommu_groups", ok, "missing", "", now);
    return iommu;
}

nlohmann::json collect_dev_entries(const std::string& base_path, std::string_view id,
                                   std::initializer_list<const char*> attrs,
                                   std::string_view prefix, bool label_attr, HostSnapshot& snapshot,
                                   std::uint64_t now) {
    nlohmann::json entries = nlohmann::json::array();
    std::vector<std::string> names;
    const bool ok = list_dir(base_path, names);
    for (const std::string& name : names) {
        if (!prefix.empty() && name.rfind(prefix, 0U) != 0U) {
            continue;
        }
        nlohmann::json entry = nlohmann::json{{"name", name}};
        for (const char* attr : attrs) {
            const ReadResult r = read_file(base_path + "/" + name + "/" + attr, 4096U);
            if (!r.ok) {
                continue;
            }
            entry[label_attr ? "label" : attr] = trim(r.content);
        }
        entries.push_back(std::move(entry));
    }
    add_status(snapshot, std::string(id), base_path, ok, "missing", "", now);
    return entries;
}

nlohmann::json collect_dmi(const std::string& sys, HostSnapshot& snapshot, std::uint64_t now) {
    nlohmann::json dmi = nlohmann::json::object();
    std::string dmi_base = sys + "/class/dmi/id";
    std::vector<std::string> attrs;
    if (!list_dir(dmi_base, attrs)) {
        dmi_base = sys + "/devices/virtual/dmi/id";
        if (!list_dir(dmi_base, attrs)) {
            add_status(snapshot, "dmi", dmi_base, false, "missing", "", now);
            return dmi;
        }
    }
    for (const std::string& attr : attrs) {
        const ReadResult r = read_file(dmi_base + "/" + attr, 4096U);
        if (r.ok) {
            dmi[attr] = trim(r.content);
        }
    }
    add_status(snapshot, "dmi", dmi_base, true, "none", "", now);
    return dmi;
}

void collect_inventory(HostCollector::Impl& impl, HostSnapshot& snapshot, std::uint64_t now) {
    nlohmann::json section = nlohmann::json::object();
    const std::string sys = impl.options.sys_root;
    section["iommu"] = collect_iommu(sys, snapshot, now);
    section["nvme"] = collect_dev_entries(sys + "/class/nvme", "nvme",
                                          {"model", "serial", "state", "firmware_rev"}, "nvme",
                                          false, snapshot, now);
    section["iio"] =
        collect_dev_entries(sys + "/bus/iio/devices", "iio", {"name"}, "", true, snapshot, now);
    section["ptp"] =
        collect_dev_entries(sys + "/class/ptp", "ptp", {"clock_name"}, "", false, snapshot, now);
    section["usb"] = collect_dev_entries(sys + "/bus/usb/devices", "usb",
                                         {"idVendor", "idProduct", "product", "manufacturer"}, "",
                                         false, snapshot, now);
    section["block"] =
        collect_dev_entries(sys + "/block", "block", {"size", "device/model", "queue/rotational"},
                            "", false, snapshot, now);
    section["net"] =
        collect_dev_entries(sys + "/class/net", "net", {"address", "operstate", "mtu", "speed"}, "",
                            false, snapshot, now);
    section["dmi"] = collect_dmi(sys, snapshot, now);
    impl.inventory_cache = std::move(section);
    impl.last_inventory_mono_ns = now;
}

} // namespace

HostSnapshot HostCollector::collect(std::uint64_t now_mono_ns) {
    const std::uint64_t now = now_mono_ns == 0U ? current_mono_ns() : now_mono_ns;
    HostSnapshot snapshot{};
    snapshot.generated_mono_ns = now;
    Impl& impl = *impl_;
    const bool refresh_cpu = impl.last_cpu_mono_ns == 0U || now < impl.last_cpu_mono_ns ||
                             now - impl.last_cpu_mono_ns >= 1000000000ULL;
    if (refresh_cpu) {
        collect_cpu_section(impl, snapshot, now);
    } else {
        snapshot.cpu = impl.cpu_cache;
        add_status(snapshot, "cpu", impl.options.proc_root + "/cpuinfo", true, "none", "", now);
    }
    collect_interrupts(impl, snapshot, now);
    const bool refresh_sensors = impl.last_sensor_mono_ns == 0U || now < impl.last_sensor_mono_ns ||
                                 now - impl.last_sensor_mono_ns >= 5000000000ULL;
    if (refresh_sensors) {
        collect_sensors(impl, snapshot, now);
    }
    const bool refresh_inventory = impl.last_inventory_mono_ns == 0U ||
                                   now < impl.last_inventory_mono_ns ||
                                   now - impl.last_inventory_mono_ns >= 60000000000ULL;
    if (refresh_inventory) {
        collect_inventory(impl, snapshot, now);
    }
    snapshot.cpu = impl.cpu_cache;
    snapshot.sensors = impl.sensor_cache;
    snapshot.inventory = impl.inventory_cache;
    snapshot.warnings.insert(snapshot.warnings.end(), impl.sensor_warnings.begin(),
                             impl.sensor_warnings.end());
    snapshot.warnings.insert(snapshot.warnings.end(), impl.inventory_warnings.begin(),
                             impl.inventory_warnings.end());
    return snapshot;
}

} // namespace nexigen::observe
