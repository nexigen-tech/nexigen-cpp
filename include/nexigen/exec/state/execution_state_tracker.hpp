// nexigen::exec — readiness and completion tracker (change
// introduce-platformfg-process-model; spec exec/process-types).
//
// Tracks the readiness of every manifested process so a Function Group switch
// to `Run` can be confirmed only when all bound daemons have reported `Run`
// and all bound oneshots have exited with status 0. COM-free by design: the
// state channel feeds it from the control path and it can be unit-tested
// without the iceoryx2 gate. This header is declarative only; the cold-path
// member and free `to_string` definitions live in
// `src/exec/state/execution_state_tracker.cpp` (nexigen_exec_state_control).
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/contracts/app_state.hpp>
#include <nexigen/exec/process/process_state.hpp>
#include <nexigen/exec/process/process_type.hpp>
#include <nexigen/exec/state/state_dependent_startup_config.hpp>

namespace nexigen::exec {

/// @brief Per-process readiness and completion bookkeeping.
///
/// One record per manifested application. A `daemon` starts in
/// `AppState::Unknown` and becomes `Running` when it reports readiness; an
/// `oneshot` never reports and becomes `Exited` when it exits 0. Any other
/// termination (including a daemon exiting without a stop request) marks the
/// record `Failed`. A requested stop resets the record, so a later start must
/// report readiness again. Single-threaded: owned by the EM control thread.
///
/// @note Spec `exec/process-types`, requirement "Daemon readiness is
///       reported".
/// @note Spec `exec/process-types`, requirement "State change is confirmed by
///       readiness and completion".
class ExecutionStateTracker {
public:
    /// @brief Register one manifested process.
    ///
    /// Registration is idempotent: an existing record keeps its state and only
    /// its declared type is refreshed, so a repeated `SetState` does not erase
    /// a readiness report.
    ///
    /// @param name Application name.
    /// @param type Declared termination behavior.
    /// @param reporting Whether the process reports readiness.
    /// @param config Startup configuration associated with the current state.
    /// @param attempt Attempt number for the current launch.
    void register_process(std::string_view name, ProcessType type, bool reporting = true,
                          const StateDependentStartupConfig* config = nullptr,
                          std::uint32_t attempt = 0, bool optional = false) noexcept;

    /// @brief Mark a process as optional/non-gating for confirmation.
    void set_optional(std::string_view name, bool optional = true) noexcept;
    /// @brief Whether a process is optional/non-gating.
    [[nodiscard]] bool optional(std::string_view name) const noexcept;

    /// @brief Report the readiness of a daemon.
    ///
    /// Only a `daemon` reporting `AppState::Running` is accepted; a `oneshot`
    /// does not report readiness (Non-reporting process).
    ///
    /// @param name Application name.
    /// @param state Reported state; only `Running` confirms readiness.
    /// @return `true` when the report was accepted and recorded.
    [[nodiscard]] bool report_execution_state(std::string_view name,
                                              nexigen::contracts::AppState state) noexcept;

    /// @brief Record a process exit and classify it by type and status.
    ///
    /// A `oneshot` exiting 0 is a normal termination; any other exit (a
    /// non-zero `oneshot`, or any `daemon` exit without a stop request) is an
    /// unexpected self-termination.
    ///
    /// @param name Application name.
    /// @param exit_code Process exit status.
    /// @return `true` for a normal oneshot termination, `false` for a failure
    ///         or an unknown name.
    [[nodiscard]] bool on_exit(std::string_view name, int exit_code) noexcept;

    /// @brief Record a requested stop.
    ///
    /// A deliberate stop is not a self-termination, so the record returns to
    /// the unready starting state instead of `Failed`.
    ///
    /// @param name Application name.
    void on_stop(std::string_view name) noexcept;

    /// @brief Record a successful launch.
    ///
    /// A reporting process starts in `Starting` and must report `Running`; a
    /// non-reporting process enters `Running` immediately. A previous terminal
    /// or failed record is cleared so a relaunch cannot confirm on stale data.
    ///
    /// @param name Application name.
    /// @param config Startup configuration associated with the launch.
    /// @param attempt Attempt number for the launch.
    void on_launch(std::string_view name, const StateDependentStartupConfig* config = nullptr,
                   std::uint32_t attempt = 0) noexcept;

    /// @brief Record a successful reap after a deliberate stop.
    ///
    /// @param name Application name.
    void on_reaped(std::string_view name) noexcept;

    /// @brief Backward-compatible alias for `on_launch`.
    ///
    /// @param name Application name.
    void on_start(std::string_view name) noexcept;

    /// @brief Current state of one process.
    ///
    /// @param name Application name.
    /// @return The recorded state, or `AppState::Unknown` for an unknown name.
    [[nodiscard]] nexigen::contracts::AppState state(std::string_view name) const noexcept;

    /// @brief Current AUTOSAR process state.
    ///
    /// @param name Application name.
    /// @return The recorded process state, or `Idle` for an unknown name.
    [[nodiscard]] ProcessState process_state(std::string_view name) const noexcept;

    /// @brief Whether an application reports readiness.
    ///
    /// @param name Application name.
    /// @return `true` when the process was registered as reporting and has
    ///         reported readiness.
    [[nodiscard]] bool reporting(std::string_view name) const noexcept;

    /// @brief Startup configuration associated with the last launch.
    ///
    /// @param name Application name.
    /// @return The associated configuration, or `nullptr` when the name is
    ///         unknown or no configuration was recorded.
    [[nodiscard]] const StateDependentStartupConfig* config(std::string_view name) const noexcept;

    /// @brief Attempt number associated with the last launch.
    ///
    /// @param name Application name.
    /// @return The recorded attempt number, or `0` for an unknown name.
    [[nodiscard]] std::uint32_t attempt(std::string_view name) const noexcept;

    /// @brief Whether a daemon has reported readiness.
    ///
    /// @param name Application name.
    /// @return `true` only for a `daemon` whose recorded state is `Running`.
    [[nodiscard]] bool ready(std::string_view name) const noexcept;

    /// @brief Number of registered processes.
    ///
    /// @return The record count.
    [[nodiscard]] std::size_t process_count() const noexcept;

    /// @brief Whether every registered process satisfies the `Run` condition.
    ///
    /// @return `true` when every daemon has reported readiness and every
    ///         oneshot has exited 0; `true` when nothing is registered.
    [[nodiscard]] bool run_confirmed() const noexcept;

    /// @brief Whether a bound subset satisfies the `Run` condition.
    ///
    /// @param names Applications bound to the switching Function Group.
    /// @return `true` when every named daemon has reported readiness and every
    ///         named oneshot has exited 0; `false` for an unknown name.
    [[nodiscard]] bool run_confirmed(std::span<const std::string> names) const noexcept;

    /// @brief Cold-path diagnostic (mandate 9).
    ///
    /// @return `ExecutionStateTracker(name=type/state, ...)`.
    [[nodiscard]] std::string to_string() const;

private:
    /// @brief One process's declared type and current state.
    struct Record {
        std::string name{};                                 ///< Application name.
        ProcessType type{ProcessType::Daemon};              ///< Declared termination behavior.
        bool reporting{true};                               ///< Whether readiness is reported.
        bool optional{false};                               ///< Non-gating (recorder) process.
        ProcessState process_state{ProcessState::Idle};     ///< AUTOSAR process state.
        bool failed{false};                                 ///< Last termination was abnormal.
        const StateDependentStartupConfig* config{nullptr}; ///< Last launch configuration.
        std::uint32_t attempt{0};                           ///< Last launch attempt.
    };

    /// @brief Mutable lookup by application name.
    ///
    /// @param name Application name.
    /// @return The record, or `nullptr` when unknown.
    [[nodiscard]] Record* find(std::string_view name) noexcept;

    /// @brief Const lookup by application name.
    ///
    /// @param name Application name.
    /// @return The record, or `nullptr` when unknown.
    [[nodiscard]] const Record* find(std::string_view name) const noexcept;

    /// @brief Whether one record satisfies the confirmation condition.
    ///
    /// @param record Record to inspect.
    /// @return `true` for a ready daemon or a successfully exited oneshot.
    [[nodiscard]] static bool confirmed(const Record& record) noexcept;

    std::vector<Record> processes_{}; ///< Records in registration order.
};

/// @brief Free helper (mandate 9): mirrors the member.
///
/// @param tracker Tracker to render.
/// @return The same text as `tracker.to_string()`.
[[nodiscard]] std::string to_string(const ExecutionStateTracker& tracker);

} // namespace nexigen::exec
