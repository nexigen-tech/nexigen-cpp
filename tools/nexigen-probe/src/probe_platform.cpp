// nexigen::tools::probe — read-only Linux syscall facade.
#include "nexigen/tools/probe/probe_platform.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <linux/bpf.h>
#include <linux/capability.h>
#include <linux/perf_event.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include <nexigen/tools/probe/protocol/probe_degradation_reason.hpp>

namespace nexigen::tools::probe {

namespace {

using protocol::ProbeDegradationReason;

core::ErrorCode map_errno(int error) noexcept {
    switch (error) {
        case EACCES:
        case EPERM:      return core::ErrorCode::SecurityError;
        case ENOENT:
        case ENODEV:     return core::ErrorCode::NotFound;
        case EINVAL:
        case ENOSYS:
        case EOPNOTSUPP: return core::ErrorCode::UnsupportedFormat;
        case ENOMEM:
        case ENOSPC:
        case EMFILE:
        case ENFILE:     return core::ErrorCode::ResourceExhausted;
        default:         return core::ErrorCode::SystemError;
    }
}

} // namespace

std::uint8_t probe_reason_from_error(core::ErrorCode code) noexcept {
    switch (code) {
        case core::ErrorCode::SecurityError:
            return static_cast<std::uint8_t>(ProbeDegradationReason::PermissionDenied);
        case core::ErrorCode::NotFound:
            return static_cast<std::uint8_t>(ProbeDegradationReason::HardwareMissing);
        case core::ErrorCode::UnsupportedFormat:
            return static_cast<std::uint8_t>(ProbeDegradationReason::KernelUnsupported);
        case core::ErrorCode::ResourceExhausted:
            return static_cast<std::uint8_t>(ProbeDegradationReason::ResourceExhausted);
        default: return static_cast<std::uint8_t>(ProbeDegradationReason::InternalError);
    }
}

core::Result<int, core::ErrorCode> LinuxProbePlatform::open_readonly(const std::string& path,
                                                                     bool directory) {
    if (path.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    int flags = O_RDONLY | O_CLOEXEC;
    if (directory) {
        flags |= O_DIRECTORY;
    }
    const int fd = ::open(path.c_str(), flags);
    if (fd < 0) {
        return std::unexpected(map_errno(errno));
    }
    return fd;
}

void LinuxProbePlatform::close_fd(int fd) noexcept {
    if (fd >= 0) {
        static_cast<void>(::close(fd));
    }
}

core::Result<std::string, core::ErrorCode> LinuxProbePlatform::read_file(const std::string& path,
                                                                         std::size_t max_bytes) {
    const auto opened = open_readonly(path, false);
    if (!opened) {
        return std::unexpected(opened.error());
    }
    const int fd = *opened;
    std::string content;
    content.reserve(std::min<std::size_t>(max_bytes, 4096));
    std::array<char, 4096> buffer{};
    while (true) {
        const ssize_t got = ::read(fd, buffer.data(), buffer.size());
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            const auto code = map_errno(errno);
            close_fd(fd);
            return std::unexpected(code);
        }
        if (got == 0) {
            break;
        }
        if (content.size() + static_cast<std::size_t>(got) > max_bytes) {
            close_fd(fd);
            return std::unexpected(core::ErrorCode::ResourceExhausted);
        }
        content.append(buffer.data(), static_cast<std::size_t>(got));
    }
    close_fd(fd);
    return content;
}

core::Result<std::size_t, core::ErrorCode>
LinuxProbePlatform::read_small_file(const char* path, std::span<char> out) {
    if (path == nullptr || path[0] == '\0') {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return std::unexpected(map_errno(errno));
    }
    std::size_t total = 0;
    while (total < out.size()) {
        const ssize_t got = ::read(fd, out.data() + total, out.size() - total);
        if (got < 0) {
            if (errno == EINTR) continue;
            const auto code = map_errno(errno);
            close_fd(fd);
            return std::unexpected(code);
        }
        if (got == 0) {
            break;
        }
        total += static_cast<std::size_t>(got);
    }
    if (total == out.size()) {
        char probe = 0;
        const ssize_t extra = ::read(fd, &probe, 1);
        if (extra > 0) {
            close_fd(fd);
            return std::unexpected(core::ErrorCode::ResourceExhausted);
        }
    }
    close_fd(fd);
    return total;
}

core::Result<std::size_t, core::ErrorCode>
LinuxProbePlatform::read_fd(int fd, std::span<std::uint8_t> buffer) {
    const ssize_t got = ::read(fd, buffer.data(), buffer.size());
    if (got < 0) {
        return std::unexpected(map_errno(errno));
    }
    return static_cast<std::size_t>(got);
}

core::Result<ProbeFileInfo, core::ErrorCode>
LinuxProbePlatform::lstat_path(const std::string& path) {
    struct stat info{};
    if (::lstat(path.c_str(), &info) != 0) {
        return std::unexpected(map_errno(errno));
    }
    ProbeFileInfo out{};
    out.exists = true;
    out.is_directory = S_ISDIR(info.st_mode);
    out.is_socket = S_ISSOCK(info.st_mode);
    out.is_regular = S_ISREG(info.st_mode);
    out.mode = info.st_mode & 07777U;
    out.uid = info.st_uid;
    out.gid = info.st_gid;
    out.inode = static_cast<std::uint64_t>(info.st_ino);
    return out;
}

core::Result<std::vector<std::string>, core::ErrorCode>
LinuxProbePlatform::list_dir(const std::string& path, std::size_t max_entries) {
    DIR* dir = ::opendir(path.c_str());
    if (dir == nullptr) {
        return std::unexpected(map_errno(errno));
    }
    std::vector<std::string> entries;
    while (true) {
        errno = 0;
        const struct dirent* entry = ::readdir(dir);
        if (entry == nullptr) {
            if (errno != 0) {
                const auto code = map_errno(errno);
                static_cast<void>(::closedir(dir));
                return std::unexpected(code);
            }
            break;
        }
        const std::string name(entry->d_name);
        if (name == "." || name == "..") {
            continue;
        }
        if (entries.size() >= max_entries) {
            static_cast<void>(::closedir(dir));
            return std::unexpected(core::ErrorCode::ResourceExhausted);
        }
        entries.push_back(name);
    }
    static_cast<void>(::closedir(dir));
    std::sort(entries.begin(), entries.end());
    return entries;
}

core::Result<std::string, core::ErrorCode> LinuxProbePlatform::read_link(const std::string& path) {
    std::array<char, 4096> buffer{};
    const ssize_t size = ::readlink(path.c_str(), buffer.data(), buffer.size() - 1);
    if (size < 0) {
        return std::unexpected(map_errno(errno));
    }
    return std::string(buffer.data(), static_cast<std::size_t>(size));
}

std::int64_t LinuxProbePlatform::monotonic_raw_ns() const noexcept {
    struct timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
        return 0;
    }
    return static_cast<std::int64_t>(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}

bool LinuxProbePlatform::read_utc_ns(std::uint64_t& out) const noexcept {
    struct timespec ts{};
    if (::clock_gettime(CLOCK_REALTIME, &ts) != 0) {
        return false;
    }
    out = static_cast<std::uint64_t>(ts.tv_sec) * 1000000000ULL +
          static_cast<std::uint64_t>(ts.tv_nsec);
    return true;
}

void LinuxProbePlatform::sleep_until(std::int64_t deadline_ns,
                                     const std::atomic<bool>& stop_flag) noexcept {
    while (!stop_flag.load(std::memory_order_acquire)) {
        const std::int64_t now = monotonic_raw_ns();
        if (now >= deadline_ns) {
            return;
        }
        const std::uint64_t remaining = static_cast<std::uint64_t>(deadline_ns - now);
        const auto chunk = std::min<std::uint64_t>(remaining, 50000000ULL);
        struct timespec ts{};
        ts.tv_sec = static_cast<time_t>(chunk / 1000000000ULL);
        ts.tv_nsec = static_cast<long>(chunk % 1000000000ULL);
        static_cast<void>(::clock_nanosleep(CLOCK_MONOTONIC_RAW, 0, &ts, nullptr));
    }
}

std::uint32_t LinuxProbePlatform::geteuid() const noexcept {
    return ::geteuid();
}
std::uint32_t LinuxProbePlatform::getegid() const noexcept {
    return ::getegid();
}
std::uint32_t LinuxProbePlatform::getpid() const noexcept {
    return static_cast<std::uint32_t>(::getpid());
}

core::Result<std::array<std::uint64_t, 8>, core::ErrorCode>
LinuxProbePlatform::read_capabilities() {
    __user_cap_header_struct header{};
    header.version = _LINUX_CAPABILITY_VERSION_3;
    header.pid = 0;
    std::array<__user_cap_data_struct, 2> data{};
    if (::syscall(SYS_capget, &header, data.data()) != 0) {
        return std::unexpected(map_errno(errno));
    }
    std::array<std::uint64_t, 8> words{};
    words[0] = static_cast<std::uint64_t>(data[0].effective) |
               (static_cast<std::uint64_t>(data[1].effective) << 32U);
    words[1] = static_cast<std::uint64_t>(data[0].permitted) |
               (static_cast<std::uint64_t>(data[1].permitted) << 32U);
    words[2] = static_cast<std::uint64_t>(data[0].inheritable) |
               (static_cast<std::uint64_t>(data[1].inheritable) << 32U);
    words[3] = 0;
    return words;
}

core::Status LinuxProbePlatform::write_capabilities(const std::array<std::uint64_t, 8>& words) {
    __user_cap_header_struct header{};
    header.version = _LINUX_CAPABILITY_VERSION_3;
    header.pid = 0;
    std::array<__user_cap_data_struct, 2> data{};
    data[0].effective = static_cast<std::uint32_t>(words[0]);
    data[0].permitted = static_cast<std::uint32_t>(words[1]);
    data[0].inheritable = static_cast<std::uint32_t>(words[2]);
    data[1].effective = static_cast<std::uint32_t>(words[0] >> 32U);
    data[1].permitted = static_cast<std::uint32_t>(words[1] >> 32U);
    data[1].inheritable = static_cast<std::uint32_t>(words[2] >> 32U);
    if (::syscall(SYS_capset, &header, data.data()) != 0) {
        return std::unexpected(map_errno(errno));
    }
    return {};
}

core::Result<std::uint64_t, core::ErrorCode> LinuxProbePlatform::read_ambient_capabilities() {
    std::uint64_t ambient = 0;
    for (std::uint32_t cap = 0; cap < 64U; ++cap) {
        errno = 0;
        const int set = ::prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_IS_SET,
                                static_cast<unsigned long>(cap), 0UL, 0UL);
        if (set == 1) {
            ambient |= (1ULL << cap);
            continue;
        }
        if (set == 0) continue;
        if (errno == EINVAL || errno == ENOSYS) return ambient;
        return std::unexpected(map_errno(errno));
    }
    return ambient;
}

core::Status LinuxProbePlatform::clear_ambient_capabilities() {
    if (::prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0UL, 0UL, 0UL) == 0) return {};
    if (errno == EINVAL || errno == ENOSYS) return {};
    return std::unexpected(map_errno(errno));
}

core::Status LinuxProbePlatform::drop_bounding_capability(std::uint32_t capability) {
    if (::prctl(PR_CAPBSET_DROP, capability, 0, 0, 0) != 0) {
        if (errno == EINVAL || errno == EPERM) {
            return std::unexpected(core::ErrorCode::SecurityError);
        }
        return std::unexpected(map_errno(errno));
    }
    return {};
}

core::Status LinuxProbePlatform::set_no_new_privs() {
    if (::prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) {
        return std::unexpected(map_errno(errno));
    }
    return {};
}

core::Status LinuxProbePlatform::setresgid_setresuid(std::uint32_t gid, std::uint32_t uid) {
    if (gid != 0 && ::setresgid(static_cast<gid_t>(gid), static_cast<gid_t>(gid),
                                static_cast<gid_t>(gid)) != 0) {
        return std::unexpected(map_errno(errno));
    }
    if (uid != 0 && ::setresuid(static_cast<uid_t>(uid), static_cast<uid_t>(uid),
                                static_cast<uid_t>(uid)) != 0) {
        return std::unexpected(map_errno(errno));
    }
    return {};
}

core::Result<std::pair<std::uint64_t, std::uint64_t>, core::ErrorCode>
LinuxProbePlatform::get_rlimit(int resource) {
    struct rlimit limit{};
    if (::getrlimit(resource, &limit) != 0) {
        return std::unexpected(map_errno(errno));
    }
    const auto convert = [](rlim_t value) -> std::uint64_t {
        if (value == RLIM_INFINITY) {
            return UINT64_MAX;
        }
        return static_cast<std::uint64_t>(value);
    };
    return std::make_pair(convert(limit.rlim_cur), convert(limit.rlim_max));
}

core::Status LinuxProbePlatform::set_rlimit(int resource, std::uint64_t limit) {
    struct rlimit current{};
    if (::getrlimit(resource, &current) != 0) {
        return std::unexpected(map_errno(errno));
    }
    struct rlimit next = current;
    next.rlim_cur = static_cast<rlim_t>(limit);
    if (::setrlimit(resource, &next) != 0) {
        return std::unexpected(map_errno(errno));
    }
    return {};
}

core::Result<int, core::ErrorCode>
LinuxProbePlatform::perf_event_open(const struct perf_event_attr& attr, int pid, int cpu,
                                    int group_fd, unsigned long flags) {
    const int fd =
        static_cast<int>(::syscall(SYS_perf_event_open, &attr, pid, cpu, group_fd, flags));
    if (fd < 0) {
        return std::unexpected(map_errno(errno));
    }
    return fd;
}

core::Result<int, core::ErrorCode> LinuxProbePlatform::bpf_syscall(int cmd, const void* attr,
                                                                   unsigned int size) {
    const int fd = static_cast<int>(::syscall(SYS_bpf, cmd, attr, size));
    if (fd < 0) {
        return std::unexpected(map_errno(errno));
    }
    return fd;
}

core::Result<int, core::ErrorCode> LinuxProbePlatform::ioctl_read(int fd, unsigned long request,
                                                                  void* arg) {
    const int result = ::ioctl(fd, request, arg);
    if (result < 0) {
        return std::unexpected(map_errno(errno));
    }
    return result;
}

core::Status LinuxProbePlatform::apply_self(const runtime::ThreadSpec& spec,
                                            runtime::ThreadApplyReport& report) {
    return runtime::apply_thread_spec_self(spec, report);
}

} // namespace nexigen::tools::probe
