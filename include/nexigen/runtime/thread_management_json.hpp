// nexigen::runtime — JSON glue for thread management (change slim-result-header;
// moved by change split-core-runtime).
//
// Split out of thread_management.hpp so the hot-path header is JSON-free. A
// translation unit that serializes CpuSet/ThreadSpec or parses a thread spec
// includes this header; the vocabulary and application path do not.
//
// The non-template pairs are compiled in
// `src/runtime/thread_management_json.cpp` (design D3).
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/runtime/thread_management.hpp>
#include <vector>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/core/settings_source.hpp>
#include <nexigen/runtime/worker_thread.hpp>

namespace nexigen::runtime {

/// @brief Cold JSON parser for a CPU array with all-or-nothing semantics.
///
/// Shared by the ADL `from_json` below and `parse_thread_spec_json`, so invalid
/// input never leaves a partially updated destination.
///
/// @param j JSON value to parse; must be an array of unsigned CPU ids.
/// @param out Destination, assigned only when the whole array is valid.
/// @return `true` when `j` is a valid array and `out` was replaced; `false` for
///         a non-array, a non-numeric entry, an id above 1023, or a duplicate.
/// @note Spec `core/thread-management`, scenario "Invalid CpuSet JSON leaves
///       the destination unchanged".
[[nodiscard]] bool parse_cpu_set_json(const nlohmann::json& j, CpuSet& out) noexcept;

/// @brief ADL JSON writer for a CPU set: a sorted array of numeric CPU ids.
///
/// @param j JSON value overwritten with the array.
/// @param cpus Set to serialize.
/// @note Spec `core/thread-management`, requirement "CpuSet has canonical
///       diagnostics and JSON"; mandate 10.
void to_json(nlohmann::json& j, const CpuSet& cpus);

/// @brief ADL JSON reader for a CPU set, non-throwing and all-or-nothing.
///
/// @param j JSON value to parse.
/// @param out Destination, untouched when parsing rejects the input.
/// @note Spec `core/thread-management`, scenario "Invalid CpuSet JSON leaves
///       the destination unchanged"; mandate 10.
void from_json(const nlohmann::json& j, CpuSet& out) noexcept;

/// @brief ADL JSON writer for a scheduling policy: its canonical name.
///
/// @param j JSON value overwritten with the string.
/// @param policy Policy to serialize.
/// @note Spec `core/thread-management`, requirement "Thread enums and specs
///       follow the serialization mandates"; mandate 10.
void to_json(nlohmann::json& j, SchedulingPolicy policy);

/// @brief ADL JSON reader for a scheduling policy, non-throwing.
///
/// @param j JSON value to parse.
/// @param out Destination, untouched on a non-string or unknown name.
/// @note Spec `core/thread-management`, requirement "Thread enums and specs
///       follow the serialization mandates"; mandate 10.
void from_json(const nlohmann::json& j, SchedulingPolicy& out) noexcept;

/// @brief ADL JSON writer for an apply mode: its canonical name.
///
/// @param j JSON value overwritten with the string.
/// @param mode Apply mode to serialize.
/// @note Spec `core/thread-management`, requirement "Thread enums and specs
///       follow the serialization mandates"; mandate 10.
void to_json(nlohmann::json& j, ThreadApplyMode mode);

/// @brief ADL JSON reader for an apply mode, non-throwing.
///
/// @param j JSON value to parse.
/// @param out Destination, untouched on a non-string or unknown name.
/// @note Spec `core/thread-management`, requirement "Thread enums and specs
///       follow the serialization mandates"; mandate 10.
void from_json(const nlohmann::json& j, ThreadApplyMode& out) noexcept;

/// @brief ADL JSON writer for a thread spec.
///
/// Emits `name`, `cpus`, and `mode`, plus `policy`/`priority` only when the
/// scheduler was explicitly configured: an omitted pair preserves inheritance,
/// while an explicit `Other,0` pair is a real reset request and round-trips as
/// configured.
///
/// @param j JSON value overwritten with the object.
/// @param spec Spec to serialize.
/// @note Spec `core/thread-management`, scenario "ThreadSpec round-trips all
///       attributes"; mandate 10.
void to_json(nlohmann::json& j, const ThreadSpec& spec);

/// @brief Cold JSON parser for a thread spec with all-or-nothing semantics.
///
/// Parses each field through its dedicated helper against a staging copy, so a
/// bad field never mutates the caller's spec.
///
/// @param j JSON value to parse; must be an object.
/// @param out Destination, replaced only when every present field is valid.
/// @return `true` when `j` was parsed and `out` replaced; `false` for a
///         non-object or any invalid field.
/// @note Spec `core/thread-management`, requirement "parse_thread_spec_json
///       delegates to field parsers".
[[nodiscard]] bool parse_thread_spec_json(const nlohmann::json& j, ThreadSpec& out) noexcept;

/// @brief ADL JSON reader for a thread spec, non-throwing.
///
/// @param j JSON value to parse.
/// @param out Destination, untouched when parsing rejects the input.
/// @note Spec `core/thread-management`, scenario "Invalid spec JSON is non-throwing"; mandate 10.
void from_json(const nlohmann::json& j, ThreadSpec& out) noexcept;

/// @brief ADL JSON writer for a startup report.
///
/// @param j JSON value overwritten with the five report fields.
/// @param report Report to serialize.
/// @note Spec `core/thread-management`, requirement "ThreadApplyReport is a
///       serializable startup snapshot"; mandate 10.
void to_json(nlohmann::json& j, const ThreadApplyReport& report);

/// @brief ADL JSON reader for a startup report, all-or-nothing and
///        non-throwing.
///
/// @param j JSON value to parse; a non-object is ignored.
/// @param out Destination, untouched unless every present field parses.
/// @note Spec `core/thread-management`, requirement "ThreadApplyReport is a
///       serializable startup snapshot"; mandate 10.
void from_json(const nlohmann::json& j, ThreadApplyReport& out) noexcept;

} // namespace nexigen::runtime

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

// nexigen::runtime — JSON surface for WorkerThread (change split-core-runtime,
// design D4). Split out of worker_thread.hpp so the thread utility is JSON-free
// and only a consumer that serialises worker state pays for nlohmann/json.
//
// A live worker is not reconstructible: there is deliberately no `from_json`.

namespace nexigen::runtime {

/// @brief Cold-path ADL JSON dump of the worker state.
///
/// @tparam Body Worker body type constrained by `WorkerBody`.
/// @param j JSON value overwritten with spec/ready/start_code/mask/report.
/// @param worker Worker to serialize.
/// @note Spec `core/worker-thread`, requirement "WorkerThread diagnostics follow
///       the serialization contract"; mandate 10.
template <WorkerBody Body>
inline void to_json(nlohmann::json& j, const WorkerThread<Body>& worker) {
    const ThreadApplyReport& report = worker.report();
    j = nlohmann::json{
        {"spec", worker.spec()},
        {"ready", worker.ready()},
        {"start_code", std::string(core::to_string(worker.start_code()))},
        {"mask", worker.mask()},
        {"report",
         nlohmann::json{
             {"requested", report.requested()},
             {"applied", report.applied()},
             {"failed", report.failed()},
             {"rollback_failed", report.rollback_failed()},
             {"first_error", std::string(core::to_string(report.first_error()))},
         }},
    };
}

} // namespace nexigen::runtime
