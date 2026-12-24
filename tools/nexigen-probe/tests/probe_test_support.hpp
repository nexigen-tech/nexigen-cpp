// Shared test support for nexigen-probe tests (fake platform, checks).
#pragma once

#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <linux/bpf.h>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <unistd.h>
#include <vector>

#include <nexigen/tools/probe/probe_platform.hpp>

namespace probe_test {

inline int failures = 0;
inline void check(bool condition, const char* text, int line) {
    if (!condition) {
        std::fprintf(stderr, "FAIL line %d: %s\n", line, text);
        ++failures;
    }
}

struct PerfOpenCall {
    perf_event_attr attr{};
    int pid = 0;
    int cpu = 0;
    int group_fd = -1;
    unsigned long flags = 0;
    int fd = -1;
};

class FakeProbePlatform final : public nexigen::tools::probe::ProbePlatform {
public:
    using ResultInt = nexigen::core::Result<int, nexigen::core::ErrorCode>;
    using Status = nexigen::core::Status;

    std::map<std::string, std::string> files;
    std::map<std::string, std::vector<std::string>> dirs;
    std::map<std::string, nexigen::tools::probe::ProbeFileInfo> stats;
    std::map<std::string, std::string> links;
    std::map<std::string, nexigen::core::ErrorCode> read_errors;
    std::map<std::string, nexigen::core::ErrorCode> open_errors;
    std::vector<std::string> opened_paths;
    std::vector<std::string> read_paths;
    std::vector<std::string> closed_fd_log;
    std::map<int, std::deque<std::vector<std::uint8_t>>> fd_reads;

    std::array<std::uint64_t, 8> caps{};
    std::uint32_t euid_value = 1000;
    std::uint32_t egid_value = 1000;
    std::uint32_t pid_value = 4242;
    bool utc_ok = true;
    bool sleep_realtime = false;
    bool disable_tracing = false;
    std::atomic<std::int64_t> clock_ns{1000000};
    std::atomic<int> sleep_count{0};
    mutable std::mutex mutex_;

    std::vector<PerfOpenCall> perf_opens;
    std::map<std::uint64_t, nexigen::core::ErrorCode> perf_open_errors;
    std::vector<nexigen::runtime::ThreadSpec> applied_specs;
    std::function<bool(const nexigen::runtime::ThreadSpec&)> apply_handler;
    int apply_fail_count = 0;

    std::vector<std::array<std::uint64_t, 8>> cap_writes;
    std::vector<std::uint32_t> bounding_drops;
    std::uint64_t ambient_caps = 0;
    bool ambient_cleared = false;
    bool enforce_capability_order = false;
    bool no_new_privs = false;
    std::uint32_t dropped_gid = 0;
    std::uint32_t dropped_uid = 0;

    std::map<int, std::pair<std::uint64_t, std::uint64_t>> rlimits;
    std::vector<std::pair<int, std::uint64_t>> rlimit_sets;

    std::vector<int> bpf_calls;
    std::function<ResultInt(int, const void*, unsigned)> bpf_handler;

    std::vector<unsigned long> ioctl_requests;
    std::function<ResultInt(int, unsigned long, void*)> ioctl_handler;

    int next_fd = 100;

    static constexpr std::uint64_t cap_bit(std::uint32_t cap) { return 1ULL << cap; }

    void add_file(const std::string& path, const std::string& content) {
        files[path] = content;
        nexigen::tools::probe::ProbeFileInfo info{};
        info.exists = true;
        info.is_regular = true;
        info.mode = 0644;
        info.uid = euid_value;
        info.gid = egid_value;
        info.inode = stats.size() + 1;
        stats[path] = info;
    }
    void add_dir(const std::string& path, const std::vector<std::string>& entries = {}) {
        dirs[path] = entries;
        nexigen::tools::probe::ProbeFileInfo info{};
        info.exists = true;
        info.is_directory = true;
        info.mode = 0755;
        info.uid = euid_value;
        info.gid = egid_value;
        info.inode = stats.size() + 1;
        stats[path] = info;
    }
    void add_stat(const std::string& path, nexigen::tools::probe::ProbeFileInfo info) {
        info.exists = true;
        if (info.inode == 0) info.inode = stats.size() + 1;
        stats[path] = info;
    }
    void add_socket(const std::string& path) {
        nexigen::tools::probe::ProbeFileInfo info{};
        info.exists = true;
        info.is_socket = true;
        info.mode = 0660;
        info.uid = euid_value;
        info.gid = egid_value;
        add_stat(path, info);
    }

    int alloc_fd() { return next_fd++; }

    ResultInt open_readonly(const std::string& path, bool /*directory*/) override {
        std::lock_guard<std::mutex> lock(mutex_);
        opened_paths.push_back(path);
        if (const auto it = open_errors.find(path); it != open_errors.end()) {
            return std::unexpected(it->second);
        }
        if (path == "/proc/self/cgroup" || path == "/sys/fs/resctrl/info/L3_MON/mon_features") {
            return next_fd++;
        }
        return next_fd++;
    }
    void close_fd(int fd) noexcept override {
        std::lock_guard<std::mutex> lock(mutex_);
        closed_fd_log.push_back(std::to_string(fd));
    }

    nexigen::core::Result<std::string, nexigen::core::ErrorCode>
    read_file_impl(const std::string& path) {
        std::lock_guard<std::mutex> lock(mutex_);
        read_paths.push_back(path);
        if (const auto it = read_errors.find(path); it != read_errors.end()) {
            return std::unexpected(it->second);
        }
        const auto it = files.find(path);
        if (it == files.end()) {
            return std::unexpected(nexigen::core::ErrorCode::NotFound);
        }
        return it->second;
    }

    nexigen::core::Result<std::string, nexigen::core::ErrorCode>
    read_file(const std::string& path, std::size_t max_bytes) override {
        auto read = read_file_impl(path);
        if (!read) return std::unexpected(read.error());
        if (read->size() > max_bytes)
            return std::unexpected(nexigen::core::ErrorCode::ResourceExhausted);
        return *read;
    }
    nexigen::core::Result<std::size_t, nexigen::core::ErrorCode>
    read_small_file(const char* path, std::span<char> out) override {
        if (disable_tracing) {
            std::lock_guard<std::mutex> lock(mutex_);
            const std::string key = path == nullptr ? "" : path;
            if (const auto error = read_errors.find(key); error != read_errors.end()) {
                return std::unexpected(error->second);
            }
            const auto it = files.find(key);
            if (it == files.end()) return std::unexpected(nexigen::core::ErrorCode::NotFound);
            if (it->second.size() > out.size()) {
                return std::unexpected(nexigen::core::ErrorCode::ResourceExhausted);
            }
            std::memcpy(out.data(), it->second.data(), it->second.size());
            return it->second.size();
        }
        auto read = read_file_impl(path == nullptr ? "" : path);
        if (!read) return std::unexpected(read.error());
        if (read->size() > out.size())
            return std::unexpected(nexigen::core::ErrorCode::ResourceExhausted);
        std::memcpy(out.data(), read->data(), read->size());
        return read->size();
    }
    nexigen::core::Result<std::size_t, nexigen::core::ErrorCode>
    read_fd(int fd, std::span<std::uint8_t> buffer) override {
        const auto it = fd_reads.find(fd);
        if (it == fd_reads.end() || it->second.empty()) {
            return std::unexpected(nexigen::core::ErrorCode::NotFound);
        }
        const auto data = std::move(it->second.front());
        it->second.pop_front();
        if (data.size() > buffer.size())
            return std::unexpected(nexigen::core::ErrorCode::ResourceExhausted);
        std::memcpy(buffer.data(), data.data(), data.size());
        return data.size();
    }
    nexigen::core::Result<nexigen::tools::probe::ProbeFileInfo, nexigen::core::ErrorCode>
    lstat_path(const std::string& path) override {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = stats.find(path);
        if (it == stats.end()) return std::unexpected(nexigen::core::ErrorCode::NotFound);
        return it->second;
    }
    nexigen::core::Result<std::vector<std::string>, nexigen::core::ErrorCode>
    list_dir(const std::string& path, std::size_t max_entries) override {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = dirs.find(path);
        if (it == dirs.end()) return std::unexpected(nexigen::core::ErrorCode::NotFound);
        if (it->second.size() > max_entries) {
            return std::unexpected(nexigen::core::ErrorCode::ResourceExhausted);
        }
        return it->second;
    }
    nexigen::core::Result<std::string, nexigen::core::ErrorCode>
    read_link(const std::string& path) override {
        const auto it = links.find(path);
        if (it == links.end()) return std::unexpected(nexigen::core::ErrorCode::NotFound);
        return it->second;
    }
    std::int64_t monotonic_raw_ns() const noexcept override { return clock_ns.load(); }
    bool read_utc_ns(std::uint64_t& out) const noexcept override {
        if (!utc_ok) return false;
        out = static_cast<std::uint64_t>(clock_ns.load()) + 1000ULL;
        return true;
    }
    void sleep_until(std::int64_t deadline_ns,
                     const std::atomic<bool>& stop_flag) noexcept override {
        sleep_count.fetch_add(1);
        const std::int64_t target = deadline_ns;
        if (!sleep_realtime) {
            std::int64_t current = clock_ns.load();
            while (target > current && !clock_ns.compare_exchange_weak(current, target)) {}
            ::usleep(1000);
            return;
        }
        while (!stop_flag.load(std::memory_order_acquire)) {
            const std::int64_t current = clock_ns.load();
            if (current >= target) break;
            const std::int64_t step = std::min<std::int64_t>(target - current, 1000000LL);
            clock_ns.store(current + step);
            ::usleep(1000);
        }
    }
    std::uint32_t geteuid() const noexcept override { return euid_value; }
    std::uint32_t getegid() const noexcept override { return egid_value; }
    std::uint32_t getpid() const noexcept override { return pid_value; }

    nexigen::core::Result<std::array<std::uint64_t, 8>, nexigen::core::ErrorCode>
    read_capabilities() override {
        return caps;
    }
    Status write_capabilities(const std::array<std::uint64_t, 8>& words) override {
        if (enforce_capability_order && (words[0] & ~words[1]) != 0U) {
            return std::unexpected(nexigen::core::ErrorCode::SecurityError);
        }
        cap_writes.push_back(words);
        caps = words;
        return {};
    }
    nexigen::core::Result<std::uint64_t, nexigen::core::ErrorCode>
    read_ambient_capabilities() override {
        return ambient_caps;
    }
    Status clear_ambient_capabilities() override {
        ambient_cleared = true;
        ambient_caps = 0;
        return {};
    }
    Status drop_bounding_capability(std::uint32_t capability) override {
        if (enforce_capability_order && (caps[0] & (1ULL << 8U)) == 0U) {
            return std::unexpected(nexigen::core::ErrorCode::SecurityError);
        }
        bounding_drops.push_back(capability);
        return {};
    }
    Status set_no_new_privs() override {
        no_new_privs = true;
        return {};
    }
    Status setresgid_setresuid(std::uint32_t gid, std::uint32_t uid) override {
        if (enforce_capability_order) {
            if (gid != 0U && (caps[0] & (1ULL << 6U)) == 0U) {
                return std::unexpected(nexigen::core::ErrorCode::SecurityError);
            }
            if (uid != 0U && (caps[0] & (1ULL << 7U)) == 0U) {
                return std::unexpected(nexigen::core::ErrorCode::SecurityError);
            }
        }
        dropped_gid = gid;
        dropped_uid = uid;
        if (gid != 0) egid_value = gid;
        if (uid != 0) euid_value = uid;
        return {};
    }
    nexigen::core::Result<std::pair<std::uint64_t, std::uint64_t>, nexigen::core::ErrorCode>
    get_rlimit(int resource) override {
        const auto it = rlimits.find(resource);
        if (it == rlimits.end()) return std::make_pair(UINT64_MAX, UINT64_MAX);
        return it->second;
    }
    Status set_rlimit(int resource, std::uint64_t limit) override {
        rlimit_sets.emplace_back(resource, limit);
        auto& entry = rlimits[resource];
        if (entry.second == 0) entry.second = UINT64_MAX;
        if (limit > entry.second) return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
        entry.first = limit;
        return {};
    }
    ResultInt perf_event_open(const perf_event_attr& attr, int pid, int cpu, int group_fd,
                              unsigned long flags) override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (const auto it = perf_open_errors.find(attr.config); it != perf_open_errors.end()) {
            perf_opens.push_back(PerfOpenCall{attr, pid, cpu, group_fd, flags, -1});
            return std::unexpected(it->second);
        }
        const int fd = next_fd++;
        perf_opens.push_back(PerfOpenCall{attr, pid, cpu, group_fd, flags, fd});
        return fd;
    }
    ResultInt bpf_syscall(int cmd, const void* attr, unsigned int size) override {
        if (!disable_tracing) bpf_calls.push_back(cmd);
        if (bpf_handler) return bpf_handler(cmd, attr, size);
        if (cmd == BPF_MAP_CREATE || cmd == BPF_PROG_LOAD || cmd == BPF_RAW_TRACEPOINT_OPEN) {
            return next_fd++;
        }
        return 0;
    }
    ResultInt ioctl_read(int fd, unsigned long request, void* arg) override {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!disable_tracing) ioctl_requests.push_back(request);
        if (ioctl_handler) return ioctl_handler(fd, request, arg);
        return 0;
    }
    Status apply_self(const nexigen::runtime::ThreadSpec& spec,
                      nexigen::runtime::ThreadApplyReport& /*report*/) override {
        std::lock_guard<std::mutex> lock(mutex_);
        applied_specs.push_back(spec);
        if (apply_handler && !apply_handler(spec)) {
            return std::unexpected(nexigen::core::ErrorCode::SystemError);
        }
        if (apply_fail_count > 0) {
            --apply_fail_count;
            return std::unexpected(nexigen::core::ErrorCode::SystemError);
        }
        return {};
    }
};

inline std::vector<std::uint8_t> make_perf_group_read(const std::vector<std::uint64_t>& values,
                                                      std::uint64_t time_enabled,
                                                      std::uint64_t time_running) {
    std::vector<std::uint8_t> out(24U + values.size() * 8U, 0);
    auto put = [&](std::size_t offset, std::uint64_t v) {
        for (std::size_t i = 0; i < 8U; ++i) {
            out[offset + i] =
                static_cast<std::uint8_t>((v >> (8U * static_cast<unsigned>(i))) & 0xFFU);
        }
    };
    put(0, values.size());
    put(8, time_enabled);
    put(16, time_running);
    for (std::size_t i = 0; i < values.size(); ++i)
        put(24U + i * 8U, values[i]);
    return out;
}

} // namespace probe_test

#define NX_CHECK(condition) ::probe_test::check(!!(condition), #condition, __LINE__)
