// nexigen::tools::probe::protocol — private JSON helper utilities shared by
// the probe_types_* translation units.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json.hpp>

#include <nexigen/core/json_field.hpp>

namespace nexigen::tools::probe::protocol {
struct ProbeProtocolVersion;
struct ProbeSourceHealth;
struct ProbePlacementStatus;
struct ProbeResourceLimitsStatus;
namespace detail {

using nlohmann::json;

using nlohmann::json;

inline bool json_u64(const json& j, const char* key, std::uint64_t& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    return core::json_field::to_unsigned(*it, out);
}
inline bool json_u32(const json& j, const char* key, std::uint32_t& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    return core::json_field::to_unsigned(*it, out);
}
inline bool json_u16(const json& j, const char* key, std::uint16_t& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    return core::json_field::to_unsigned(*it, out);
}
inline bool json_u8(const json& j, const char* key, std::uint8_t& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    return core::json_field::to_unsigned(*it, out);
}
inline bool json_i64(const json& j, const char* key, std::int64_t& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    return core::json_field::to_signed(*it, out);
}
inline bool json_f64(const json& j, const char* key, double& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    if (!it->is_number()) return false;
    out = it->get<double>();
    return true;
}
inline bool json_enum(const json& j, const char* key, auto& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    if (!it->is_string()) return false;
    const auto* name = it->get_ptr<const json::string_t*>();
    if (name == nullptr) return false;
    auto tmp = out;
    if (!from_string(std::string_view(*name), tmp)) return false;
    out = tmp;
    return true;
}
template <std::size_t N> bool json_fixed(const json& j, const char* key, char (&out)[N]) {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    if (!it->is_string()) return false;
    const std::string text = it->get<std::string>();
    if (text.size() >= N) return false;
    for (std::size_t i = 0; i < N; ++i)
        out[i] = '\0';
    for (std::size_t i = 0; i < text.size(); ++i)
        out[i] = text[i];
    return true;
}
template <class T, std::size_t N>
bool json_array_nums(const json& j, const char* key, T (&out)[N]) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    if (!it->is_array() || it->size() > N) return false;
    T tmp[N]{};
    std::size_t i = 0;
    for (const auto& element : *it) {
        if constexpr (std::is_floating_point_v<T>) {
            if (!element.is_number()) return false;
            tmp[i] = element.get<double>();
        } else if constexpr (std::is_signed_v<T>) {
            if (!core::json_field::to_signed(element, tmp[i])) return false;
        } else {
            if (!core::json_field::to_unsigned(element, tmp[i])) return false;
        }
        ++i;
    }
    for (std::size_t k = 0; k < N; ++k)
        out[k] = tmp[k];
    return true;
}
template <class E, std::size_t N>
bool json_array_enums(const json& j, const char* key, E (&out)[N]) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    if (!it->is_array() || it->size() > N) return false;
    E tmp[N]{};
    std::size_t i = 0;
    for (const auto& element : *it) {
        if (!element.is_string()) return false;
        const auto* name = element.get_ptr<const json::string_t*>();
        if (name == nullptr) return false;
        if (!from_string(std::string_view(*name), tmp[i])) return false;
        ++i;
    }
    for (std::size_t k = 0; k < N; ++k)
        out[k] = tmp[k];
    return true;
}
template <class T, std::size_t N, class Parse>
bool json_struct_array(const json& j, const char* key, T (&out)[N], Parse&& parse) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    if (!it->is_array() || it->size() > N) return false;
    T tmp[N]{};
    std::size_t idx = 0;
    for (const auto& item : *it) {
        if (!item.is_object()) return false;
        if (!parse(item, tmp[idx])) return false;
        ++idx;
    }
    for (std::size_t k = 0; k < N; ++k)
        out[k] = tmp[k];
    return true;
}
template <class T, std::size_t N>
void write_json_array_nums(nlohmann::json& j, const T (&values)[N], std::size_t count) {
    nlohmann::json arr = nlohmann::json::array();
    for (std::size_t i = 0; i < count; ++i)
        arr.push_back(values[i]);
    j = std::move(arr);
}
template <class E, std::size_t N>
void write_json_array_enums(nlohmann::json& j, const E (&values)[N], std::size_t count) {
    nlohmann::json arr = nlohmann::json::array();
    for (std::size_t i = 0; i < count; ++i)
        arr.push_back(std::string(to_string(values[i])));
    j = std::move(arr);
}

bool parse_ProbeProtocolVersion(const json& j, ProbeProtocolVersion& v) noexcept;
bool parse_ProbeSourceHealth(const json& j, ProbeSourceHealth& v) noexcept;
bool parse_ProbePlacementStatus(const json& j, ProbePlacementStatus& v) noexcept;
bool parse_ProbeResourceLimitsStatus(const json& j, ProbeResourceLimitsStatus& v) noexcept;

} // namespace detail
} // namespace nexigen::tools::probe::protocol
