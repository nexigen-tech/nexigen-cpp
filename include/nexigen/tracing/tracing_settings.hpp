// nexigen::tracing — single-file tracing settings loader (change
// refactor-settings-into-subsystem-modules; spec tracing/tracing-settings).
//
// COLD PATH ONLY. `load_tracing_settings` runs once before real-time
// execution: it reads an explicitly supplied settings JSON file, then applies
// environment overrides, merging field by field into best-effort `Settings::Options`
// plus nested `sinks.iceoryx2` and `sinks.file` configurations. Every problem
// becomes a `core::SettingsDiagnostic`; a bad value leaves the previous/default
// value in place so the caller can still initialize a provider. The loader
// never touches a span or sink hot path.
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
#include <nexigen/tracing/iceoryx2_trace_sink_settings.hpp>
#include <nexigen/tracing/json_file_trace_sink_config.hpp>
#include <nexigen/tracing/tracer_provider_config.hpp>

namespace nexigen::tracing {

/// @brief Nested sink sections carried by `tracing.json` under `sinks`.
///
/// `iceoryx2` is the primary typed sink configuration; `file` is optional and
/// an empty `path` means no explicit file sink is configured. Provider-wide
/// rate limits stay in `ValidatedTracerProviderConfig`; these sink sections hold their
/// own file-sink limits only.
///
/// @note Spec `tracing/tracing-settings`, requirement "Nested typed sink
///       sections are the canonical tracing schema".
struct Sinks {
    /// @brief Primary iceoryx2 trace sink settings.
    Iceoryx2TraceSinkSettings iceoryx2{};
    /// @brief Optional JSONL file-sink configuration; empty path = unconfigured.
    JsonFileTraceSinkConfig file{};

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
/// Carries the provider configuration, both nested sink configurations, the
/// file-presence flag, and every non-fatal diagnostic. The type is a
/// best-effort value: even a failed load leaves usable defaults in place.
///
/// @note Spec `tracing/tracing-settings`, requirements "Tracing settings carry
///       a sink member" and "Invalid input degrades to best effort".
struct Settings {
    /// @brief Best-effort merged provider loader DTO (loader-dto exception).
    struct Options {
        nexigen::runtime::CpuSet background_cpus{};
        std::uint32_t max_tracers{16};
        std::uint64_t max_spans_per_window{0};
        std::uint64_t window_ns{0};
        std::uint32_t worker_poll_interval_us{
            nexigen::runtime::WorkerTuning::default_poll_interval_us};
        [[nodiscard]] std::string to_string() const;
    };
    Options options{};                                   ///< Provider configuration.
    Sinks sinks{};                                       ///< Nested sink configurations.
    bool loaded{false};                                  ///< Settings file was present and parsed.
    std::vector<core::SettingsDiagnostic> diagnostics{}; ///< Every non-fatal problem.

    /// @brief Render the merged settings as a cold-path diagnostic string.
    ///
    /// @return Text naming the provider options, both sink configurations,
    ///         loaded flags, and the diagnostics.
    /// @note Spec `tracing/tracing-settings`, requirement "Tracing settings are
    ///       serializable"; project mandate 9 (`to_string`).
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic helper mirroring `Settings::to_string()`.
///
/// @param settings Settings to render.
/// @return The same text the member returns.
/// @note Project mandate 9 (`to_string`); cold path only.
[[nodiscard]] inline std::string to_string(const Settings& settings) {
    return settings.to_string();
}

// --- cold-path ADL serialization (body in src/tracing/tracing_settings.cpp)

/// @brief Serialize the merged settings as JSON (cold path).
///
/// Includes both nested sink configurations in addition to provider fields,
/// the loaded flags, and the diagnostics. There is deliberately no
/// `from_json(Settings&)` because the loader reconstructs the object.
///
/// @param j Destination JSON value, overwritten with the merged settings.
/// @param settings Settings to serialize.
/// @note Spec `tracing/tracing-settings`, requirement "Tracing settings are
///       serializable"; project mandate 10 (JSON).
void to_json(nlohmann::json& j, const Settings& settings);
// Deliberately no from_json(Settings&): reconstructed by the loader.

/// @brief Read, merge, and validate tracing settings from explicit paths.
///
/// Reads the optional settings JSON file, then applies the documented
/// environment overrides, merging field by field in the precedence
/// defaults → file → environment. A missing or empty path is not an error; every malformed value
/// becomes a diagnostic while the last valid/default value is retained, so `out` is always
/// populated best-effort. Nested `sinks` is the only supported JSON input
/// schema; a retired top-level `sink` object is diagnosed against its
/// `sinks.file.*` replacement and ignored, while `sinks.file` wins when both
/// are present and the narrow `NEXIGEN_TRACING_*` overrides remain.
///
/// @param path Explicit settings file supplied by the caller.
/// @param out Destination settings, always populated; never reset on failure.
/// @param apply_environment When `true` (default) the documented environment
///        overrides are applied after the file merge; when `false` the
///        environment is ignored and only defaults and the file contribute.
/// @return Success when no diagnostic was recorded, `InvalidArgument` when a
///         value/type/JSON problem was recorded, or `SystemError` when a
///         supplied file exists but cannot be read.
/// @note Spec `tracing/tracing-settings`, requirements "Settings sources are
///       explicit", "Merge precedence matches the other subsystems", and
///       "Invalid input degrades to best effort"; cold path only.
[[nodiscard]] core::Status load_tracing_settings(const core::SettingsPath& path, Settings& out,
                                                 bool apply_environment = true) noexcept;

/// @brief Map merged tracing settings directly to an immutable validated config.
[[nodiscard]] core::Result<ValidatedTracerProviderConfig>
make_validated_tracer_provider_config(const Settings& settings,
                                      std::string_view* failure_field = nullptr) noexcept;

} // namespace nexigen::tracing
