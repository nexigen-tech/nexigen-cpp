// nexigen::runtime — settings-io helpers for a `ThreadSpec` (change
// split-core-runtime).
//
// `core::settings_io` keeps the module-agnostic settings vocabulary and stays
// in `core`; these three helpers are the only part of it that names a runtime
// type, so they move down to `runtime` and the one caller (`chrono`) includes
// this header. Without the split, `core` would have to include a rank-1 header.
//
// This is a JSON companion header (the `_json` suffix): the three operations
// take `nlohmann::json` and are declared here, defined in
// `src/runtime/thread_spec_settings_json.cpp`, so the declarations are the only
// surface a consumer parses.
#pragma once

#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/core/settings_source.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::runtime::settings_io {

/// @brief Read the legacy `core_mask` key into a `ThreadSpec`.
///
/// Parsed with the uint vocabulary; the spec applies the mask whenever the key
/// is PRESENT, even if invalid (the mask then stays 0, matching the historical
/// merge order).
///
/// @param document JSON object to probe.
/// @param key Field name to look up.
/// @param source Merge layer attributed to a finding.
/// @param diagnostics Vector receiving a finding on rejection.
/// @param spec Spec whose CPU set is replaced when the key is present.
void read_core_mask_into(const nlohmann::json& document, const char* key,
                         core::SettingsSource source,
                         std::vector<core::SettingsDiagnostic>& diagnostics, ThreadSpec& spec);

/// @brief Read a full `worker_thread` object through the shared vocabulary.
///
/// @param document JSON object to probe.
/// @param key Field name holding the worker object.
/// @param source Merge layer attributed to a finding.
/// @param diagnostics Vector receiving a finding for an invalid spec.
/// @param spec Destination replaced only when the object parses fully.
/// @note Invalid `name`/`cpus`/`policy`/`priority`/`mode` fields report one
///       finding and leave the previous spec intact.
void read_worker_spec(const nlohmann::json& document, const char* key, core::SettingsSource source,
                      std::vector<core::SettingsDiagnostic>& diagnostics, ThreadSpec& spec);

/// @brief Core-mask environment override applied onto a `ThreadSpec`.
///
/// @param env_name Environment variable name.
/// @param field Diagnostic field name attributed to a finding.
/// @param diagnostics Vector receiving a finding on rejection.
/// @param spec Spec whose CPU set is replaced on a successful parse.
/// @note Shared `expected a non-negative integer mask` wording.
void read_env_core_mask(const char* env_name, const char* field,
                        std::vector<core::SettingsDiagnostic>& diagnostics, ThreadSpec& spec);

} // namespace nexigen::runtime::settings_io
