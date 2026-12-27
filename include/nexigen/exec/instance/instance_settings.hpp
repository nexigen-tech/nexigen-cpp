// nexigen::exec — generated instance settings files
// (change refactor-execution_manager-structure; spec execution_manager/instance-lifecycle).
#pragma once

#include <string_view>
#include <format>
#include <string>
#include <nlohmann/json_fwd.hpp>

#include <nexigen/app/telemetry_paths.hpp>
#include <nexigen/core/result.hpp>

namespace nexigen::exec {

/// @brief Write the four generated settings files with the instance directory
///        as the stream root.
///
/// Convenience overload for a single-instance start: `stream_root` is
/// `instance_dir`, so every sink and `log_root_directory` point there.
///
/// @param instance_dir Control instance directory containing `settings/`.
/// @param resolved Telemetry paths to honour when they lie inside the root.
/// @return Success, `InvalidArgument` for a bad path, or `SystemError` when a
///         settings file cannot be written.
/// @note Spec `exec/instance-lifecycle`, requirement "Generated settings
///       contain absolute sink paths".
[[nodiscard]] core::Status generate_settings(std::string_view instance_dir,
                                             const app::TelemetryPaths& resolved) noexcept;

/// @brief Write the four generated settings files under
///        `<instance_dir>/settings/`.
///
/// `stream_root` is the directory that receives `app.jsonl`, `metrics.jsonl`,
/// `traces.jsonl`, `chrono.jsonl`, and `stdout.log`/`stderr.log`. Each
/// `sink.path` is an absolute path inside `stream_root`. A path in `resolved`
/// is used only when it is absolute and lies inside `stream_root`; otherwise
/// the deterministic `<stream_root>/<stream>.jsonl` default is written.
/// `log_root_directory` is exactly `stream_root`.
///
/// @param instance_dir Control instance directory containing `settings/`.
/// @param stream_root Attempt artifact directory (or the instance directory).
/// @param resolved Telemetry paths from the identity contract and settings.
/// @return Success, `InvalidArgument` for a bad path, or `SystemError` when a
///         settings file cannot be written.
/// @note Spec `exec/app-suite`, requirement "Generated settings point at the
///       attempt artifacts".
/// @note Spec `exec/instance-lifecycle`, requirement "Generated settings
///       contain absolute sink paths".
[[nodiscard]] core::Status generate_settings(std::string_view instance_dir,
                                             std::string_view stream_root,
                                             const app::TelemetryPaths& resolved) noexcept;

} // namespace nexigen::exec

// nexigen::exec — instance directory layout helpers
// (change refactor-execution_manager-structure; spec execution_manager/instance-lifecycle).

namespace nexigen::exec {

/// @brief Deterministic path `<instance_dir>/<file_name>`.
///
/// @param instance_dir Control instance directory.
/// @param file_name File name to append; the caller owns identifier safety.
/// @return The joined path as a plain string.
/// @note Spec `exec/instance-lifecycle`, requirement "Instance directory layout
///       is deterministic".
[[nodiscard]] std::string instance_file_path(std::string_view instance_dir,
                                             std::string_view file_name);

/// @brief Create `<instance_dir>/` and `<instance_dir>/settings/`.
///
/// Missing parents are created as well. `resource.json`, `exit.json`, and the
/// four generated settings files remain in this control directory even when
/// runtime streams are relocated to an attempt artifact directory.
///
/// @param instance_dir Absolute path of at most 511 bytes.
/// @return Success, `InvalidArgument` for a bad path, or `SystemError` on
///         `mkdir` failure (for example a permission error).
/// @note Spec `exec/instance-lifecycle`, requirement "Instance directory layout
///       is deterministic".
/// @warning Cold path only; performs file-system I/O before the child starts.
[[nodiscard]] core::Status create_instance_dir(std::string_view instance_dir) noexcept;

/// @brief Create an absolute directory tree (`mkdir -p`) for runtime artifacts.
///
/// Used for the per-attempt artifact directory supplied by a suite launch.
///
/// @param artifact_dir Absolute artifact directory.
/// @return Success, `InvalidArgument` for a bad path, or `SystemError` when the
///         tree cannot be created.
/// @note Spec `exec/app-suite`, requirement "Each attempt writes to a new
///       artifact directory".
[[nodiscard]] core::Status create_artifact_dir(std::string_view artifact_dir) noexcept;

} // namespace nexigen::exec

// nexigen::exec — settings-file digest entry (change verify-settings-digests).

namespace nexigen::exec {

/// @brief One verified settings file: absolute path plus expected SHA-256.
///
/// @note Spec `exec/app-suite`, requirement "Settings files are
///       digest-verified before launch".
struct SettingsDigest {
    std::string path{};   ///< Absolute settings-file path.
    std::string sha256{}; ///< Expected 64-character hex digest.

    /// @brief Cold-path diagnostic rendering.
    ///
    /// @return Human-readable text with the path and digest.
    [[nodiscard]] std::string to_string() const {
        return std::format("SettingsDigest(path={}, sha256={})", path, sha256);
    }
};

/// @brief Free helper mirroring `SettingsDigest::to_string()` (mandate 9).
[[nodiscard]] inline std::string to_string(const SettingsDigest& digest) {
    return digest.to_string();
}

/// @brief ADL JSON writer for one settings digest.
void to_json(nlohmann::json& j, const SettingsDigest& digest);

/// @brief ADL JSON reader for one settings digest (non-throwing).
void from_json(const nlohmann::json& j, SettingsDigest& digest) noexcept;

} // namespace nexigen::exec

/// @brief `std::formatter` for a settings digest (project mandate 11).
template <>
struct std::formatter<nexigen::exec::SettingsDigest> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::exec::SettingsDigest& digest, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(digest.to_string(), ctx);
    }
};
