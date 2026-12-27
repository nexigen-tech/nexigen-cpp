// nexigen::chrono — single-file chrono settings loader (change
// add-chrono-clock-service; spec chrono/chrono-settings).
//
// COLD PATH ONLY. `load_chrono_settings` runs once before real-time
// execution: it reads an explicitly supplied settings JSON file, then applies
// environment overrides, merging field by field into best-effort `Settings` options. Every problem
// becomes a `core::SettingsDiagnostic`; a bad value leaves the previous/default value in place so
// the caller can still initialize a provider.
//
// The shared `SettingsSource`/`SettingsPaths`/`SettingsDiagnostic` vocabulary
// lives in `nexigen::core`, so chrono no longer duplicates it (and no longer
// needs to depend on the logging module to avoid the duplication).
#pragma once

#include <chrono>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/chrono/provider_config.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/core/settings_source.hpp>

namespace nexigen::chrono {

/// @brief Merged result of one chrono settings load.
///
/// Carries the provider configuration, per-source presence flags, and every
/// non-fatal diagnostic. The loader always populates
/// this value best-effort, so a caller may construct a provider even when the
/// returned `Status` reports a problem. `loaded` reports file presence, not
/// parse success.
///
/// @note Spec `chrono/chrono-settings`, requirement "Invalid input degrades to
///       best effort"; requirement "Settings diagnostics are serializable".
struct Settings {
    /// @brief Best-effort merged provider loader DTO (loader-dto exception).
    struct Options {
        std::chrono::nanoseconds collect_interval{0}; ///< Snapshot period; zero disables.
        nexigen::runtime::ThreadSpec worker_thread{}; ///< Background thread specification.
        ProviderKind kind{ProviderKind::daemon};      ///< Daemon or manual trigger mode.
        [[nodiscard]] std::string to_string() const;
    };
    Options options{}; ///< Merged provider configuration.
    /// POSIX shared-memory name of the time-base segment this application attaches to.
    std::string segment_name{"/nexigen-timebase"};
    /// Domain ids the application requires beyond the canonical row.
    std::vector<std::uint16_t> required_domains{};
    /// Heartbeat age after which the client reports holdover.
    std::chrono::nanoseconds stale_after{std::chrono::seconds{1}};
    /// Heartbeat age after which the client reports the base lost.
    std::chrono::nanoseconds holdover{std::chrono::seconds{2}};
    bool loaded{false}; ///< Whether the supplied settings file was present.
    std::vector<core::SettingsDiagnostic> diagnostics{}; ///< Every non-fatal finding.

    /// @brief Render the merged settings as a diagnostic string.
    ///
    /// The body lives in `src/chrono/settings.cpp`; allocates.
    ///
    /// @return The rendered text naming provider fields, loaded flags, and diagnostics.
    /// @note Spec `chrono/chrono-settings`, requirement "Settings diagnostics
    ///       are serializable"; project mandate 9.
    [[nodiscard]] std::string to_string() const;
};
/// @brief Free-helper mirror of `Settings::to_string`.
///
/// @param settings Merged settings to render.
/// @return The same text as `settings.to_string()`.
/// @note Spec `chrono/chrono-settings`, requirement "Settings diagnostics are
///       serializable"; project mandate 9.
[[nodiscard]] inline std::string to_string(const Settings& settings) {
    return settings.to_string();
}

/// @brief Serialize merged settings as JSON (cold path).
///
/// Includes provider fields, loaded flags, and diagnostics. The body lives in
/// `src/chrono/settings.cpp`. There is deliberately no `from_json(Settings&)`: the loader is the
/// only reconstruction path, so a partially read document can never masquerade as a merged result.
///
/// @param j Destination JSON value, replaced by the serialized settings.
/// @param settings Merged settings to serialize.
/// @note Spec `chrono/chrono-settings`, requirement "Settings diagnostics are
///       serializable"; requirement "Sink configuration is part of chrono
///       settings serialization"; project mandate 10.
void to_json(nlohmann::json& j, const Settings& settings);

/// @brief Read, merge, and validate chrono settings from explicit paths.
///
/// Precedence is built-in defaults, then the settings file, then the documented
/// environment overrides; absent fields inherit from the lower-priority source.
/// The loader never consults implicit directories, and `out` is always populated
/// best-effort. A missing or empty path is not a failure.
///
/// @param path Explicit settings file; empty disables the file source.
/// @param out Destination merged settings, populated even on failure.
/// @param apply_environment When `true` (default) the documented environment
///        overrides are applied after the file merge; when `false` the
///        environment is ignored and only defaults and the file contribute.
/// @return `core::ErrorCode::Ok` when no diagnostic was recorded,
///         `core::ErrorCode::InvalidArgument` when a value, type, or JSON
///         problem was recorded, or `core::ErrorCode::SystemError` when a
///         supplied file exists but cannot be read.
/// @note Spec `chrono/chrono-settings`, requirement "Settings sources are
///       explicit"; requirement "Merge precedence is deterministic";
///       requirement "Invalid input degrades to best effort"; requirement
///       "Settings loading is cold path only".
[[nodiscard]] core::Status load_chrono_settings(const core::SettingsPath& path, Settings& out,
                                                bool apply_environment = true) noexcept;

/// @brief Map merged settings directly to an immutable validated provider config.
///
/// Transfers the interval, the complete worker thread spec, and the provider
/// kind. Failure returns `InvalidArgument` with the canonical field token and
/// no partially validated value.
[[nodiscard]] core::Result<ValidatedProviderConfig>
make_validated_provider_config(const Settings& settings,
                               std::string_view* failure_field = nullptr) noexcept;

} // namespace nexigen::chrono
