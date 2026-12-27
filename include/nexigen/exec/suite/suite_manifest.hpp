// nexigen::exec — parsed and validated suite manifest
// (change refactor-execution_manager-structure; spec execution_manager/app-suite).
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/exec/instance/app_spec.hpp>
#include <nexigen/exec/control/platform_controls.hpp>
#include <nexigen/exec/instance/instance_settings.hpp>
#include <nexigen/exec/suite/metrics_bridge_config.hpp>
#include <nexigen/exec/suite/recorder_config.hpp>
#include <nexigen/contracts/root_function_group.hpp>
#include <nexigen/exec/resource/host_capacity.hpp>

namespace nexigen::exec {

/// @brief One Function Group of the EM's own configuration (REQ_EM_005): its
///        name and the states it can be in.
///
/// Owned by `SuiteManifest` and copied into `FunctionGroupRegistry` at startup.
/// The list of states is the vocabulary a `SetState` target is validated
/// against; the group's current state is runtime data held by the registry,
/// not here.
///
/// @note Spec `exec/app-suite`, requirement "Function Group configuration".
struct FunctionGroupConfig {
    std::string name{};                ///< Group name, e.g. `ADAS`.
    std::vector<std::string> states{}; ///< States the group can be in.
    /// Optional suite-start state; empty = first non-Off state.
    std::string initial_state{};

    /// @brief Cold-path diagnostic rendering of the group configuration.
    ///
    /// @return Human-readable text naming the group, its states, and its initial state.
    /// @note Project mandate 9.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Parsed and validated suite manifest.
///
/// The declarative description of a suite: identity, roots, logging level,
/// restart budget, EM thread placement, Function Groups, and applications.
/// `load_suite_manifest` fills it and `validate_suite_manifest` checks it
/// before any process starts; the detached supervisor then holds it read-only
/// for the suite lifetime. Cold path only.
///
/// @note Spec `exec/app-suite`, requirement "Suite manifest has a fixed
///       schema".
/// @note Spec `exec/app-suite`, requirement "Suite manifest is validated
///       before launch".
/// @note Spec `exec/logging`, requirement "Manifest configures
///       execution_manager thread affinity".
/// @note Spec `exec/app-suite`, requirement "Suite types follow the
///       serialization contract".
struct SuiteManifest {
    std::uint32_t version{0};             ///< Schema version; must be 1.
    std::string suite_id{};               ///< Suite id; must be a safe identifier.
    std::string execution_manager_name{}; ///< EM identity; empty = `nexigen-exec`.
    /// @brief Execution manager's own telemetry identifier (default `exec_manager`).
    std::string exec_manager{"exec_manager"};
    std::string run_id{};                      ///< Run id shared by all applications.
    std::string run_dir{};                     ///< Absolute run directory.
    std::string settings_path{};               ///< Absolute settings directory or empty.
    std::string artifacts_path{};              ///< Absolute artifact root.
    std::optional<core::LogLevel> log_level{}; ///< Suite level; empty = settings value.
    std::uint32_t suite_restart_attempts{0};   ///< Shared whole-suite relaunch budget.
    std::uint64_t suite_restart_delay_s{5};    ///< Delay before a whole-suite relaunch.
    std::string manifest_path{};               ///< Absolute manifest path.
    nexigen::runtime::ThreadSpec execution_manager_control_thread{}; ///< Control-thread placement.
    nexigen::runtime::ThreadSpec execution_manager_logger_thread{};  ///< Logger-worker placement.
    /// Suite-wide background core pool; empty means no background pinning.
    /// An application may override it through `AppSpec::background_cpu_affinity`.
    nexigen::runtime::CpuSet background_cpu_affinity{};
    std::vector<ResourceGroupConfig> resource_groups{}; ///< Named resource limits.
    TrustedPlatformConfig trusted_platform{};           ///< Executable digest policy.
    std::vector<SettingsDigest> settings_digests{};     ///< Optional settings-file integrity.
    std::string cgroup_root{}; ///< cgroup v2 mount; empty = /sys/fs/cgroup.
    /// Authorized `(requester, Function Group)` pairs; empty = accept all.
    std::vector<FunctionGroupPortMapping> function_group_port_mapping{};
    std::vector<FunctionGroupConfig> function_groups{}; ///< Declared Function Groups.
    std::vector<AppSpec> apps{};                        ///< Applications; must be non-empty.
    /// Process name of the time-base daemon; empty disables the readiness gate.
    std::string time_base_process{};
    /// POSIX shared-memory name of the published base; defaulted from `suite_id`.
    std::string time_base_segment{};
    /// @brief Required suite recorder configuration section.
    RecorderConfig recorder{};
    /// @brief Optional suite metrics-bridge section; absent disables the bridge.
    std::optional<MetricsBridgeConfig> metrics_bridge{};

    /// @brief Cold-path diagnostic rendering of the manifest.
    ///
    /// @return Human-readable text naming the suite and applications.
    /// @note Project mandate 9.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free helper (project mandate 9): mirrors the member.
///
/// @param value Manifest to render.
/// @return The same text as `value.to_string()`.
[[nodiscard]] inline std::string to_string(const SuiteManifest& value) {
    return value.to_string();
}

/// @brief The CPU set an application is restricted to by the manifest.
///
/// Mirrors launch resolution: the application's own `cpus` wins; otherwise a
/// joined resource group's `cpus` applies. Empty means unrestricted.
///
/// @param manifest Manifest owning the application.
/// @param app Application entry to resolve.
/// @return The application CPU set, or an empty set when unrestricted.
/// @note Spec `exec/app-suite`, requirement "Background core pool is validated
///       against the application CPUs".
[[nodiscard]] inline nexigen::runtime::CpuSet effective_app_cpus(const SuiteManifest& manifest,
                                                                 const AppSpec& app) noexcept {
    if (!app.cpus.empty()) {
        return app.cpus;
    }
    if (!app.resource_group.empty()) {
        for (const ResourceGroupConfig& group : manifest.resource_groups) {
            if (group.name == app.resource_group) {
                return group.cpus;
            }
        }
    }
    return {};
}

/// @brief Resolve the background core pool for one application.
///
/// A non-empty per-application override wins; otherwise the suite pool is
/// inherited. An empty result means no background pinning is requested.
///
/// @param manifest Manifest owning the application.
/// @param app Application entry to resolve.
/// @return The resolved background CPU set.
/// @note Spec `exec/app-suite`, requirement "Background core pool is declared
///       per suite and per application".
[[nodiscard]] inline nexigen::runtime::CpuSet
resolved_background_cpus(const SuiteManifest& manifest, const AppSpec& app) noexcept {
    return app.background_cpu_affinity.empty() ? manifest.background_cpu_affinity
                                               : app.background_cpu_affinity;
}

/// @brief Serialize the manifest into its JSON document.
///
/// @param j Destination JSON value.
/// @param manifest Manifest to serialize.
/// @note Spec `exec/app-suite`, requirement "Suite types follow the
///       serialization contract"; project mandate 10.
void to_json(nlohmann::json& j, const SuiteManifest& manifest);

/// @brief Parse a manifest from JSON without throwing.
///
/// Unknown fields are ignored; hostile or wrong-typed input leaves `manifest`
/// unchanged.
///
/// @param j Source JSON value.
/// @param manifest Target manifest.
/// @note Spec `exec/app-suite`, requirement "Suite manifest has a fixed
///       schema"; project mandate 10.
void from_json(const nlohmann::json& j, SuiteManifest& manifest) noexcept;

/// @brief Read, parse, and validate one suite manifest.
///
/// `manifest_path` is resolved to an absolute path so relative local settings
/// resolve deterministically. Parsing is non-throwing; validation runs after
/// parsing and completes before any process starts.
///
/// @param path Manifest path supplied on the command line.
/// @param out Receives the parsed manifest; reset before parsing.
/// @return Success, `InvalidArgument` for a malformed or invalid manifest, or
///         `SystemError` when the file cannot be read.
/// @note Spec `exec/app-suite`, requirement "Suite manifest is validated
///       before launch".
/// @note Spec `exec/app-suite`, scenario "Validation failure starts nothing".
[[nodiscard]] core::Status load_suite_manifest(std::string_view path, SuiteManifest& out) noexcept;

/// @brief Load a suite manifest after verifying its SHA-256.
///
/// The file is read once, the digest of that exact buffer is compared with
/// `expected_sha256_hex`, and the same buffer is parsed. A mismatch returns
/// `SecurityError` and starts nothing.
///
/// @param path Manifest path supplied on the command line.
/// @param expected_sha256_hex Expected lowercase or uppercase hex digest; an
///        empty value disables the check.
/// @param out Receives the parsed manifest; reset before parsing.
/// @return Success, or the read/parse/validation error.
/// @note Spec `core/integrity`, requirement "Verified file load".
/// @note Spec `exec/app-suite`, requirement "Suite manifest is validated
///       before launch".
[[nodiscard]] core::Status load_suite_manifest(std::string_view path,
                                               std::string_view expected_sha256_hex,
                                               SuiteManifest& out) noexcept;

/// @brief Verify every listed settings file against its SHA-256.
///
/// Cold path, run once before any application is launched. Each file goes
/// through `read_verified`, so the digest covers exactly the bytes that were
/// read.
///
/// @param manifest Manifest whose `settings_digests` are checked.
/// @param error Receives the offending path; cleared on success.
/// @return `true` when the list is empty or every file matches.
/// @note Spec `exec/app-suite`, requirement "Settings files are
///       digest-verified before launch".
[[nodiscard]] bool verify_settings_digests(const SuiteManifest& manifest,
                                           std::string& error) noexcept;

/// @brief Pure validation over an already parsed manifest.
///
/// Rejects a wrong version, missing required fields, an empty `apps` array,
/// duplicate `(app, instance)` pairs, unsafe identifiers, relative
/// `run_dir`/`artifacts_path`, invalid settings paths, unknown impact or log
/// level values, negative counts, and invalid or offline CPU sets. Performs no
/// I/O and starts nothing.
///
/// @param manifest Parsed manifest to check.
/// @return Success or `InvalidArgument` naming the first violated rule.
/// @note Spec `exec/app-suite`, requirement "Suite manifest is validated
///       before launch".
/// @note Spec `exec/app-suite`, scenario "CPU index outside the online set is rejected".
[[nodiscard]] core::Status validate_suite_manifest(const SuiteManifest& manifest) noexcept;

} // namespace nexigen::exec

// nexigen::exec — reserved RootFG Function Group manifest validation
// (change machinefg-as-em-function-group; spec exec/root-function-group).
//
// The state vocabulary itself is shared with `sm` and lives in
// `nexigen/contracts/root_function_group.hpp`; this header keeps the `exec`
// names as aliases and declares the validation that needs the parsed Function
// Group configuration.

namespace nexigen::exec {

struct FunctionGroupConfig;

using contracts::is_root_function_group;
using contracts::k_root_function_group_name;
using contracts::k_root_state_off;
using contracts::k_root_state_restart;
using contracts::k_root_state_run;
using contracts::k_root_state_shutdown;
using contracts::k_root_state_startup;
using contracts::k_root_state_verify;
using contracts::root_function_group_initial_state;
using contracts::root_function_group_states;

/// @brief Validate a declared `RootFG` group.
///
/// Requires exactly the six canonical states and an `initial_state` of empty,
/// `Off`, or `Startup`.
///
/// @param group Parsed Function Group configuration named `RootFG`.
/// @return Success, or `InvalidArgument` when the vocabulary or initial state
///         violates the reserved contract.
[[nodiscard]] core::Status validate_root_function_group(const FunctionGroupConfig& group) noexcept;

} // namespace nexigen::exec

// nexigen::exec — deterministic suite/attempt path contract
// (change refactor-execution_manager-structure; spec execution_manager/app-suite).

namespace nexigen::exec {

/// @brief Deterministic suite metadata directory `<run_dir>/.suite/<suite_id>`.
///
/// @param run_dir Absolute run directory.
/// @param suite_id Manifest suite id.
/// @return The suite directory path as a plain string.
/// @note Spec `exec/app-suite`, requirement "Suite metadata lives in a
///       deterministic suite directory".
[[nodiscard]] std::string suite_dir_path(std::string_view run_dir, std::string_view suite_id);

/// @brief Deterministic artifact directory of one launch attempt.
///
/// The attempt number is rendered zero-padded to four digits (`0001`, `0002`,
/// ...); a restart always allocates a new directory and never reuses or
/// truncates an earlier attempt.
///
/// @param artifacts_path Absolute artifact root from the manifest.
/// @param suite_id Manifest suite id.
/// @param app Application name.
/// @param instance Instance id.
/// @param attempt 1-based attempt number.
/// @return `<artifacts_path>/<suite_id>/<app>/<instance>/attempt-<NNNN>`.
/// @note Spec `exec/app-suite`, requirement "Each attempt writes to a new
///       artifact directory".
[[nodiscard]] std::string attempt_dir_path(std::string_view artifacts_path,
                                           std::string_view suite_id, std::string_view app,
                                           std::string_view instance, std::uint32_t attempt);

} // namespace nexigen::exec

// nexigen::exec — detached suite lifecycle control
// (change refactor-execution_manager-structure; spec execution_manager/app-suite).

namespace nexigen::exec {

/// @brief Start a detached suite supervisor.
///
/// Validates the manifest, preflights the thread specs, checks for an
/// already-running suite, creates `<run_dir>/.suite/<suite_id>`, forks and
/// detaches the supervisor (`setsid`, redirect to `/dev/null`), and waits for
/// its start report. Returns once the supervisor owns the suite and wrote
/// `suite.json`. Per-application launch failures are recorded in suite state
/// and handled by policy, not by this status.
///
/// @param manifest Parsed and validated suite manifest.
/// @param suite_dir_out Receives the absolute suite directory on success.
/// @param capacity Effective host capacity for admission; the host default
///        is used when the caller has no Machine Manifest override.
/// @return Success, `InvalidArgument` for an invalid manifest or a budget set
///         that exceeds `capacity`, `Conflict` when the suite is already
///         running, or `SystemError` when the supervisor cannot be created or
///         reports a failed start. A rejected manifest starts nothing and
///         publishes no `resource.json`.
/// @note Spec `exec/app-suite`, requirement "Suite launch is detached".
/// @note Spec `exec/app-suite`, requirement "`start_suite` is split into
///       validation, conflict check, and supervisor launch".
/// @note Spec `exec/app-suite`, requirement "Manifest launch settings reach
///       each child".
/// @note Spec `exec/admission-control`, scenario "Rejection starts nothing".
/// @warning Cold path only; forks and performs file I/O.
[[nodiscard]] core::Status start_suite(const SuiteManifest& manifest, std::string& suite_dir_out,
                                       const HostCapacity& capacity = HostCapacity::query());

/// @brief Request a final suite stop and wait for the recorded outcome.
///
/// Writes the stop request, computes the effective grace period, and waits for
/// `suite-exit.json`. When the supervisor does not finalize within the
/// deadline, a fallback path verifies the supervisor identity anchor and
/// signals the supervisor plus each recorded instance. Idempotent: a suite
/// that already recorded a terminal outcome is left unchanged.
///
/// @param suite_dir Absolute `<run_dir>/.suite/<suite_id>` directory.
/// @param grace_override Optional grace period overriding each application's
///        `stop_grace_s`.
/// @return Success when the terminal record exists or was written, or an error
///         when the suite directory is unreadable or signalling fails.
/// @note Spec `exec/app-suite`, requirement "Suite stop is final and
///       idempotent".
/// @note Spec `exec/app-suite`, requirement "`stop_suite` is split into
///       request, wait, and finalize phases".
/// @warning Cold path only; blocks while waiting and sends signals.
[[nodiscard]] core::Status
stop_suite(std::string_view suite_dir,
           std::optional<std::uint64_t> grace_override = std::nullopt) noexcept;

} // namespace nexigen::exec
