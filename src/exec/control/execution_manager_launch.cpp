// nexigen::exec — execution manager child launch and supervision finalization
// (change decompose-exec; spec execution_manager/process-supervision).
//
// COLD PATH ONLY. Split from `execution_manager.cpp`: owns the supervisor
// context, child setup (`setsid`, stdio, affinity, environment, credentials,
// cgroup), the `fork`/`execvp` handshake and supervision finalization. The
// parent orchestration (`start`/`stop`/`status`, layout preparation and state
// helpers) stays in `execution_manager.cpp`; behavior is unchanged.
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <fcntl.h>
#include <grp.h>
#include <linux/capability.h>
#include <sched.h>
#include <signal.h>
#include <sys/prctl.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/app/app_settings.hpp>
#include <nexigen/core/fault_injection.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/logging/logger_options.hpp>
#include <nexigen/tracing/tracing_settings.hpp>
#include <nexigen/exec/process/detail/child_setup.hpp>
#include <nexigen/exec/resource/detail/cpu_validation.hpp>
#include <nexigen/exec/instance/detail/instance_stop.hpp>
#include <nexigen/exec/process/detail/path_utils.hpp>
#include <nexigen/exec/detail/sys_helpers.hpp>
#include <nexigen/core/integrity/sha256.hpp>
#include <nexigen/exec/process/exit_metadata.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/instance/instance_settings.hpp>
#include <nexigen/exec/resource/resource_metadata.hpp>
#include <nexigen/exec/control/execution_manager.hpp>
#include <nexigen/exec/control/execution_manager_logging.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>

#include "../coverage_flush.hpp"

namespace nexigen::exec {

using detail::attribution;
using detail::child_exit;
using detail::max_path_bytes;
using detail::monotonic_now_ns;
using detail::nanoseconds_per_second;
using detail::read_all;
using detail::read_start_report;
using detail::redirect_to_null;
using detail::rewrite_terminated_by;
using detail::send_group_signal;
using detail::StartReport;
using detail::sleep_ms;
using detail::wait_for_exit_or_settle;
using detail::write_fallback_exit;
using detail::write_start_report;

namespace {

constexpr std::uint64_t timeout_grace_seconds = 5;
constexpr std::uint64_t poll_interval_ms = 20;

/// Wait for the child while enforcing the optional idle timeout. When the
/// deadline expires, run the same SIGTERM → grace → SIGKILL sequence as
/// `ExecutionManager::stop`.
struct SuperviseResult {
    bool reaped{false};
    bool execution_manager_stopped{false};
    /// `status` carries a real waitpid outcome. Only a successful waitpid
    /// sets this: waitpid errors (ECHILD after a foreign reap, and any
    /// error ≠ EINTR) leave it false so callers never fabricate a kid exit
    /// (spec process-supervision "Unreapable child errors do not fabricate
    /// success"; analysis #6).
    bool status_valid{false};
};

[[nodiscard]] SuperviseResult wait_child_blocking(pid_t child, int& status) noexcept {
    SuperviseResult result;
    for (;;) {
        const pid_t wait_result = ::waitpid(child, &status, 0);
        if (wait_result == child) {
            result.reaped = true;
            result.status_valid = true;
            break;
        }
        if (wait_result < 0 && errno == EINTR) {
            continue;
        }
        break;
    }
    return result;
}

[[nodiscard]] bool send_process_signal(pid_t child, int signal) noexcept {
    return ::kill(-child, signal) == 0;
}

[[nodiscard]] SuperviseResult wait_child_deadline(pid_t child, int& status, std::uint64_t timeout_s,
                                                  std::uint64_t start_mono_ns) noexcept {
    SuperviseResult result;
    for (;;) {
        const pid_t wait_result = ::waitpid(child, &status, WNOHANG);
        if (wait_result == child) {
            result.reaped = true;
            result.status_valid = true;
            break;
        }
        if (wait_result < 0 && errno != EINTR) {
            break;
        }
        const std::uint64_t now = monotonic_now_ns();
        if (now != 0 && start_mono_ns != 0 &&
            now - start_mono_ns >= timeout_s * nanoseconds_per_second) {
            result.execution_manager_stopped = true;
            static_cast<void>(send_process_signal(child, SIGTERM));
            const std::uint64_t grace_end =
                monotonic_now_ns() + timeout_grace_seconds * nanoseconds_per_second;
            while (monotonic_now_ns() < grace_end) {
                const pid_t grace_result = ::waitpid(child, &status, WNOHANG);
                if (grace_result == child) {
                    result.reaped = true;
                    result.status_valid = true;
                    break;
                }
                sleep_ms(poll_interval_ms);
            }
            if (!result.reaped) {
                static_cast<void>(send_process_signal(child, SIGKILL));
                // Honest-outcome rule (spec process-supervision
                // "Unreapable child errors do not fabricate success"):
                // an error here (ECHILD — reaped elsewhere; or anything
                // ≠ EINTR) must NOT be presented as a reap with the old
                // standing status. Only a real waitpid success validates.
                const pid_t final_wait = ::waitpid(child, &status, 0);
                if (final_wait == child) {
                    result.reaped = true;
                    result.status_valid = true;
                }
            }
            break;
        }
        sleep_ms(poll_interval_ms);
    }
    return result;
}

[[nodiscard]] SuperviseResult supervise_child(pid_t child, std::uint64_t timeout_s,
                                              std::uint64_t start_mono_ns, int& status) noexcept {
    if (timeout_s == 0) {
        return wait_child_blocking(child, status);
    }
    return wait_child_deadline(child, status, timeout_s, start_mono_ns);
}

void reap_child(pid_t child) noexcept {
    int status = 0;
    while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {}
}

struct SupervisorContext {
    int report_fd{-1};
    int stdout_fd{-1};
    int stderr_fd{-1};
    int null_fd{-1};
    const StartOptions* options{nullptr};
    const app::RunIdentity* resolved{nullptr};
    const std::string* instance_dir{nullptr};
    const std::vector<const char*>* argv{nullptr};
    std::uint64_t timeout_s{0};
    std::string app_name{};
    bool accounting_degraded{false};
    ResourceMetadata metadata{};
};

[[noreturn]] void report_supervisor_failure(
    int report_fd,
    std::int32_t error_code = static_cast<std::int32_t>(core::ErrorCode::SystemError),
    int exit_code = 1) noexcept {
    StartReport report{0, error_code};
    static_cast<void>(write_start_report(report_fd, report));
    static_cast<void>(::close(report_fd));
    child_exit(exit_code);
}

[[nodiscard]] bool setup_exec_pipe(int report_fd, int setup_pipe[2]) noexcept {
    if (::pipe2(setup_pipe, O_CLOEXEC) != 0) {
        report_supervisor_failure(report_fd);
    }
    return true;
}

/// @brief Report a child setup failure and exit.
[[noreturn]] void child_fail_setup(int setup_fd, std::int32_t setup_status) {
    // SIGPIPE shielded (spec process-supervision; analysis #23 —
    // the parent may already have closed the pipe on a failure).
    static_cast<void>(detail::write_all_no_sigpipe(setup_fd, &setup_status, sizeof(setup_status)));
    static_cast<void>(::close(setup_fd));
    child_exit(126);
}

/// @brief Move the child into a new session.
void start_child_session(int setup_fd) {
    if (::setsid() < 0) {
        child_fail_setup(setup_fd, 1);
    }
}

/// @brief Point stdin/stdout/stderr at the configured descriptors.
void redirect_child_stdio(const SupervisorContext& context, int setup_fd) {
    if (::dup2(context.null_fd, STDIN_FILENO) < 0 || ::dup2(context.stdout_fd, STDOUT_FILENO) < 0 ||
        ::dup2(context.stderr_fd, STDERR_FILENO) < 0) {
        child_fail_setup(setup_fd, 1);
    }
    if (context.null_fd > STDERR_FILENO) {
        static_cast<void>(::close(context.null_fd));
    }
    if (context.stdout_fd > STDERR_FILENO) {
        static_cast<void>(::close(context.stdout_fd));
    }
    if (context.stderr_fd > STDERR_FILENO) {
        static_cast<void>(::close(context.stderr_fd));
    }
}

/// @brief Apply affinity and environment entries to the child.
void apply_child_environment(const SupervisorContext& context, int setup_fd) {
    if (!context.options->cpus.empty()) {
        cpu_set_t mask;
        nexigen::runtime::thread_management_detail::fill_native_cpu_set(context.options->cpus,
                                                                        mask);
        if (::sched_setaffinity(0, sizeof(mask), &mask) != 0) {
            child_fail_setup(setup_fd, 2);
        }
    }

    for (const auto& [key, value] : context.options->env) {
        if (::setenv(key.c_str(), value.c_str(), 1) != 0) {
            child_fail_setup(setup_fd, 3);
        }
    }

    if (is_root_function_group(context.options->function_group)) {
        if (context.options->background_cpus.empty()) {
            static_cast<void>(::unsetenv("NEXIGEN_BACKGROUND_CPUS"));
        } else {
            nlohmann::json pool;
            to_json(pool, context.options->background_cpus);
            const std::string value = pool.dump();
            if (::setenv("NEXIGEN_BACKGROUND_CPUS", value.c_str(), 1) != 0) {
                child_fail_setup(setup_fd, 3);
            }
        }
    }

    const app::RunIdentity& resolved = *context.resolved;
    static_cast<void>(::setenv("NEXIGEN_RUN_ID", resolved.run_id.c_str(), 1));
    static_cast<void>(::setenv("NEXIGEN_EXEC_DIR", resolved.run_dir.c_str(), 1));
    static_cast<void>(::setenv("NEXIGEN_APP_NAME", context.app_name.c_str(), 1));
    static_cast<void>(::setenv("NEXIGEN_INSTANCE_ID", resolved.instance_id.c_str(), 1));
    static_cast<void>(::setenv("NEXIGEN_INSTANCE_DIR", context.instance_dir->c_str(), 1));
}

/// @brief Apply the child-only resource and privilege setup.
void apply_child_setup(const SupervisorContext& context, int setup_fd) {
    detail::coverage_flush();
    if (const int resource_status = detail::apply_child_resources(*context.options);
        resource_status != 0) {
        child_fail_setup(setup_fd, resource_status);
    }
    if (const int privileged_status = detail::apply_child_privileged_setup(*context.options);
        privileged_status != 0) {
        if (privileged_status == detail::kChildSetupCgroupAccountingDegraded) {
            const std::int32_t degraded = privileged_status;
            static_cast<void>(detail::write_all_no_sigpipe(setup_fd, &degraded, sizeof(degraded)));
        } else {
            child_fail_setup(setup_fd, privileged_status);
        }
    }
    // Capture the child-setup counters (credentials and capability drop) before
    // exec replaces the image, so the coverage gate can see these branches.
    detail::coverage_flush();
}

/// @brief Replace the child image and report an exec failure.
[[noreturn]] void exec_child(const SupervisorContext& context, int setup_fd) {
    // POSIX declares execvp's `argv` as `char* const[]`, but it never
    // mutates the argument strings. Cast away the inner const once, here,
    // instead of per-element in the argv construction above.
    ::execvp((*context.argv)[0], const_cast<char**>(context.argv->data()));
    // Exec-correct handshake (spec execution_manager/process-supervision "Setup
    // handshake completes only after a successful exec"): only failures
    // write through the pipe; the exec'd image consumes its O_CLOEXEC fd
    // so the supervisor observes EOF as success. On exec failure the fd
    // is still ours — report status 4 (exec) before dying.
    const std::int32_t exec_status = 4;
    static_cast<void>(detail::write_all_no_sigpipe(setup_fd, &exec_status, sizeof(exec_status)));
    static_cast<void>(::close(setup_fd));
    child_exit(127);
}

[[noreturn]] void launch_application_child(SupervisorContext& context, int setup_pipe[2]) {
    // --- Application child ---
    static_cast<void>(::close(context.report_fd));
    static_cast<void>(::close(setup_pipe[0]));
    static_cast<void>(reset_execution_manager_affinity());
    start_child_session(setup_pipe[1]);
    redirect_child_stdio(context, setup_pipe[1]);
    apply_child_environment(context, setup_pipe[1]);
    apply_child_setup(context, setup_pipe[1]);
    exec_child(context, setup_pipe[1]);
}

struct HandshakeResult {
    bool failure{false};
    bool accounting_degraded{false};
};

[[nodiscard]] HandshakeResult await_exec_handshake(int setup_read_fd) noexcept {
    HandshakeResult result{};
    std::int32_t setup_status = 0;
    std::size_t filled = 0;
    char* const bytes = reinterpret_cast<char*>(&setup_status);
    // Exec-correct handshake: the child writes nonzero status words only for
    // failures, plus an optional 13 word when an accounting-only cgroup join
    // degraded. A successful `execvp` closes the O_CLOEXEC pipe, so EOF ends
    // the loop and every complete status must be zero or the degraded code.
    for (;;) {
        const ssize_t count = ::read(setup_read_fd, bytes + filled, sizeof(setup_status) - filled);
        if (count == 0) {
            if (filled != 0) {
                result.failure = true;
            }
            break;
        }
        if (count < 0) {
            if (errno == EINTR) {
                continue;
            }
            result.failure = true;
            break;
        }
        filled += static_cast<std::size_t>(count);
        if (filled == sizeof(setup_status)) {
            filled = 0;
            if (setup_status == detail::kChildSetupCgroupAccountingDegraded) {
                result.accounting_degraded = true;
            } else if (setup_status != 0) {
                result.failure = true;
                break;
            }
            setup_status = 0;
        }
    }
    static_cast<void>(::close(setup_read_fd));
    return result;
}

void close_supervisor_fds(int null_fd, int stdout_fd, int stderr_fd) noexcept {
    if (null_fd > STDERR_FILENO) {
        static_cast<void>(::close(null_fd));
    }
    if (stdout_fd > STDERR_FILENO) {
        static_cast<void>(::close(stdout_fd));
    }
    if (stderr_fd > STDERR_FILENO) {
        static_cast<void>(::close(stderr_fd));
    }
}

[[noreturn]] void finalize_supervision(SupervisorContext& context, pid_t child) noexcept {
    context.metadata.pid = child;
    context.metadata.ppid = ::getpid();
    // Identity anchor: read the child's starttime ticks while the supervisor
    // owns it (spec execution_manager/process-supervision "Identity is verified before
    // signals are sent"; analysis #5 PID-recycling). An unreadable /proc
    // records 0 and keeps the legacy pid-only stop behavior.
    context.metadata.proc_start_ticks = detail::proc_start_ticks(child);
    const core::Status resource_status =
        write_resource_json(*context.instance_dir, context.metadata);
    if (!resource_status) {
        static_cast<void>(::kill(-child, SIGKILL));
        reap_child(child);
        report_supervisor_failure(context.report_fd);
    }

    StartReport report{context.metadata.pid, 0};
    if (context.accounting_degraded) {
        report.flags |= detail::kStartReportFlagAccountingDegraded;
    }
    static_cast<void>(write_start_report(context.report_fd, report));
    static_cast<void>(::close(context.report_fd));

    int child_status = 0;
    const SuperviseResult supervised = supervise_child(
        child, context.timeout_s, context.metadata.start_time_mono_ns, child_status);
    const std::uint64_t end_ns = monotonic_now_ns();
    std::uint64_t uptime = 0;
    if (supervised.reaped && end_ns != 0 && context.metadata.start_time_mono_ns != 0 &&
        end_ns >= context.metadata.start_time_mono_ns) {
        uptime = (end_ns - context.metadata.start_time_mono_ns) / nanoseconds_per_second;
    }

    if (supervised.status_valid) {
        const TerminatedBy terminated_by =
            attribution(supervised.execution_manager_stopped, supervised.reaped, child_status);
        if (supervised.execution_manager_stopped) {
            // REQ_EM_002: the startup deadline expired and the EM forced the
            // stop — record it so the recovery policy sees a visible failure.
            log_execution_manager(
                core::LogLevel::Warning,
                std::format("event=startup_timeout instance_dir={}", *context.instance_dir));
        }
        const ExitMetadata exit_metadata =
            ExitMetadata::from_child_status(child, child_status, uptime, terminated_by);
        static_cast<void>(write_exit_json(*context.instance_dir, exit_metadata));
    } else {
        // Unreapable child (waitpid error ≠ EINTR — analysis #6): the exit
        // record must not assert a stale/foreign status as a real outcome
        // (spec process-supervision "Unreapable child errors do not
        // fabricate success").
        ExitMetadata unknown_metadata{};
        unknown_metadata.uptime_s = uptime;
        unknown_metadata.terminated_by = TerminatedBy::Unknown;
        static_cast<void>(write_exit_json(*context.instance_dir, unknown_metadata));
    }
    child_exit(0);
}

[[noreturn]] void run_instance_supervisor(SupervisorContext& context) noexcept {
    static_cast<void>(reset_execution_manager_affinity());
    static_cast<void>(::setsid());
    redirect_to_null(context.null_fd);

    // The child reports setup/exec failures through this pipe; a successful
    // `execvp` consumes the `O_CLOEXEC` fd and the supervisor reads EOF as
    // success. `resource.json` is written only after the handshake, so
    // `start` never returns success for a failed launch, and any pre-exec
    // setup failure is reported before the group exists.
    int setup_pipe[2]{-1, -1};
    static_cast<void>(setup_exec_pipe(context.report_fd, setup_pipe));

    const pid_t child = ::fork();
    if (child < 0) {
        static_cast<void>(::close(setup_pipe[0]));
        static_cast<void>(::close(setup_pipe[1]));
        report_supervisor_failure(context.report_fd);
    }

    if (child == 0) {
        launch_application_child(context, setup_pipe);
    }

    // --- Supervisor parent of the application child ---
    static_cast<void>(::close(setup_pipe[1]));
    const HandshakeResult handshake = await_exec_handshake(setup_pipe[0]);
    close_supervisor_fds(context.null_fd, context.stdout_fd, context.stderr_fd);

    if (handshake.failure) {
        static_cast<void>(::kill(-child, SIGKILL));
        reap_child(child);
        report_supervisor_failure(context.report_fd);
    }
    context.accounting_degraded = handshake.accounting_degraded;

    finalize_supervision(context, child);
}

/// @brief Assemble the context handed to the forked supervisor.
[[nodiscard]] SupervisorContext
make_supervisor_context(int report_fd, int stdout_fd, int stderr_fd, int null_fd,
                        const StartOptions& options, const app::RunIdentity& resolved,
                        const std::string& instance_dir, const std::vector<const char*>& argv,
                        std::uint64_t timeout_s, std::string app_name, ResourceMetadata metadata) {
    SupervisorContext context;
    context.report_fd = report_fd;
    context.stdout_fd = stdout_fd;
    context.stderr_fd = stderr_fd;
    context.null_fd = null_fd;
    context.options = &options;
    context.resolved = &resolved;
    context.instance_dir = &instance_dir;
    context.argv = &argv;
    context.timeout_s = timeout_s;
    context.app_name = std::move(app_name);
    context.metadata = metadata;
    return context;
}

} // namespace

namespace detail {

[[noreturn]] void run_supervisor_process(int report_fd, int stdout_fd, int stderr_fd, int null_fd,
                                         const StartOptions& options,
                                         const app::RunIdentity& resolved,
                                         const std::string& instance_dir,
                                         const std::vector<const char*>& argv,
                                         std::uint64_t timeout_s, std::string app_name,
                                         ResourceMetadata metadata) noexcept {
    SupervisorContext context =
        make_supervisor_context(report_fd, stdout_fd, stderr_fd, null_fd, options, resolved,
                                instance_dir, argv, timeout_s, std::move(app_name), metadata);
    run_instance_supervisor(context);
}

} // namespace detail

} // namespace nexigen::exec
