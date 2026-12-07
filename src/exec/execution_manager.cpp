// nexigen::exec — process supervisor implementation
// (change nexigen-exec; spec execution_manager/process-supervision).
//
// COLD PATH ONLY. The execution_manager forks a detached supervisor, which forks and
// reaps the application child. `start` returns as soon as the child PID is
// recorded; `stop` and `status` derive everything from the instance directory.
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
#include <nexigen/core/detail/fault_injection.hpp>
#include <nexigen/logging/logger_options.hpp>
#include <nexigen/exec/detail/cpu_validation.hpp>
#include <nexigen/exec/detail/path_utils.hpp>
#include <nexigen/exec/detail/sys_helpers.hpp>
#include <nexigen/exec/executable_digest.hpp>
#include <nexigen/exec/instance_lifecycle.hpp>
#include <nexigen/exec/execution_manager.hpp>
#include <nexigen/exec/execution_manager_logging.hpp>
#include <nexigen/exec/suite_control.hpp>

#include "coverage_flush.hpp"

namespace nexigen::exec {

using detail::absolute_path;
using detail::child_exit;
using detail::cpus_within_online;
using detail::file_exists;
using detail::group_alive;
using detail::identity_matches;
using detail::max_path_bytes;
using detail::monotonic_now_ns;
using detail::nanoseconds_per_second;
using detail::process_alive;
using detail::proc_start_ticks;
using detail::read_all;
using detail::read_start_report;
using detail::redirect_to_null;
using detail::sleep_ms;
using detail::StartReport;
using detail::validate_env_entries;
using detail::write_start_report;

namespace {

constexpr std::uint64_t timeout_grace_seconds = 5;
constexpr std::uint64_t stop_settle_seconds = 5;
constexpr std::uint64_t poll_interval_ms = 20;

/// Create (or truncate) then reopen a log file in append mode. The truncation
/// happens on every start, as required by the spec.
[[nodiscard]] int open_truncated_log(const std::string& path) noexcept {
    const int truncate_fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (truncate_fd < 0) {
        return -1;
    }
    static_cast<void>(::close(truncate_fd));
    return ::open(path.c_str(), O_WRONLY | O_APPEND | O_CLOEXEC, 0644);
}

[[nodiscard]] core::Status validate_artifact_dir(std::string_view artifact_dir) noexcept {
    if (!artifact_dir.empty() &&
        (!absolute_path(artifact_dir) || artifact_dir.size() > max_path_bytes)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

[[nodiscard]] core::Status validate_settings_dir(std::string_view settings_dir) noexcept {
    if (!settings_dir.empty() && !absolute_path(settings_dir)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

[[nodiscard]] core::Status validate_cpu_set(const core::CpuSet& cpus) noexcept {
    return cpus_within_online(cpus) ? core::Status{}
                                    : std::unexpected(core::ErrorCode::InvalidArgument);
}

[[nodiscard]] core::Status validate_start_options(const StartOptions& options) noexcept {
    if (const core::Status status = validate_artifact_dir(options.artifact_dir); !status) {
        return status;
    }
    if (const core::Status status = validate_settings_dir(options.settings_dir); !status) {
        return status;
    }
    if (const core::Status status = validate_env_entries(options.env); !status) {
        return status;
    }
    if (options.uid.has_value() && *options.uid == 0U) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (options.gid.has_value() && *options.gid == 0U) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (options.gid.has_value() && !options.uid.has_value()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return validate_cpu_set(options.cpus);
}

[[nodiscard]] nlohmann::json logging_document(const logging::LoggerOptions& options,
                                              std::string_view stream_root,
                                              const std::optional<core::LogLevel> level) {
    nlohmann::json document;
    to_json(document, options);
    document["log_root_directory"] = std::string(stream_root);
    if (level.has_value()) {
        document["initial_log_level"] = std::string(core::to_string(*level));
    }
    document["sink"] =
        nlohmann::json{{"path", instance_file_path(stream_root, "app.jsonl")}, {"append", true}};
    return document;
}

[[nodiscard]] core::Status write_suite_settings(std::string_view instance_dir,
                                                std::string_view stream_root,
                                                const StartOptions& options) noexcept {
    app::Settings settings{};
    if (!options.settings_dir.empty()) {
        app::AppSettingsPaths paths{};
        auto make_path = [dir = std::string_view(options.settings_dir)](const char* name) {
            return core::SettingsPath{std::string(dir) + "/" + name};
        };
        paths.logging = make_path("logging.json");
        paths.metrics = make_path("metrics.json");
        paths.tracing = make_path("tracing.json");
        paths.chrono = make_path("chrono.json");
        const core::Status loaded = app::load_app_settings(paths, settings);
        if (!loaded) {
            return loaded;
        }
    }

    settings.logging.options.log_root_directory = std::string(stream_root);
    if (options.log_level.has_value()) {
        settings.logging.options.initial_log_level = *options.log_level;
    }

    settings.metrics.sink.path = instance_file_path(stream_root, "metrics.jsonl");
    settings.metrics.sink.append = true;
    settings.tracing.sink.path = instance_file_path(stream_root, "traces.jsonl");

    const std::string settings_dir = instance_file_path(instance_dir, "settings");
    auto write = [&](const char* name, const nlohmann::json& document) {
        return write_json_file(instance_file_path(settings_dir, name), document);
    };

    nlohmann::json logging_json =
        logging_document(settings.logging.options, stream_root, options.log_level);
    const core::Status logging_status = write("logging.json", logging_json);
    if (!logging_status) {
        return logging_status;
    }

    nlohmann::json metrics_json;
    to_json(metrics_json, settings.metrics);
    metrics_json["sink"] = nlohmann::json{{"path", settings.metrics.sink.path},
                                          {"append", settings.metrics.sink.append}};
    const core::Status metrics_status = write("metrics.json", metrics_json);
    if (!metrics_status) {
        return metrics_status;
    }

    nlohmann::json tracing_json;
    to_json(tracing_json, settings.tracing);
    tracing_json["sink"]["path"] = settings.tracing.sink.path;
    const core::Status tracing_status = write("tracing.json", tracing_json);
    if (!tracing_status) {
        return tracing_status;
    }

    // The resolved background core pool is delivered as a dedicated app-level
    // file: the child reads it into `app::Settings::background_cpus` and applies
    // it to every background thread it owns.
    nlohmann::json application_json{{"background_cpus", options.background_cpus}};
    const core::Status application_status = write("application.json", application_json);
    if (!application_status) {
        return application_status;
    }

    // The time-base history is suite-level (nexigen-chronod); no per-instance
    // chrono settings file is generated.
    return {};
}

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

[[nodiscard]] TerminatedBy attribution(bool execution_manager_stopped, bool reaped,
                                       int status) noexcept {
    if (execution_manager_stopped) {
        return TerminatedBy::ExecutionManager;
    }
    if (!reaped) {
        return TerminatedBy::Unknown;
    }
    if (WIFEXITED(status)) {
        return TerminatedBy::Self;
    }
    if (WIFSIGNALED(status)) {
        const int signal_number = WTERMSIG(status);
        if (signal_number == SIGTERM || signal_number == SIGKILL) {
            return TerminatedBy::ExecutionManager;
        }
    }
    return TerminatedBy::Unknown;
}

void rewrite_terminated_by(const std::string& exit_path, TerminatedBy value) noexcept {
    ExitMetadata metadata{};
    if (!read_json_into(exit_path, metadata)) {
        return;
    }
    metadata.terminated_by = value;
    nlohmann::json updated;
    to_json(updated, metadata);
    static_cast<void>(write_json_file(exit_path, updated));
}

void write_fallback_exit(const std::string& exit_path, const ResourceMetadata& resource,
                         std::optional<std::int32_t> signal_number,
                         TerminatedBy attribution_value) noexcept {
    const std::uint64_t now = monotonic_now_ns();
    std::uint64_t uptime = 0;
    if (now != 0 && resource.start_time_mono_ns != 0 && now >= resource.start_time_mono_ns) {
        uptime = (now - resource.start_time_mono_ns) / nanoseconds_per_second;
    }
    ExitMetadata metadata;
    metadata.signal = signal_number;
    metadata.uptime_s = uptime;
    metadata.terminated_by = attribution_value;
    nlohmann::json document;
    to_json(document, metadata);
    static_cast<void>(write_json_file(exit_path, document));
}

void reap_child(pid_t child) noexcept {
    int status = 0;
    while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {}
}

struct StartLayout {
    app::RunIdentity resolved{};
    std::string instance_dir{};
    std::string stream_root{};
    std::string exit_path{};
};

/// @brief Resolve and validate the instance directory.
[[nodiscard]] core::Status resolve_instance_identity(const app::RunIdentity& identity,
                                                     std::string_view app_name,
                                                     app::RunIdentity& resolved) noexcept {
    resolved = identity;
    if (resolved.instance_dir.empty()) {
        if (resolved.run_dir.empty() || app_name.empty() || resolved.instance_id.empty()) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        resolved.instance_dir =
            resolved.run_dir + "/" + std::string(app_name) + "/" + resolved.instance_id;
    }
    while (resolved.instance_dir.size() > 1 && resolved.instance_dir.back() == '/') {
        resolved.instance_dir.pop_back();
    }
    if (resolved.instance_dir.empty() || resolved.instance_dir.size() > max_path_bytes) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return app::validate_run_identity(resolved);
}

/// @brief Fill the layout paths and reject a live, unfinished instance.
[[nodiscard]] core::Status resolve_instance_paths(app::RunIdentity resolved,
                                                  const StartOptions& options,
                                                  StartLayout& out) noexcept {
    out.instance_dir = resolved.instance_dir;
    out.stream_root = options.artifact_dir.empty() ? out.instance_dir : options.artifact_dir;
    if (out.stream_root.size() > max_path_bytes) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }

    // One live instance per directory: refuse to clobber an unfinished run.
    const std::string resource_path = instance_file_path(out.instance_dir, "resource.json");
    out.exit_path = instance_file_path(out.instance_dir, "exit.json");
    if (file_exists(resource_path) && !file_exists(out.exit_path)) {
        return std::unexpected(core::ErrorCode::Conflict);
    }
    out.resolved = std::move(resolved);
    return {};
}

[[nodiscard]] core::Status resolve_start_layout(const app::RunIdentity& identity,
                                                std::string_view app_name,
                                                const StartOptions& options,
                                                StartLayout& out) noexcept {
    app::RunIdentity resolved;
    if (const core::Status status = resolve_instance_identity(identity, app_name, resolved);
        !status) {
        return status;
    }
    return resolve_instance_paths(std::move(resolved), options, out);
}

[[nodiscard]] core::Status prepare_start_layout(const StartLayout& layout,
                                                const StartOptions& options) noexcept {
    const core::Status created = create_instance_dir(layout.instance_dir);
    if (!created) {
        return created;
    }
    if (layout.stream_root != layout.instance_dir) {
        const core::Status artifact_created = create_artifact_dir(layout.stream_root);
        if (!artifact_created) {
            return artifact_created;
        }
    }

    app::TelemetryPaths resolved_paths{};
    const core::Status paths_status =
        app::resolve_telemetry_paths(layout.resolved, "", "", resolved_paths);
    if (!paths_status) {
        return paths_status;
    }
    const bool suite_settings = !options.artifact_dir.empty() || !options.settings_dir.empty() ||
                                options.log_level.has_value();
    const core::Status settings_status =
        suite_settings ? write_suite_settings(layout.instance_dir, layout.stream_root, options)
                       : generate_settings(layout.instance_dir, resolved_paths);
    if (!settings_status) {
        return settings_status;
    }

    // The deterministic layout lists the per-instance JSONL streams; the
    // suite-level time-base history is written by nexigen-chronod instead.
    for (const char* stream : {"app.jsonl", "metrics.jsonl", "traces.jsonl"}) {
        const std::string stream_file = instance_file_path(layout.stream_root, stream);
        const int stream_fd = ::open(stream_file.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
        if (stream_fd < 0) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        static_cast<void>(::close(stream_fd));
    }

    // A new run supersedes any previous completion record.
    static_cast<void>(::unlink(layout.exit_path.c_str()));
    return {};
}

[[nodiscard]] core::Status open_start_logs(std::string_view stream_root, int& stdout_fd,
                                           int& stderr_fd, int& null_fd) noexcept {
    stdout_fd = open_truncated_log(instance_file_path(stream_root, "stdout.log"));
    if (stdout_fd < 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    stderr_fd = open_truncated_log(instance_file_path(stream_root, "stderr.log"));
    if (stderr_fd < 0) {
        static_cast<void>(::close(stdout_fd));
        stdout_fd = -1;
        return std::unexpected(core::ErrorCode::SystemError);
    }
    if (core::fault_injection::fault(
            core::fault_injection::FaultPoint::ExecutionManager_open_null)) {
        static_cast<void>(::close(stdout_fd));
        static_cast<void>(::close(stderr_fd));
        stdout_fd = -1;
        stderr_fd = -1;
        return std::unexpected(core::ErrorCode::SystemError);
    }
    null_fd = ::open("/dev/null", O_RDWR | O_CLOEXEC);
    if (null_fd < 0) {
        static_cast<void>(::close(stdout_fd));
        static_cast<void>(::close(stderr_fd));
        stdout_fd = -1;
        stderr_fd = -1;
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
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
    std::string log_level{};
    std::string app_name{};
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

[[nodiscard]] int apply_child_cgroup(const StartOptions& options) noexcept;
[[nodiscard]] int apply_child_capabilities(const StartOptions& options) noexcept;
[[nodiscard]] int apply_child_privileged_setup(const StartOptions& options) noexcept;
[[nodiscard]] int apply_child_credentials(const StartOptions& options) noexcept;
[[nodiscard]] int apply_child_resources(const StartOptions& options) noexcept;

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
        core::thread_management_detail::fill_native_cpu_set(context.options->cpus, mask);
        if (::sched_setaffinity(0, sizeof(mask), &mask) != 0) {
            child_fail_setup(setup_fd, 2);
        }
    }

    for (const auto& [key, value] : context.options->env) {
        if (::setenv(key.c_str(), value.c_str(), 1) != 0) {
            child_fail_setup(setup_fd, 3);
        }
    }

    const app::RunIdentity& resolved = *context.resolved;
    static_cast<void>(::setenv("NEXIGEN_RUN_ID", resolved.run_id.c_str(), 1));
    static_cast<void>(::setenv("NEXIGEN_EXEC_DIR", resolved.run_dir.c_str(), 1));
    static_cast<void>(::setenv("NEXIGEN_APP_NAME", context.app_name.c_str(), 1));
    static_cast<void>(::setenv("NEXIGEN_INSTANCE_ID", resolved.instance_id.c_str(), 1));
    static_cast<void>(::setenv("NEXIGEN_INSTANCE_DIR", context.instance_dir->c_str(), 1));
    if (!context.log_level.empty()) {
        static_cast<void>(::setenv("NEXIGEN_LOG_LEVEL", context.log_level.c_str(), 1));
    }
}

/// @brief Apply the child-only resource and privilege setup.
void apply_child_setup(const SupervisorContext& context, int setup_fd) {
    detail::coverage_flush();
    if (const int resource_status = apply_child_resources(*context.options); resource_status != 0) {
        child_fail_setup(setup_fd, resource_status);
    }
    if (const int privileged_status = apply_child_privileged_setup(*context.options);
        privileged_status != 0) {
        child_fail_setup(setup_fd, privileged_status);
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

[[nodiscard]] bool await_exec_handshake(int setup_read_fd) noexcept {
    std::int32_t setup_status = 0;
    // Exec-correct handshake (spec execution_manager/process-supervision): the child
    // writes a nonzero setup status ONLY on failure (1 setsid, 2 affinity,
    // 3 setenv, 4 exec, 7 setgroups, 8 setgid, 9 setuid, 10 verification,
    // 11 cgroup, 12 capability); a
    // successful `execvp` closes the child's O_CLOEXEC
    // fd, so EOF is the success signal. A full 4-byte read therefore always
    // means a reported setup/exec failure (the `!= 0` check stays as a
    // protocol belt; zero is never written on purpose).
    const bool failure_reported = read_all(setup_read_fd, &setup_status, sizeof(setup_status));
    static_cast<void>(::close(setup_read_fd));
    return failure_reported || setup_status != 0;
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
    const bool failure_reported = await_exec_handshake(setup_pipe[0]);
    close_supervisor_fds(context.null_fd, context.stdout_fd, context.stderr_fd);

    if (failure_reported) {
        static_cast<void>(::kill(-child, SIGKILL));
        reap_child(child);
        report_supervisor_failure(context.report_fd);
    }

    finalize_supervision(context, child);
}

struct StopSignalTarget {
    ResourceMetadata resource{};
    std::int32_t pid{0};
};

/// @brief Finalize the idempotent stop path when exit.json already exists.
void resolve_completed_stop(const std::string& resource_path, core::Status& early_status) noexcept {
    // Idempotent path: nothing to signal, but success still requires the
    // whole group to be gone, as the stop contract promises. A recycled
    // PID (identity-gate mismatch) says nothing about THIS instance —
    // foreign group liveness implies a foreign process, not a stop
    // failure (spec process-supervision "Identity is verified before
    // signals are sent").
    ResourceMetadata completed_metadata{};
    if (!read_json_into(resource_path, completed_metadata)) {
        return;
    }
    if (completed_metadata.pid > 0 &&
        identity_matches(completed_metadata.pid, completed_metadata.proc_start_ticks) &&
        group_alive(completed_metadata.pid)) {
        early_status = std::unexpected(core::ErrorCode::SystemError);
    }
}

/// @brief Wait out a supervisor that is finishing its own exit.json write.
[[nodiscard]] bool wait_for_supervisor_exit(const std::string& exit_path) noexcept {
    const std::uint64_t wait_end = monotonic_now_ns() + nanoseconds_per_second;
    while (monotonic_now_ns() < wait_end && !file_exists(exit_path)) {
        sleep_ms(poll_interval_ms);
    }
    return file_exists(exit_path);
}

[[nodiscard]] std::optional<StopSignalTarget>
resolve_stop_state(const std::string& resource_path, const std::string& exit_path,
                   core::Status& early_status) noexcept {
    if (file_exists(exit_path)) {
        resolve_completed_stop(resource_path, early_status);
        return std::nullopt;
    }

    core::Result<nlohmann::json> resource_document = read_json_file(resource_path);
    if (!resource_document) {
        early_status = std::unexpected(resource_document.error());
        return std::nullopt;
    }
    ResourceMetadata resource{};
    from_json(*resource_document, resource);
    if (resource.pid <= 0) {
        early_status = std::unexpected(core::ErrorCode::InvalidArgument);
        return std::nullopt;
    }
    const std::int32_t pid = resource.pid;

    // Identity gate before the first signal (spec process-supervision
    // "Identity is verified before signals are sent"; analysis #5): a live
    // process whose start-ticks differ from resource.json is a recycled PID
    // — no signal mandate. It follows the dead-instance fallback so stop
    // still finalizes the instance (terminated_by "unknown") and reports
    // success without ever touching a foreign process group.
    if (!identity_matches(pid, resource.proc_start_ticks)) {
        write_fallback_exit(exit_path, resource, std::nullopt, TerminatedBy::Unknown);
        return std::nullopt;
    }

    if (!process_alive(pid) && !group_alive(pid)) {
        // The supervisor may be in the middle of writing exit.json.
        if (!wait_for_supervisor_exit(exit_path)) {
            write_fallback_exit(exit_path, resource, std::nullopt, TerminatedBy::Unknown);
        }
        return std::nullopt;
    }

    return StopSignalTarget{resource, pid};
}

[[nodiscard]] core::Status send_instance_signal(std::int32_t pid, int signal, bool& sent_signal,
                                                std::optional<std::int32_t>& last_signal) noexcept {
    if (::kill(-static_cast<pid_t>(pid), signal) == 0) {
        sent_signal = true;
        last_signal = signal;
        return {};
    }
    if (errno != ESRCH) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

[[nodiscard]] bool wait_for_exit_or_settle(std::uint64_t deadline_ns, const std::string& exit_path,
                                           std::int32_t pid) noexcept {
    while (monotonic_now_ns() < deadline_ns) {
        if (file_exists(exit_path) && !group_alive(pid)) {
            return true;
        }
        sleep_ms(poll_interval_ms);
    }
    return false;
}

[[nodiscard]] core::Status finalize_stop(const std::string& exit_path, std::int32_t pid,
                                         const ResourceMetadata& resource, bool sent_signal,
                                         std::optional<std::int32_t> last_signal) noexcept {
    if (file_exists(exit_path)) {
        if (sent_signal) {
            rewrite_terminated_by(exit_path, TerminatedBy::ExecutionManager);
        }
        if (group_alive(pid)) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        return {};
    }

    write_fallback_exit(exit_path, resource, last_signal,
                        sent_signal ? TerminatedBy::ExecutionManager : TerminatedBy::Unknown);
    if (group_alive(pid)) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

[[nodiscard]] core::Status validate_start_inputs(const std::vector<std::string>& command,
                                                 const StartOptions& options) noexcept {
    if (command.empty() || command.front().empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return validate_start_options(options);
}

[[nodiscard]] core::Status prepare_instance_layout(const app::RunIdentity& identity,
                                                   std::string_view app_name,
                                                   const StartOptions& options,
                                                   StartLayout& layout) noexcept {
    const core::Status resolved = resolve_start_layout(identity, app_name, options, layout);
    if (!resolved) {
        return resolved;
    }
    return prepare_start_layout(layout, options);
}

[[nodiscard]] std::vector<const char*> build_argv(const std::vector<std::string>& command,
                                                  const std::string& app_name_arg,
                                                  const std::string& app_id_arg) noexcept {
    std::vector<const char*> argv;
    argv.reserve(command.size() + 5);
    for (const std::string& argument : command) {
        argv.push_back(argument.c_str());
    }
    if (!app_name_arg.empty()) {
        argv.push_back("--app-name");
        argv.push_back(app_name_arg.c_str());
    }
    if (!app_id_arg.empty()) {
        argv.push_back("--app-id");
        argv.push_back(app_id_arg.c_str());
    }
    argv.push_back(nullptr);
    return argv;
}

[[nodiscard]] core::Status verify_executable_trust(const std::vector<std::string>& command,
                                                   const StartOptions& options) noexcept {
    if (options.expected_executable_digest.empty()) {
        return {};
    }
    if (command.front().empty() || command.front().front() != '/') {
        return std::unexpected(core::ErrorCode::SecurityError);
    }
    const auto digest = sha256_file(command.front());
    if (!digest || ::strcasecmp(digest->c_str(), options.expected_executable_digest.c_str()) != 0) {
        return std::unexpected(core::ErrorCode::SecurityError);
    }
    return {};
}

[[nodiscard]] core::Status prepare_working_directory(const StartOptions& options) noexcept {
    if (options.working_dir.empty()) {
        return {};
    }
    return create_artifact_dir(options.working_dir);
}

/// @brief Move the child into its prepared cgroup; returns a setup-failure code.
///
/// cgroup v2 moves the calling process when `0` is written to `cgroup.procs`.
/// The join happens before the credential drop, while the child still has the
/// supervisor's permissions, which is what a delegated hierarchy expects.
[[nodiscard]] int apply_child_cgroup(const StartOptions& options) noexcept {
    if (options.cgroup_path.empty()) {
        return 0;
    }
    const std::string path = options.cgroup_path + "/cgroup.procs";
    const int fd = ::open(path.c_str(), O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
        return 11;
    }
    constexpr char zero = '0';
    const ssize_t written = ::write(fd, &zero, 1);
    static_cast<void>(::close(fd));
    return written == 1 ? 0 : 11;
}

/// @brief Join the prepared cgroup and drop credentials; setup-failure code.
[[nodiscard]] int apply_child_privileged_setup(const StartOptions& options) noexcept {
    if (const int cgroup = apply_child_cgroup(options); cgroup != 0) {
        return cgroup;
    }
    if (const int capabilities = apply_child_capabilities(options); capabilities != 0) {
        return capabilities;
    }
    return apply_child_credentials(options);
}

/// @brief Drop CAP_SYS_NICE from the bounding set unless RT priority is opted in.
///
/// Only a privileged child can (and needs to) drop from the bounding set; a
/// non-root application cannot use the capability to escalate priority anyway,
/// so the call is skipped there. A failed drop on a privileged child is fatal.
[[nodiscard]] int apply_child_capabilities(const StartOptions& options) noexcept {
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

/// @brief Drop to the configured user; returns a setup-failure code.
///
/// Supplementary groups are cleared only when the child is privileged: a
/// non-root process may not call `setgroups`, and dropping to its own user is
/// a supported no-op. The drop is verified before `exec`.
[[nodiscard]] int apply_child_credentials(const StartOptions& options) noexcept {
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

/// @brief Apply the child-only resource limits; returns a setup-failure code.
[[nodiscard]] int apply_child_resources(const StartOptions& options) noexcept {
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

/// @brief Validate the start request before touching the filesystem.
[[nodiscard]] core::Status validate_start_request(const std::vector<std::string>& command,
                                                  const StartOptions& options) {
    if (const core::Status valid = validate_start_inputs(command, options); !valid) {
        return valid;
    }
    if (const core::Status trust = verify_executable_trust(command, options); !trust) {
        return trust;
    }
    if (options.require_non_root && ::geteuid() == 0 && !options.uid.has_value()) {
        return std::unexpected(core::ErrorCode::SecurityError);
    }
    return {};
}

/// @brief Close the start log descriptors after a failed launch.
void close_start_fds(int stdout_fd, int stderr_fd, int null_fd) noexcept {
    static_cast<void>(::close(stdout_fd));
    static_cast<void>(::close(stderr_fd));
    static_cast<void>(::close(null_fd));
}

/// @brief Create the close-on-exec report pipe, cleaning up logs on failure.
[[nodiscard]] core::Status open_report_pipe(int pipe_fds[2], int stdout_fd, int stderr_fd,
                                            int null_fd) {
    if (core::fault_injection::fault(core::fault_injection::FaultPoint::ExecutionManager_pipe2) ||
        ::pipe2(pipe_fds, O_CLOEXEC) != 0) {
        close_start_fds(stdout_fd, stderr_fd, null_fd);
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

/// @brief Assemble the context handed to the forked supervisor.
[[nodiscard]] SupervisorContext
make_supervisor_context(int report_fd, int stdout_fd, int stderr_fd, int null_fd,
                        const StartOptions& options, const StartLayout& layout,
                        const std::vector<const char*>& argv, std::uint64_t timeout_s,
                        std::string app_name, ResourceMetadata metadata) {
    SupervisorContext context;
    context.report_fd = report_fd;
    context.stdout_fd = stdout_fd;
    context.stderr_fd = stderr_fd;
    context.null_fd = null_fd;
    context.options = &options;
    context.resolved = &layout.resolved;
    context.instance_dir = &layout.instance_dir;
    context.argv = &argv;
    context.timeout_s = timeout_s;
    context.app_name = std::move(app_name);
    context.metadata = metadata;
    if (options.log_level.has_value()) {
        context.log_level = std::string(core::to_string(*options.log_level));
    }
    return context;
}

} // namespace

std::string StartOptions::to_string() const {
    return std::format("StartOptions(app_id={}, artifact_dir={}, settings_dir={}, "
                       "log_level={}, env={}, cpus={}, background_cpus={}, memory_limit_bytes={}, "
                       "working_dir={}, digest={}, uid={}, gid={}, require_non_root={}, cgroup={})",
                       app_id.text(), artifact_dir, settings_dir,
                       log_level.has_value() ? std::string(core::to_string(*log_level))
                                             : std::string("inherit"),
                       env.size(), cpus.count(), background_cpus.count(), memory_limit_bytes,
                       working_dir, expected_executable_digest.empty() ? "none" : "set",
                       uid.has_value() ? std::to_string(*uid) : std::string("inherit"),
                       gid.has_value() ? std::to_string(*gid) : std::string("inherit"),
                       require_non_root, cgroup_path.empty() ? std::string("none") : cgroup_path);
}

core::Status ExecutionManager::start(const app::RunIdentity& identity, std::string_view app_name,
                                     const std::vector<std::string>& command,
                                     std::uint64_t timeout_s) {
    return start(identity, app_name, command, timeout_s, StartOptions{});
}

core::Status ExecutionManager::start(const app::RunIdentity& identity, std::string_view app_name,
                                     const std::vector<std::string>& command,
                                     std::uint64_t timeout_s, const StartOptions& options) {
    if (const core::Status valid = validate_start_request(command, options); !valid) {
        return valid;
    }
    if (const core::Status working = prepare_working_directory(options); !working) {
        return working;
    }

    StartLayout layout;
    if (const core::Status prepared = prepare_instance_layout(identity, app_name, options, layout);
        !prepared) {
        return prepared;
    }

    int stdout_fd = -1;
    int stderr_fd = -1;
    int null_fd = -1;
    if (const core::Status logs =
            open_start_logs(layout.stream_root, stdout_fd, stderr_fd, null_fd);
        !logs) {
        return logs;
    }

    const std::string app_name_arg{app_name};
    const std::string app_id_arg{options.app_id.text()};
    const std::vector<const char*> argv = build_argv(command, app_name_arg, app_id_arg);
    ResourceMetadata metadata = ResourceMetadata::from_identity(layout.resolved, app_name, 0, 0);

    int pipe_fds[2]{-1, -1};
    if (const core::Status pipe = open_report_pipe(pipe_fds, stdout_fd, stderr_fd, null_fd);
        !pipe) {
        return pipe;
    }

    SupervisorContext context =
        make_supervisor_context(pipe_fds[1], stdout_fd, stderr_fd, null_fd, options, layout, argv,
                                timeout_s, app_name_arg, metadata);

    const pid_t supervisor =
        core::fault_injection::fault(core::fault_injection::FaultPoint::ExecutionManager_fork)
            ? -1
            : ::fork();
    if (supervisor < 0) {
        static_cast<void>(::close(pipe_fds[0]));
        static_cast<void>(::close(pipe_fds[1]));
        close_start_fds(stdout_fd, stderr_fd, null_fd);
        return std::unexpected(core::ErrorCode::SystemError);
    }

    if (supervisor == 0) {
        static_cast<void>(::close(pipe_fds[0]));
        run_instance_supervisor(context);
    }

    // --- Start caller ---
    static_cast<void>(::close(pipe_fds[1]));
    close_start_fds(stdout_fd, stderr_fd, null_fd);

    return read_start_report(pipe_fds[0], supervisor);
}

core::Status ExecutionManager::start_suite(const SuiteManifest& manifest,
                                           std::string& suite_dir_out,
                                           const MachineCapacity& capacity) {
    return ::nexigen::exec::start_suite(manifest, suite_dir_out, capacity);
}

core::Status ExecutionManager::stop(std::string_view instance_dir, std::uint64_t grace_s) {
    if (instance_dir.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const std::string directory(instance_dir);
    const std::string resource_path = instance_file_path(directory, "resource.json");
    const std::string exit_path = instance_file_path(directory, "exit.json");

    core::Status early_status{};
    const std::optional<StopSignalTarget> target =
        resolve_stop_state(resource_path, exit_path, early_status);
    if (!target.has_value()) {
        return early_status;
    }

    bool sent_signal = false;
    std::optional<std::int32_t> last_signal;
    if (const core::Status sig_status =
            send_instance_signal(target->pid, SIGTERM, sent_signal, last_signal);
        !sig_status) {
        return sig_status;
    }

    const std::uint64_t grace_end = monotonic_now_ns() + grace_s * nanoseconds_per_second;
    static_cast<void>(wait_for_exit_or_settle(grace_end, exit_path, target->pid));

    if (group_alive(target->pid) || !file_exists(exit_path)) {
        if (const core::Status sig_status =
                send_instance_signal(target->pid, SIGKILL, sent_signal, last_signal);
            !sig_status) {
            return sig_status;
        }
    }

    const std::uint64_t settle_end =
        monotonic_now_ns() + stop_settle_seconds * nanoseconds_per_second;
    static_cast<void>(wait_for_exit_or_settle(settle_end, exit_path, target->pid));

    return finalize_stop(exit_path, target->pid, target->resource, sent_signal, last_signal);
}

core::Status ExecutionManager::status(std::string_view instance_dir, std::string& state) noexcept {
    state = "unknown";
    if (instance_dir.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const std::string directory(instance_dir);
    ResourceMetadata resource{};
    if (!read_json_into(instance_file_path(directory, "resource.json"), resource)) {
        return {};
    }
    if (resource.pid <= 0) {
        return {};
    }

    // Identity gate (spec process-supervision "Status reports lifecycle
    // state"; analysis #5): a live pid whose /proc start-ticks differ from
    // resource.json is a recycled PID of an unrelated process — not this
    // instance running. Legacy anchors (0) keep the plain pid check.
    if (process_alive(resource.pid) && identity_matches(resource.pid, resource.proc_start_ticks)) {
        state = "running";
        return {};
    }

    ExitMetadata exit_metadata{};
    if (!read_json_into(instance_file_path(directory, "exit.json"), exit_metadata)) {
        // The process is gone and no completion record exists; a supervisor
        // may still be about to publish one, but the state is already final.
        state = "exited";
        return {};
    }
    state = exit_metadata.terminated_by == TerminatedBy::ExecutionManager ? "stopped" : "exited";
    return {};
}

} // namespace nexigen::exec
