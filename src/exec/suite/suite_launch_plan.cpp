// nexigen::exec — suite scenario resolution: AppSpec -> launch plan
// (change refactor-app-suite-layers; spec execution_manager/app-suite).
//
// COLD PATH ONLY. Resolves the settings sources, log level, environment,
// affinity, argv, and identity for one attempt; it never creates a process.
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nexigen/core/app_id.hpp>
#include <nexigen/exec/control/root_function_group.hpp>
#include <nexigen/exec/instance/app_spec.hpp>
#include <nexigen/exec/resource/cgroup_budget.hpp>
#include <nexigen/exec/process/detail/path_utils.hpp>
#include <nexigen/exec/suite/detail/suite_launch_plan.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/suite/suite_paths.hpp>
#include <nexigen/exec/detail/suite_telemetry_profile.hpp>

namespace nexigen::exec::detail {

namespace {

[[nodiscard]] std::vector<std::string> command_vector(const AppSpec& spec,
                                                      const StateDependentStartupConfig& config) {
    std::vector<std::string> command;
    command.reserve(config.args.size() + 1);
    command.push_back(spec.command);
    for (const std::string& argument : config.args) {
        command.push_back(argument);
    }
    return command;
}

void apply_resource_group(SuiteLaunchPlan& plan, const SuiteManifest& manifest,
                          const AppSpec& spec) {
    const ResourceGroupConfig* group = nullptr;
    for (const ResourceGroupConfig& candidate : manifest.resource_groups) {
        if (candidate.name == spec.resource_group) {
            group = &candidate;
            break;
        }
    }
    if (group == nullptr) {
        return;
    }
    constexpr std::uint64_t bytes_per_mib = 1024ULL * 1024ULL;
    plan.options.memory_limit_bytes = group->memory_limit_mb > (UINT64_MAX / bytes_per_mib)
                                          ? UINT64_MAX
                                          : group->memory_limit_mb * bytes_per_mib;
    if (plan.options.cpus.empty()) {
        plan.options.cpus = group->cpus;
    }
    plan.options.working_dir = group->working_dir;
    plan.options.cgroup_required = group_has_cgroup_budget(*group);
}

void append_pair(std::vector<std::string>& command, std::string_view flag, std::string_view value) {
    command.emplace_back(flag);
    command.emplace_back(value);
}

void append_root_launch_args(SuiteLaunchPlan& plan, const SuiteManifest& manifest,
                             const AppSpec& spec, std::string_view id_text,
                             std::string_view instance_dir) {
    append_pair(plan.command, "--app-id", id_text);
    if (spec.app == manifest.recorder.process) {
        const std::string config = std::string(instance_dir) + "/settings/recd.json";
        append_pair(plan.command, "--config", config);
    } else {
        append_pair(plan.command, "--telemetry-settings", suite_telemetry_profile_dir(manifest));
        if (manifest.metrics_bridge.has_value() && spec.app == manifest.metrics_bridge->process) {
            append_pair(plan.command, "--config",
                        std::string(instance_dir) + "/settings/metrics_bridge.json");
        }
    }
    if (spec.app == manifest.time_base_process && !manifest.time_base_segment.empty()) {
        append_pair(plan.command, "--segment", manifest.time_base_segment);
    }
}

} // namespace

SuiteLaunchPlan resolve_suite_launch(const SuiteManifest& manifest, const AppSpec& spec,
                                     const StateDependentStartupConfig& config,
                                     std::uint32_t attempt, std::string_view instance_dir) {
    SuiteLaunchPlan plan{};
    const std::string_view id_text =
        spec.app_id.empty() ? std::string_view(spec.app) : std::string_view(spec.app_id);
    const bool root_foundation = is_root_function_group(spec.function_group);
    if (auto parsed = core::AppId::create(id_text); parsed) {
        plan.app_id = *parsed;
        if (!root_foundation) {
            plan.options.app_id = *parsed;
        }
    }
    plan.artifact_dir = attempt_dir_path(manifest.artifacts_path, manifest.suite_id, spec.app,
                                         spec.instance, attempt);

    plan.options.artifact_dir = plan.artifact_dir;
    plan.options.settings_dir =
        spec.settings_path.empty()
            ? manifest.settings_path
            : (absolute_path(spec.settings_path)
                   ? spec.settings_path
                   : join_path(directory_of(manifest.manifest_path), spec.settings_path));
    plan.options.log_level = spec.log_level.has_value() ? spec.log_level : manifest.log_level;
    plan.options.env = config.env;
    plan.options.cpus = spec.cpus;
    plan.options.background_cpus = resolved_background_cpus(manifest, spec);
    if (!is_root_function_group(spec.function_group)) {
        plan.options.settings_snapshot_dir = std::string(instance_dir) + "/settings";
    }
    plan.options.function_group = spec.function_group;
    if (!manifest.time_base_process.empty()) {
        plan.options.time_base_segment = manifest.time_base_segment;
    }
    plan.options.expected_executable_digest = spec.executable_digest;
    plan.options.uid = spec.uid;
    plan.options.gid = spec.gid;
    plan.options.require_non_root = manifest.trusted_platform.require_non_root;
    plan.options.allow_rt_priority = spec.allow_rt_priority;

    apply_resource_group(plan, manifest, spec);
    plan.options.cgroup_path = application_cgroup_path(manifest, spec);

    plan.identity = app::RunIdentity{manifest.run_id, manifest.run_dir, spec.instance,
                                     std::string(instance_dir)};
    plan.command = command_vector(spec, config);
    if (root_foundation) {
        append_root_launch_args(plan, manifest, spec, id_text, instance_dir);
    }
    return plan;
}

} // namespace nexigen::exec::detail
