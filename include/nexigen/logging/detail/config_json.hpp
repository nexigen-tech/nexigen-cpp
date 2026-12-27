// nexigen::logging — shared cold-path JSON dialect for the sink configurations
// (change harden-logging-config-and-console; spec logging/config-json).
//
// Every logger sink config parses the same nested policy objects. This header
// carries those compound readers and writers once, so ValidatedConsoleLoggerConfig,
// ValidatedFileLoggerConfig and ValidatedIceoryx2LoggerConfig accept or reject the same document
// the same way: a malformed known field rejects the whole document, unknown
// keys are ignored, and a non-object document is ignored.
//
// Strictly non-throwing under `JSON_NOEXCEPTION=1`. Cold path only — these
// helpers allocate JSON nodes and must never be reached from a producer or
// worker hot path.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/app_id.hpp>
#include <nexigen/core/json_field.hpp>
#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/logging/rotation_config.hpp>
#include <nexigen/logging/spam_protection_config.hpp>
#include <nexigen/logging/throttle_config.hpp>

namespace nexigen::logging {

struct LoggerPolicyConfig;
struct Settings;

namespace detail {

/// @brief Copy the settings fields shared by every logger config.
///
/// Writes `initial_level`, `worker_poll_interval_us` and `spam_protection`
/// from the merged settings into the destination policy. Placement is applied
/// by the application layer, not by a logger settings file, so nothing else
/// is copied here.
///
/// @param settings Merged settings produced by `load_logging_settings`.
/// @param out Destination policy, overwritten in place.
/// @note Cold path only; defined in `src/logging/logger_options.cpp`.
void apply_common_settings(const Settings& settings, LoggerPolicyConfig& out) noexcept;

/// @brief Parse a throttle policy with all-or-nothing semantics.
///
/// Builds into a local copy and assigns `out` only when every present known
/// field validates; a non-object document or a wrong-typed/out-of-range field
/// leaves `out` untouched.
///
/// @param j JSON value to parse; must be an object.
/// @param out Destination, replaced only when the whole value is valid.
/// @return `true` when `j` was parsed and `out` replaced; `false` otherwise.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       rejects malformed documents".
[[nodiscard]] inline bool parse_throttle_json(const nlohmann::json& j,
                                              ThrottleConfig& out) noexcept {
    if (!j.is_object()) {
        return false;
    }
    ThrottleConfig parsed = out;
    if (!core::detail::read_optional_bool(j, "enabled", parsed.enabled) ||
        !core::detail::read_optional_unsigned(j, "max_records_per_window",
                                              parsed.max_records_per_window) ||
        !core::detail::read_optional_unsigned(j, "window_ns", parsed.window_ns)) {
        return false;
    }
    out = parsed;
    return true;
}

/// @brief Parse a rotation policy with all-or-nothing semantics.
///
/// @param j JSON value to parse; must be an object.
/// @param out Destination, replaced only when the whole value is valid.
/// @return `true` when `j` was parsed and `out` replaced; `false` for a
///         non-object, a wrong-typed/out-of-range field, or an unknown schedule
///         name.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       rejects malformed documents".
[[nodiscard]] inline bool parse_rotation_json(const nlohmann::json& j,
                                              RotationConfig& out) noexcept {
    if (!j.is_object()) {
        return false;
    }
    RotationConfig parsed = out;
    if (!core::mandate::read_optional_enum(j, "kind", parsed.kind) ||
        !core::detail::read_optional_unsigned(j, "custom_ns", parsed.custom_ns)) {
        return false;
    }
    out = parsed;
    return true;
}

/// @brief Parse an anti-spam policy with all-or-nothing semantics.
///
/// @param j JSON value to parse; must be an object.
/// @param out Destination, replaced only when the whole value is valid.
/// @return `true` when `j` was parsed and `out` replaced; `false` for a
///         non-object, a wrong-typed/out-of-range field, or an unknown level
///         name.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       rejects malformed documents", scenario "Spam protection is strict".
[[nodiscard]] inline bool parse_spam_json(const nlohmann::json& j,
                                          SpamProtectionConfig& out) noexcept {
    if (!j.is_object()) {
        return false;
    }
    SpamProtectionConfig parsed = out;
    if (!core::detail::read_optional_bool(j, "enable_repeat_suppression",
                                          parsed.enable_repeat_suppression) ||
        !core::detail::read_optional_unsigned(j, "repeat_suppression_window_ms",
                                              parsed.repeat_suppression_window_ms) ||
        !core::detail::read_optional_unsigned(j, "max_messages_per_sec_per_shard",
                                              parsed.max_messages_per_sec_per_shard) ||
        !core::mandate::read_optional_enum(j, "bypass_min_level", parsed.bypass_min_level)) {
        return false;
    }
    out = parsed;
    return true;
}

/// @brief Read an optional throttle object, rejecting a malformed one.
///
/// @param document JSON object to probe; a non-object is treated as "absent".
/// @param key Field name to look up.
/// @param out Destination, assigned only when the field is present and valid.
/// @return `true` when the key is absent or the nested value parses; `false`
///         when the key is present and malformed.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       rejects malformed documents".
[[nodiscard]] inline bool read_optional_throttle(const nlohmann::json& document, const char* key,
                                                 ThrottleConfig& out) noexcept {
    return core::detail::read_optional_object(
        document, key,
        [&out](const nlohmann::json& value) noexcept { return parse_throttle_json(value, out); });
}

/// @brief Read an optional rotation object, rejecting a malformed one.
///
/// @param document JSON object to probe; a non-object is treated as "absent".
/// @param key Field name to look up.
/// @param out Destination, assigned only when the field is present and valid.
/// @return `true` when the key is absent or the nested value parses; `false`
///         when the key is present and malformed.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       rejects malformed documents".
[[nodiscard]] inline bool read_optional_rotation(const nlohmann::json& document, const char* key,
                                                 RotationConfig& out) noexcept {
    return core::detail::read_optional_object(
        document, key,
        [&out](const nlohmann::json& value) noexcept { return parse_rotation_json(value, out); });
}

/// @brief Read an optional anti-spam object, rejecting a malformed one.
///
/// @param document JSON object to probe; a non-object is treated as "absent".
/// @param key Field name to look up.
/// @param out Destination, assigned only when the field is present and valid.
/// @return `true` when the key is absent or the nested value parses; `false`
///         when the key is present and malformed.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       rejects malformed documents", scenario "Spam protection is strict".
[[nodiscard]] inline bool read_optional_spam(const nlohmann::json& document, const char* key,
                                             SpamProtectionConfig& out) noexcept {
    return core::detail::read_optional_object(
        document, key,
        [&out](const nlohmann::json& value) noexcept { return parse_spam_json(value, out); });
}

/// @brief Read an optional level name, rejecting a wrong-typed or unknown one.
///
/// @param document JSON object to probe; a non-object is treated as "absent".
/// @param key Field name to look up.
/// @param out Destination, assigned only when the field is present and valid.
/// @return `true` when the key is absent or parses to a known level; `false`
///         otherwise.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       rejects malformed documents".
[[nodiscard]] inline bool read_optional_level(const nlohmann::json& document, const char* key,
                                              core::LogLevel& out) noexcept {
    return core::mandate::read_optional_enum(document, key, out);
}

/// @brief Read an optional worker thread spec, rejecting a malformed one.
///
/// Delegates to `nexigen::runtime::parse_thread_spec_json`, which already has
/// all-or-nothing semantics.
///
/// @param document JSON object to probe; a non-object is treated as "absent".
/// @param key Field name to look up.
/// @param out Destination, assigned only when the field is present and valid.
/// @return `true` when the key is absent or the spec parses; `false` when the
///         key is present and malformed.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       rejects malformed documents".
[[nodiscard]] inline bool read_optional_worker(const nlohmann::json& document, const char* key,
                                               nexigen::runtime::ThreadSpec& out) noexcept {
    return core::detail::read_optional_object(
        document, key, [&out](const nlohmann::json& value) noexcept {
            return nexigen::runtime::parse_thread_spec_json(value, out);
        });
}

/// @brief Read an optional CPU set, rejecting a malformed array.
///
/// Uses `nexigen::runtime::parse_cpu_set_json`'s all-or-nothing semantics.
///
/// @param document JSON object to probe; a non-object is treated as "absent".
/// @param key Field name to look up.
/// @param out Destination, assigned only when the field is present and valid.
/// @return `true` when the key is absent or the array parses; `false` when the
///         key is present and malformed.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       rejects malformed documents".
[[nodiscard]] inline bool read_optional_cpu_set(const nlohmann::json& document, const char* key,
                                                nexigen::runtime::CpuSet& out) noexcept {
    const auto it = document.find(key);
    if (it == document.end()) {
        return true;
    }
    nexigen::runtime::CpuSet parsed = out;
    if (!nexigen::runtime::parse_cpu_set_json(*it, parsed)) {
        return false;
    }
    out = parsed;
    return true;
}

/// @brief Read an optional 32-bit unsigned poll ceiling.
///
/// Absent is valid; a wrong-typed or out-of-range value rejects the document.
///
/// @param document JSON object to probe.
/// @param key Field name to look up.
/// @param out Destination, assigned only when the field is present and valid.
/// @return `true` when the key is absent or holds a 32-bit unsigned value;
///         `false` otherwise.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       rejects malformed documents".
[[nodiscard]] inline bool read_optional_poll(const nlohmann::json& document, const char* key,
                                             std::uint32_t& out) noexcept {
    return core::detail::read_optional_unsigned(document, key, out);
}

/// @brief Read an optional application id, rejecting an invalid code.
///
/// Absent is valid; a non-string or a string `core::AppId::create` rejects
/// aborts the whole document instead of silently falling back to an unset id.
///
/// @param document JSON object to probe.
/// @param key Field name to look up.
/// @param out Destination, assigned only when the field is present and valid.
/// @return `true` when the key is absent or holds a valid application code;
///         `false` otherwise.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       rejects malformed documents".
[[nodiscard]] inline bool read_optional_app_id(const nlohmann::json& document, const char* key,
                                               core::AppId& out) noexcept {
    const auto it = document.find(key);
    if (it == document.end()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    const core::Result<core::AppId> created = core::AppId::create(it->get<std::string>());
    if (!created) {
        return false;
    }
    out = *created;
    return true;
}

/// @brief Write a throttle policy as its three named fields.
///
/// @param j Destination JSON value; overwritten with the object.
/// @param cfg Policy to serialize.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       ignores unknown keys and non-objects".
inline void write_throttle_json(nlohmann::json& j, const ThrottleConfig& cfg) {
    j = nlohmann::json{
        {"enabled", cfg.enabled},
        {"max_records_per_window", cfg.max_records_per_window},
        {"window_ns", cfg.window_ns},
    };
}

/// @brief Write a rotation policy as its schedule name and custom period.
///
/// @param j Destination JSON value; overwritten with the object.
/// @param cfg Policy to serialize.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       ignores unknown keys and non-objects".
inline void write_rotation_json(nlohmann::json& j, const RotationConfig& cfg) {
    j = nlohmann::json{
        {"kind", std::string(to_string(cfg.kind))},
        {"custom_ns", cfg.custom_ns},
    };
}

/// @brief Write an anti-spam policy as its four named fields.
///
/// @param j Destination JSON value; overwritten with the object.
/// @param cfg Policy to serialize.
/// @note Spec `logging/config-json`, requirement "Logger configuration JSON
///       ignores unknown keys and non-objects".
inline void write_spam_json(nlohmann::json& j, const SpamProtectionConfig& cfg) {
    j = nlohmann::json{
        {"enable_repeat_suppression", cfg.enable_repeat_suppression},
        {"repeat_suppression_window_ms", cfg.repeat_suppression_window_ms},
        {"max_messages_per_sec_per_shard", cfg.max_messages_per_sec_per_shard},
        {"bypass_min_level", std::string(nexigen::core::to_string(cfg.bypass_min_level))},
    };
}

} // namespace detail
} // namespace nexigen::logging

namespace nexigen::logging {

// --- ADL JSON entry points for the two simple policy value types ------------
//
// `SpamProtectionConfig` keeps its own declarations in its public header; the
// throttle and rotation policies have no separate translation unit, so their
// wrappers live beside the shared dialect. Both follow the same document-level
// contract as every sink config: a malformed known field rejects the whole
// document and leaves the target unchanged, unknown keys are ignored, and a
// non-object document is ignored.

/// @brief ADL JSON writer for the throttle policy.
///
/// @param j Destination JSON value; overwritten with the object.
/// @param cfg Policy to serialize.
/// @note Project mandate 10; spec `logging/config-json`.
inline void to_json(nlohmann::json& j, const ThrottleConfig& cfg) {
    detail::write_throttle_json(j, cfg);
}

/// @brief ADL JSON reader for the throttle policy (strict, non-throwing).
///
/// @param j Source JSON value.
/// @param out Destination, replaced only when the whole document is valid.
/// @note Project mandate 10; non-throwing under `JSON_NOEXCEPTION=1`.
inline void from_json(const nlohmann::json& j, ThrottleConfig& out) noexcept {
    static_cast<void>(detail::parse_throttle_json(j, out));
}

/// @brief ADL JSON writer for the rotation policy.
///
/// @param j Destination JSON value; overwritten with the object.
/// @param cfg Policy to serialize.
/// @note Project mandate 10; spec `logging/config-json`.
inline void to_json(nlohmann::json& j, const RotationConfig& cfg) {
    detail::write_rotation_json(j, cfg);
}

/// @brief ADL JSON reader for the rotation policy (strict, non-throwing).
///
/// @param j Source JSON value.
/// @param out Destination, replaced only when the whole document is valid.
/// @note Project mandate 10; non-throwing under `JSON_NOEXCEPTION=1`.
inline void from_json(const nlohmann::json& j, RotationConfig& out) noexcept {
    static_cast<void>(detail::parse_rotation_json(j, out));
}

} // namespace nexigen::logging
