// nexigen::exec — suite scenario resolution: manifest, paths, validation
// (change refactor-app-suite-layers; spec execution_manager/app-suite).
//
// COLD PATH ONLY. This translation unit parses, validates, and resolves suite
// manifests; it never creates or signals a process.
#include <algorithm>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/core/app_id.hpp>
#include <nexigen/core/json_field.hpp>
#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/integrity/verified_file.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/exec/instance/app_spec.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/exec/resource/detail/cpu_validation.hpp>
#include <nexigen/exec/process/detail/path_utils.hpp>
#include <nexigen/exec/process/sys_helpers.hpp>
#include <nexigen/exec/suite/detail/suite_json.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/exec/suite/impact_on_app_suite_operability.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/control/root_function_group.hpp>
#include <nexigen/exec/suite/suite_app_metadata.hpp>
#include <nexigen/exec/suite/suite_app_status.hpp>
#include <nexigen/exec/suite/suite_exit.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/suite/suite_metadata.hpp>
#include <nexigen/exec/suite/suite_paths.hpp>
#include <nexigen/exec/suite/suite_status.hpp>

namespace nexigen::exec {

using detail::absolute_from_cwd;
using detail::absolute_path;
using detail::cpus_within_online;
using detail::has_parent_segment;
using detail::instance_dir_path;
using detail::max_path_bytes;
using core::mandate::read_enum;
using detail::log_level_json;
using detail::read_canonical_thread;
using detail::read_cpu_array;
using detail::read_cpu_set;
using detail::read_env_object;
using detail::read_legacy_execution_manager_cpus;
using detail::read_log_level;
using detail::read_string_array;
using detail::safe_id;
using detail::validate_env_entries;

namespace {

constexpr std::size_t max_apps = 256;
constexpr std::uint32_t max_restart_attempts = 1000;
constexpr std::uint64_t max_delay_seconds = 86400;

// --- to_string -------------------------------------------------------------

} // namespace

std::string AppSpec::to_string() const {
    return std::format(
        "AppSpec(app={}, instance={}, app_id={}, command={}, function_group={}, "
        "startup_configs={}, cpus={}, background_cpu_affinity={}, idle_timeout_s={}, impact={}, "
        "type={}, reporting={}, settings_path={}, log_level={}, uid={}, gid={}, "
        "allow_rt_priority={})",
        app, instance, app_id, command, function_group, startup_configs.size(), cpus.count(),
        background_cpu_affinity.count(), idle_timeout_s, nexigen::exec::to_string(impact),
        nexigen::exec::to_string(type), reporting, settings_path,
        log_level.has_value() ? std::string(core::to_string(*log_level)) : std::string("inherit"),
        uid.has_value() ? std::to_string(*uid) : std::string("inherit"),
        gid.has_value() ? std::to_string(*gid) : std::string("inherit"), allow_rt_priority);
}

std::string FunctionGroupConfig::to_string() const {
    return std::format("FunctionGroupConfig(name={}, states={}, initial_state={})", name,
                       states.size(), initial_state);
}

std::string SuiteManifest::to_string() const {
    return std::format("SuiteManifest(version={}, suite_id={}, run_id={}, run_dir={}, "
                       "settings_path={}, artifacts_path={}, log_level={}, "
                       "suite_restart_attempts={}, suite_restart_delay_s={}, time_base={}, "
                       "background_cpu_affinity={}, apps={})",
                       version, suite_id, run_id, run_dir, settings_path, artifacts_path,
                       log_level.has_value() ? std::string(core::to_string(*log_level))
                                             : std::string("inherit"),
                       suite_restart_attempts, suite_restart_delay_s,
                       time_base_process.empty() ? std::string("none")
                                                 : time_base_process + "@" + time_base_segment,
                       background_cpu_affinity.count(), apps.size());
}

std::string SuiteAppMetadata::to_string() const {
    return std::format("SuiteAppMetadata(app={}, instance={}, instance_dir={}, "
                       "stop_grace_s={})",
                       app, instance, instance_dir, stop_grace_s);
}

std::string SuiteMetadata::to_string() const {
    return std::format("SuiteMetadata(suite_id={}, run_id={}, run_dir={}, "
                       "settings_path={}, artifacts_path={}, pid={}, "
                       "start_time_rfc3339={}, proc_start_ticks={}, "
                       "manifest_path={}, apps={})",
                       suite_id, run_id, run_dir, settings_path, artifacts_path, pid,
                       start_time_rfc3339, proc_start_ticks, manifest_path, apps.size());
}

std::string SuiteExit::to_string() const {
    return std::format("SuiteExit(state={}, reason={}, uptime_s={})",
                       nexigen::exec::to_string(state), reason, uptime_s);
}

std::string SuiteAppStatus::to_string() const {
    return std::format("SuiteAppStatus(app={}, instance={}, instance_dir={}, "
                       "artifact_dir={}, attempt={}, state={}, restarts_used={})",
                       app, instance, instance_dir, artifact_dir, attempt,
                       nexigen::contracts::to_string(state), restarts_used);
}

std::string SuiteStatus::to_string() const {
    return std::format("SuiteStatus(state={}, suite_id={}, run_dir={}, artifacts_path={}, "
                       "suite_restarts_used={}, apps={})",
                       nexigen::exec::to_string(state), suite_id, run_dir, artifacts_path,
                       suite_restarts_used, apps.size());
}

// --- struct JSON -----------------------------------------------------------

void to_json(nlohmann::json& j, const AppSpec& spec) {
    auto startup_configs = nlohmann::json::array();
    for (const StateDependentStartupConfig& config : spec.startup_configs) {
        nlohmann::json item;
        to_json(item, config);
        startup_configs.push_back(std::move(item));
    }
    j = nlohmann::json{
        {"app", spec.app},
        {"instance", spec.instance},
        {"app_id", spec.app_id},
        {"command", spec.command},
        {"function_group", spec.function_group},
        {"startup_configs", std::move(startup_configs)},
        {"cpus", spec.cpus},
        {"background_cpu_affinity", spec.background_cpu_affinity},
        {"idle_timeout_s", spec.idle_timeout_s},
        {"impact_on_app_suite_operability", std::string(to_string(spec.impact))},
        {"type", std::string(to_string(spec.type))},
        {"reporting", spec.reporting},
        {"settings_path", spec.settings_path},
        {"log_level", log_level_json(spec.log_level)},
        {"resource_group", spec.resource_group},
        {"executable_digest", spec.executable_digest},
        {"allow_rt_priority", spec.allow_rt_priority},
    };
    if (spec.uid.has_value()) {
        j["uid"] = *spec.uid;
    }
    if (spec.gid.has_value()) {
        j["gid"] = *spec.gid;
    }
}

void from_json(const nlohmann::json& j, AppSpec& spec) noexcept {
    static_cast<void>(core::detail::read_string(j, "app", spec.app));
    static_cast<void>(core::detail::read_string(j, "instance", spec.instance));
    static_cast<void>(core::detail::read_string(j, "app_id", spec.app_id));
    static_cast<void>(core::detail::read_string(j, "command", spec.command));
    static_cast<void>(core::detail::read_string(j, "function_group", spec.function_group));
    if (const auto configs = j.find("startup_configs"); configs != j.end() && configs->is_array()) {
        std::vector<StateDependentStartupConfig> parsed;
        parsed.reserve(configs->size());
        for (const auto& item : *configs) {
            StateDependentStartupConfig config;
            from_json(item, config);
            parsed.push_back(std::move(config));
        }
        spec.startup_configs = std::move(parsed);
    }
    static_cast<void>(read_cpu_set(j, "cpus", spec.cpus));
    static_cast<void>(read_cpu_set(j, "background_cpu_affinity", spec.background_cpu_affinity));
    static_cast<void>(core::detail::read_unsigned(j, "idle_timeout_s", spec.idle_timeout_s));
    read_enum(j, "impact_on_app_suite_operability", spec.impact);
    read_enum(j, "type", spec.type);
    static_cast<void>(core::detail::read_bool(j, "reporting", spec.reporting));
    static_cast<void>(core::detail::read_string(j, "settings_path", spec.settings_path));
    static_cast<void>(read_log_level(j, "log_level", spec.log_level));
    static_cast<void>(core::detail::read_string(j, "resource_group", spec.resource_group));
    static_cast<void>(core::detail::read_string(j, "executable_digest", spec.executable_digest));
    std::uint32_t uid = 0;
    if (core::detail::read_unsigned(j, "uid", uid)) {
        spec.uid = uid;
    }
    std::uint32_t gid = 0;
    if (core::detail::read_unsigned(j, "gid", gid)) {
        spec.gid = gid;
    }
    static_cast<void>(core::detail::read_bool(j, "allow_rt_priority", spec.allow_rt_priority));
}

void to_json(nlohmann::json& j, const SuiteManifest& manifest) {
    nlohmann::json apps = nlohmann::json::array();
    for (const AppSpec& app : manifest.apps) {
        nlohmann::json entry;
        to_json(entry, app);
        apps.push_back(std::move(entry));
    }
    nlohmann::json groups = nlohmann::json::array();
    for (const FunctionGroupConfig& group : manifest.function_groups) {
        groups.push_back(nlohmann::json{{"name", group.name},
                                        {"states", group.states},
                                        {"initial_state", group.initial_state}});
    }
    nlohmann::json resource_groups = nlohmann::json::array();
    for (const ResourceGroupConfig& group : manifest.resource_groups) {
        nlohmann::json entry;
        to_json(entry, group);
        resource_groups.push_back(std::move(entry));
    }
    nlohmann::json port_mappings = nlohmann::json::array();
    for (const FunctionGroupPortMapping& mapping : manifest.function_group_port_mapping) {
        nlohmann::json entry;
        to_json(entry, mapping);
        port_mappings.push_back(std::move(entry));
    }
    nlohmann::json trusted;
    to_json(trusted, manifest.trusted_platform);
    nlohmann::json settings_digests = nlohmann::json::array();
    for (const SettingsDigest& digest : manifest.settings_digests) {
        nlohmann::json entry;
        to_json(entry, digest);
        settings_digests.push_back(std::move(entry));
    }
    j = nlohmann::json{
        {"version", manifest.version},
        {"suite_id", manifest.suite_id},
        {"execution_manager_name", manifest.execution_manager_name},
        {"run_id", manifest.run_id},
        {"run_dir", manifest.run_dir},
        {"settings_path", manifest.settings_path},
        {"artifacts_path", manifest.artifacts_path},
        {"log_level", log_level_json(manifest.log_level)},
        {"suite_restart_attempts", manifest.suite_restart_attempts},
        {"suite_restart_delay_s", manifest.suite_restart_delay_s},
        {"manifest_path", manifest.manifest_path},
        {"execution_manager_control_thread", manifest.execution_manager_control_thread},
        {"execution_manager_logger_thread", manifest.execution_manager_logger_thread},
        {"background_cpu_affinity", manifest.background_cpu_affinity},
        {"resource_groups", std::move(resource_groups)},
        {"trusted_platform", std::move(trusted)},
        {"settings_digests", std::move(settings_digests)},
        {"cgroup_root", manifest.cgroup_root},
        {"function_group_port_mapping", std::move(port_mappings)},
        {"function_groups", std::move(groups)},
        {"time_base",
         {{"process", manifest.time_base_process}, {"segment", manifest.time_base_segment}}},
        {"apps", std::move(apps)},
    };
}

/// @brief Read the optional time-base binding and default its segment.
///
/// @param j Source manifest object.
/// @param manifest Destination manifest.
void read_time_base(const nlohmann::json& j, SuiteManifest& manifest) {
    const auto it = j.find("time_base");
    if (it == j.end() || !it->is_object()) {
        return;
    }
    static_cast<void>(core::detail::read_string(*it, "process", manifest.time_base_process));
    static_cast<void>(core::detail::read_string(*it, "segment", manifest.time_base_segment));
    if (!manifest.time_base_process.empty() && manifest.time_base_segment.empty()) {
        manifest.time_base_segment = "/nexigen-timebase-" + manifest.suite_id;
    }
}

void read_suite_identity(const nlohmann::json& j, SuiteManifest& manifest) {
    static_cast<void>(core::detail::read_unsigned(j, "version", manifest.version));
    static_cast<void>(core::detail::read_string(j, "suite_id", manifest.suite_id));
    static_cast<void>(
        core::detail::read_string(j, "execution_manager_name", manifest.execution_manager_name));
    static_cast<void>(core::detail::read_string(j, "run_id", manifest.run_id));
    static_cast<void>(core::detail::read_string(j, "run_dir", manifest.run_dir));
    static_cast<void>(core::detail::read_string(j, "settings_path", manifest.settings_path));
    static_cast<void>(core::detail::read_string(j, "artifacts_path", manifest.artifacts_path));
    static_cast<void>(read_log_level(j, "log_level", manifest.log_level));
}

void read_suite_restart(const nlohmann::json& j, SuiteManifest& manifest) {
    static_cast<void>(
        core::detail::read_unsigned(j, "suite_restart_attempts", manifest.suite_restart_attempts));
    static_cast<void>(
        core::detail::read_unsigned(j, "suite_restart_delay_s", manifest.suite_restart_delay_s));
    static_cast<void>(core::detail::read_string(j, "manifest_path", manifest.manifest_path));
    static_cast<void>(core::detail::read_string(j, "cgroup_root", manifest.cgroup_root));
    static_cast<void>(read_cpu_set(j, "background_cpu_affinity", manifest.background_cpu_affinity));
    read_legacy_execution_manager_cpus(j, "execution_manager_control_cpus",
                                       manifest.execution_manager_control_thread);
    read_legacy_execution_manager_cpus(j, "execution_manager_logger_cpus",
                                       manifest.execution_manager_logger_thread);
    read_canonical_thread(j, "execution_manager_control_thread",
                          manifest.execution_manager_control_thread);
    read_canonical_thread(j, "execution_manager_logger_thread",
                          manifest.execution_manager_logger_thread);
}

void read_function_groups(const nlohmann::json& j, SuiteManifest& manifest) {
    const auto it = j.find("function_groups");
    if (it == j.end() || !it->is_array()) {
        return;
    }
    std::vector<FunctionGroupConfig> groups;
    groups.reserve(it->size());
    for (const auto& entry : *it) {
        if (!entry.is_object()) {
            continue;
        }
        FunctionGroupConfig group;
        static_cast<void>(core::detail::read_string(entry, "name", group.name));
        static_cast<void>(read_string_array(entry, "states", group.states));
        static_cast<void>(core::detail::read_string(entry, "initial_state", group.initial_state));
        groups.push_back(std::move(group));
    }
    manifest.function_groups = std::move(groups);
}

void read_resource_groups(const nlohmann::json& j, SuiteManifest& manifest) {
    const auto it = j.find("resource_groups");
    if (it == j.end() || !it->is_array()) {
        return;
    }
    std::vector<ResourceGroupConfig> groups;
    groups.reserve(it->size());
    for (const auto& entry : *it) {
        ResourceGroupConfig group;
        from_json(entry, group);
        groups.push_back(std::move(group));
    }
    manifest.resource_groups = std::move(groups);
}

void read_trusted_platform(const nlohmann::json& j, SuiteManifest& manifest) {
    if (const auto it = j.find("trusted_platform"); it != j.end()) {
        from_json(*it, manifest.trusted_platform);
    }
}

void read_settings_digests(const nlohmann::json& j, SuiteManifest& manifest) {
    static_cast<void>(core::detail::collect_array_into<SettingsDigest>(
        j, "settings_digests", manifest.settings_digests,
        [](const nlohmann::json& item, SettingsDigest& digest) noexcept {
            from_json(item, digest);
            return true;
        }));
}

void read_port_mapping(const nlohmann::json& j, SuiteManifest& manifest) {
    const auto it = j.find("function_group_port_mapping");
    if (it == j.end() || !it->is_array()) {
        return;
    }
    std::vector<FunctionGroupPortMapping> mappings;
    mappings.reserve(it->size());
    for (const auto& entry : *it) {
        FunctionGroupPortMapping mapping;
        from_json(entry, mapping);
        mappings.push_back(std::move(mapping));
    }
    manifest.function_group_port_mapping = std::move(mappings);
}

void read_suite_apps(const nlohmann::json& j, SuiteManifest& manifest) {
    const auto it = j.find("apps");
    if (it == j.end() || !it->is_array()) {
        return;
    }
    std::vector<AppSpec> apps;
    apps.reserve(it->size());
    for (const auto& entry : *it) {
        AppSpec app;
        from_json(entry, app);
        apps.push_back(std::move(app));
    }
    manifest.apps = std::move(apps);
}

void from_json(const nlohmann::json& j, SuiteManifest& manifest) noexcept {
    read_suite_identity(j, manifest);
    read_suite_restart(j, manifest);
    read_function_groups(j, manifest);
    read_resource_groups(j, manifest);
    read_trusted_platform(j, manifest);
    read_settings_digests(j, manifest);
    read_port_mapping(j, manifest);
    read_suite_apps(j, manifest);
    read_time_base(j, manifest);
}

void to_json(nlohmann::json& j, const SuiteAppMetadata& app) {
    j = nlohmann::json{{"app", app.app},
                       {"instance", app.instance},
                       {"instance_dir", app.instance_dir},
                       {"stop_grace_s", app.stop_grace_s}};
}

void from_json(const nlohmann::json& j, SuiteAppMetadata& app) noexcept {
    static_cast<void>(core::detail::read_string(j, "app", app.app));
    static_cast<void>(core::detail::read_string(j, "instance", app.instance));
    static_cast<void>(core::detail::read_string(j, "instance_dir", app.instance_dir));
    static_cast<void>(core::detail::read_unsigned(j, "stop_grace_s", app.stop_grace_s));
}

void to_json(nlohmann::json& j, const SuiteMetadata& metadata) {
    nlohmann::json apps = nlohmann::json::array();
    for (const SuiteAppMetadata& app : metadata.apps) {
        nlohmann::json entry;
        to_json(entry, app);
        apps.push_back(std::move(entry));
    }
    j = nlohmann::json{
        {"suite_id", metadata.suite_id},
        {"execution_manager_name", metadata.execution_manager_name},
        {"run_id", metadata.run_id},
        {"run_dir", metadata.run_dir},
        {"settings_path", metadata.settings_path},
        {"artifacts_path", metadata.artifacts_path},
        {"pid", metadata.pid},
        {"start_time_rfc3339", metadata.start_time_rfc3339},
        {"start_time_mono_ns", metadata.start_time_mono_ns},
        {"proc_start_ticks", metadata.proc_start_ticks},
        {"manifest_path", metadata.manifest_path},
        {"execution_manager_control_thread", metadata.execution_manager_control_thread},
        {"execution_manager_logger_thread", metadata.execution_manager_logger_thread},
        {"background_cpu_affinity", metadata.background_cpu_affinity},
        {"apps", std::move(apps)},
    };
}

void from_json(const nlohmann::json& j, SuiteMetadata& metadata) noexcept {
    static_cast<void>(core::detail::read_string(j, "suite_id", metadata.suite_id));
    static_cast<void>(
        core::detail::read_string(j, "execution_manager_name", metadata.execution_manager_name));
    static_cast<void>(core::detail::read_string(j, "run_id", metadata.run_id));
    static_cast<void>(core::detail::read_string(j, "run_dir", metadata.run_dir));
    static_cast<void>(core::detail::read_string(j, "settings_path", metadata.settings_path));
    static_cast<void>(core::detail::read_string(j, "artifacts_path", metadata.artifacts_path));
    static_cast<void>(core::detail::read_signed(j, "pid", metadata.pid));
    static_cast<void>(
        core::detail::read_string(j, "start_time_rfc3339", metadata.start_time_rfc3339));
    static_cast<void>(
        core::detail::read_unsigned(j, "start_time_mono_ns", metadata.start_time_mono_ns));
    static_cast<void>(
        core::detail::read_unsigned(j, "proc_start_ticks", metadata.proc_start_ticks));
    static_cast<void>(core::detail::read_string(j, "manifest_path", metadata.manifest_path));
    read_legacy_execution_manager_cpus(j, "execution_manager_control_cpus",
                                       metadata.execution_manager_control_thread);
    read_legacy_execution_manager_cpus(j, "execution_manager_logger_cpus",
                                       metadata.execution_manager_logger_thread);
    read_canonical_thread(j, "execution_manager_control_thread",
                          metadata.execution_manager_control_thread);
    read_canonical_thread(j, "execution_manager_logger_thread",
                          metadata.execution_manager_logger_thread);
    static_cast<void>(read_cpu_set(j, "background_cpu_affinity", metadata.background_cpu_affinity));
    if (const auto it = j.find("apps"); it != j.end() && it->is_array()) {
        std::vector<SuiteAppMetadata> apps;
        apps.reserve(it->size());
        for (const auto& entry : *it) {
            SuiteAppMetadata app;
            from_json(entry, app);
            apps.push_back(std::move(app));
        }
        metadata.apps = std::move(apps);
    }
}

void to_json(nlohmann::json& j, const SuiteExit& exit) {
    j = nlohmann::json{{"state", std::string(to_string(exit.state))},
                       {"reason", exit.reason},
                       {"uptime_s", exit.uptime_s}};
}

void from_json(const nlohmann::json& j, SuiteExit& exit) noexcept {
    read_enum(j, "state", exit.state);
    static_cast<void>(core::detail::read_string(j, "reason", exit.reason));
    static_cast<void>(core::detail::read_unsigned(j, "uptime_s", exit.uptime_s));
}

void to_json(nlohmann::json& j, const SuiteAppStatus& status) {
    j = nlohmann::json{{"app", status.app},
                       {"instance", status.instance},
                       {"instance_dir", status.instance_dir},
                       {"artifact_dir", status.artifact_dir},
                       {"attempt", status.attempt},
                       {"state", std::string(to_string(status.state))},
                       {"restarts_used", status.restarts_used}};
}

void from_json(const nlohmann::json& j, SuiteAppStatus& status) noexcept {
    static_cast<void>(core::detail::read_string(j, "app", status.app));
    static_cast<void>(core::detail::read_string(j, "instance", status.instance));
    static_cast<void>(core::detail::read_string(j, "instance_dir", status.instance_dir));
    static_cast<void>(core::detail::read_string(j, "artifact_dir", status.artifact_dir));
    static_cast<void>(core::detail::read_unsigned(j, "attempt", status.attempt));
    read_enum(j, "state", status.state);
    static_cast<void>(core::detail::read_unsigned(j, "restarts_used", status.restarts_used));
}

void to_json(nlohmann::json& j, const SuiteStatus& status) {
    nlohmann::json apps = nlohmann::json::array();
    for (const SuiteAppStatus& app : status.apps) {
        nlohmann::json entry;
        to_json(entry, app);
        apps.push_back(std::move(entry));
    }
    j = nlohmann::json{{"state", std::string(to_string(status.state))},
                       {"suite_id", status.suite_id},
                       {"run_dir", status.run_dir},
                       {"artifacts_path", status.artifacts_path},
                       {"suite_restarts_used", status.suite_restarts_used},
                       {"apps", std::move(apps)}};
}

void from_json(const nlohmann::json& j, SuiteStatus& status) noexcept {
    read_enum(j, "state", status.state);
    static_cast<void>(core::detail::read_string(j, "suite_id", status.suite_id));
    static_cast<void>(core::detail::read_string(j, "run_dir", status.run_dir));
    static_cast<void>(core::detail::read_string(j, "artifacts_path", status.artifacts_path));
    static_cast<void>(
        core::detail::read_unsigned(j, "suite_restarts_used", status.suite_restarts_used));
    if (const auto it = j.find("apps"); it != j.end() && it->is_array()) {
        std::vector<SuiteAppStatus> apps;
        apps.reserve(it->size());
        for (const auto& entry : *it) {
            SuiteAppStatus app;
            from_json(entry, app);
            apps.push_back(std::move(app));
        }
        status.apps = std::move(apps);
    }
}

// --- path contract ---------------------------------------------------------

std::string suite_dir_path(std::string_view run_dir, std::string_view suite_id) {
    return std::string(run_dir) + "/.suite/" + std::string(suite_id);
}

std::string attempt_dir_path(std::string_view artifacts_path, std::string_view suite_id,
                             std::string_view app, std::string_view instance,
                             std::uint32_t attempt) {
    return std::string(artifacts_path) + "/" + std::string(suite_id) + "/" + std::string(app) +
           "/" + std::string(instance) + "/" + std::format("attempt-{:04}", attempt);
}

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
    if (!safe_id(manifest.suite_id) || !absolute_path(manifest.run_dir) ||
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
    return validate_unique_app_ids(manifest.apps);
}

[[nodiscard]] bool valid_json_log_level(const nlohmann::json& object, const char* key) {
    const auto it = object.find(key);
    if (it == object.end() || it->is_null()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    const auto* const name = it->get_ptr<const nlohmann::json::string_t*>();
    if (name == nullptr) {
        return false;
    }
    core::LogLevel level = core::LogLevel::Info;
    return core::from_string(std::string_view(*name), level);
}

[[nodiscard]] bool valid_json_cpu_array(const nlohmann::json& object, const char* key) {
    const auto it = object.find(key);
    if (it == object.end()) {
        return true;
    }
    if (!it->is_array()) {
        return false;
    }
    for (const auto& item : *it) {
        if (!item.is_number_unsigned()) {
            return false;
        }
        if (item.get<std::uint64_t>() > UINT32_MAX) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool valid_json_thread_spec(const nlohmann::json& object, const char* key) {
    const auto it = object.find(key);
    if (it == object.end()) {
        return true;
    }
    nexigen::runtime::ThreadSpec spec{};
    return nexigen::runtime::parse_thread_spec_json(*it, spec);
}

[[nodiscard]] bool valid_json_app_entry(const nlohmann::json& entry) {
    if (!entry.is_object()) {
        return false;
    }
    const auto impact = entry.find("impact_on_app_suite_operability");
    if (impact == entry.end() || !impact->is_string()) {
        return false;
    }
    const auto* const name = impact->get_ptr<const nlohmann::json::string_t*>();
    if (name == nullptr) {
        return false;
    }
    ImpactOnAppSuiteOperability parsed = ImpactOnAppSuiteOperability::Degrade;
    if (!from_string(std::string_view(*name), parsed)) {
        return false;
    }
    ProcessType parsed_type = ProcessType::Daemon;
    if (!core::mandate::read_optional_enum(entry, "type", parsed_type)) {
        return false;
    }
    if (!valid_json_cpu_array(entry, "background_cpu_affinity")) {
        return false;
    }
    return valid_json_log_level(entry, "log_level");
}

[[nodiscard]] bool valid_json_thread_specs(const nlohmann::json& document) {
    for (const char* key :
         {"execution_manager_control_thread", "execution_manager_logger_thread"}) {
        if (!valid_json_thread_spec(document, key)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool valid_json_apps(const nlohmann::json& document) {
    const auto apps = document.find("apps");
    if (apps == document.end() || !apps->is_array()) {
        return false;
    }
    for (const auto& entry : *apps) {
        if (!valid_json_app_entry(entry)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool json_enum_fields_valid(const nlohmann::json& document) {
    if (!document.is_object()) {
        return false;
    }
    if (!valid_json_log_level(document, "log_level")) {
        return false;
    }
    if (!valid_json_cpu_array(document, "execution_manager_control_cpus") ||
        !valid_json_cpu_array(document, "execution_manager_logger_cpus") ||
        !valid_json_cpu_array(document, "background_cpu_affinity")) {
        return false;
    }
    if (!valid_json_thread_specs(document)) {
        return false;
    }
    return valid_json_apps(document);
}

namespace {

/// @brief Finish a load from an already parsed document.
[[nodiscard]] core::Status install_suite_manifest(std::string_view path,
                                                  const nlohmann::json& document,
                                                  SuiteManifest& out) noexcept {
    if (!json_enum_fields_valid(document)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    SuiteManifest parsed{};
    from_json(document, parsed);
    parsed.manifest_path = absolute_from_cwd(path);
    const core::Status valid = validate_suite_manifest(parsed);
    if (!valid) {
        return valid;
    }
    out = std::move(parsed);
    return {};
}

} // namespace

core::Status load_suite_manifest(std::string_view path, SuiteManifest& out) noexcept {
    const core::Result<nlohmann::json> document = read_json_file(path);
    if (!document) {
        return std::unexpected(document.error());
    }
    return install_suite_manifest(path, *document, out);
}

core::Status load_suite_manifest(std::string_view path, std::string_view expected_sha256_hex,
                                 SuiteManifest& out) noexcept {
    if (expected_sha256_hex.empty()) {
        return load_suite_manifest(path, out);
    }
    core::Result<std::string> text = core::integrity::read_verified(path, expected_sha256_hex);
    if (!text) {
        return std::unexpected(text.error());
    }
    const nlohmann::json document = nlohmann::json::parse(*text, nullptr, false);
    if (document.is_discarded()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return install_suite_manifest(path, document, out);
}

bool verify_settings_digests(const SuiteManifest& manifest, std::string& error) noexcept {
    error.clear();
    for (const SettingsDigest& digest : manifest.settings_digests) {
        core::Result<std::string> content =
            core::integrity::read_verified(digest.path, digest.sha256);
        if (!content) {
            error = "settings digest verification failed for '" + digest.path + "'";
            return false;
        }
    }
    return true;
}

} // namespace nexigen::exec
