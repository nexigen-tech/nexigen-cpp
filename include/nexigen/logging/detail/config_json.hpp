// nexigen::logging — shared cold-path JSON dialect helpers for the sink and
// logger configurations (spec logging/config-json).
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

class LoggerPolicyConfig;
class Settings;

namespace detail {

/// @brief Build the shared logger policy from a merged settings snapshot.
[[nodiscard]] LoggerPolicyConfig make_common_policy(const Settings& settings) noexcept;

/// @brief Read an optional level name, rejecting a wrong-typed or unknown one.
[[nodiscard]] inline bool read_optional_level(const nlohmann::json& document, const char* key,
                                              core::LogLevel& out) noexcept {
    return core::mandate::read_optional_enum(document, key, out);
}

/// @brief Read an optional worker thread spec, rejecting a malformed one.
[[nodiscard]] inline bool read_optional_worker(const nlohmann::json& document, const char* key,
                                               nexigen::runtime::ThreadSpec& out) noexcept {
    const auto it = document.find(key);
    if (it == document.end()) {
        return true;
    }
    return nexigen::runtime::parse_thread_spec_json(*it, out);
}

/// @brief Read an optional CPU set, rejecting a malformed array.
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
[[nodiscard]] inline bool read_optional_poll(const nlohmann::json& document, const char* key,
                                             std::uint32_t& out) noexcept {
    return core::json_field::read_optional_unsigned(document, key, out);
}

/// @brief Read an optional application id, rejecting an invalid code.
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
inline void write_throttle_json(nlohmann::json& j, const ThrottleConfig& cfg) {
    j = nlohmann::json{
        {"enabled", cfg.enabled()},
        {"max_records_per_window", cfg.max_records_per_window()},
        {"window_ns", cfg.window_ns()},
    };
}

/// @brief Write a rotation policy as its schedule name and custom period.
inline void write_rotation_json(nlohmann::json& j, const RotationConfig& cfg) {
    j = nlohmann::json{
        {"kind", std::string(to_string(cfg.kind()))},
        {"custom_ns", cfg.custom_ns()},
    };
}

/// @brief Write an anti-spam policy as its four named fields.
inline void write_spam_json(nlohmann::json& j, const SpamProtectionConfig& cfg) {
    j = nlohmann::json{
        {"enable_repeat_suppression", cfg.enable_repeat_suppression()},
        {"repeat_suppression_window_ms", cfg.repeat_suppression_window_ms()},
        {"max_messages_per_sec_per_shard", cfg.max_messages_per_sec_per_shard()},
        {"bypass_min_level", std::string(nexigen::core::to_string(cfg.bypass_min_level()))},
    };
}

} // namespace detail
} // namespace nexigen::logging
