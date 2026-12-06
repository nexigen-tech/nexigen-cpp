// nexigen::app — the six explicit settings locations (spec app/settings).
#pragma once
#include <string>
#include <nlohmann/json.hpp>
#include <nexigen/core/settings_paths.hpp>
namespace nexigen::app {

/// @brief The six explicit settings locations of one settings load.
///
/// Each member carries the single file consumed by one subsystem loader. An
/// empty location disables the file source for that subsystem; the command-line
/// mapping fills it from the supplied directory.
///
/// @note Spec `app/settings`, requirement "App settings aggregate every
///       subsystem".
/// @note Rendering, JSON and formatting follow project mandates 9, 10 and 11.
struct AppSettingsPaths {
    core::SettingsPath logging{};     ///< Logging settings file.
    core::SettingsPath metrics{};     ///< Metrics settings file.
    core::SettingsPath tracing{};     ///< Tracing settings file.
    core::SettingsPath chrono{};      ///< Chrono settings file.
    core::SettingsPath supervision{}; ///< Supervision override settings file.
    /// Application-level settings file carrying `background_cpus`.
    core::SettingsPath application{};

    /// @brief Render the six locations as a cold-path diagnostic string.
    ///
    /// @return Text naming every configured settings file.
    /// @note Spec `app/settings`, requirement "App settings are serializable";
    ///       diagnostic only (project mandate 9).
    [[nodiscard]] std::string to_string() const;
};
/// @brief Free diagnostic helper mirroring `AppSettingsPaths::to_string()`.
///
/// @param paths Locations to render.
/// @return The same text the member returns.
/// @note Spec `app/settings`, requirement "App settings are serializable";
///       diagnostic only (project mandate 9).
[[nodiscard]] inline std::string to_string(const AppSettingsPaths& paths) {
    return paths.to_string();
}
/// @brief Write the five locations as JSON (cold path).
///
/// @param j Output JSON object with one member per subsystem location.
/// @param paths Locations to serialize.
/// @note Spec `app/settings`, requirement "App settings are serializable";
///       JSON only (project mandate 10).
void to_json(nlohmann::json& j, const AppSettingsPaths& paths);

/// @brief Read the five locations from JSON (cold path).
///
/// A non-object value or a mistyped member leaves the matching location
/// unchanged; never throws under `JSON_NOEXCEPTION=1`.
///
/// @param j Input JSON with one object per subsystem.
/// @param paths Destination updated per present, valid member.
/// @note Spec `app/settings`, requirement "App settings are serializable";
///       JSON only (project mandate 10).
inline void from_json(const nlohmann::json& j, AppSettingsPaths& paths) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto read = [&j](const char* key, core::SettingsPath& target) noexcept {
        const auto it = j.find(key);
        if (it != j.end()) {
            core::from_json(*it, target);
        }
    };
    read("logging", paths.logging);
    read("metrics", paths.metrics);
    read("tracing", paths.tracing);
    read("chrono", paths.chrono);
    read("supervision", paths.supervision);
    read("application", paths.application);
}
} // namespace nexigen::app
