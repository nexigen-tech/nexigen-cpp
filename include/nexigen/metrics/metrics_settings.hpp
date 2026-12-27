// nexigen::metrics — single-file metrics settings loader (change
// refactor-settings-into-subsystem-modules; spec metrics/metrics-settings).
//
// COLD PATH ONLY. `load_metrics_settings` runs once before real-time
// execution: it reads an explicitly supplied settings JSON file, then applies
// environment overrides, merging field by field into best-effort `Settings::Options` / `Validation`
// inputs plus nested `sinks.iceoryx2` and `sinks.file` configurations. Every problem becomes a
// `core::SettingsDiagnostic`; a bad value leaves the previous/default value in place so the caller
// can still initialize a provider. The loader never touches a producer or collection hot path.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/core/settings_source.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_settings.hpp>
#include <nexigen/metrics/json_file_metric_sink_config.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>

namespace nexigen::metrics {

/// @brief Nested sink sections carried by `metrics.json` under `sinks`.
///
/// `iceoryx2` is the primary typed sink configuration; `file` is optional and
/// an empty `path` means no explicit file sink is configured.
///
/// @note Spec `metrics/metrics-settings`, requirement "Nested typed sink
///       sections are the canonical metrics schema".
struct Sinks {
    /// @brief Primary iceoryx2 metric sink settings.
    Iceoryx2MetricSinkSettings iceoryx2{};
    /// @brief Optional JSONL file-sink configuration; empty path = unconfigured.
    JsonFileMetricSinkConfig file{};

    /// @brief Render both sink configurations for cold-path diagnostics.
    ///
    /// @return Text naming each sink and its fields.
    /// @note Project mandate 9 (`to_string` on every public value type).
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free `to_string` helper mirroring `Sinks::to_string`.
///
/// @param sinks Sink settings to render.
/// @return Exactly `sinks.to_string()`.
/// @note Project mandate 9; ADL-friendly mirror.
[[nodiscard]] inline std::string to_string(const Sinks& sinks) {
    return sinks.to_string();
}

/// @brief Merged result of one settings load.
///
/// `loaded` reports file presence, not success; `diagnostics` carries every
/// non-fatal problem encountered while merging. The loader always populates
/// this value best-effort, so a partially bad file still yields a usable
/// provider configuration.
///
/// @note Spec `metrics/metrics-settings`, requirement "Merge precedence matches
///       the other subsystems".
/// @note Spec `metrics/metrics-settings`, requirement "Metrics settings carry a
///       sink member".
struct Settings {
    /// @brief Best-effort merged provider loader DTO (loader-dto exception).
    struct Options {
        std::chrono::nanoseconds collect_interval{0};
        nexigen::runtime::CpuSet background_cpus{};
        MetricCapacityConfig capacity{};
        bool publish_unchanged{true};

        [[nodiscard]] std::string to_string() const;
    };
    Options options{};  ///< Provider configuration.
    Sinks sinks{};      ///< Nested sink configurations.
    bool loaded{false}; ///< Settings JSON file existed and was parsed.
    std::vector<core::SettingsDiagnostic> diagnostics{}; ///< Non-fatal problems.

    /// @brief Render the merged settings as a cold-path diagnostic string.
    ///
    /// @return Text covering provider fields, both sinks, loaded flags, and
    ///         diagnostics.
    /// @note Spec `metrics/metrics-settings`, requirement "Metrics settings are
    ///       serializable"; diagnostic only (project mandate 9).
    [[nodiscard]] std::string to_string() const;
};
/// @brief Free diagnostic helper mirroring `Settings::to_string()`.
///
/// @param settings Settings to render.
/// @return The same text the member returns.
/// @note Spec `metrics/metrics-settings`, requirement "Metrics settings are
///       serializable"; diagnostic only (project mandate 9).
[[nodiscard]] inline std::string to_string(const Settings& settings) {
    return settings.to_string();
}

/// @brief Write the merged settings as JSON (cold path).
///
/// @param j Output JSON object with provider fields, nested `sinks.iceoryx2`
///        and `sinks.file`, loaded flags, and diagnostics.
/// @param settings Settings to serialize.
/// @note Spec `metrics/metrics-settings`, requirement "Metrics settings are
///       serializable"; JSON only (project mandate 10).
void to_json(nlohmann::json& j, const Settings& settings);
// Deliberately no from_json(Settings&): the loader reconstructs Settings. The
// absence is a pinned contract; see the metrics-settings spec.

/// @brief Read, merge, and validate metrics settings from an explicit file.
///
/// The settings file is parsed first, then the documented environment overrides
/// are applied field by field. `out` is always populated best-effort, so the
/// caller can initialize a provider even after a failure. Nested `sinks` is the
/// only supported JSON input schema; a retired top-level `sink` object is
/// diagnosed against its `sinks.file.*` replacement and ignored, while
/// `sinks.file` wins when both are present and the narrow
/// `NEXIGEN_METRICS_*` overrides remain.
///
/// @param path Explicit settings file; empty means "not supplied".
/// @param out Destination, always usable after the call.
/// @param apply_environment When `true` (default) the documented environment
///        overrides are applied after the file merge; when `false` the
///        environment is ignored and only defaults and the file contribute.
/// @return `Ok` when no diagnostic was recorded; `InvalidArgument` when a
///         value, type, or JSON problem was recorded; `SystemError` when a
///         supplied file exists but cannot be read. Missing files are not
///         errors.
/// @note Spec `metrics/metrics-settings`, requirement "Settings sources are
///       explicit".
/// @note Spec `metrics/metrics-settings`, requirement "Invalid input degrades
///       to best effort".
/// @note Cold path only: never called from a collection or sink hot path.
[[nodiscard]] core::Status load_metrics_settings(const core::SettingsPath& path, Settings& out,
                                                 bool apply_environment = true) noexcept;

/// @brief Map merged metrics settings directly to an immutable validated config.
[[nodiscard]] core::Result<ValidatedMetricProviderConfig>
make_validated_metric_provider_config(const Settings& settings,
                                      std::string_view* failure_field = nullptr) noexcept;

} // namespace nexigen::metrics
