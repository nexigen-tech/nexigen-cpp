// nexigen::exec — pure supervisor planning helpers (change
// raise-aggregate-coverage, task 3.2).
#include <nexigen/exec/suite/detail/suite_helpers.hpp>

#include <algorithm>

#include <nexigen/exec/control/root_function_group.hpp>

namespace nexigen::exec::detail {

std::string initial_state_for_group(const SuiteManifest& manifest, std::string_view group_name) {
    for (const FunctionGroupConfig& group : manifest.function_groups) {
        if (group.name == group_name) {
            return active_state_for_group(group);
        }
    }
    return "Off";
}

StartRequestOutcome start_request_outcome(bool app_found, bool config_found) noexcept {
    if (!app_found) {
        return StartRequestOutcome::UnknownApp;
    }
    return config_found ? StartRequestOutcome::Launch : StartRequestOutcome::NothingToLaunch;
}

nexigen::contracts::RecoveryReason recovery_admission_reason(SuiteState state, bool app_found,
                                                             bool restarting,
                                                             bool budget_exhausted) noexcept {
    if (!accepts_recovery_restart(state)) {
        return nexigen::contracts::RecoveryReason::NotOperational;
    }
    if (!app_found) {
        return nexigen::contracts::RecoveryReason::UnknownProcess;
    }
    if (restarting || budget_exhausted) {
        return nexigen::contracts::RecoveryReason::AlreadyRestarting;
    }
    return nexigen::contracts::RecoveryReason::None;
}

core::Status restart_precheck(SuiteState state, bool app_found, bool restarting,
                              bool budget_exhausted) noexcept {
    if (!accepts_recovery_restart(state)) {
        return std::unexpected(core::ErrorCode::Conflict);
    }
    if (!app_found) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (restarting || budget_exhausted) {
        return std::unexpected(core::ErrorCode::Conflict);
    }
    return {};
}

namespace {

[[nodiscard]] const AppSpec* find_app(const SuiteManifest& manifest,
                                      std::string_view name) noexcept {
    for (const AppSpec& app : manifest.apps) {
        if (app.app == name) {
            return &app;
        }
    }
    return nullptr;
}

void collect_termination(const SuiteManifest& manifest, std::string_view state, const AppSpec& app,
                         std::vector<std::string>& visited, std::vector<std::string>& order) {
    if (std::find(visited.begin(), visited.end(), app.app) != visited.end()) {
        return;
    }
    visited.emplace_back(app.app);
    if (const StateDependentStartupConfig* config = find_startup_config(app, state);
        config != nullptr) {
        for (const ExecutionDependency& dependency : config->dependencies) {
            if (const AppSpec* target = find_app(manifest, dependency.process); target != nullptr) {
                collect_termination(manifest, state, *target, visited, order);
            }
        }
    }
    order.emplace_back(app.app);
}

} // namespace

std::string active_state_for_group(const FunctionGroupConfig& group) {
    if (is_root_function_group(group.name)) {
        return std::string(root_function_group_initial_state(group.initial_state));
    }
    if (!group.initial_state.empty()) {
        return group.initial_state;
    }
    for (const std::string& state : group.states) {
        if (state != "Off") {
            return state;
        }
    }
    return "Off";
}

std::vector<std::string> termination_order(const SuiteManifest& manifest, const AppSpec& app,
                                           std::string_view state) {
    std::vector<std::string> visited;
    std::vector<std::string> order;
    collect_termination(manifest, state, app, visited, order);
    return order;
}

bool dependency_satisfied(ProcessState tracked, nexigen::contracts::AppState fallback,
                          ProcessState required, bool has_control) noexcept {
    if (has_control) {
        return tracked == required;
    }
    if (required == ProcessState::Terminated) {
        return fallback == nexigen::contracts::AppState::Exited;
    }
    return fallback == nexigen::contracts::AppState::Running;
}

bool dependencies_ready(
    const SuiteManifest& manifest, const AppSpec& app, std::string_view state,
    const std::function<ProcessState(std::string_view)>& tracked,
    const std::function<nexigen::contracts::AppState(std::string_view)>& fallback,
    bool has_control) {
    const StateDependentStartupConfig* config = find_startup_config(app, state);
    if (config == nullptr) {
        return true;
    }
    for (const ExecutionDependency& dependency : config->dependencies) {
        if (find_app(manifest, dependency.process) == nullptr) {
            return false;
        }
        if (!dependency_satisfied(tracked(dependency.process), fallback(dependency.process),
                                  dependency.state, has_control)) {
            return false;
        }
    }
    return true;
}

bool dependency_failed(
    const SuiteManifest& manifest, const AppSpec& app, std::string_view state,
    const std::function<nexigen::contracts::AppState(std::string_view)>& state_of) {
    const StateDependentStartupConfig* config = find_startup_config(app, state);
    if (config == nullptr) {
        return false;
    }
    for (const ExecutionDependency& dependency : config->dependencies) {
        if (find_app(manifest, dependency.process) == nullptr) {
            continue;
        }
        const nexigen::contracts::AppState observed = state_of(dependency.process);
        if (observed == nexigen::contracts::AppState::Failed ||
            (observed == nexigen::contracts::AppState::Exited &&
             dependency.state == ProcessState::Running)) {
            return true;
        }
    }
    return false;
}

std::uint64_t max_dependency_startup_ns(
    const SuiteManifest& manifest, const AppSpec& app, std::string_view state,
    const std::function<std::string_view(std::string_view)>& active_state_of) {
    const StateDependentStartupConfig* config = find_startup_config(app, state);
    if (config == nullptr) {
        return 0U;
    }
    std::uint64_t max_ms = 0;
    for (const ExecutionDependency& dependency : config->dependencies) {
        const AppSpec* target = find_app(manifest, dependency.process);
        if (target == nullptr) {
            continue;
        }
        const StateDependentStartupConfig* dependency_config =
            find_startup_config(*target, active_state_of(dependency.process));
        if (dependency_config != nullptr && dependency_config->startup_timeout_ms > max_ms) {
            max_ms = dependency_config->startup_timeout_ms;
        }
    }
    return max_ms * 1'000'000U;
}

bool time_base_daemon_running(
    const SuiteManifest& manifest,
    const std::function<nexigen::contracts::AppState(std::string_view)>& state_of) {
    if (manifest.time_base_process.empty()) {
        return true;
    }
    return state_of(manifest.time_base_process) == nexigen::contracts::AppState::Running;
}

} // namespace nexigen::exec::detail
