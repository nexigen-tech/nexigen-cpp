// nexigen::exec — suite telemetry profile directory and generation.
#pragma once

#include <string>
#include <string_view>

#include <nexigen/core/result.hpp>

namespace nexigen::exec {

struct SuiteManifest;

namespace detail {

/// @brief Directory of the suite-level telemetry profile
///        (`<artifacts_path>/<suite_id>/telemetry`).
[[nodiscard]] std::string suite_telemetry_profile_dir(const SuiteManifest& manifest);

/// @brief Generate logging.json, metrics.json and tracing.json from settings_path.
///
/// Environment-isolated: only defaults and the manifest settings files
/// contribute. The profile directory is created when missing.
[[nodiscard]] core::Status generate_suite_telemetry_profile(const SuiteManifest& manifest) noexcept;

/// @brief Write `<instance_dir>/settings/metrics_bridge.json` for the bridge app.
///
/// Generates the run-scoped metrics/log services, bridge identity, generated EM
/// state and PHM checkpoint/health channels, probe endpoints, cadence and
/// profile flags, spool path/size, resolved placement/threads, and read-only
/// resource limits for the configured bridge process.
///
/// @param manifest Suite manifest with a configured `metrics_bridge` section.
/// @param app_name Bridge application name (must match `metrics_bridge.process`).
/// @param instance_dir Control instance directory of the bridge app.
/// @return Success after the JSON file is written, or a validation/I/O error.
/// @note Cold path only; names and bounds are validated before writing.
[[nodiscard]] core::Status write_metrics_bridge_config(const SuiteManifest& manifest,
                                                       std::string_view app_name,
                                                       std::string_view instance_dir) noexcept;

/// @brief Resolve the recorder session root default
///        (`<artifacts_path>/<suite_id>/sessions`).
[[nodiscard]] std::string suite_recorder_session_root(const SuiteManifest& manifest);

/// @brief Resolve the recorder late-attach segment (recorder override or manifest).
[[nodiscard]] std::string_view suite_recorder_time_base_segment(const SuiteManifest& manifest);

/// @brief Write `<instance_dir>/settings/recd.json` for the recorder process.
[[nodiscard]] core::Status write_suite_recorder_config(const SuiteManifest& manifest,
                                                       std::string_view app_name,
                                                       std::string_view instance_dir) noexcept;

} // namespace detail
} // namespace nexigen::exec
