// nexigen::exec — stop-path primitives (change raise-aggregate-coverage,
// task 3.2).
#include <nexigen/exec/instance/detail/instance_stop.hpp>

#include <cerrno>
#include <cstdint>
#include <optional>
#include <string>

#include <signal.h>
#include <sys/wait.h>

#include <nlohmann/json.hpp>

#include <nexigen/exec/process/exit_metadata.hpp>
#include <nexigen/exec/process/sys_helpers.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>

namespace nexigen::exec::detail {

namespace {
constexpr std::uint64_t poll_interval_ms = 20;
}

TerminatedBy attribution(bool execution_manager_stopped, bool reaped, int status) noexcept {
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

core::Status send_group_signal(std::int32_t pid, int signal, bool& sent_signal,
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

bool wait_for_exit_or_settle(std::uint64_t deadline_ns, const std::string& exit_path,
                             std::int32_t pid) noexcept {
    while (monotonic_now_ns() < deadline_ns) {
        if (file_exists(exit_path) && !group_alive(pid)) {
            return true;
        }
        sleep_ms(poll_interval_ms);
    }
    return false;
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

core::Status finalize_stop(const std::string& exit_path, std::int32_t pid,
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

} // namespace nexigen::exec::detail
