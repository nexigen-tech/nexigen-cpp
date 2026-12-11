// nexigen::core — JSON glue for thread management (change slim-result-header).
//
// Split out of thread_management.hpp so the hot-path header is JSON-free. A
// translation unit that serializes CpuSet/ThreadSpec or parses a thread spec
// includes this header; the vocabulary and application path do not.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/thread_management.hpp>

namespace nexigen::core {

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
[[nodiscard]] inline bool parse_cpu_set_json(const nlohmann::json& j, CpuSet& out) noexcept {
    if (!j.is_array()) {
        return false;
    }
    CpuSet parsed{};
    for (const auto& item : j) {
        if (!item.is_number_unsigned()) {
            return false;
        }
        const std::uint64_t cpu = item.get<std::uint64_t>();
        if (cpu > CpuSet::max_cpu_id) {
            return false;
        }
        if (!parsed.add(static_cast<std::int64_t>(cpu))) {
            return false;
        }
    }
    out = parsed;
    return true;
}

/// @brief ADL JSON writer for a CPU set: a sorted array of numeric CPU ids.
///
/// @param j JSON value overwritten with the array.
/// @param cpus Set to serialize.
/// @note Spec `core/thread-management`, requirement "CpuSet has canonical
///       diagnostics and JSON"; mandate 10.
inline void to_json(nlohmann::json& j, const CpuSet& cpus) {
    j = nlohmann::json::array();
    for (std::uint32_t cpu = 0; cpu <= CpuSet::max_cpu_id; ++cpu) {
        if (cpus.contains(cpu)) {
            j.push_back(cpu);
        }
    }
}

/// @brief ADL JSON reader for a CPU set, non-throwing and all-or-nothing.
///
/// @param j JSON value to parse.
/// @param out Destination, untouched when parsing rejects the input.
/// @note Spec `core/thread-management`, scenario "Invalid CpuSet JSON leaves
///       the destination unchanged"; mandate 10.
inline void from_json(const nlohmann::json& j, CpuSet& out) noexcept {
    static_cast<void>(parse_cpu_set_json(j, out));
}

/// @brief ADL JSON writer for a scheduling policy: its canonical name.
///
/// @param j JSON value overwritten with the string.
/// @param policy Policy to serialize.
/// @note Spec `core/thread-management`, requirement "Thread enums and specs
///       follow the serialization mandates"; mandate 10.
inline void to_json(nlohmann::json& j, const SchedulingPolicy policy) {
    mandate::enum_to_json(j, policy);
}

/// @brief ADL JSON reader for a scheduling policy, non-throwing.
///
/// @param j JSON value to parse.
/// @param out Destination, untouched on a non-string or unknown name.
/// @note Spec `core/thread-management`, requirement "Thread enums and specs
///       follow the serialization mandates"; mandate 10.
inline void from_json(const nlohmann::json& j, SchedulingPolicy& out) noexcept {
    mandate::enum_from_json(j, out);
}

/// @brief ADL JSON writer for an apply mode: its canonical name.
///
/// @param j JSON value overwritten with the string.
/// @param mode Apply mode to serialize.
/// @note Spec `core/thread-management`, requirement "Thread enums and specs
///       follow the serialization mandates"; mandate 10.
inline void to_json(nlohmann::json& j, const ThreadApplyMode mode) {
    mandate::enum_to_json(j, mode);
}

/// @brief ADL JSON reader for an apply mode, non-throwing.
///
/// @param j JSON value to parse.
/// @param out Destination, untouched on a non-string or unknown name.
/// @note Spec `core/thread-management`, requirement "Thread enums and specs
///       follow the serialization mandates"; mandate 10.
inline void from_json(const nlohmann::json& j, ThreadApplyMode& out) noexcept {
    mandate::enum_from_json(j, out);
}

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
inline void to_json(nlohmann::json& j, const ThreadSpec& spec) {
    j = nlohmann::json{
        {"name", std::string(spec.name())},
        {"cpus", spec.cpus()},
        {"mode", spec.apply_mode()},
    };
    // Scheduler presence is represented by the presence of these fields: an
    // omitted pair preserves inheritance, while an explicit Other,0 pair is a
    // real reset request and therefore round-trips as configured.
    if (spec.scheduler_configured()) {
        j["policy"] = spec.policy();
        j["priority"] = spec.priority();
    }
}

namespace thread_management_detail {

/// @brief Parse the optional `name` field into a staging spec.
///
/// @param j JSON object holding the field.
/// @param parsed Staging spec updated only when the field is valid.
/// @return `true` when the field is absent or a valid name; `false` for a
///         non-string, overlong, or NUL-containing name.
[[nodiscard]] inline bool parse_name(const nlohmann::json& j, ThreadSpec& parsed) noexcept {
    const auto name = j.find("name");
    if (name == j.end()) {
        return true;
    }
    const auto* const value = name->get_ptr<const nlohmann::json::string_t*>();
    if (value == nullptr) {
        return false;
    }
    return parsed.set_name(std::string_view(*value)).has_value();
}

/// @brief Parse the optional `cpus` field into a staging spec.
///
/// @param j JSON object holding the field.
/// @param parsed Staging spec updated only when the array is fully valid.
/// @return `true` when the field is absent or a valid CPU array; `false` when
///         the set parser rejects it (duplicate, out-of-range, non-numeric).
[[nodiscard]] inline bool parse_cpus(const nlohmann::json& j, ThreadSpec& parsed) noexcept {
    const auto cpus = j.find("cpus");
    if (cpus == j.end()) {
        return true;
    }
    CpuSet converted = parsed.cpus();
    if (!parse_cpu_set_json(*cpus, converted)) {
        return false;
    }
    parsed.set_cpus(converted);
    return true;
}

/// @brief Parse the optional `mode` field into a staging spec.
///
/// @param j JSON object holding the field.
/// @param parsed Staging spec updated only when the mode parses.
/// @return `true` when the field is absent or a canonical mode name; `false`
///         for a non-string or unknown name.
[[nodiscard]] inline bool parse_mode(const nlohmann::json& j, ThreadSpec& parsed) noexcept {
    const auto mode = j.find("mode");
    if (mode == j.end()) {
        return true;
    }
    const auto* const value = mode->get_ptr<const nlohmann::json::string_t*>();
    ThreadApplyMode converted = parsed.apply_mode();
    if (value == nullptr || !from_string(std::string_view(*value), converted)) {
        return false;
    }
    parsed.set_apply_mode(converted);
    return true;
}

/// @brief Parse the optional `policy`/`priority` pair into a staging spec.
///
/// Both fields participate: a present pair is validated against the
/// `Other=0`, `FIFO`/`RR=1..99` rule and recorded as explicitly configured.
///
/// @param j JSON object holding the fields.
/// @param parsed Staging spec updated only when the pair is valid.
/// @return `true` when both fields are absent or the pair is valid; `false`
///         for an unknown policy or an out-of-range priority.
[[nodiscard]] inline bool parse_scheduler(const nlohmann::json& j, ThreadSpec& parsed) noexcept {
    const auto policy = j.find("policy");
    const auto priority = j.find("priority");
    if (policy == j.end() && priority == j.end()) {
        return true;
    }
    SchedulingPolicy converted_policy = parsed.policy();
    std::int64_t converted_priority = parsed.priority();
    if (policy != j.end()) {
        const auto* const value = policy->get_ptr<const nlohmann::json::string_t*>();
        if (value == nullptr || !from_string(std::string_view(*value), converted_policy)) {
            return false;
        }
    }
    if (priority != j.end()) {
        if (!priority->is_number_integer() && !priority->is_number_unsigned()) {
            return false;
        }
        if (priority->is_number_unsigned() && priority->get<std::uint64_t>() > 99ULL) {
            return false;
        }
        converted_priority = priority->get<std::int64_t>();
        if (converted_priority < 0 || converted_priority > 99) {
            return false;
        }
    }
    return parsed.set_scheduler(converted_policy, static_cast<std::int32_t>(converted_priority))
        .has_value();
}

} // namespace thread_management_detail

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
[[nodiscard]] inline bool parse_thread_spec_json(const nlohmann::json& j,
                                                 ThreadSpec& out) noexcept {
    if (!j.is_object()) {
        return false;
    }
    ThreadSpec parsed = out;
    if (!thread_management_detail::parse_name(j, parsed) ||
        !thread_management_detail::parse_cpus(j, parsed) ||
        !thread_management_detail::parse_mode(j, parsed) ||
        !thread_management_detail::parse_scheduler(j, parsed)) {
        return false;
    }
    out = parsed;
    return true;
}

/// @brief ADL JSON reader for a thread spec, non-throwing.
///
/// @param j JSON value to parse.
/// @param out Destination, untouched when parsing rejects the input.
/// @note Spec `core/thread-management`, scenario "Invalid spec JSON is non-throwing"; mandate 10.
inline void from_json(const nlohmann::json& j, ThreadSpec& out) noexcept {
    static_cast<void>(parse_thread_spec_json(j, out));
}

/// @brief ADL JSON writer for a startup report.
///
/// @param j JSON value overwritten with the five report fields.
/// @param report Report to serialize.
/// @note Spec `core/thread-management`, requirement "ThreadApplyReport is a
///       serializable startup snapshot"; mandate 10.
inline void to_json(nlohmann::json& j, const ThreadApplyReport& report) {
    j = nlohmann::json{
        {"requested", report.requested()},     {"applied", report.applied()},
        {"failed", report.failed()},           {"rollback_failed", report.rollback_failed()},
        {"first_error", report.first_error()},
    };
}

/// @brief ADL JSON reader for a startup report, all-or-nothing and
///        non-throwing.
///
/// @param j JSON value to parse; a non-object is ignored.
/// @param out Destination, untouched unless every present field parses.
/// @note Spec `core/thread-management`, requirement "ThreadApplyReport is a
///       serializable startup snapshot"; mandate 10.
struct ThreadApplyReportJsonAccess {
    static void from_json(const nlohmann::json& j, ThreadApplyReport& out) noexcept {
        if (!j.is_object()) {
            return;
        }
        ThreadApplyReport parsed = out;
        auto read_mask = [&](const char* key, std::uint32_t& destination) {
            const auto it = j.find(key);
            if (it == j.end()) {
                return true;
            }
            if (!it->is_number_unsigned() || it->get<std::uint64_t>() > 0xffffffffULL) {
                return false;
            }
            destination = static_cast<std::uint32_t>(it->get<std::uint64_t>());
            return true;
        };
        if (!read_mask("requested", parsed.requested_) || !read_mask("applied", parsed.applied_) ||
            !read_mask("failed", parsed.failed_) ||
            !read_mask("rollback_failed", parsed.rollback_failed_)) {
            return;
        }
        const auto error = j.find("first_error");
        if (error != j.end()) {
            const auto* const name = error->get_ptr<const nlohmann::json::string_t*>();
            if (name == nullptr ||
                !core::from_string(std::string_view(*name), parsed.first_error_)) {
                return;
            }
        }
        out = parsed;
    }
};

inline void from_json(const nlohmann::json& j, ThreadApplyReport& out) noexcept {
    ThreadApplyReportJsonAccess::from_json(j, out);
}

} // namespace nexigen::core
