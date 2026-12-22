// nexigen::app — merged app settings (spec app/settings).
// AppSettingsPaths was split into app_settings_paths.hpp.
#pragma once

#include <memory>
#include <string>
#include <utility>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/app/app_settings_paths.hpp>
#include <nexigen/app/supervision_settings.hpp>
#include <nexigen/chrono/settings.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/settings_source.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/metrics_settings.hpp>

namespace nexigen::tracing {
/// @brief Merged tracing settings (defined in `tracing_settings.hpp`).
///
/// The aggregate publishes them through `shared_ptr<const tracing::Settings>`,
/// so the header needs only this declaration and does not pull the tracing
/// settings tree into every consumer.
struct Settings;
} // namespace nexigen::tracing

namespace nexigen::app {

/// @brief One merged value consumed by `TelemetryCore::initialize`.
///
/// Aggregates the five subsystem settings with the application name, the
/// application-wide background core pool, and the application identifier. The
/// loader builds it on the cold path; no tick, producer, snapshot, or sink path
/// reads it. An empty `app_name` means that no application identity is imposed.
///
/// @note Spec `app/settings`, requirement "App settings aggregate every
///       subsystem".
/// @note Spec `app/settings`, requirement "Application settings carry the
///       background core pool".
/// @note Rendering, JSON and formatting follow project mandates 9, 10 and 11.
struct Settings {
    std::string app_name{};      ///< Application name for telemetry (supplied from the CLI).
    logging::Settings logging{}; ///< Merged logging settings.
    metrics::Settings metrics{}; ///< Merged metrics settings.
    /// Immutable merged tracing settings; empty storage means the built-in
    /// defaults. Copies share the value, so the aggregate stays cheaply
    /// copyable and the header does not need the complete tracing type.
    std::shared_ptr<const tracing::Settings> tracing_storage{};
    chrono::Settings chrono{}; ///< Merged chrono settings.
    /// CPUs shared by every background thread; empty preserves inheritance.
    nexigen::runtime::CpuSet background_cpus{};
    /// Canonical telemetry identifier (supplied from the CLI; unset = the
    /// policy keeps its own fallback).
    core::AppId app_id{};
    /// Merged supervision overrides; appended last so existing aggregate
    /// initializers keep their positional meaning.
    SupervisionSettings supervision{};

    /// @brief Read the merged tracing settings.
    ///
    /// @return The published tracing value, or the built-in defaults when
    ///         nothing has been published yet (an empty storage).
    /// @note Spec `app/settings`, requirement "App settings aggregate every
    ///       subsystem"; the complete type is required only by the definition,
    ///       not by the header.
    [[nodiscard]] const tracing::Settings& tracing() const noexcept;

    /// @brief Publish a merged tracing value, replacing the current one.
    ///
    /// Cold path only (loading and setup): allocates the immutable shared
    /// value that later copies of the aggregate share.
    ///
    /// @param value Merged tracing settings stored by move.
    /// @note Spec `app/settings`, requirement "App settings aggregate every
    ///       subsystem".
    void set_tracing(tracing::Settings value);

    /// @brief Stable named construction path that keeps `Settings` an aggregate.
    ///
    /// Legacy positional initialization keeps its field order because
    /// `background_cpus` is appended before the opt-in fields; the tracing slot
    /// now holds the opaque storage, so a tracing value travels through
    /// `set_tracing`. This factory only assigns the application name.
    ///
    /// @param name Application name for telemetry.
    /// @return A default-constructed aggregate carrying `name` as `app_name`.
    /// @note Spec `app/settings`, requirement "Application name is app-level".
    [[nodiscard]] static Settings create(std::string name) {
        Settings settings;
        settings.app_name = std::move(name);
        return settings;
    }

    /// @brief Render the aggregate as a cold-path diagnostic string.
    ///
    /// @return Text naming the application and every subsystem's rendering.
    /// @note Spec `app/settings`, requirement "App settings are serializable";
    ///       diagnostic only (project mandate 9).
    [[nodiscard]] std::string to_string() const;
};
/// @brief Free diagnostic helper mirroring `Settings::to_string()`.
///
/// @param settings Aggregate to render.
/// @return The same text the member returns.
/// @note Spec `app/settings`, requirement "App settings are serializable";
///       diagnostic only (project mandate 9).
[[nodiscard]] inline std::string to_string(const Settings& settings) {
    return settings.to_string();
}

/// @brief Write the aggregate as JSON (cold path).
///
/// @param j Output JSON object covering `app_name`, `background_cpus`, and the
///        five subsystem members.
/// @param settings Aggregate to serialize.
/// @note Spec `app/settings`, requirement "App settings are serializable";
///       JSON only (project mandate 10).
/// @note Deliberately no `from_json`: the aggregate is reconstructed by the
///       subsystem loaders, so the overload is pinned absent.
void to_json(nlohmann::json& j, const Settings& settings);

/// @brief Load the application-level settings file into `out.background_cpus`.
///
/// The file is a JSON object with an optional `background_cpus` CPU array. An
/// absent or empty location is not an error and leaves the set empty; a
/// supplied file that cannot be read is `SystemError`; malformed JSON, a
/// non-object document, or an invalid CPU array is `InvalidArgument`. Unknown
/// keys are ignored.
///
/// @param path Application settings location.
/// @param out Destination aggregate whose `background_cpus` is replaced on a
///        successfully parsed file.
/// @return OK for an absent/valid file; `SystemError` when it cannot be read;
///         `InvalidArgument` for malformed content.
/// @note Spec `app/settings`, requirement "Application settings carry the
///       background core pool".
/// @note Cold path only.
[[nodiscard]] core::Status load_application_settings(const core::SettingsPath& path,
                                                     Settings& out) noexcept;

/// @brief Load logging, metrics, tracing, chrono, supervision, and application settings.
///
/// Delegates to the six subsystem loaders and always populates `out`
/// best-effort, so a partially bad file still yields usable settings.
///
/// @param paths The six explicit subsystem settings locations.
/// @param out Destination aggregate, usable after the call.
/// @param apply_environment When `true` (default) each subsystem applies its
///        documented environment overrides; when `false` only defaults and the
///        supplied files contribute, so the process environment cannot leak
///        into the aggregate.
/// @return `SystemError` when a supplied file could not be read; otherwise
///         `InvalidArgument` when any diagnostic exists; otherwise OK.
/// @note Spec `app/settings`, requirement "App settings aggregate every
///       subsystem".
/// @note Cold path only: called before workers start, never from a tick,
///       producer, or worker hot path.
[[nodiscard]] core::Status load_app_settings(const AppSettingsPaths& paths, Settings& out,
                                             bool apply_environment = true) noexcept;

} // namespace nexigen::app
