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

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/runtime/thread_management.hpp>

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
