// nexigen::exec — cold-path child setup primitives (change
// raise-aggregate-coverage, task 3.2).
#include <nexigen/exec/process/detail/child_setup.hpp>

#include <cerrno>
#include <string>

#include <fcntl.h>
#include <grp.h>
#include <linux/capability.h>
#include <strings.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <unistd.h>

#include <nexigen/core/fault_injection.hpp>
#include <nexigen/core/integrity/sha256.hpp>
#include <nexigen/exec/instance/instance_settings.hpp>

namespace nexigen::exec::detail {

core::Status verify_executable_trust(const std::vector<std::string>& command,
                                     const StartOptions& options) noexcept {
    if (options.expected_executable_digest.empty()) {
        return {};
    }
    if (command.front().empty() || command.front().front() != '/') {
        return std::unexpected(core::ErrorCode::SecurityError);
    }
    const auto digest = core::integrity::sha256_file(command.front());
    if (!digest || ::strcasecmp(digest->c_str(), options.expected_executable_digest.c_str()) != 0) {
        return std::unexpected(core::ErrorCode::SecurityError);
    }
    return {};
}

core::Status prepare_working_directory(const StartOptions& options) noexcept {
    if (options.working_dir.empty()) {
        return {};
    }
    return create_artifact_dir(options.working_dir);
}

int apply_child_cgroup(const StartOptions& options) noexcept {
    if (options.cgroup_path.empty()) {
        return 0;
    }
    const std::string path = options.cgroup_path + "/cgroup.procs";
    const int fd = ::open(path.c_str(), O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
        return kChildSetupCgroupFailed;
    }
    constexpr char zero = '0';
    const ssize_t written = ::write(fd, &zero, 1);
    static_cast<void>(::close(fd));
    return written == 1 ? 0 : kChildSetupCgroupFailed;
}

int apply_child_privileged_setup(const StartOptions& options) noexcept {
    bool accounting_degraded = false;
    if (const int cgroup = apply_child_cgroup(options); cgroup != 0) {
        if (options.cgroup_required) {
            return kChildSetupCgroupFailed;
        }
        accounting_degraded = true;
    }
    if (const int capabilities = apply_child_capabilities(options); capabilities != 0) {
        return capabilities;
    }
    if (const int credentials = apply_child_credentials(options); credentials != 0) {
        return credentials;
    }
    return accounting_degraded ? kChildSetupCgroupAccountingDegraded : 0;
}

int apply_child_capabilities(const StartOptions& options) noexcept {
    if (options.allow_rt_priority || ::geteuid() != 0) {
        return 0;
    }
    if (core::fault_injection::fault(
            core::fault_injection::FaultPoint::ExecutionManager_capability) ||
        ::prctl(PR_CAPBSET_DROP, static_cast<unsigned long>(CAP_SYS_NICE), 0UL, 0UL, 0UL) != 0) {
        return 12;
    }
    return 0;
}

int apply_child_credentials(const StartOptions& options) noexcept {
    if (!options.uid.has_value()) {
        return 0;
    }
    const std::uint32_t uid = *options.uid;
    const std::uint32_t gid = options.gid.value_or(*options.uid);
    if (::geteuid() == 0 && ::setgroups(0, nullptr) != 0) {
        return 7;
    }
    if (::setgid(gid) != 0) {
        return 8;
    }
    if (::setuid(uid) != 0) {
        return 9;
    }
    if (::getuid() != uid || ::geteuid() != uid || ::getgid() != gid) {
        return 10;
    }
    return 0;
}

int apply_child_resources(const StartOptions& options) noexcept {
    if (!options.working_dir.empty() && ::chdir(options.working_dir.c_str()) != 0) {
        return 5;
    }
    if (options.memory_limit_bytes != 0U) {
        const rlimit limit{static_cast<rlim_t>(options.memory_limit_bytes),
                           static_cast<rlim_t>(options.memory_limit_bytes)};
        if (::setrlimit(RLIMIT_AS, &limit) != 0) {
            return 6;
        }
    }
    return 0;
}

} // namespace nexigen::exec::detail
