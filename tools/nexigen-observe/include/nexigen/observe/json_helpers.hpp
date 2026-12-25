// nexigen::observe — small non-throwing JSON helpers (tool-local, cold path).
#pragma once

#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace nexigen::observe {

/// @brief Read a string field from an object without throwing.
[[nodiscard]] inline const std::string* json_string(const nlohmann::json& j,
                                                    std::string_view key) noexcept {
    if (!j.is_object()) {
        return nullptr;
    }
    const auto found = j.find(std::string(key));
    if (found == j.end() || !found->is_string()) {
        return nullptr;
    }
    return found->get_ptr<const std::string*>();
}

/// @brief Read a boolean field from an object without throwing.
[[nodiscard]] inline bool json_bool(const nlohmann::json& j, std::string_view key,
                                    bool& out) noexcept {
    if (!j.is_object()) {
        return false;
    }
    const auto found = j.find(std::string(key));
    if (found == j.end() || !found->is_boolean()) {
        return false;
    }
    out = found->get<bool>();
    return true;
}

/// @brief Read an unsigned integer field without throwing.
[[nodiscard]] inline bool json_u64(const nlohmann::json& j, std::string_view key,
                                   std::uint64_t& out) noexcept {
    if (!j.is_object()) {
        return false;
    }
    const auto found = j.find(std::string(key));
    if (found == j.end() || !found->is_number_unsigned()) {
        return false;
    }
    out = found->get<std::uint64_t>();
    return true;
}

/// @brief Read a signed integer field without throwing.
[[nodiscard]] inline bool json_i64(const nlohmann::json& j, std::string_view key,
                                   std::int64_t& out) noexcept {
    if (!j.is_object()) {
        return false;
    }
    const auto found = j.find(std::string(key));
    if (found == j.end() || (!found->is_number_integer() && !found->is_number_unsigned())) {
        return false;
    }
    out = found->get<std::int64_t>();
    return true;
}

/// @brief Read a double field (integer or floating) without throwing.
[[nodiscard]] inline bool json_double(const nlohmann::json& j, std::string_view key,
                                      double& out) noexcept {
    if (!j.is_object()) {
        return false;
    }
    const auto found = j.find(std::string(key));
    if (found == j.end() || !found->is_number()) {
        return false;
    }
    out = found->get<double>();
    return true;
}

/// @brief Read an object field, returning nullptr when absent or wrong-typed.
[[nodiscard]] inline const nlohmann::json* json_object(const nlohmann::json& j,
                                                       std::string_view key) noexcept {
    if (!j.is_object()) {
        return nullptr;
    }
    const auto found = j.find(std::string(key));
    if (found == j.end() || !found->is_object()) {
        return nullptr;
    }
    return &*found;
}

/// @brief Read a string from a string-or-keyed value; returns false on type error.
[[nodiscard]] inline bool json_enum_string(const nlohmann::json& j,
                                           std::string_view& out) noexcept {
    if (!j.is_string()) {
        return false;
    }
    const auto* ptr = j.get_ptr<const nlohmann::json::string_t*>();
    if (ptr == nullptr) {
        return false;
    }
    out = *ptr;
    return true;
}

/// @brief Sentinel used for an unresolved UTC timestamp.
inline constexpr std::int64_t kObserveUtcUnresolved = std::numeric_limits<std::int64_t>::min();

/// @brief Canonical shared schema version string.
inline constexpr std::string_view kObserveSchemaVersion = "observe.v1";

} // namespace nexigen::observe
