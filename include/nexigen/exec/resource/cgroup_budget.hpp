// nexigen::exec — run-scoped cgroup v2 accounting and resource-group budgets
// (change platform-status-snapshots; spec exec/accounting-cgroups,
// exec/resource-groups).
//
// COLD PATH ONLY. Prepares the run-scoped hierarchy
// `<cgroup_root>/nexigen/<run_id>/<suite_id>/` and one leaf per suite
// application, writes declared resource-group limits only where configured,
// and performs best-effort cleanup of that suite tree.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <nexigen/core/result.hpp>
#include <nexigen/exec/control/platform_controls.hpp>
#include <nexigen/exec/instance/app_spec.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>

namespace nexigen::exec {

/// @brief Validate one path segment embedded in a cgroup hierarchy.
/// @param segment Candidate segment (run id, suite id, group, app, instance).
/// @return `true` for a safe single path segment (`[A-Za-z0-9._-]`, no `..`).
[[nodiscard]] bool valid_cgroup_segment(std::string_view segment) noexcept;

/// @brief Validate every identifier that forms the run-scoped hierarchy.
/// @param manifest Suite manifest to check.
/// @return Success, or `InvalidArgument` when any segment is unsafe.
[[nodiscard]] core::Status validate_cgroup_paths(const SuiteManifest& manifest) noexcept;

/// @brief Whether a group configures a cgroup CPU or memory budget.
[[nodiscard]] inline bool group_has_cgroup_budget(const ResourceGroupConfig& group) noexcept {
    return group.cpu_quota_us > 0U || group.memory_max_mb > 0U;
}

/// @brief Effective cgroup root (`/sys/fs/cgroup` when the manifest leaves it empty).
[[nodiscard]] inline std::string cgroup_root_of(const SuiteManifest& manifest) {
    return manifest.cgroup_root.empty() ? std::string("/sys/fs/cgroup") : manifest.cgroup_root;
}

/// @brief Suite slice `<root>/nexigen/<run_id>/<suite_id>`.
/// @param manifest Suite manifest.
/// @return Path, or empty when any component is unsafe.
[[nodiscard]] std::string cgroup_slice_path(const SuiteManifest& manifest);

/// @brief Resource-group parent cgroup under the suite slice.
/// @param manifest Suite manifest.
/// @param group Resource group.
/// @return `<slice>/groups/<group>`, or empty when a segment is unsafe.
[[nodiscard]] std::string resource_group_cgroup_path(const SuiteManifest& manifest,
                                                     const ResourceGroupConfig& group);

/// @brief Application leaf for one manifest entry.
/// @param manifest Suite manifest.
/// @param spec Application entry.
/// @return `<slice>/groups/<group>/apps/<app>/<instance>` or
///         `<slice>/apps/<app>/<instance>`, or empty when a segment is unsafe.
[[nodiscard]] std::string application_cgroup_path(const SuiteManifest& manifest,
                                                  const AppSpec& spec);

/// @brief Application leaf resolved from explicit identifiers.
/// @param manifest Suite manifest.
/// @param app Application name.
/// @param instance Instance id.
/// @param resource_group Resource group name, or empty for the ungrouped path.
/// @return Leaf path, or empty when a segment is unsafe.
[[nodiscard]] std::string application_cgroup_path(const SuiteManifest& manifest,
                                                  std::string_view app, std::string_view instance,
                                                  std::string_view resource_group = {});

/// @brief Prepare the run-scoped hierarchy, leaves and declared group limits.
///
/// Declared budget failures (directory creation, `cpu.max`/`memory.max`) fail
/// with `SystemError`. Accounting-only failures are reported as degradation
/// and do not fail the call. Unsafe path segments fail with `InvalidArgument`
/// before any filesystem access.
///
/// @param manifest Suite manifest.
/// @return Empty status on success or accounting-only degradation; fatal
///         `SystemError` for a declared budget failure.
/// @note Spec `exec/accounting-cgroups`, requirement "Every suite application
///       joins a run-scoped accounting cgroup".
[[nodiscard]] core::Status prepare_resource_groups(const SuiteManifest& manifest) noexcept;

/// @brief Remove only `<root>/nexigen/<run_id>/<suite_id>/` (best-effort).
/// @param manifest Suite manifest.
/// @return Success, `InvalidArgument` for unsafe segments, or `SystemError`
///         when removing the suite tree failed.
/// @note Spec `exec/accounting-cgroups`, requirement "Run-scoped accounting
///       cgroups are cleaned up after suite stop".
[[nodiscard]] core::Status cleanup_suite_cgroups(const SuiteManifest& manifest) noexcept;

/// @brief Record one accounting degradation observed by the supervisor.
void record_cgroup_accounting_failure() noexcept;
/// @brief Atomically drain recorded accounting degradation events.
/// @return Number of events since the previous drain.
[[nodiscard]] std::uint64_t take_cgroup_accounting_failures() noexcept;
/// @brief Total recorded accounting degradation events.
/// @return Cumulative count.
[[nodiscard]] std::uint64_t cgroup_accounting_failures_total() noexcept;
/// @brief Record one cleanup failure observed by the supervisor.
void record_cgroup_cleanup_failure() noexcept;
/// @brief Atomically drain recorded cleanup failure events.
[[nodiscard]] std::uint64_t take_cgroup_cleanup_failures() noexcept;
/// @brief Total recorded cleanup failure events.
/// @return Cumulative count.
[[nodiscard]] std::uint64_t cgroup_cleanup_failures_total() noexcept;

} // namespace nexigen::exec
