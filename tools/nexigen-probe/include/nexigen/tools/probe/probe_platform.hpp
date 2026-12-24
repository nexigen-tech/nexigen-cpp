// nexigen::tools::probe — read-only syscall facade and test seam.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <linux/perf_event.h>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::tools::probe {

/// @brief Read-only metadata of one host path (from `lstat`).
struct ProbeFileInfo {
    bool exists = false;       ///< Path exists.
    bool is_directory = false; ///< Directory bit.
    bool is_socket = false;    ///< Socket bit.
    bool is_regular = false;   ///< Regular file bit.
    std::uint32_t mode = 0;    ///< Permission/mode bits.
    std::uint32_t uid = 0;     ///< Owner uid.
    std::uint32_t gid = 0;     ///< Owner gid.
    std::uint64_t inode = 0;   ///< Inode number (cgroup id identity).
};

/// @brief Error mapping shared by facade and collectors.
/// @param code Core error code from a syscall wrapper.
/// @return Typed probe degradation reason.
[[nodiscard]] std::uint8_t probe_reason_from_error(nexigen::core::ErrorCode code) noexcept;

/// @brief Read-only host/syscall facade (cold path and test seam).
class ProbePlatform {
public:
    virtual ~ProbePlatform() = default;

    /// @brief Open a host path read-only (`O_RDONLY|O_CLOEXEC`).
    /// @param path Host path.
    /// @param directory Add `O_DIRECTORY`.
    /// @return File descriptor or typed error.
    virtual nexigen::core::Result<int, nexigen::core::ErrorCode>
    open_readonly(const std::string& path, bool directory = false) = 0;

    /// @brief Close a file descriptor.
    /// @param fd Descriptor to close.
    virtual void close_fd(int fd) noexcept = 0;

    /// @brief Read a bounded file (`O_RDONLY|O_CLOEXEC`).
    /// @param path Host path.
    /// @param max_bytes Maximum accepted bytes.
    /// @return File content or typed error.
    virtual nexigen::core::Result<std::string, nexigen::core::ErrorCode>
    read_file(const std::string& path, std::size_t max_bytes) = 0;

    /// @brief Allocation-free bounded read into caller storage (hot-path seam).
    /// @param path Host path (NUL-terminated).
    /// @param out Destination buffer.
    /// @return Bytes read or typed error (ResourceExhausted when file > out).
    virtual nexigen::core::Result<std::size_t, nexigen::core::ErrorCode>
    read_small_file(const char* path, std::span<char> out) = 0;

    /// @brief Read from an open descriptor.
    /// @param fd Open descriptor.
    /// @param buffer Destination bytes.
    /// @return Bytes read or typed error.
    virtual nexigen::core::Result<std::size_t, nexigen::core::ErrorCode>
    read_fd(int fd, std::span<std::uint8_t> buffer) = 0;

    /// @brief `lstat` a host path without mutating it.
    /// @param path Host path.
    /// @return File metadata or typed error.
    virtual nexigen::core::Result<ProbeFileInfo, nexigen::core::ErrorCode>
    lstat_path(const std::string& path) = 0;

    /// @brief List a directory read-only in deterministic order.
    /// @param path Directory path.
    /// @param max_entries Hard entry cap.
    /// @return Entry names or typed error.
    virtual nexigen::core::Result<std::vector<std::string>, nexigen::core::ErrorCode>
    list_dir(const std::string& path, std::size_t max_entries) = 0;

    /// @brief Read a symlink target without following it.
    /// @param path Symlink path.
    /// @return Target text or typed error.
    virtual nexigen::core::Result<std::string, nexigen::core::ErrorCode>
    read_link(const std::string& path) = 0;

    /// @brief `clock_gettime(CLOCK_MONOTONIC_RAW)` in nanoseconds.
    [[nodiscard]] virtual std::int64_t monotonic_raw_ns() const noexcept = 0;

    /// @brief Read UTC wall time (`CLOCK_REALTIME`) when available.
    /// @param out Nanoseconds since Unix epoch.
    /// @return `false` when the clock read fails (sample UTC stays nullable).
    [[nodiscard]] virtual bool read_utc_ns(std::uint64_t& out) const noexcept = 0;

    /// @brief Return a sleep until a monotonic deadline, interruptible by stop.
    /// @param deadline_ns Absolute `CLOCK_MONOTONIC_RAW` deadline.
    /// @param stop_flag Stop flag observed while sleeping.
    virtual void sleep_until(std::int64_t deadline_ns,
                             const std::atomic<bool>& stop_flag) noexcept = 0;

    /// @brief Current effective uid.
    [[nodiscard]] virtual std::uint32_t geteuid() const noexcept = 0;
    /// @brief Current effective gid.
    [[nodiscard]] virtual std::uint32_t getegid() const noexcept = 0;
    /// @brief Current process id.
    [[nodiscard]] virtual std::uint32_t getpid() const noexcept = 0;

    /// @brief Read effective/permitted/inheritable/ambient capability words.
    /// @return Eight 64-bit words `[effective, permitted, inheritable, ambient, section, ...]`.
    virtual nexigen::core::Result<std::array<std::uint64_t, 8>, nexigen::core::ErrorCode>
    read_capabilities() = 0;

    /// @brief Write effective/permitted/inheritable capability words.
    /// @param words Eight words in `read_capabilities` order (ambient unchanged).
    virtual nexigen::core::Status write_capabilities(const std::array<std::uint64_t, 8>& words) = 0;

    /// @brief Read explicit ambient capability bits.
    /// @return Ambient capability mask or typed error.
    virtual nexigen::core::Result<std::uint64_t, nexigen::core::ErrorCode>
    read_ambient_capabilities() = 0;

    /// @brief Clear all ambient capabilities.
    virtual nexigen::core::Status clear_ambient_capabilities() = 0;

    /// @brief Drop one capability from the bounding set.
    /// @param capability Linux capability number.
    virtual nexigen::core::Status drop_bounding_capability(std::uint32_t capability) = 0;

    /// @brief Set `PR_SET_NO_NEW_PRIVS`.
    virtual nexigen::core::Status set_no_new_privs() = 0;

    /// @brief Apply optional uid/gid drop after capability setup.
    /// @param gid New gid (0 keeps current).
    /// @param uid New uid (0 keeps current).
    virtual nexigen::core::Status setresgid_setresuid(std::uint32_t gid, std::uint32_t uid) = 0;

    /// @brief Read a process resource limit (`getrlimit`).
    /// @param resource Linux `RLIMIT_*` constant.
    /// @return Soft/hard limit pair or typed error.
    virtual nexigen::core::Result<std::pair<std::uint64_t, std::uint64_t>, nexigen::core::ErrorCode>
    get_rlimit(int resource) = 0;

    /// @brief Apply a lowering-only process limit (`setrlimit`).
    /// @param resource Linux `RLIMIT_*` constant.
    /// @param limit New soft limit (hard limit is kept).
    virtual nexigen::core::Status set_rlimit(int resource, std::uint64_t limit) = 0;

    /// @brief `perf_event_open` wrapper.
    /// @param attr Perf event attribute.
    /// @param pid Target pid (-1 for per-CPU).
    /// @param cpu Target cpu (-1 for per-process).
    /// @param group_fd Group leader fd or -1.
    /// @param flags Perf open flags.
    /// @return Event fd or typed error.
    virtual nexigen::core::Result<int, nexigen::core::ErrorCode>
    perf_event_open(const struct perf_event_attr& attr, int pid, int cpu, int group_fd,
                    unsigned long flags) = 0;

    /// @brief Raw `bpf()` syscall wrapper (no calls when eBPF is disabled).
    virtual nexigen::core::Result<int, nexigen::core::ErrorCode>
    bpf_syscall(int cmd, const void* attr, unsigned int size) = 0;

    /// @brief Read-only `ioctl(fd, request, arg)` wrapper (NVMe admin allowlist).
    virtual nexigen::core::Result<int, nexigen::core::ErrorCode>
    ioctl_read(int fd, unsigned long request, void* arg) = 0;

    /// @brief Apply per-role thread spec to the calling thread.
    virtual nexigen::core::Status apply_self(const runtime::ThreadSpec& spec,
                                             runtime::ThreadApplyReport& report) = 0;
};

/// @brief Real Linux implementation of the read-only facade.
class LinuxProbePlatform final : public ProbePlatform {
public:
    nexigen::core::Result<int, nexigen::core::ErrorCode>
    open_readonly(const std::string& path, bool directory = false) override;
    void close_fd(int fd) noexcept override;
    nexigen::core::Result<std::string, nexigen::core::ErrorCode>
    read_file(const std::string& path, std::size_t max_bytes) override;
    nexigen::core::Result<std::size_t, nexigen::core::ErrorCode>
    read_small_file(const char* path, std::span<char> out) override;
    nexigen::core::Result<std::size_t, nexigen::core::ErrorCode>
    read_fd(int fd, std::span<std::uint8_t> buffer) override;
    nexigen::core::Result<ProbeFileInfo, nexigen::core::ErrorCode>
    lstat_path(const std::string& path) override;
    nexigen::core::Result<std::vector<std::string>, nexigen::core::ErrorCode>
    list_dir(const std::string& path, std::size_t max_entries) override;
    nexigen::core::Result<std::string, nexigen::core::ErrorCode>
    read_link(const std::string& path) override;
    [[nodiscard]] std::int64_t monotonic_raw_ns() const noexcept override;
    [[nodiscard]] bool read_utc_ns(std::uint64_t& out) const noexcept override;
    void sleep_until(std::int64_t deadline_ns,
                     const std::atomic<bool>& stop_flag) noexcept override;
    [[nodiscard]] std::uint32_t geteuid() const noexcept override;
    [[nodiscard]] std::uint32_t getegid() const noexcept override;
    [[nodiscard]] std::uint32_t getpid() const noexcept override;
    nexigen::core::Result<std::array<std::uint64_t, 8>, nexigen::core::ErrorCode>
    read_capabilities() override;
    nexigen::core::Status write_capabilities(const std::array<std::uint64_t, 8>& words) override;
    nexigen::core::Result<std::uint64_t, nexigen::core::ErrorCode>
    read_ambient_capabilities() override;
    nexigen::core::Status clear_ambient_capabilities() override;
    nexigen::core::Status drop_bounding_capability(std::uint32_t capability) override;
    nexigen::core::Status set_no_new_privs() override;
    nexigen::core::Status setresgid_setresuid(std::uint32_t gid, std::uint32_t uid) override;
    nexigen::core::Result<std::pair<std::uint64_t, std::uint64_t>, nexigen::core::ErrorCode>
    get_rlimit(int resource) override;
    nexigen::core::Status set_rlimit(int resource, std::uint64_t limit) override;
    nexigen::core::Result<int, nexigen::core::ErrorCode>
    perf_event_open(const struct perf_event_attr& attr, int pid, int cpu, int group_fd,
                    unsigned long flags) override;
    nexigen::core::Result<int, nexigen::core::ErrorCode> bpf_syscall(int cmd, const void* attr,
                                                                     unsigned int size) override;
    nexigen::core::Result<int, nexigen::core::ErrorCode> ioctl_read(int fd, unsigned long request,
                                                                    void* arg) override;
    nexigen::core::Status apply_self(const runtime::ThreadSpec& spec,
                                     runtime::ThreadApplyReport& report) override;
};

} // namespace nexigen::tools::probe
