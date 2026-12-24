// nexigen::exec — optional launch settings for one instance
// (change refactor-execution_manager-structure; spec execution_manager/process-supervision).
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nexigen/core/app_id.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/core/log_level.hpp>

namespace nexigen::exec {

/// @brief Optional launch settings for one instance.
///
/// Passed to `ExecutionManager::start` by suite supervision to relocate
/// streams, layer settings sources, override the log level, add child-only
/// environment entries, and restrict affinity. Defaults preserve the original
/// single-instance behavior: streams in the instance directory, no extra
/// environment, no affinity restriction, no settings sources, no level
/// override. A plain value type consumed before `fork`.
///
/// @note Spec `exec/process-supervision`, requirement "Child environment and
///       CPU affinity are configurable".
/// @note Spec `exec/app-suite`, requirement "Manifest launch settings reach
///       each child".
struct StartOptions {
    /// Telemetry identifier passed to the child as `--app-id`; empty = no
    /// override, so the child keeps its own fallback identity.
    core::AppId app_id{};
    std::string artifact_dir{};                ///< Stream root; empty = instance directory.
    std::string settings_dir{};                ///< Directory or empty.
    std::optional<core::LogLevel> log_level{}; ///< Empty = keep settings value.
    std::vector<std::pair<std::string, std::string>> env{}; ///< Child-only env.
    nexigen::runtime::CpuSet cpus{}; ///< Affinity request; empty = unrestricted.
    /// Resolved application-wide background core pool; empty = no pinning.
    /// Emitted into the instance `application.json` for the child.
    nexigen::runtime::CpuSet background_cpus{};
    std::uint64_t memory_limit_bytes{0};      ///< RLIMIT_AS budget; 0 = unlimited.
    std::string working_dir{};                ///< Child working folder; empty = inherit.
    std::string expected_executable_digest{}; ///< SHA-256 hex; empty = no trust gate.
    std::optional<std::uint32_t> uid{};       ///< Target user to drop to; empty = inherit.
    std::optional<std::uint32_t> gid{};       ///< Target group; defaults to `uid`.
    /// Refuse to launch as root unless `uid` is configured.
    bool require_non_root{false};
    std::string cgroup_path{}; ///< Prepared application leaf cgroup; empty = do not join.
    /// Whether the leaf belongs to a declared budget (failed join is fatal).
    /// Accounting-only leaves degrade and still start when the join fails.
    bool cgroup_required{false};
    /// Keep `CAP_SYS_NICE` in the child's bounding set (RT priority opt-in).
    /// @note Spec `exec/process-supervision`, requirement "RT priority
    ///       capability is opt-in". The child drops the capability unless this
    ///       is set; a non-root target uid is rejected by manifest validation.
    bool allow_rt_priority{false};
    /// Generated settings snapshot directory passed to the child as
    /// `--settings <dir>` after the manifest arguments and identity flags;
    /// empty = do not append.
    /// @note Spec `exec/app-suite`, requirement "Generated settings snapshot
    ///       points at the attempt artifacts".
    std::string settings_snapshot_dir{};
    /// Resolved Function Group written into snapshot `supervision.json`;
    /// empty = keep the source value.
    /// @note Spec `exec/app-suite`, requirement "Generated settings snapshot
    ///       points at the attempt artifacts".
    std::string function_group{};
    /// Resolved suite time-base segment written into snapshot `chrono.json`
    /// `segment_name`; empty = keep the source value.
    /// @note Spec `exec/app-suite`, requirement "Generated settings snapshot
    ///       points at the attempt artifacts".
    std::string time_base_segment{};

    /// @brief Cold-path diagnostic rendering of the launch options.
    ///
    /// @return Human-readable text naming the artifact root and overrides.
    /// @note Project mandate 9.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free helper (project mandate 9): mirrors the member.
///
/// @param options Launch options to render.
/// @return The same text as `options.to_string()`.
[[nodiscard]] inline std::string to_string(const StartOptions& options) {
    return options.to_string();
}

} // namespace nexigen::exec
