// nexigen::exec — COM-free control-host boundary for the suite supervisor
// (change unify-exec-suite-control-path).
//
// `nexigen_exec` defines only this interface and the factory slot. The concrete
// COM-enabled host lives in `nexigen_exec_control`; the executable installs its
// factory before forking a suite supervisor, so the child inherits it.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>

#include <nexigen/app/run_identity.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/exec/process/process_state.hpp>
#include <nexigen/contracts/state_result.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/contracts/recovery_reason.hpp>

namespace nexigen::exec {

/// @brief Callback that starts/stops one application through the suite host.
///
/// The first argument is the application name, the second the Function Group
/// State that selects the startup configuration. It returns success when the
/// supervised process was launched or stopped.
using ProcessHandler = std::function<core::Status(std::string_view app, std::string_view state)>;

/// @brief Side-effect-free admission check for a PHM recovery restart.
///
/// Returns `RecoveryReason::None` when the suite can take the restart, or the
/// reason it cannot. The suite supervisor installs it because only it knows the
/// suite state.
using RecoveryAdmissionFn = std::function<nexigen::contracts::RecoveryReason(std::string_view app)>;

/// @brief Readiness/transition surface shared by the suite supervisor and the
///        COM host.
///
/// The suite supervisor keeps ownership of `ChildProcess`, attempt artifacts,
/// and the restart policy; the control host owns the `StateClient`, the
/// per-application readiness listeners, the process table, and the transition
/// engine. Start/stop handlers are the only boundary between them.
class ControlHost {
public:
    virtual ~ControlHost() = default;

    /// @brief Drain readiness events and state commands.
    virtual void poll() noexcept = 0;

    /// @brief Request one Function Group state.
    ///
    /// @param group Function Group name.
    /// @param state Target state name.
    /// @return Transition result; `InProgress` means retry later.
    [[nodiscard]] virtual nexigen::contracts::StateResult
    request_state(std::string_view group, std::string_view state) noexcept = 0;

    /// @brief Current state of one Function Group (`Undefined` after failure).
    ///
    /// @param group Function Group name.
    /// @return Current state name, or `Undefined` after a failed transition.
    /// @note Spec `exec/function-group-state`, requirement "Failed transition
    ///       leaves the group Undefined".
    [[nodiscard]] virtual std::string_view group_state(std::string_view group) const noexcept = 0;

    /// @brief Whether a transition is currently running for one group.
    ///
    /// @param group Function Group name.
    /// @return `true` while a transition for the group is in flight.
    /// @note Spec `exec/function-group-state`, requirement "Transition is
    ///       single-flight and cancellable".
    [[nodiscard]] virtual bool transition_active(std::string_view group) const noexcept = 0;

    /// @brief Reset every group to its first declared state and drop pending
    ///        transitions (used before a whole-suite restart).
    virtual void reset_groups() noexcept = 0;

    /// @brief Record the EM-owned `RootFG` `Off` state at suite shutdown.
    virtual void shutdown_machine() noexcept = 0;

    /// @brief Install the suite process-start callback.
    ///
    /// @param handler Callback invoked for every subsequent process start.
    virtual void set_start_handler(ProcessHandler handler) = 0;

    /// @brief Install the suite process-stop callback.
    ///
    /// @param handler Callback invoked for every subsequent process stop.
    virtual void set_stop_handler(ProcessHandler handler) = 0;

    /// @brief Forced restart of one supervised application (PHM recovery).
    ///
    /// The suite supervisor performs the restart: it force-stops the named
    /// application when running and relaunches it in a new attempt without
    /// consuming `restart_attempts`.
    using RestartHandler = std::function<core::Status(std::string_view app)>;

    /// @brief Install the suite recovery-restart callback.
    ///
    /// @param handler Callback invoked for every subsequent PHM restart.
    virtual void set_restart_handler(RestartHandler handler) = 0;

    /// @brief Restart one application on behalf of PHM.
    ///
    /// @param app Application name from the PHM manifest.
    /// @return Success when the application was relaunched, or the supervisor
    ///         error (`InvalidArgument` for an unknown name, `Conflict` while
    ///         the suite is stopping or the application is already restarting).
    [[nodiscard]] virtual core::Status restart_process(std::string_view app) noexcept = 0;

    /// @brief Whether an application has reported readiness.
    ///
    /// @param app Application name.
    /// @return `true` when the application currently reports readiness.
    /// @note Spec `exec/process-types`, requirement "Daemon readiness is
    ///       reported".
    [[nodiscard]] virtual bool ready(std::string_view app) const noexcept = 0;

    /// @brief Current process state of one application.
    ///
    /// @param app Application name.
    /// @return The recorded process state, or `Idle` for an unknown name.
    /// @note Spec `exec/process-types`, requirement "Process lifecycle states".
    [[nodiscard]] virtual ProcessState process_state(std::string_view app) const noexcept = 0;

    /// @brief Current application state of one application.
    ///
    /// @param app Application name.
    /// @return The reported application state, or `Unknown` for an unknown name.
    /// @note Spec `exec/application-state`, requirement "Report application
    ///       state".
    [[nodiscard]] virtual nexigen::contracts::AppState
    app_state(std::string_view app) const noexcept = 0;

    /// @brief Notify the host that the supervisor launched/restarted a process.
    ///
    /// @param app Application name.
    virtual void on_launched(std::string_view app) noexcept = 0;

    /// @brief Report the launched process identity and attempt counters.
    ///
    /// The suite supervisor calls this after a successful launch so the status
    /// snapshot carries the real pid, start ticks, attempt and restart count.
    /// The default implementation is a no-op for lightweight test hosts.
    ///
    /// @param app Application name.
    /// @param pid Child pid (0 when not known).
    /// @param attempt Current attempt number.
    /// @param restarts_used Restarts consumed by the application.
    /// @param start_ticks `/proc/<pid>/stat` starttime (0 when unavailable).
    virtual void update_application(std::string_view app, std::uint32_t pid, std::uint32_t attempt,
                                    std::uint32_t restarts_used,
                                    std::uint64_t start_ticks) noexcept {
        (void)app;
        (void)pid;
        (void)attempt;
        (void)restarts_used;
        (void)start_ticks;
    }

    /// @brief Notify the host that the supervisor observed an exit.
    ///
    /// @param app Application name.
    /// @param exit_code Observed process exit status.
    virtual void on_exited(std::string_view app, int exit_code) noexcept = 0;

    /// @brief Install the admission check consulted before a PHM restart is queued.
    ///
    /// @param fn Check returning `RecoveryReason::None` when the restart may be
    ///           admitted.
    virtual void set_recovery_admission(RecoveryAdmissionFn fn) noexcept = 0;

    /// @brief Notify the host that a process spent its restart budget.
    ///
    /// @param app Application name that will not be launched again.
    /// @note Spec `exec/process-lifecycle-events`, requirement "EM publishes
    ///       process lifecycle".
    virtual void on_failed(std::string_view app) noexcept = 0;
};

/// @brief Factory installed by the COM-enabled executable.
using ControlHostFactory = std::unique_ptr<ControlHost> (*)(const SuiteManifest&,
                                                            const app::RunIdentity&);

/// @brief Install or clear the process-wide factory.
///
/// @param factory Factory function, or `nullptr` for the gate-OFF fallback.
void set_control_host_factory(ControlHostFactory factory) noexcept;

/// @brief Current process-wide factory, or `nullptr`.
[[nodiscard]] ControlHostFactory control_host_factory() noexcept;

/// @brief Install the COM control factory (defined only in
///        `nexigen_exec_control`).
void install_control_host_factory() noexcept;

/// @brief Record one best-effort suite status publication degradation.
///
/// The COM control host calls this on Field creation, write, or notification
/// failure; the supervisor drains the count into
/// `exec.suite_status_failures_total`.
void record_suite_status_failure() noexcept;

/// @brief Atomically drain recorded suite status degradation events.
/// @return Number of events since the previous drain.
[[nodiscard]] std::uint64_t take_suite_status_failures() noexcept;

/// @brief Total recorded suite status degradation events.
/// @return Cumulative count.
[[nodiscard]] std::uint64_t suite_status_failures_total() noexcept;

} // namespace nexigen::exec
