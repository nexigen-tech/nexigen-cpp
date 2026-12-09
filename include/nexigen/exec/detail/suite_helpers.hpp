// nexigen::exec — pure supervisor planning helpers (change
// raise-aggregate-coverage, task 3.2).
//
// These functions contain the manifest-only decisions used by the suite
// supervisor: initial group state selection and dependency-ordered
// termination. Keeping them free of runtime handles lets unit tests exercise
// the branches in-process.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/core/result.hpp>
#include <nexigen/exec/app_state.hpp>
#include <nexigen/exec/app_spec.hpp>
#include <nexigen/exec/process_state.hpp>
#include <nexigen/exec/suite_manifest.hpp>
#include <nexigen/exec/suite_state.hpp>
#include <nexigen/phm/recovery_reason.hpp>

namespace nexigen::exec::detail {

/// @brief Initial state for one Function Group named in the manifest.
/// @param manifest Suite manifest.
/// @param group_name Group to resolve.
/// @return The group's initial state, or `"Off"` when it is not declared.
[[nodiscard]] std::string initial_state_for_group(const SuiteManifest& manifest,
                                                  std::string_view group_name);

/// @brief Outcome of validating a start request against the runtime apps.
enum class StartRequestOutcome : std::uint8_t {
    Launch,          ///< The app and its startup configuration exist.
    NothingToLaunch, ///< The state has no configuration for this app.
    UnknownApp,      ///< The app is not part of the suite.
};

/// @brief Validate a start request before touching the runtime app.
/// @param app_found Whether the app is part of the suite.
/// @param config_found Whether the requested state has a startup configuration.
/// @return Launch, NothingToLaunch, or UnknownApp.
[[nodiscard]] StartRequestOutcome start_request_outcome(bool app_found, bool config_found) noexcept;

/// @brief Unified precheck for a PHM recovery restart.
/// @param state Current aggregate suite state.
/// @param app_found Whether the app is part of the suite.
/// @param restarting Whether the app is already restarting.
/// @param budget_exhausted Whether the restart budget is spent.
/// @return `None` when the restart may proceed, otherwise the rejection reason.
[[nodiscard]] nexigen::phm::RecoveryReason
recovery_admission_reason(SuiteState state, bool app_found, bool restarting,
                          bool budget_exhausted) noexcept;

/// @brief Validate a restart request before stopping or launching anything.
/// @param state Current aggregate suite state.
/// @param app_found Whether the app is part of the suite.
/// @param restarting Whether the app is already restarting.
/// @param budget_exhausted Whether the restart budget is spent.
/// @return Success, `InvalidArgument` for an unknown app, or `Conflict` when
///         the suite/app may not restart now.
[[nodiscard]] core::Status restart_precheck(SuiteState state, bool app_found, bool restarting,
                                            bool budget_exhausted) noexcept;

/// @brief Initial state for one Function Group.
/// @param group Manifest group entry.
/// @return Explicit initial state, the RootFG default, the first non-Off state,
///         or `"Off"`.
[[nodiscard]] std::string active_state_for_group(const FunctionGroupConfig& group);

/// @brief Whether one dependency reached its required state.
/// @param tracked Live process state from the control host, if available.
/// @param fallback App-level state used when no control host is attached.
/// @param required Required process state.
/// @param has_control Whether `tracked` is authoritative.
/// @return `true` when the dependency satisfies the requirement.
[[nodiscard]] bool dependency_satisfied(ProcessState tracked, AppState fallback,
                                        ProcessState required, bool has_control) noexcept;

/// @brief Whether every dependency of one application is ready.
/// @param manifest Suite manifest.
/// @param app Dependent application.
/// @param state Group state whose startup configuration supplies dependencies.
/// @param tracked Live process-state lookup.
/// @param fallback App-state lookup.
/// @param has_control Whether `tracked` is authoritative.
/// @return `false` for a missing or unsatisfied dependency.
[[nodiscard]] bool dependencies_ready(const SuiteManifest& manifest, const AppSpec& app,
                                      std::string_view state,
                                      const std::function<ProcessState(std::string_view)>& tracked,
                                      const std::function<AppState(std::string_view)>& fallback,
                                      bool has_control);

/// @brief Whether one dependency failed or exited before satisfying the request.
/// @param manifest Suite manifest.
/// @param app Dependent application.
/// @param state Group state whose startup configuration supplies dependencies.
/// @param state_of App-state lookup.
/// @return `true` when a dependency is Failed, or Exited while Running was required.
[[nodiscard]] bool dependency_failed(const SuiteManifest& manifest, const AppSpec& app,
                                     std::string_view state,
                                     const std::function<AppState(std::string_view)>& state_of);

/// @brief Longest configured startup timeout across one application's dependencies.
/// @param manifest Suite manifest.
/// @param app Dependent application.
/// @param state Group state whose startup configuration supplies dependencies.
/// @param active_state_of Dependency active-state lookup.
/// @return Timeout in nanoseconds, or 0 when no dependency declares one.
[[nodiscard]] std::uint64_t
max_dependency_startup_ns(const SuiteManifest& manifest, const AppSpec& app, std::string_view state,
                          const std::function<std::string_view(std::string_view)>& active_state_of);

/// @brief Whether the manifest's time-base daemon is running.
/// @param manifest Suite manifest.
/// @param state_of App-state lookup.
/// @return `true` when no daemon is declared or the declared one is Running.
[[nodiscard]] bool
time_base_daemon_running(const SuiteManifest& manifest,
                         const std::function<AppState(std::string_view)>& state_of);

/// @brief Dependency-ordered termination list for one application.
/// @param manifest Suite manifest.
/// @param app Application to stop.
/// @param state Group state whose startup configuration supplies dependencies.
/// @return Applications in stop order (dependencies first, duplicates removed).
[[nodiscard]] std::vector<std::string>
termination_order(const SuiteManifest& manifest, const AppSpec& app, std::string_view state);

} // namespace nexigen::exec::detail
