// nexigen::exec — stop-path primitives (change raise-aggregate-coverage,
// task 3.2).
//
// These functions implement the signal/exit-file half of `ExecutionManager::
// stop`. They are free of runtime handles, so unit tests can drive every
// branch with a temporary directory and a process-group id.
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include <nexigen/core/result.hpp>
#include <nexigen/exec/instance/instance_lifecycle.hpp>
#include <nexigen/exec/process/terminated_by.hpp>

namespace nexigen::exec::detail {

/// @brief Attribute a child termination to the execution_manager or itself.
/// @param execution_manager_stopped Whether the stop deadline expired first.
/// @param reaped Whether `waitpid` returned a real status.
/// @param status Raw wait status.
/// @return `ExecutionManager` for a forced stop, `Self` for a normal exit,
///         otherwise `Unknown`.
[[nodiscard]] TerminatedBy attribution(bool execution_manager_stopped, bool reaped,
                                       int status) noexcept;

/// @brief Signal a process group, tolerating a group that is already gone.
/// @param pid Process-group id (the supervisor pid).
/// @param signal Signal number.
/// @param sent_signal Set when the group accepted the signal.
/// @param last_signal Records the accepted signal.
/// @return Success, or `SystemError` for a signal error other than `ESRCH`.
[[nodiscard]] core::Status send_group_signal(std::int32_t pid, int signal, bool& sent_signal,
                                             std::optional<std::int32_t>& last_signal) noexcept;

/// @brief Poll until the exit record exists and the group is gone.
/// @param deadline_ns Monotonic deadline in nanoseconds.
/// @param exit_path Instance `exit.json` path.
/// @param pid Process-group id.
/// @return `true` when the stop settled before the deadline.
[[nodiscard]] bool wait_for_exit_or_settle(std::uint64_t deadline_ns, const std::string& exit_path,
                                           std::int32_t pid) noexcept;

/// @brief Update `terminated_by` in an existing exit record.
/// @param exit_path Instance `exit.json` path.
/// @param value New attribution.
void rewrite_terminated_by(const std::string& exit_path, TerminatedBy value) noexcept;

/// @brief Write an exit record when the supervisor did not publish one.
/// @param exit_path Instance `exit.json` path.
/// @param resource Start-time metadata for the uptime.
/// @param signal_number Last signal sent, if any.
/// @param attribution_value Attribution to record.
void write_fallback_exit(const std::string& exit_path, const ResourceMetadata& resource,
                         std::optional<std::int32_t> signal_number,
                         TerminatedBy attribution_value) noexcept;

/// @brief Finalize a stop by publishing or updating the exit record.
/// @param exit_path Instance `exit.json` path.
/// @param pid Process-group id.
/// @param resource Start-time metadata.
/// @param sent_signal Whether a signal was sent.
/// @param last_signal Last signal sent, if any.
/// @return Success, or `SystemError` when the group survives the stop.
[[nodiscard]] core::Status finalize_stop(const std::string& exit_path, std::int32_t pid,
                                         const ResourceMetadata& resource, bool sent_signal,
                                         std::optional<std::int32_t> last_signal) noexcept;

} // namespace nexigen::exec::detail
