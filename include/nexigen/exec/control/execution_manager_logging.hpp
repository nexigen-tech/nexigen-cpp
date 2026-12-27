// nexigen::exec — execution_manager-owned logging and CPU affinity
// (change nexigen-exec-logging; spec execution_manager/logging).
//
// COLD PATH ONLY. All functions are control-plane helpers used by the CLI and
// the detached suite supervisor. The asynchronous FileLogger worker is
// suspended and joined before every fork performed after initialization.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/file_logger.hpp>

namespace nexigen::exec {

struct SuiteManifest;

/// @brief Load `<settings_path>/logging.json` through the logging
///        settings pipeline.
///
/// An empty path disables only the file source: the environment overlay still
/// applies, so `NEXIGEN_LOG_*` values reach the execution_manager without a
/// settings file. A missing file keeps defaults; an unreadable or invalid file
/// produces a diagnostic and does not fail the command.
///
/// @param settings_path Absolute suite settings directory or empty.
/// @param out Receives the merged settings, including `initial_log_level`,
///        logger worker affinity, maximum file size, poll interval and
///        anti-spam policy.
/// @return Success or a `core::Status` describing why the file could not be
///         applied; `out` still carries every valid merged field on failure.
/// @note Spec `exec/logging`, requirement "Suite logging settings supply
///       operational fields".
[[nodiscard]] core::Status load_execution_manager_logging_settings(std::string_view settings_path,
                                                                   logging::Settings& out) noexcept;

/// @brief Build the execution_manager file-logger config from merged settings.
///
/// Copied out of `start_logger` so the mapping is testable without touching
/// the filesystem. The override order is:
///
/// 1. copy `settings` and replace `log_root_directory` with `primary_dir`;
/// 2. map through the shared validated logger settings factories/builders
///    (level, poll interval, maximum size and `spam_protection`);
/// 3. override `app_name` (`execution_manager_name` or `nexigen-exec`),
///    `base_dir`, `file_name` (`execution_manager.jsonl`),
///    `rotation.kind = None` and `initial_level`;
/// 4. set `background_cpus` to the shared suite background pool;
/// 5. clear `max_file_size_bytes` when `max_file_size_set` is false, so the
///    execution_manager keeps its unlimited default.
///
/// `throttle` is left at its default disabled state: settings supply the
/// anti-spam policy directly and never synthesize a file throttle.
///
/// @param settings Merged logging settings.
/// @param primary_dir Execution_manager log directory; replaces the settings
///        root and is owned by the execution_manager.
/// @param execution_manager_name Application name recorded in every line;
///        empty selects `nexigen-exec`.
/// @param level Effective execution_manager level.
/// @param background_cpus Shared suite background core pool.
/// @return Immutable validated config, or `InvalidArgument` on a mapping or
///         invariant failure.
/// @note Spec `exec/logging`, requirement "Suite logging settings supply
///       operational fields".
[[nodiscard]] core::Result<logging::ValidatedFileLoggerConfig>
make_execution_manager_logger_config(const logging::Settings& settings,
                                     std::string_view primary_dir,
                                     std::string_view execution_manager_name, core::LogLevel level,
                                     const nexigen::runtime::CpuSet& background_cpus) noexcept;

/// @brief Report a logging-settings load failure through the warning channel.
///
/// Emits one warning per recorded diagnostic, naming its source, field and
/// detail, or one fallback warning when the failure carries no diagnostics.
/// Does nothing when `status` is success. Uses `warn_execution_manager`, so the
/// warning goes to the execution_manager log when it is active and to standard
/// error before initialization.
///
/// @param settings Merged settings carrying the diagnostics.
/// @param status Result returned by `load_execution_manager_logging_settings`.
/// @note Spec `exec/logging`, requirement "Suite logging settings supply
///       operational fields".
void warn_logging_settings_diagnostics(const logging::Settings& settings,
                                       const core::Status& status) noexcept;

/// @brief Initialize the process-local execution_manager logger.
///
/// `level` is the already-resolved effective level; the shared
/// `background_cpus` pool places the writer thread. The primary directory
/// is tried first, then `<cwd>/.nexigen-exec`. The file name is always
/// `execution_manager.jsonl`, scheduled rotation stays disabled, and the
/// application name comes from `execution_manager_name` (default
/// `nexigen-exec`).
///
/// @param primary_dir Preferred log directory, normally
///        `<artifacts_path>/<suite_id>`.
/// @param settings Merged logging settings supplying the level, poll interval,
///        size limit (only when `max_file_size_set`) and anti-spam policy.
/// @param level Effective execution_manager level.
/// @param background_cpus Shared suite background core pool.
/// @param execution_manager_name Application name recorded in every line.
/// @return Success, or `SystemError` when neither location can be opened
///         (logging stays inactive and diagnostics continue on stderr).
/// @note Spec `exec/logging`, requirement "ExecutionManager diagnostics use the
///       project file logger".
/// @note Spec `exec/logging`, requirement "Log location follows the manifest
///       and suite metadata".
/// @note Spec `exec/logging`, requirement "Logging is best-effort".
[[nodiscard]] core::Status
init_execution_manager_logging(std::string_view primary_dir, const logging::Settings& settings,
                               core::LogLevel level,
                               const nexigen::runtime::CpuSet& background_cpus = {},
                               std::string_view execution_manager_name = {}) noexcept;

/// @brief Flush and destroy the logger so no worker thread survives a fork.
///
/// The stored directory, settings, level, and background pool are retained for
/// `resume_execution_manager_logging`.
///
/// @note Spec `exec/logging`, requirement "Logger lifecycle is fork-safe".
void suspend_execution_manager_logging() noexcept;

/// @brief Recreate the logger with the stored directory/settings/level/thread
///        spec.
///
/// Called in the parent after every fork while logging was active.
///
/// @return Success when the logger is active again, or `SystemError` when it
///         cannot be recreated; supervision continues either way.
/// @note Spec `exec/logging`, requirement "Logger lifecycle is fork-safe".
/// @note Spec `exec/logging`, requirement "Logging is best-effort".
[[nodiscard]] core::Status resume_execution_manager_logging() noexcept;

/// @brief Flush accepted records.
///
/// @return Success when logging is inactive, or the logger flush result.
/// @note Spec `exec/logging`, requirement "Logger lifecycle is fork-safe".
[[nodiscard]] core::Status flush_execution_manager_logging() noexcept;

/// @brief Emit one execution_manager record.
///
/// Formatting and enqueue happen on the calling control thread only; the call
/// is a no-op when logging is inactive.
///
/// @param level Record level; records below the effective level are dropped.
/// @param message Message text, copied before the call returns.
/// @note Spec `exec/logging`, requirement "ExecutionManager logging is cold
///       path only".
void log_execution_manager(core::LogLevel level, std::string_view message) noexcept;

/// @brief Configure the suite supervisor's log replay/live mirror on the cold path.
void configure_execution_manager_mirror(const SuiteManifest& manifest) noexcept;
/// @brief Pump status polling and bounded replay/live mirroring on a supervisor tick.
void pump_execution_manager_logging_mirror() noexcept;
/// @brief Drain mirror failure delta since the previous call.
[[nodiscard]] std::uint64_t take_execution_manager_mirror_failures() noexcept;

/// @brief Report a warning through the execution_manager warning channel.
///
/// Writes a warning-level record when logging is active, otherwise one
/// `nexigen-exec:` line on standard error. Used before returning any JSON
/// state-write error.
///
/// @param message Warning text.
/// @note Spec `exec/logging`, requirement "State write failures are reported".
void warn_execution_manager(std::string_view message) noexcept;

/// @brief Whether the execution_manager logger is currently initialized.
///
/// @return `true` when records would be written to a file.
/// @note Spec `exec/logging`, requirement "Logging is best-effort".
[[nodiscard]] bool execution_manager_logging_active() noexcept;

/// @brief Path of the active execution_manager log.
///
/// @return `<base_dir>/execution_manager.jsonl` when active, otherwise empty.
/// @note Spec `exec/logging`, requirement "ExecutionManager diagnostics use the
///       project file logger".
[[nodiscard]] std::string execution_manager_logging_path();

/// @brief Post-pin worker CPU mask of the active logger.
///
/// @return The worker mask when active, otherwise 0.
/// @note Spec `exec/logging`, requirement "Global logging settings supply
///       operational fields".
[[nodiscard]] std::uint64_t execution_manager_logging_writer_mask() noexcept;

/// @brief Flush and destroy the logger; idempotent.
///
/// Called before `_exit` so accepted records reach the file.
///
/// @note Spec `exec/logging`, requirement "Logger lifecycle is fork-safe".
void shutdown_execution_manager_logging() noexcept;

/// @brief Apply a full thread spec on the calling thread before its control
///        loop.
///
/// Applies name, affinity, and scheduler attributes as requested and exposes
/// the per-attribute outcome for diagnostics. Under the default `BestEffort`
/// mode a rejected attribute produces a warning and does not abort; a
/// `Required` attribute that cannot be applied returns `SystemError`.
///
/// @param spec Thread placement to apply; empty fields are not requested.
/// @param report Receives the per-attribute application outcome.
/// @param context Diagnostic context appended to warnings, such as
///        `control thread`.
/// @return Success (including best-effort partial application), or
///         `SystemError` when a required attribute fails.
/// @note Spec `exec/logging`, requirement "Manifest configures
///       execution_manager thread affinity".
/// @note Spec `exec/logging`, requirement "Affinity failures are non-fatal
///       warnings".
[[nodiscard]] core::Status
apply_execution_manager_thread_spec(const nexigen::runtime::ThreadSpec& spec,
                                    nexigen::runtime::ThreadApplyReport& report,
                                    std::string_view context = {}) noexcept;

/// @brief Apply a full thread spec on the calling thread before its control
///        loop.
///
/// Convenience overload that discards the per-attribute report.
///
/// @param spec Thread placement to apply; empty fields are not requested.
/// @param context Diagnostic context appended to warnings.
/// @return Success (including best-effort partial application), or
///         `SystemError` when a required attribute fails.
/// @note Spec `exec/logging`, requirement "Manifest configures
///       execution_manager thread affinity".
[[nodiscard]] core::Status
apply_execution_manager_thread_spec(const nexigen::runtime::ThreadSpec& spec,
                                    std::string_view context = {}) noexcept;

/// @brief Human-readable per-attribute rendering of a thread apply report.
///
/// Names which of name, affinity, and scheduler were requested, applied, and
/// failed, plus the first error, without claiming the thread is unpinned when
/// some attributes applied.
///
/// @param report Report produced by `apply_execution_manager_thread_spec`.
/// @return Operator-facing warning text.
/// @note Spec `exec/logging`, requirement "Affinity failures are non-fatal
///       warnings".
[[nodiscard]] std::string
describe_thread_apply_report(const nexigen::runtime::ThreadApplyReport& report);

/// @brief Legacy CPU-list adapter for control-thread affinity.
///
/// An empty list means "leave untouched".
///
/// @param cpus CPU indices to apply; duplicates and out-of-range entries are
///        reported as warnings under best-effort.
/// @param context Diagnostic context appended to warnings.
/// @return Success, or `SystemError` when a required application fails.
/// @note Spec `exec/logging`, requirement "Affinity failures are non-fatal
///       warnings".
[[nodiscard]] core::Status apply_execution_manager_affinity(std::span<const std::uint32_t> cpus,
                                                            std::string_view context = {}) noexcept;

/// @brief Reset the calling thread to all online CPUs.
///
/// Used in forked children so an execution_manager control pin never leaks
/// into application processes.
///
/// @return Success or the `core::Status` from the affinity call.
/// @note Spec `exec/logging`, scenario "Applications keep their own affinity".
/// @note Spec `exec/process-supervision`, scenario "Empty CPU set retains existing reset behavior".
[[nodiscard]] core::Status reset_execution_manager_affinity() noexcept;

} // namespace nexigen::exec
