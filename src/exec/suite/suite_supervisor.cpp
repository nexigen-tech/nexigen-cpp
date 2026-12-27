// nexigen::exec — suite process orchestration and supervisor loop
// (change refactor-app-suite-layers; spec execution_manager/app-suite).
//
// COLD PATH ONLY. The suite supervisor launches one per-instance supervisor
// per application, polls instance files, and applies restart/impact policy.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <nexigen/core/result.hpp>
#include <nexigen/app/stop_reason.hpp>
#include <nexigen/app/run_identity.hpp>
#include <nexigen/chrono/time_base_client.hpp>
#include <nexigen/exec/state/detail/time_base_gate.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/exec/process/child_process.hpp>
#include <nexigen/exec/control/control_host.hpp>
#include <nexigen/exec/control/detail/execution_time_monitor.hpp>
#include <nexigen/exec/process/detail/path_utils.hpp>
#include <nexigen/exec/suite/detail/suite_helpers.hpp>
#include <nexigen/exec/suite/detail/suite_launch_plan.hpp>
#include <nexigen/exec/suite/detail/suite_reporting.hpp>
#include <nexigen/exec/suite/detail/suite_runtime_state.hpp>
#include <nexigen/exec/suite/detail/suite_supervisor.hpp>
#include <nexigen/exec/detail/sys_helpers.hpp>
#include <nexigen/exec/process/exit_metadata.hpp>
#include <nexigen/exec/suite/impact_on_app_suite_operability.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/instance/instance_layout.hpp>
#include <nexigen/exec/control/execution_manager_logging.hpp>
#include <nexigen/exec/control/root_function_group.hpp>
#include <nexigen/contracts/root_function_group.hpp>
#include <nexigen/exec/suite/suite_app_status.hpp>
#include <nexigen/exec/control/execution_manager_metric_sink.hpp>
#include <nexigen/exec/suite/suite_exit.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/detail/suite_telemetry_profile.hpp>
#include <nexigen/exec/suite/suite_state.hpp>
#include <nexigen/exec/suite/suite_status.hpp>
#include <nexigen/exec/state/unrecoverable_state.hpp>
#include <nexigen/exec/resource/cgroup_budget.hpp>

#include "../coverage_flush.hpp"

namespace nexigen::exec::detail {

namespace {

[[nodiscard]] const StateDependentStartupConfig& active_config(const RuntimeApp& app) noexcept {
    const StateDependentStartupConfig* config = find_startup_config(app.spec, app.active_state);
    return config == nullptr ? app.spec.startup_configs.front() : *config;
}

[[nodiscard]] std::uint64_t
termination_grace_s(const StateDependentStartupConfig& config) noexcept {
    return (config.termination_timeout_ms + 999U) / 1000U;
}

void reap_supervisors() noexcept {
    int status = 0;
    while (::waitpid(-1, &status, WNOHANG) > 0) {}
}

[[nodiscard]] bool read_exit_metadata(const std::string& instance_dir, ExitMetadata& out) noexcept {
    return read_json_into(instance_file_path(instance_dir, "exit.json"), out);
}

[[nodiscard]] SuiteStatus build_suite_status(const RuntimeSuite& suite) {
    SuiteStatus status{};
    status.state = suite.state;
    status.suite_id = suite.manifest->suite_id;
    status.run_dir = suite.manifest->run_dir;
    status.artifacts_path = suite.manifest->artifacts_path;
    status.suite_restarts_used = suite.suite_restarts_used;
    status.apps.reserve(suite.apps.size());
    for (const RuntimeApp& app : suite.apps) {
        SuiteAppStatus entry{};
        entry.app = app.spec.app;
        entry.instance = app.spec.instance;
        entry.instance_dir = app.instance_dir;
        entry.artifact_dir = app.artifact_dir;
        entry.attempt = app.attempt;
        entry.state = app.state;
        entry.restarts_used = app.restarts_used;
        status.apps.push_back(std::move(entry));
    }
    return status;
}

void write_suite_status(const RuntimeSuite& suite) {
    write_suite_status_file(build_suite_status(suite), suite.state_path);
}

void write_suite_exit(RuntimeSuite& suite, SuiteState state, std::string_view reason) {
    suite.state = state;
    SuiteExit exit{};
    exit.state = state;
    exit.reason = std::string(reason);
    const std::uint64_t now = monotonic_now_ns();
    if (now != 0 && suite.start_mono_ns != 0 && now >= suite.start_mono_ns) {
        exit.uptime_s = (now - suite.start_mono_ns) / nanoseconds_per_second;
    }
    write_suite_exit_file(exit, suite.exit_path);
    write_suite_status(suite);
}

[[nodiscard]] RuntimeApp* find_runtime_app(RuntimeSuite& suite, std::string_view name) noexcept {
    for (RuntimeApp& app : suite.apps) {
        if (app.spec.app == name) {
            return &app;
        }
    }
    return nullptr;
}

void collect_stop_order(const RuntimeSuite& suite, const RuntimeApp& app,
                        std::vector<std::string>& visited, std::vector<std::string>& order) {
    for (const std::string& name :
         detail::termination_order(*suite.manifest, app.spec, app.active_state)) {
        if (std::find(visited.begin(), visited.end(), name) == visited.end()) {
            visited.push_back(name);
            order.push_back(name);
        }
    }
}

void stop_all(RuntimeSuite& suite) {
    std::vector<std::string> visited;
    std::vector<std::string> order;
    for (const RuntimeApp& app : suite.apps) {
        collect_stop_order(suite, app, visited, order);
    }
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        RuntimeApp* app = nullptr;
        for (RuntimeApp& candidate : suite.apps) {
            if (candidate.spec.app == *it) {
                app = &candidate;
                break;
            }
        }
        if (app == nullptr) {
            continue;
        }
        if (app->state == nexigen::contracts::AppState::Running ||
            app->state == nexigen::contracts::AppState::Restarting || app->child_pid > 0 ||
            app->supervisor_pid > 0) {
            static_cast<void>(app->stop(termination_grace_s(active_config(*app))));
        }
        const std::int32_t pgid = app->child_pid;
        if (pgid > 0 && group_alive(pgid)) {
            static_cast<void>(::kill(-static_cast<pid_t>(pgid), SIGKILL));
        }
    }
    reap_supervisors();
}

[[nodiscard]] bool launch_app(RuntimeSuite& suite, RuntimeApp& app) {
    ++app.attempt;
    if (app.spec.app == suite.manifest->recorder.process &&
        !write_suite_recorder_config(*suite.manifest, app.spec.app, app.instance_dir).has_value()) {
        return false;
    }
    if (suite.manifest->metrics_bridge.has_value() &&
        app.spec.app == suite.manifest->metrics_bridge->process &&
        !write_metrics_bridge_config(*suite.manifest, app.spec.app, app.instance_dir).has_value()) {
        return false;
    }
    const SuiteLaunchPlan plan = resolve_suite_launch(*suite.manifest, app.spec, active_config(app),
                                                      app.attempt, app.instance_dir);
    app.artifact_dir = plan.artifact_dir;

    const core::Status started = app.launch(plan.identity, plan.command, plan.options);
    if (started) {
        suite.execution_time.add_aggregate("exec.app_launch_total");
        if (suite.control != nullptr) {
            suite.control->on_launched(app.spec.app);
            const std::uint64_t start_ticks =
                app.child_pid > 0 ? proc_start_ticks(app.child_pid) : 0U;
            suite.control->update_application(app.spec.app,
                                              static_cast<std::uint32_t>(app.child_pid),
                                              app.attempt, app.restarts_used, start_ticks);
        }
    }
    return started.has_value();
}

void schedule_retry_or_fail(RuntimeSuite& suite, RuntimeApp& app) {
    const StateDependentStartupConfig& config = active_config(app);
    if (app.restarts_used < config.restart_attempts) {
        ++app.restarts_used;
        app.state = nexigen::contracts::AppState::Restarting;
        app.next_restart_ns = monotonic_now_ns() + config.restart_delay_s * nanoseconds_per_second;
        suite.execution_time.add_aggregate("exec.app_restart_scheduled_total");
        log_execution_manager(core::LogLevel::Info,
                              std::format("event=retry_scheduled app={} instance={} "
                                          "attempt={} impact={} delay_s={}",
                                          app.spec.app, app.spec.instance, app.attempt,
                                          nexigen::exec::to_string(app.spec.impact),
                                          config.restart_delay_s));
    } else {
        app.state = nexigen::contracts::AppState::Failed;
        suite.execution_time.add_aggregate("exec.app_failure_total");
        if (suite.control != nullptr) {
            suite.control->on_failed(app.spec.app);
        }
        if (app.spec.impact == ImpactOnAppSuiteOperability::Degrade) {
            suite.state = SuiteState::Degraded;
        }
        log_execution_manager(core::LogLevel::Warning,
                              std::format("event=app_failed app={} instance={} impact={} "
                                          "suite_state={}",
                                          app.spec.app, app.spec.instance,
                                          nexigen::exec::to_string(app.spec.impact),
                                          nexigen::exec::to_string(suite.state)));
    }
    if (suite.control != nullptr) {
        suite.control->update_application(app.spec.app, static_cast<std::uint32_t>(app.child_pid),
                                          app.attempt, app.restarts_used, 0U);
    }
    suite.dirty = true;
}

void cleanup_suite_cgroups_after_stop(RuntimeSuite& suite) {
    if (suite.manifest == nullptr) {
        return;
    }
    const core::Status cleaned = cleanup_suite_cgroups(*suite.manifest);
    if (!cleaned) {
        log_execution_manager(core::LogLevel::Warning,
                              std::format("event=cgroup_cleanup_failed suite={} detail={}",
                                          suite.manifest->suite_id,
                                          core::to_string(cleaned.error())));
    }
    if (const std::uint64_t failures = take_cgroup_cleanup_failures(); failures > 0U) {
        suite.execution_time.add_aggregate("exec.cgroup_cleanup_failures_total", failures);
    }
}

void finish_failed(RuntimeSuite& suite) {
    // Unrecoverable State (spec exec/process-types): the suite owns a one-way
    // latch, so a repeated failure path cannot re-run the terminator or hook.
    suite.unrecoverable.enter();
    if (suite.control != nullptr) {
        suite.control->shutdown_machine();
    }
    for (RuntimeApp& app : suite.apps) {
        if (app.state != nexigen::contracts::AppState::Failed) {
            app.state = nexigen::contracts::AppState::Stopped;
        }
    }
    suite.execution_time.add_aggregate("exec.suite_fail_total");
    log_execution_manager(core::LogLevel::Error,
                          std::format("event=suite_failed suite={} reason=restart_exhausted",
                                      suite.manifest->suite_id));
    stop_all(suite);
    cleanup_suite_cgroups_after_stop(suite);
    write_suite_exit(suite, SuiteState::Failed, "restart_exhausted");
    shutdown_execution_manager_logging();
    child_exit(0);
}

void trigger_suite_restart(RuntimeSuite& suite) {
    if (suite.suite_restarts_used >= suite.manifest->suite_restart_attempts) {
        finish_failed(suite);
    }
    ++suite.suite_restarts_used;
    suite.execution_time.add_aggregate("exec.suite_restart_total");
    log_execution_manager(core::LogLevel::Warning,
                          std::format("event=suite_restart trigger={} used={} limit={} "
                                      "delay_s={}",
                                      "failure", suite.suite_restarts_used,
                                      suite.manifest->suite_restart_attempts,
                                      suite.manifest->suite_restart_delay_s));
    stop_all(suite);
    suite.pending_states.clear();
    for (RuntimeApp& app : suite.apps) {
        app.state = nexigen::contracts::AppState::Restarting;
        app.restarts_used = 0;
        app.exit_consumed = false;
        app.launch_failed = false;
        app.child_pid = 0;
        app.supervisor_pid = 0;
        app.next_restart_ns = 0;
    }
    suite.state = SuiteState::Running;
    suite.suite_restart_pending = true;
    suite.next_suite_restart_ns =
        monotonic_now_ns() + suite.manifest->suite_restart_delay_s * nanoseconds_per_second;
    suite.dirty = true;
    write_suite_status(suite);
}

/// The manifest's time-base daemon is alive (or no binding is declared).
[[nodiscard]] const RuntimeApp* find_app_by_name(const RuntimeSuite& suite,
                                                 std::string_view name) noexcept;

[[nodiscard]] ProcessState tracked_state_of(const RuntimeSuite& suite,
                                            std::string_view name) noexcept {
    return suite.control != nullptr ? suite.control->process_state(name) : ProcessState::Idle;
}

[[nodiscard]] nexigen::contracts::AppState app_state_of(const RuntimeSuite& suite,
                                                        std::string_view name) noexcept {
    const RuntimeApp* app = find_app_by_name(suite, name);
    return app != nullptr ? app->state : nexigen::contracts::AppState::Unknown;
}

[[nodiscard]] std::string_view active_state_of(const RuntimeSuite& suite,
                                               std::string_view name) noexcept {
    const RuntimeApp* app = find_app_by_name(suite, name);
    return app != nullptr ? std::string_view(app->active_state) : std::string_view{};
}

[[nodiscard]] bool time_base_daemon_running(const RuntimeSuite& suite) noexcept {
    return detail::time_base_daemon_running(
        *suite.manifest, [&](std::string_view name) { return app_state_of(suite, name); });
}

void handle_abnormal(RuntimeSuite& suite, RuntimeApp& app, int exit_code) {
    if (suite.manifest != nullptr && suite.manifest->metrics_bridge.has_value() &&
        app.spec.app == suite.manifest->metrics_bridge->process) {
        if (suite.state == SuiteState::Running) {
            suite.state = SuiteState::Degraded;
        }
        log_execution_manager(core::LogLevel::Warning,
                              std::format("event=metrics_bridge_degraded app={} instance={} "
                                          "reason=exited exit_code={}",
                                          app.spec.app, app.spec.instance, exit_code));
        schedule_retry_or_fail(suite, app);
        return;
    }
    if (app.spec.impact == ImpactOnAppSuiteOperability::Failure) {
        trigger_suite_restart(suite);
        return;
    }
    // A process that stopped because the time base was lost is held out of the
    // restart loop until the daemon is running and Ready again; the hold does
    // not consume its restart budget.
    if (suite.manifest != nullptr && !suite.manifest->time_base_process.empty() &&
        detail::hold_retry_for_time_base(suite.manifest->time_base_segment,
                                         time_base_daemon_running(suite), exit_code)) {
        app.state = nexigen::contracts::AppState::Restarting;
        app.time_base_held = true;
        app.next_restart_ns =
            monotonic_now_ns() + active_config(app).restart_delay_s * nanoseconds_per_second;
        log_execution_manager(core::LogLevel::Warning,
                              std::format("event=retry_held app={} instance={} "
                                          "reason=time_base_lost",
                                          app.spec.app, app.spec.instance));
        suite.dirty = true;
        return;
    }
    schedule_retry_or_fail(suite, app);
}

/// A dependency is ready when its application is alive (state Running).
[[nodiscard]] const RuntimeApp* find_app_by_name(const RuntimeSuite& suite,
                                                 std::string_view name) noexcept {
    for (const RuntimeApp& candidate : suite.apps) {
        if (candidate.spec.app == name) {
            return &candidate;
        }
    }
    return nullptr;
}

/// All declared dependencies have reached their required state; an unknown
/// dependency is never ready (the dependent fails visibly instead of launching
/// blind).
[[nodiscard]] bool dependencies_ready(const RuntimeSuite& suite, const RuntimeApp& app) noexcept {
    if (!detail::dependencies_ready(
            *suite.manifest, app.spec, app.active_state,
            [&](std::string_view name) { return tracked_state_of(suite, name); },
            [&](std::string_view name) { return app_state_of(suite, name); },
            suite.control != nullptr)) {
        return false;
    }
    for (const ExecutionDependency& dependency : active_config(app).dependencies) {
        if (!suite.manifest->time_base_process.empty() &&
            dependency.process == suite.manifest->time_base_process &&
            !detail::time_base_ready(suite.manifest->time_base_segment)) {
            return false; // daemon is Running but the base is not Ready yet
        }
    }
    return true;
}

/// A dependency that failed or exited can never satisfy a Running dependency.
[[nodiscard]] bool dependency_failed(const RuntimeSuite& suite, const RuntimeApp& app) noexcept {
    return detail::dependency_failed(
        *suite.manifest, app.spec, app.active_state,
        [&](std::string_view name) { return app_state_of(suite, name); });
}

/// The longest configured dependency startup timeout (0 = unset).
[[nodiscard]] std::uint64_t max_dependency_startup_ns(const RuntimeSuite& suite,
                                                      const RuntimeApp& app) noexcept {
    return detail::max_dependency_startup_ns(
        *suite.manifest, app.spec, app.active_state,
        [&](std::string_view name) { return active_state_of(suite, name); });
}

void launch_all(RuntimeSuite& suite) {
    const std::uint64_t now = monotonic_now_ns();
    for (RuntimeApp& app : suite.apps) {
        app.active_state =
            detail::initial_state_for_group(*suite.manifest, app.spec.function_group);
        if (find_startup_config(app.spec, app.active_state) == nullptr) {
            app.state = nexigen::contracts::AppState::Stopped;
            suite.dirty = true;
            continue;
        }
        if (suite.manifest->metrics_bridge.has_value() &&
            app.spec.app == suite.manifest->metrics_bridge->process) {
            app.state = nexigen::contracts::AppState::Stopped;
            log_execution_manager(core::LogLevel::Info,
                                  std::format("event=metrics_bridge_awaiting_recorder app={} "
                                              "instance={} reason=no_control_host",
                                              app.spec.app, app.spec.instance));
            suite.dirty = true;
            continue;
        }
        if (!active_config(app).dependencies.empty() && !dependencies_ready(suite, app)) {
            // Dependency gating (REQ_EM_001): wait until every dependency
            // reports Running.
            app.dependencies_pending = true;
            const std::uint64_t deadline = max_dependency_startup_ns(suite, app);
            app.dependency_deadline_ns = deadline == 0U ? 0U : now + deadline;
            log_execution_manager(core::LogLevel::Info,
                                  std::format("event=dependency_wait app={} instance={}",
                                              app.spec.app, app.spec.instance));
            suite.dirty = true;
            continue;
        }
        static_cast<void>(launch_app(suite, app));
    }
}

/// Advance every configured initial state through the shared transition engine.
/// Each request returns `InProgress` until readiness confirms or the transition
/// fails; a failed transition leaves the group `Undefined` and the suite
/// `Degraded`.
void advance_pending_states(RuntimeSuite& suite) {
    if (suite.control == nullptr || suite.pending_states.empty()) {
        return;
    }
    for (auto it = suite.pending_states.begin(); it != suite.pending_states.end();) {
        const nexigen::contracts::StateResult result =
            suite.control->request_state(it->group, it->target);
        if (result == nexigen::contracts::StateResult::InProgress) {
            ++it;
            continue;
        }
        if (result == nexigen::contracts::StateResult::Success) {
            suite.execution_time.add_aggregate("exec.state_transition_total");
            log_execution_manager(core::LogLevel::Info,
                                  std::format("event=state_entered group={} state={}", it->group,
                                              suite.control->group_state(it->group)));
        } else {
            suite.execution_time.add_aggregate("exec.state_transition_total");
            suite.execution_time.add_aggregate("exec.state_transition_failure_total");
            if (suite.state == SuiteState::Running) {
                suite.state = SuiteState::Degraded;
            }
            log_execution_manager(
                core::LogLevel::Error,
                std::format("event=state_transition_failed group={} state={} result={}", it->group,
                            it->target, nexigen::contracts::to_string(result)));
        }
        suite.dirty = true;
        it = suite.pending_states.erase(it);
    }
}

/// @brief Suite start requests only RootFG Startup when RootFG is declared.
///
/// Without RootFG every configured group enters its initial state as before.
/// With RootFG declared the supervisor does not pre-start application groups
/// beside RootFG:Startup; they are started later after RootFG reaches Run.
///
/// @param suite Runtime suite whose pending state list is filled.
/// @note Spec `exec/app-suite`, requirement "Suite start requests only RootFG
///       Startup".
/// @note Spec `exec/root-function-group`, requirement "Application Function
///       Groups do not start before RootFG Run".
void start_suite_apps(RuntimeSuite& suite) {
    if (suite.control == nullptr) {
        launch_all(suite);
        return;
    }
    suite.control->reset_groups();
    for (RuntimeApp& app : suite.apps) {
        app.state = nexigen::contracts::AppState::Stopped;
        app.dependencies_pending = false;
        app.dependency_deadline_ns = 0;
        app.exit_consumed = false;
        app.launch_failed = false;
    }
    suite.pending_states.clear();
    const bool has_root = std::any_of(
        suite.manifest->function_groups.begin(), suite.manifest->function_groups.end(),
        [](const FunctionGroupConfig& group) { return is_root_function_group(group.name); });
    suite.pending_states.reserve(has_root ? 1U : suite.manifest->function_groups.size());
    for (const FunctionGroupConfig& group : suite.manifest->function_groups) {
        if (has_root && !is_root_function_group(group.name)) {
            continue;
        }
        suite.pending_states.push_back(PendingGroupState{
            group.name, detail::initial_state_for_group(*suite.manifest, group.name)});
    }
    advance_pending_states(suite);
}

void apply_launch_failures(RuntimeSuite& suite) {
    bool failure_impact_failed = false;
    for (const RuntimeApp& app : suite.apps) {
        if (suite.manifest != nullptr && suite.manifest->metrics_bridge.has_value() &&
            app.spec.app == suite.manifest->metrics_bridge->process) {
            continue;
        }
        if (app.launch_failed && app.spec.impact == ImpactOnAppSuiteOperability::Failure) {
            failure_impact_failed = true;
            break;
        }
    }
    if (failure_impact_failed) {
        trigger_suite_restart(suite);
        return;
    }
    for (RuntimeApp& app : suite.apps) {
        if (app.launch_failed) {
            app.launch_failed = false;
            schedule_retry_or_fail(suite, app);
        }
    }
}

[[noreturn]] void finish_suite_stop(RuntimeSuite& suite, const SuiteManifest& manifest) {
    log_execution_manager(core::LogLevel::Info,
                          std::format("event=stop_requested suite={}", manifest.suite_id));
    if (suite.control != nullptr) {
        suite.control->shutdown_machine();
    }
    stop_all(suite);
    for (RuntimeApp& app : suite.apps) {
        app.state = nexigen::contracts::AppState::Stopped;
    }
    cleanup_suite_cgroups_after_stop(suite);
    write_suite_exit(suite, SuiteState::Stopped, "operator_stop");
    log_execution_manager(
        core::LogLevel::Info,
        std::format("event=suite_stopped suite={} reason=operator_stop", manifest.suite_id));
    shutdown_execution_manager_logging();
    child_exit(0);
}

[[nodiscard]] bool advance_suite_restart(RuntimeSuite& suite, const SuiteManifest& manifest,
                                         std::uint64_t now) {
    if (!suite.suite_restart_pending) {
        return false;
    }
    if (now >= suite.next_suite_restart_ns) {
        suite.suite_restart_pending = false;
        suspend_execution_manager_logging();
        start_suite_apps(suite);
        if (suite.control == nullptr) {
            apply_launch_failures(suite);
        }
        static_cast<void>(resume_execution_manager_logging());
        log_execution_manager(core::LogLevel::Info,
                              std::format("event=suite_restart suite={} used={} limit={}",
                                          manifest.suite_id, suite.suite_restarts_used,
                                          manifest.suite_restart_attempts));
        for (const RuntimeApp& app : suite.apps) {
            log_execution_manager(core::LogLevel::Info,
                                  std::format("event=app_launch app={} instance={} "
                                              "attempt={} pid={} state={}",
                                              app.spec.app, app.spec.instance, app.attempt,
                                              app.child_pid,
                                              nexigen::contracts::to_string(app.state)));
        }
        write_suite_status(suite);
    }
    return true;
}

/// Explicit per-application state machine. Returns true when an abnormal exit
/// scheduled a suite-wide restart, so the caller stops scanning this tick.
class AppStateMachine {
public:
    AppStateMachine(RuntimeSuite& suite, RuntimeApp& app) noexcept : suite_(suite), app_(app) {}

    [[nodiscard]] bool advance(std::uint64_t now) {
        switch (app_.state) {
            case nexigen::contracts::AppState::Running:    return on_running();
            case nexigen::contracts::AppState::Restarting: return on_restart_timer(now);
            default:                                       return false;
        }
    }

private:
    void log_exit(const ExitMetadata& exit) const {
        if (exit.exit_code.has_value()) {
            log_execution_manager(core::LogLevel::Info,
                                  std::format("event=app_exit app={} instance={} "
                                              "attempt={} exit_code={}",
                                              app_.spec.app, app_.spec.instance, app_.attempt,
                                              *exit.exit_code));
        } else if (exit.signal.has_value()) {
            log_execution_manager(core::LogLevel::Warning,
                                  std::format("event=app_exit app={} instance={} "
                                              "attempt={} signal={}",
                                              app_.spec.app, app_.spec.instance, app_.attempt,
                                              *exit.signal));
        }
    }

    [[nodiscard]] bool on_running() {
        if (app_.exit_consumed) {
            return false;
        }
        ExitMetadata exit{};
        if (!read_exit_metadata(app_.instance_dir, exit)) {
            return false;
        }
        app_.exit_consumed = true;
        return on_exit_consumed(exit);
    }

    [[nodiscard]] bool on_exit_consumed(const ExitMetadata& exit) {
        log_exit(exit);
        suite_.execution_time.add_aggregate("exec.app_exit_total");
        if (suite_.control != nullptr) {
            suite_.control->on_exited(app_.spec.app, exit.exit_code.value_or(1));
        }
        // A oneshot exiting 0 is a normal termination; a daemon exiting at all
        // without a stop request is an unexpected self-termination, and any
        // non-zero status is a failure (spec exec/process-types).
        if (exit.exit_code.has_value() && *exit.exit_code == 0 &&
            app_.spec.type == ProcessType::Oneshot) {
            app_.state = nexigen::contracts::AppState::Exited;
            suite_.dirty = true;
            return false;
        }
        // While the control host drives a transition, the shared transition
        // engine owns the failure result; do not race it with the supervisor's
        // own retry policy.
        if (suite_.control != nullptr &&
            suite_.control->transition_active(app_.spec.function_group)) {
            app_.state = nexigen::contracts::AppState::Failed;
            suite_.dirty = true;
            return false;
        }
        handle_abnormal(suite_, app_, exit.exit_code.value_or(1));
        return suite_.suite_restart_pending;
    }

    [[nodiscard]] bool on_restart_timer(std::uint64_t now) {
        if (app_.next_restart_ns == 0 || now < app_.next_restart_ns) {
            return false;
        }
        // A retry held because the time base was lost stays parked until the
        // daemon reports Ready; polling keeps the restart budget untouched and
        // never launches while the base is unusable.
        if (app_.time_base_held) {
            if (suite_.manifest == nullptr ||
                !detail::time_base_ready(suite_.manifest->time_base_segment)) {
                app_.next_restart_ns = now;
                return false;
            }
            app_.time_base_held = false;
        }
        app_.launch_failed = false;
        suspend_execution_manager_logging();
        const bool launched = launch_app(suite_, app_);
        static_cast<void>(resume_execution_manager_logging());
        if (!launched) {
            on_launch_failed();
        } else {
            log_execution_manager(core::LogLevel::Info,
                                  std::format("event=app_launch app={} instance={} "
                                              "attempt={} pid={} state=running",
                                              app_.spec.app, app_.spec.instance, app_.attempt,
                                              app_.child_pid));
        }
        suite_.dirty = true;
        return false;
    }

    void on_launch_failed() {
        app_.launch_failed = false;
        log_execution_manager(core::LogLevel::Warning,
                              std::format("event=app_launch_failed app={} "
                                          "instance={} attempt={}",
                                          app_.spec.app, app_.spec.instance, app_.attempt));
        schedule_retry_or_fail(suite_, app_);
    }

    RuntimeSuite& suite_;
    RuntimeApp& app_;
};

void advance_suite_apps(RuntimeSuite& suite, std::uint64_t now) {
    for (RuntimeApp& app : suite.apps) {
        if (app.dependencies_pending) {
            // Dependency gating (REQ_EM_001): launch once ready, fail visibly
            // on a failed dependency or an expired deadline.
            if (dependencies_ready(suite, app)) {
                app.dependencies_pending = false;
                app.dependency_deadline_ns = 0;
                suspend_execution_manager_logging();
                const bool ok = launch_app(suite, app);
                static_cast<void>(resume_execution_manager_logging());
                if (!ok) {
                    app.launch_failed = true;
                    apply_launch_failures(suite);
                    return;
                }
                suite.dirty = true;
                continue;
            }
            if (dependency_failed(suite, app) ||
                (app.dependency_deadline_ns != 0U && now >= app.dependency_deadline_ns)) {
                app.dependencies_pending = false;
                app.dependency_deadline_ns = 0;
                app.state = nexigen::contracts::AppState::Failed;
                if (app.spec.impact == ImpactOnAppSuiteOperability::Degrade) {
                    suite.state = SuiteState::Degraded;
                }
                log_execution_manager(core::LogLevel::Warning,
                                      std::format("event=dependency_failed app={} instance={}",
                                                  app.spec.app, app.spec.instance));
                suite.dirty = true;
                continue;
            }
            continue; // still waiting
        }
        AppStateMachine machine(suite, app);
        if (machine.advance(now)) {
            break;
        }
    }
}

void apply_suite_control_thread(const SuiteManifest& manifest) noexcept {
    nexigen::runtime::ThreadApplyReport report{};
    const core::Status status = apply_execution_manager_thread_spec(
        manifest.execution_manager_control_thread, report, "suite-supervisor");
    if (!status) {
        const std::string detail = describe_thread_apply_report(report);
        std::fprintf(stderr, "nexigen-exec: control thread spec application failed: %s\n",
                     detail.c_str());
        if (manifest.execution_manager_control_thread.apply_mode() ==
            nexigen::runtime::ThreadApplyMode::Required) {
            child_exit(1); // no application has been launched at this point
        }
    }
}

void initialize_runtime_apps(RuntimeSuite& suite, const SuiteManifest& manifest) {
    suite.apps.reserve(manifest.apps.size());
    for (const AppSpec& app : manifest.apps) {
        RuntimeApp runtime(app);
        runtime.instance_dir = instance_dir_path(manifest.run_dir, app.app, app.instance);
        suite.apps.push_back(std::move(runtime));
    }
}

/// Create the COM control host through the factory inherited from the
/// executable, or return null for the gate-OFF fallback.
[[nodiscard]] std::unique_ptr<ControlHost> create_suite_control(const SuiteManifest& manifest) {
    const ControlHostFactory factory = control_host_factory();
    if (factory == nullptr) {
        return nullptr;
    }
    app::RunIdentity identity{};
    identity.run_id = manifest.run_id;
    identity.run_dir = manifest.run_dir;
    identity.instance_id = "1";
    return factory(manifest, identity);
}

/// Start handler: the transition engine asked for one application in one state.
[[nodiscard]] core::Status suite_start_process(RuntimeSuite& suite, std::string_view app_name,
                                               std::string_view state_name) {
    RuntimeApp* app = find_runtime_app(suite, app_name);
    const bool config_found =
        app != nullptr && find_startup_config(app->spec, state_name) != nullptr;
    switch (detail::start_request_outcome(app != nullptr, config_found)) {
        case detail::StartRequestOutcome::UnknownApp:
            return std::unexpected(core::ErrorCode::InvalidArgument);
        case detail::StartRequestOutcome::NothingToLaunch:
            app->active_state = std::string(state_name);
            return {}; // Not configured for this state: nothing to launch.
        case detail::StartRequestOutcome::Launch: break;
    }
    app->active_state = std::string(state_name);
    suspend_execution_manager_logging();
    const bool started = launch_app(suite, *app);
    static_cast<void>(resume_execution_manager_logging());
    if (!started) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

/// Stop handler: the transition engine asked to stop one application.
[[nodiscard]] core::Status suite_stop_process(RuntimeSuite& suite, std::string_view app_name,
                                              std::string_view state_name) {
    RuntimeApp* app = find_runtime_app(suite, app_name);
    if (app == nullptr) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    std::uint64_t grace_s = 5;
    if (const StateDependentStartupConfig* config = find_startup_config(app->spec, state_name);
        config != nullptr) {
        grace_s = termination_grace_s(*config);
    }
    const core::Status stopped = app->stop(grace_s);
    app->state = nexigen::contracts::AppState::Stopped;
    app->child_pid = 0;
    app->supervisor_pid = 0;
    app->exit_consumed = true;
    if (suite.control != nullptr) {
        suite.control->update_application(app->spec.app, 0U, app->attempt, app->restarts_used, 0U);
    }
    suite.dirty = true;
    return stopped;
}

/// PHM recovery: force-stop and relaunch one application in a new attempt.
///
/// Bypasses the abnormal-termination-only rule but spends one attempt of the
/// process restart budget; the suite state must still be operational and the
/// application may not already be restarting. A failed relaunch hands the
/// process to the retry policy so the budget is exhausted visibly.
[[nodiscard]] core::Status suite_restart_process(RuntimeSuite& suite, std::string_view app_name) {
    RuntimeApp* app = find_runtime_app(suite, app_name);
    const bool restarting =
        app != nullptr && app->state == nexigen::contracts::AppState::Restarting;
    const bool budget_exhausted =
        app != nullptr && app->restarts_used >= active_config(*app).restart_attempts;
    if (const core::Status precheck =
            detail::restart_precheck(suite.state, app != nullptr, restarting, budget_exhausted);
        !precheck) {
        return precheck;
    }
    if (app->child_pid > 0 || app->is_running()) {
        const core::Status stopped = app->stop(termination_grace_s(active_config(*app)));
        app->state = nexigen::contracts::AppState::Stopped;
        app->child_pid = 0;
        app->supervisor_pid = 0;
        app->exit_consumed = true;
        if (!stopped) {
            return stopped;
        }
    }
    app->launch_failed = false;
    app->dependencies_pending = false;
    suspend_execution_manager_logging();
    const bool relaunched = launch_app(suite, *app);
    static_cast<void>(resume_execution_manager_logging());
    if (!relaunched) {
        schedule_retry_or_fail(suite, *app);
        return std::unexpected(core::ErrorCode::SystemError);
    }
    ++app->restarts_used;
    suite.dirty = true;
    return {};
}

void init_suite_logging(const SuiteManifest& manifest) {
    logging::Settings log_settings{};
    const std::string profile_dir = suite_telemetry_profile_dir(manifest);
    const std::string profile_file = profile_dir + "/logging.json";
    const std::string settings_source =
        ::access(profile_file.c_str(), R_OK) == 0 ? profile_dir : manifest.settings_path;
    const core::Status settings_status =
        load_execution_manager_logging_settings(settings_source, log_settings);
    warn_logging_settings_diagnostics(log_settings, settings_status);
    const core::LogLevel log_level =
        manifest.log_level.value_or(log_settings.options().initial_log_level());
    const core::Status log_status = init_execution_manager_logging(
        join_path(manifest.artifacts_path, manifest.suite_id), log_settings, log_level,
        manifest.background_cpu_affinity, manifest.execution_manager_name);
    if (!log_status) {
        warn_execution_manager(
            "event=logging_unavailable detail=execution_manager.jsonl not writable");
    }
}

void log_initial_app_launches(const RuntimeSuite& suite) {
    log_execution_manager(core::LogLevel::Info,
                          std::format("event=suite_started suite={} apps={}",
                                      suite.manifest->suite_id, suite.apps.size()));
    for (const RuntimeApp& app : suite.apps) {
        log_execution_manager(app.state == nexigen::contracts::AppState::Failed
                                  ? core::LogLevel::Warning
                                  : core::LogLevel::Info,
                              std::format("event=app_launch app={} instance={} attempt={} "
                                          "pid={} state={}",
                                          app.spec.app, app.spec.instance, app.attempt,
                                          app.child_pid, nexigen::contracts::to_string(app.state)));
    }
}

} // namespace

void supervisor_tick(RuntimeSuite& suite, const SuiteManifest& manifest,
                     std::uint64_t now) noexcept {
    const bool measure_tick = suite.execution_time.has_tick_jitter();
    const std::uint64_t tick_start = measure_tick ? monotonic_now_ns() : 0U;
    if (file_exists(suite.stop_path)) {
        finish_suite_stop(suite, manifest);
    }
    reap_supervisors();

    if (suite.control != nullptr) {
        suite.control->poll();
        advance_pending_states(suite);
    }

    if (!advance_suite_restart(suite, manifest, now)) {
        advance_suite_apps(suite, now);
    }

    suite.execution_time.sample();
    pump_execution_manager_logging_mirror();
    if (const std::uint64_t failures = take_execution_manager_mirror_failures(); failures > 0U) {
        suite.execution_time.add_aggregate("exec.telemetry_mirror_failures_total", failures);
    }
    if (const std::uint64_t dropped = take_execution_manager_metric_spool_dropped(); dropped > 0U) {
        suite.execution_time.add_aggregate("exec.telemetry_spool_dropped_total", dropped);
    }
    if (const std::uint64_t accounting = take_cgroup_accounting_failures(); accounting > 0U) {
        suite.execution_time.add_aggregate("exec.cgroup_accounting_failures_total", accounting);
    }
    if (const std::uint64_t cleanup = take_cgroup_cleanup_failures(); cleanup > 0U) {
        suite.execution_time.add_aggregate("exec.cgroup_cleanup_failures_total", cleanup);
    }
    if (const std::uint64_t status_failures = take_suite_status_failures(); status_failures > 0U) {
        suite.execution_time.add_aggregate("exec.suite_status_failures_total", status_failures);
    }

    if (suite.dirty) {
        write_suite_status(suite);
        suite.dirty = false;
    }

    if (measure_tick) {
        const std::uint64_t tick_end = monotonic_now_ns();
        if (tick_start != 0U && tick_end >= tick_start) {
            suite.execution_time.record_tick_duration_us(
                static_cast<double>(tick_end - tick_start) / 1000.0);
        }
    }
}

/// Register the execution-time budget meter and fix the budgeted probe set.
///
/// Runs before the control transport opens. A registration failure writes a
/// failing start report and names the offending group on standard error, so the
/// suite fails to start instead of running without its execution-time metric.
void initialize_suite_execution_time(RuntimeSuite& suite, const SuiteManifest& manifest,
                                     int report_fd, std::uint32_t max_explicit_histograms) {
    const core::Result<void, ExecutionManagerMetrics::RegistrationFailure> initialized =
        suite.execution_time.initialize(manifest, max_explicit_histograms);
    if (initialized.has_value()) {
        return;
    }
    const ExecutionManagerMetrics::RegistrationFailure& failure = initialized.error();
    const std::string group{failure.group};
    std::fprintf(stderr, "nexigen-exec: %s\n",
                 std::format("event=execution_time_meter_unavailable group={} code={}", group,
                             core::to_string(failure.code))
                     .c_str());
    StartReport report{0, static_cast<std::int32_t>(core::ErrorCode::SystemError)};
    static_cast<void>(write_start_report(report_fd, report));
    static_cast<void>(::close(report_fd));
    child_exit(1);
}

/// Prepare paths, start time, unrecoverable hooks, and suite.json.
void initialize_suite_runtime(RuntimeSuite& suite, const SuiteManifest& manifest,
                              const std::string& suite_dir, int report_fd) {
    suite.manifest = &manifest;
    suite.suite_dir = suite_dir;
    suite.state_path = join_path(suite_dir, "suite-state.json");
    suite.exit_path = join_path(suite_dir, "suite-exit.json");
    suite.stop_path = join_path(suite_dir, "stop.request");
    suite.start_mono_ns = monotonic_now_ns();
    suite.unrecoverable.set_process_terminator([&suite] { stop_all(suite); });
    suite.unrecoverable.set_project_hook([&suite] {
        log_execution_manager(
            core::LogLevel::Error,
            std::format("event=unrecoverable_state suite={}", suite.manifest->suite_id));
    });

    const SuiteMetadata metadata = build_suite_metadata(manifest, ::getpid(), suite.start_mono_ns);
    if (!write_suite_metadata_file(metadata, suite_dir)) {
        StartReport report{0, static_cast<std::int32_t>(core::ErrorCode::SystemError)};
        static_cast<void>(write_start_report(report_fd, report));
        static_cast<void>(::close(report_fd));
        child_exit(1);
    }
}

/// Create the control host and install the suite start/stop handlers.
void install_suite_control(RuntimeSuite& suite, const SuiteManifest& manifest) {
    suite.control = create_suite_control(manifest);
    if (suite.control == nullptr) {
        return;
    }
    suite.control->set_start_handler([&suite](std::string_view app, std::string_view state) {
        return suite_start_process(suite, app, state);
    });
    suite.control->set_stop_handler([&suite](std::string_view app, std::string_view state) {
        return suite_stop_process(suite, app, state);
    });
    suite.control->set_restart_handler(
        [&suite](std::string_view app) { return suite_restart_process(suite, app); });
    suite.control->set_recovery_admission([&suite](std::string_view app) {
        const RuntimeApp* target = find_app_by_name(suite, app);
        const bool restarting =
            target != nullptr && target->state == nexigen::contracts::AppState::Restarting;
        const bool budget_exhausted =
            target != nullptr && target->restarts_used >= active_config(*target).restart_attempts;
        return detail::recovery_admission_reason(suite.state, target != nullptr, restarting,
                                                 budget_exhausted);
    });
}

/// Start the configured initial states, report success, and initialize logs.
void start_suite_and_report(RuntimeSuite& suite, const SuiteManifest& manifest, int report_fd) {
    std::string digest_error;
    if (!verify_settings_digests(manifest, digest_error)) {
        std::fprintf(stderr, "nexigen-exec: %s\n", digest_error.c_str());
        StartReport report{0, static_cast<std::int32_t>(core::ErrorCode::SecurityError)};
        static_cast<void>(write_start_report(report_fd, report));
        static_cast<void>(::close(report_fd));
        child_exit(1);
    }
    start_suite_apps(suite);
    write_suite_status(suite);

    StartReport report{::getpid(), 0};
    static_cast<void>(write_start_report(report_fd, report));
    static_cast<void>(::close(report_fd));

    init_suite_logging(manifest);
    configure_execution_manager_mirror(manifest);
    log_initial_app_launches(suite);

    if (suite.control == nullptr) {
        apply_launch_failures(suite);
    }
    write_suite_status(suite);
}

/// Run the supervisor polling loop until the process exits.
[[noreturn]] void run_suite_loop(RuntimeSuite& suite, const SuiteManifest& manifest) {
    for (;;) {
        const std::uint64_t now = monotonic_now_ns();
        supervisor_tick(suite, manifest, now);
        sleep_ms(suite_poll_interval_ms);
    }
}

void run_suite_supervisor(const SuiteManifest& manifest, const std::string& suite_dir,
                          int report_fd, std::uint32_t max_explicit_histograms) {
    static_cast<void>(reset_execution_manager_affinity());
    apply_suite_control_thread(manifest);

    RuntimeSuite suite{};
    initialize_suite_runtime(suite, manifest, suite_dir, report_fd);
    initialize_suite_execution_time(suite, manifest, report_fd, max_explicit_histograms);
    initialize_runtime_apps(suite, manifest);
    install_suite_control(suite, manifest);
    start_suite_and_report(suite, manifest, report_fd);
    run_suite_loop(suite, manifest);
}

} // namespace nexigen::exec::detail
