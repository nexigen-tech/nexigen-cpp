// nexigen::exec — suite manifest validation unit
// (change decompose-exec; spec execution_manager/app-suite).
//
// COLD PATH ONLY. Holds the validation helpers and the public
// `validate_suite_manifest` entry point split out of `suite_manifest.cpp`; the
// manifest serialization/parsing entry points remain in that unit. No symbol,
// diagnostic or behavior changes.
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/core/app_id.hpp>
#include <nexigen/core/json_field.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/exec/instance/app_spec.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/exec/resource/detail/cpu_validation.hpp>
#include <nexigen/exec/process/detail/path_utils.hpp>
#include <nexigen/exec/detail/sys_helpers.hpp>
#include <nexigen/exec/suite/detail/suite_json.hpp>
#include <nexigen/exec/suite/impact_on_app_suite_operability.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/control/root_function_group.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/suite/suite_paths.hpp>
#include <nexigen/exec/suite/detail/run_scope_check.hpp>
#if defined(NEXIGEN_ENABLE_COM)
#include <nexigen/com/pubsub/run_scope.hpp>
#endif

namespace nexigen::exec {

using detail::absolute_path;
using detail::cpus_within_online;
using detail::has_parent_segment;
using detail::instance_dir_path;
using detail::max_path_bytes;
using detail::safe_id;
using detail::validate_env_entries;

constexpr std::size_t max_apps = 256;
constexpr std::uint32_t max_restart_attempts = 1000;
constexpr std::uint64_t max_delay_seconds = 86400;

// --- validation ------------------------------------------------------------

namespace {

[[nodiscard]] core::Status invalid_argument() noexcept {
    return std::unexpected(core::ErrorCode::InvalidArgument);
}

[[nodiscard]] bool is_valid_log_level(const std::optional<core::LogLevel>& level) noexcept {
    if (!level.has_value()) {
        return true;
    }
    switch (*level) {
        case core::LogLevel::Verbose:
        case core::LogLevel::Debug:
        case core::LogLevel::Info:
        case core::LogLevel::Warning:
        case core::LogLevel::Error:
        case core::LogLevel::Fatal:
        case core::LogLevel::Off:     return true;
        default:                      return false;
    }
}

[[nodiscard]] core::Status
validate_suite_version_and_log_level(const SuiteManifest& manifest) noexcept {
    if (manifest.version != 1U) {
        return invalid_argument();
    }
    if (!is_valid_log_level(manifest.log_level)) {
        return invalid_argument();
    }
    return {};
}

[[nodiscard]] core::Status validate_suite_paths(const SuiteManifest& manifest) noexcept {
    bool valid_run_id = false;
#if defined(NEXIGEN_ENABLE_COM)
    valid_run_id = com::RunScope::create(manifest.run_id).has_value();
#else
    valid_run_id = detail::valid_run_scope_id(manifest.run_id);
#endif
    if (!safe_id(manifest.suite_id) || !valid_run_id || !absolute_path(manifest.run_dir) ||
        !absolute_path(manifest.artifacts_path)) {
        return invalid_argument();
    }
    if (manifest.run_dir.find('\0') != std::string::npos ||
        manifest.artifacts_path.find('\0') != std::string::npos ||
        manifest.settings_path.find('\0') != std::string::npos) {
        return invalid_argument();
    }
    if (!manifest.settings_path.empty() && !absolute_path(manifest.settings_path)) {
        return invalid_argument();
    }
    return {};
}

[[nodiscard]] core::Status validate_suite_restart_budgets(const SuiteManifest& manifest) noexcept {
    if (manifest.suite_restart_attempts > max_restart_attempts ||
        manifest.suite_restart_delay_s > max_delay_seconds) {
        return invalid_argument();
    }
    return {};
}

[[nodiscard]] core::Status validate_suite_header_and_paths(const SuiteManifest& manifest) noexcept {
    if (const core::Status status = validate_suite_version_and_log_level(manifest); !status) {
        return status;
    }
    if (const core::Status status = validate_suite_paths(manifest); !status) {
        return status;
    }
    return validate_suite_restart_budgets(manifest);
}

[[nodiscard]] core::Status validate_app_count(const SuiteManifest& manifest) noexcept {
    if (manifest.apps.empty() || manifest.apps.size() > max_apps) {
        return invalid_argument();
    }
    return {};
}

/// @brief The identifier an application entry resolves to.
///
/// An explicit `app_id` wins; otherwise the application name is the
/// identifier. The result is still subject to `core::AppId` validation, so a
/// name that is too long or contains a forbidden byte is a manifest error, not
/// a truncation.
///
/// @param app Manifest entry to inspect.
/// @return Text view of the explicit id or the application name.
[[nodiscard]] std::string_view resolved_app_id(const AppSpec& app) noexcept {
    return app.app_id.empty() ? std::string_view(app.app) : std::string_view(app.app_id);
}

[[nodiscard]] core::Status validate_app_identity_and_command(const AppSpec& app) noexcept {
    if (!safe_id(app.app) || !safe_id(app.instance) || app.app == ".suite" || app.command.empty() ||
        app.command.find('\0') != std::string::npos ||
        !core::AppId::create(resolved_app_id(app)).has_value()) {
        return invalid_argument();
    }
    return {};
}

[[nodiscard]] const AppSpec* find_app(const std::vector<AppSpec>& apps,
                                      std::string_view name) noexcept {
    for (const AppSpec& app : apps) {
        if (app.app == name) {
            return &app;
        }
    }
    return nullptr;
}

[[nodiscard]] const StateDependentStartupConfig* find_config(const AppSpec& app,
                                                             std::string_view state) noexcept {
    for (const StateDependentStartupConfig& config : app.startup_configs) {
        if (config.state == state) {
            return &config;
        }
    }
    return nullptr;
}

[[nodiscard]] bool dependency_cycle(const std::vector<AppSpec>& apps, std::string_view app_name,
                                    std::string_view state,
                                    std::vector<std::string>& stack) noexcept {
    if (std::find(stack.begin(), stack.end(), app_name) != stack.end()) {
        return true;
    }
    const AppSpec* app = find_app(apps, app_name);
    if (app == nullptr) {
        return false;
    }
    const StateDependentStartupConfig* config = find_config(*app, state);
    if (config == nullptr) {
        return false;
    }
    stack.emplace_back(app_name);
    for (const ExecutionDependency& dependency : config->dependencies) {
        if (dependency_cycle(apps, dependency.process, state, stack)) {
            return true;
        }
    }
    stack.pop_back();
    return false;
}

[[nodiscard]] core::Status validate_app_arguments(const AppSpec& app) noexcept {
    for (const StateDependentStartupConfig& config : app.startup_configs) {
        for (const std::string& argument : config.args) {
            if (argument.find('\0') != std::string::npos) {
                return invalid_argument();
            }
        }
    }
    return {};
}

[[nodiscard]] core::Status validate_app_impact_and_log_level(const AppSpec& app) noexcept {
    if (app.impact != ImpactOnAppSuiteOperability::Failure &&
        app.impact != ImpactOnAppSuiteOperability::Degrade &&
        app.impact != ImpactOnAppSuiteOperability::Not_impact) {
        return invalid_argument();
    }
    if (!is_valid_log_level(app.log_level)) {
        return invalid_argument();
    }
    return {};
}

[[nodiscard]] core::Status validate_app_timeouts(const AppSpec& app) noexcept {
    if (app.idle_timeout_s > max_delay_seconds) {
        return invalid_argument();
    }
    for (const StateDependentStartupConfig& config : app.startup_configs) {
        if (config.restart_attempts > max_restart_attempts ||
            config.restart_delay_s > max_delay_seconds ||
            config.startup_timeout_ms > max_delay_seconds * 1000U ||
            config.termination_timeout_ms > max_delay_seconds * 1000U) {
            return invalid_argument();
        }
    }
    return {};
}

[[nodiscard]] const FunctionGroupConfig* find_group_config(const SuiteManifest& manifest,
                                                           std::string_view name) noexcept {
    for (const FunctionGroupConfig& group : manifest.function_groups) {
        if (group.name == name) {
            return &group;
        }
    }
    return nullptr;
}

[[nodiscard]] core::Status
validate_dependency_entries(const AppSpec& app, const SuiteManifest& manifest,
                            const StateDependentStartupConfig& config) noexcept {
    for (const ExecutionDependency& dependency : config.dependencies) {
        if (!safe_id(dependency.process) || (dependency.state != ProcessState::Running &&
                                             dependency.state != ProcessState::Terminated)) {
            return invalid_argument();
        }
        const AppSpec* target = find_app(manifest.apps, dependency.process);
        if (target == nullptr || target->function_group != app.function_group ||
            find_config(*target, config.state) == nullptr) {
            return invalid_argument();
        }
    }
    std::vector<std::string> stack;
    if (dependency_cycle(manifest.apps, app.app, config.state, stack)) {
        return invalid_argument();
    }
    return {};
}

[[nodiscard]] core::Status validate_one_startup_config(const AppSpec& app,
                                                       const SuiteManifest& manifest,
                                                       const FunctionGroupConfig& group,
                                                       std::size_t index) noexcept {
    const StateDependentStartupConfig& config = app.startup_configs[index];
    if (config.state.empty() || config.state == "Off" ||
        std::find(group.states.begin(), group.states.end(), config.state) == group.states.end()) {
        return invalid_argument();
    }
    for (std::size_t other = 0; other < index; ++other) {
        if (app.startup_configs[other].state == config.state) {
            return invalid_argument();
        }
    }
    return validate_dependency_entries(app, manifest, config);
}

[[nodiscard]] core::Status validate_startup_configs(const AppSpec& app,
                                                    const SuiteManifest& manifest) noexcept {
    if (!safe_id(app.function_group)) {
        return invalid_argument();
    }
    const FunctionGroupConfig* group = find_group_config(manifest, app.function_group);
    if (group == nullptr || app.startup_configs.empty()) {
        return invalid_argument();
    }
    for (std::size_t i = 0; i < app.startup_configs.size(); ++i) {
        if (const core::Status status = validate_one_startup_config(app, manifest, *group, i);
            !status) {
            return status;
        }
    }
    return {};
}

[[nodiscard]] bool valid_resource_group(const SuiteManifest& manifest, std::size_t index) {
    const ResourceGroupConfig& group = manifest.resource_groups[index];
    if (!valid_control_id(group.name)) {
        return false;
    }
    if (!group.working_dir.empty() && !absolute_path(group.working_dir)) {
        return false;
    }
    if (group.cpu_quota_us > 0U &&
        (group.cpu_period_us < 1000U || group.cpu_period_us > 1000000U)) {
        return false;
    }
    if (group.cpu_quota_us > 0U && group.name.size() > max_budgeted_group_name_length) {
        return false;
    }
    for (std::size_t j = index + 1; j < manifest.resource_groups.size(); ++j) {
        if (manifest.resource_groups[j].name == group.name) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool app_group_reference_exists(const SuiteManifest& manifest, const AppSpec& app) {
    return std::any_of(
        manifest.resource_groups.begin(), manifest.resource_groups.end(),
        [&app](const ResourceGroupConfig& group) { return group.name == app.resource_group; });
}

[[nodiscard]] core::Status validate_group_references(const SuiteManifest& manifest) noexcept {
    for (const AppSpec& app : manifest.apps) {
        if (app.resource_group.empty()) {
            continue;
        }
        if (!app_group_reference_exists(manifest, app)) {
            return invalid_argument();
        }
    }
    return {};
}

[[nodiscard]] core::Status validate_resource_groups(const SuiteManifest& manifest) noexcept {
    if (!manifest.cgroup_root.empty() && !absolute_path(manifest.cgroup_root)) {
        return invalid_argument();
    }
    for (std::size_t i = 0; i < manifest.resource_groups.size(); ++i) {
        if (!valid_resource_group(manifest, i)) {
            return invalid_argument();
        }
    }
    return validate_group_references(manifest);
}

[[nodiscard]] core::Status validate_trusted_policy(const SuiteManifest& manifest) noexcept {
    for (const AppSpec& app : manifest.apps) {
        if (!app.executable_digest.empty() && !is_sha256_hex(app.executable_digest)) {
            return invalid_argument();
        }
        if (manifest.trusted_platform.require_executable_digest) {
            if (app.executable_digest.empty() || !absolute_path(app.command)) {
                return invalid_argument();
            }
        } else if (!app.executable_digest.empty() && !absolute_path(app.command)) {
            return invalid_argument();
        }
    }
    return {};
}

[[nodiscard]] core::Status validate_port_mappings(const SuiteManifest& manifest) noexcept {
    for (std::size_t i = 0; i < manifest.function_group_port_mapping.size(); ++i) {
        const FunctionGroupPortMapping& mapping = manifest.function_group_port_mapping[i];
        if (!valid_control_id(mapping.requester_id) ||
            std::none_of(manifest.function_groups.begin(), manifest.function_groups.end(),
                         [&mapping](const FunctionGroupConfig& group) {
                             return group.name == mapping.function_group;
                         })) {
            return invalid_argument();
        }
        for (std::size_t j = i + 1; j < manifest.function_group_port_mapping.size(); ++j) {
            const FunctionGroupPortMapping& other = manifest.function_group_port_mapping[j];
            if (other.requester_id == mapping.requester_id &&
                other.function_group == mapping.function_group) {
                return invalid_argument();
            }
        }
    }
    return {};
}

[[nodiscard]] core::Status validate_function_groups(const SuiteManifest& manifest) noexcept {
    for (const FunctionGroupConfig& group : manifest.function_groups) {
        if (!safe_id(group.name) || group.states.empty()) {
            return invalid_argument();
        }
        if (!group.initial_state.empty() && std::find(group.states.begin(), group.states.end(),
                                                      group.initial_state) == group.states.end()) {
            return invalid_argument();
        }
        if (const core::Status machine = validate_root_function_group(group); !machine) {
            return machine;
        }
    }
    return {};
}

[[nodiscard]] core::Status validate_app_settings_paths(const AppSpec& app) noexcept {
    if (!app.settings_path.empty() && has_parent_segment(app.settings_path)) {
        return invalid_argument();
    }
    return {};
}

[[nodiscard]] core::Status validate_app_cpu_set(const AppSpec& app) noexcept {
    return cpus_within_online(app.cpus) ? core::Status{} : invalid_argument();
}

/// @brief Whether every member of `subset` is a member of `superset`.
///
/// @param subset Set to test.
/// @param superset Allowed upper bound.
/// @return `true` when the subset is contained; an empty subset is contained.
[[nodiscard]] bool cpu_set_subset(const nexigen::runtime::CpuSet& subset,
                                  const nexigen::runtime::CpuSet& superset) noexcept {
    if (subset.empty()) {
        return true;
    }
    for (std::uint32_t cpu = 0; cpu <= nexigen::runtime::CpuSet::max_cpu_id; ++cpu) {
        if (subset.contains(cpu) && !superset.contains(cpu)) {
            return false;
        }
    }
    return true;
}

/// @brief Validate the resolved background pool of one application.
///
/// The pool must be online and, when the application is restricted to a CPU
/// set, a subset of that set. An unrestricted application accepts any online
/// pool.
///
/// @param manifest Manifest owning the application.
/// @param app Application entry to check.
/// @return OK, or `InvalidArgument` for an offline or out-of-bounds pool.
/// @note Spec `exec/app-suite`, requirement "Background core pool is validated
///       against the application CPUs".
[[nodiscard]] core::Status validate_app_background_pool(const SuiteManifest& manifest,
                                                        const AppSpec& app) noexcept {
    const nexigen::runtime::CpuSet pool = resolved_background_cpus(manifest, app);
    if (!cpus_within_online(pool)) {
        return invalid_argument();
    }
    const nexigen::runtime::CpuSet allowed = effective_app_cpus(manifest, app);
    if (!allowed.empty() && !cpu_set_subset(pool, allowed)) {
        return invalid_argument();
    }
    return {};
}

[[nodiscard]] core::Status validate_app_paths(const AppSpec& app,
                                              const SuiteManifest& manifest) noexcept {
    const std::string instance_dir = instance_dir_path(manifest.run_dir, app.app, app.instance);
    if (instance_dir.size() > max_path_bytes) {
        return invalid_argument();
    }
    const std::string attempt_dir =
        attempt_dir_path(manifest.artifacts_path, manifest.suite_id, app.app, app.instance, 1);
    if (attempt_dir.size() > max_path_bytes) {
        return invalid_argument();
    }
    return {};
}

/// @brief Validate the credential and capability options of one application.
///
/// Rejects a root target uid, a gid without a uid, and the RT-priority opt-in
/// combined with a non-root uid: the credential drop clears the permitted set,
/// so keeping `CAP_SYS_NICE` in the bounding set would be a silent no-op.
[[nodiscard]] core::Status validate_app_credentials(const AppSpec& app) noexcept {
    if (app.uid.has_value() && *app.uid == 0U) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (app.gid.has_value() && (!app.uid.has_value() || *app.gid == 0U)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (app.allow_rt_priority && app.uid.has_value()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

[[nodiscard]] core::Status validate_app_spec(const AppSpec& app,
                                             const SuiteManifest& manifest) noexcept {
    if (const core::Status status = validate_app_identity_and_command(app); !status) {
        return status;
    }
    if (const core::Status status = validate_app_arguments(app); !status) {
        return status;
    }
    if (const core::Status status = validate_startup_configs(app, manifest); !status) {
        return status;
    }
    for (const StateDependentStartupConfig& config : app.startup_configs) {
        if (const core::Status status = validate_env_entries(config.env); !status) {
            return status;
        }
    }
    if (const core::Status status = validate_app_impact_and_log_level(app); !status) {
        return status;
    }
    if (const core::Status status = validate_app_timeouts(app); !status) {
        return status;
    }
    if (const core::Status status = validate_app_credentials(app); !status) {
        return status;
    }
    if (const core::Status status = validate_app_settings_paths(app); !status) {
        return status;
    }
    if (const core::Status status = validate_app_cpu_set(app); !status) {
        return status;
    }
    if (const core::Status status = validate_app_background_pool(manifest, app); !status) {
        return status;
    }
    return validate_app_paths(app, manifest);
}

[[nodiscard]] core::Status
validate_unique_app_instances(const std::vector<AppSpec>& apps) noexcept {
    for (std::size_t index = 0; index < apps.size(); ++index) {
        const AppSpec& app = apps[index];
        for (std::size_t other = 0; other < index; ++other) {
            if (apps[other].app == app.app && apps[other].instance == app.instance) {
                return invalid_argument();
            }
        }
    }
    return {};
}

/// @brief Reject two applications that resolve to the same identifier.
///
/// Uniqueness is scoped to the suite: another manifest may reuse the code, but
/// within one suite the daemons must be able to tell the applications apart.
///
/// @param apps Applications of one manifest.
/// @return OK, or `InvalidArgument` on the first duplicate.
/// @note Spec `exec/app-suite`, requirement "Identifier uniqueness is scoped to
///       the suite".
[[nodiscard]] core::Status validate_unique_app_ids(const std::vector<AppSpec>& apps) noexcept {
    for (std::size_t index = 0; index < apps.size(); ++index) {
        for (std::size_t other = 0; other < index; ++other) {
            if (resolved_app_id(apps[index]) == resolved_app_id(apps[other])) {
                return invalid_argument();
            }
        }
    }
    return {};
}

[[nodiscard]] core::Status
validate_recorder_dependency_isolation(const SuiteManifest& manifest) noexcept {
    for (const AppSpec& app : manifest.apps) {
        for (const StateDependentStartupConfig& config : app.startup_configs) {
            for (const ExecutionDependency& dependency : config.dependencies) {
                if (app.app == manifest.recorder.process ||
                    dependency.process == manifest.recorder.process) {
                    return invalid_argument();
                }
            }
        }
    }
    return {};
}

[[nodiscard]] core::Status
validate_exec_manager_and_recorder(const SuiteManifest& manifest) noexcept {
    if (manifest.exec_manager.empty() || !core::AppId::create(manifest.exec_manager).has_value()) {
        return invalid_argument();
    }
    for (const AppSpec& app : manifest.apps) {
        if (resolved_app_id(app) == manifest.exec_manager) {
            return invalid_argument();
        }
    }
    if (const core::Status valid = manifest.recorder.validate(); !valid) {
        return valid;
    }
    if (!manifest.recorder.session_root.empty() && !absolute_path(manifest.recorder.session_root)) {
        return invalid_argument();
    }
    const AppSpec* recorder_app = find_app(manifest.apps, manifest.recorder.process);
    if (recorder_app == nullptr || !is_root_function_group(recorder_app->function_group)) {
        return invalid_argument();
    }
    return validate_recorder_dependency_isolation(manifest);
}

[[nodiscard]] bool bridge_dependency_isolated(const SuiteManifest& manifest,
                                              std::string_view process) noexcept {
    for (const AppSpec& app : manifest.apps) {
        for (const StateDependentStartupConfig& config : app.startup_configs) {
            for (const ExecutionDependency& dependency : config.dependencies) {
                if (app.app == process || dependency.process == process) {
                    return false;
                }
            }
        }
    }
    return true;
}

[[nodiscard]] const ResourceGroupConfig*
find_bridge_resource_group(const SuiteManifest& manifest, std::string_view name) noexcept {
    if (name.empty()) {
        return nullptr;
    }
    for (const ResourceGroupConfig& candidate : manifest.resource_groups) {
        if (candidate.name == name) {
            return &candidate;
        }
    }
    return nullptr;
}

[[nodiscard]] core::Status validate_bridge_role(const nexigen::runtime::ThreadSpec& role,
                                                const nexigen::runtime::CpuSet& allowed,
                                                bool& requests_rt) noexcept {
    if (const core::Status valid = role.validate(); !valid) {
        return valid;
    }
    if (!role.cpus().empty()) {
        if (!cpus_within_online(role.cpus())) {
            return invalid_argument();
        }
        if (!allowed.empty() && !cpu_set_subset(role.cpus(), allowed)) {
            return invalid_argument();
        }
    }
    if (role.scheduler_configured() && (role.policy() == nexigen::runtime::SchedulingPolicy::FIFO ||
                                        role.policy() == nexigen::runtime::SchedulingPolicy::RR)) {
        requests_rt = true;
    }
    return {};
}

[[nodiscard]] core::Status validate_metrics_bridge_config(const SuiteManifest& manifest) noexcept {
    if (!manifest.metrics_bridge.has_value()) {
        return {};
    }
    const MetricsBridgeConfig& bridge = *manifest.metrics_bridge;
    if (const core::Status valid = bridge.validate(); !valid) {
        return valid;
    }
    const AppSpec* bridge_app = find_app(manifest.apps, bridge.process);
    if (bridge_app == nullptr || !is_root_function_group(bridge_app->function_group) ||
        bridge.process == manifest.recorder.process) {
        return invalid_argument();
    }
    if (!bridge_dependency_isolated(manifest, bridge.process)) {
        return invalid_argument();
    }
    const nexigen::runtime::CpuSet allowed = effective_app_cpus(manifest, *bridge_app);
    const ResourceGroupConfig* const group =
        find_bridge_resource_group(manifest, bridge_app->resource_group);
    const nexigen::runtime::ThreadSpec* const roles[] = {
        &bridge.threads.main, &bridge.threads.collector, &bridge.threads.logger,
        &bridge.threads.spool};
    bool requests_rt = false;
    for (const nexigen::runtime::ThreadSpec* role : roles) {
        if (const core::Status valid = validate_bridge_role(*role, allowed, requests_rt); !valid) {
            return valid;
        }
    }
    if (requests_rt) {
        if (!bridge_app->allow_rt_priority || bridge_app->uid.has_value()) {
            return invalid_argument();
        }
        if (group != nullptr && group->cpu_quota_us != 0U) {
            return invalid_argument();
        }
    }
    return {};
}

} // namespace

namespace {

core::Status validate_settings_digests(const SuiteManifest& manifest) noexcept {
    for (const SettingsDigest& digest : manifest.settings_digests) {
        if (digest.path.empty() || digest.path.front() != '/') {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (!is_sha256_hex(digest.sha256)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
    }
    return {};
}

} // namespace

/// @brief Validate the optional time-base binding.
///
/// An absent process disables the gate and forbids a segment; a present process
/// must name an application in the same manifest, and the segment must be a
/// single-slash POSIX shared-memory name.
///
/// @param manifest Manifest to check.
/// @return OK, or `InvalidArgument` when the binding is inconsistent.
[[nodiscard]] core::Status validate_time_base_binding(const SuiteManifest& manifest) noexcept {
    if (manifest.time_base_process.empty()) {
        if (!manifest.time_base_segment.empty()) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        return {};
    }
    bool named = false;
    for (const AppSpec& app : manifest.apps) {
        if (app.app == manifest.time_base_process) {
            named = true;
            break;
        }
    }
    if (!named) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const std::string& segment = manifest.time_base_segment;
    if (segment.size() < 2U || segment.size() > 255U || segment[0] != '/' ||
        segment.find('/', 1U) != std::string::npos) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

core::Status validate_suite_manifest(const SuiteManifest& manifest) noexcept {
    if (const core::Status status = validate_suite_header_and_paths(manifest); !status) {
        return status;
    }
    if (const core::Status status = validate_app_count(manifest); !status) {
        return status;
    }
    if (const core::Status status = validate_function_groups(manifest); !status) {
        return status;
    }
    if (const core::Status status = validate_resource_groups(manifest); !status) {
        return status;
    }
    if (const core::Status status = validate_trusted_policy(manifest); !status) {
        return status;
    }
    if (const core::Status status = validate_settings_digests(manifest); !status) {
        return status;
    }
    if (const core::Status status = validate_port_mappings(manifest); !status) {
        return status;
    }
    for (const AppSpec& app : manifest.apps) {
        if (const core::Status status = validate_app_spec(app, manifest); !status) {
            return status;
        }
    }
    if (const core::Status status = validate_time_base_binding(manifest); !status) {
        return status;
    }
    if (const core::Status status = validate_unique_app_instances(manifest.apps); !status) {
        return status;
    }
    if (const core::Status status = validate_unique_app_ids(manifest.apps); !status) {
        return status;
    }
    if (const core::Status status = validate_exec_manager_and_recorder(manifest); !status) {
        return status;
    }
    return validate_metrics_bridge_config(manifest);
}

} // namespace nexigen::exec
