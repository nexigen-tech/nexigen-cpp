// nexigen::exec — COM-free run-scope grammar checks for cold configuration.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace nexigen::exec::detail {

inline constexpr std::size_t k_run_scope_max_service_bytes = 250U;

/// @brief Whether one text is a safe run-scope identifier segment.
/// @param segment Candidate segment.
/// @return `true` for non-empty bounded `safe_id` text.
[[nodiscard]] inline bool run_scope_safe_char(char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
           c == '_' || c == '-';
}

[[nodiscard]] inline bool run_scope_safe_segment(std::string_view segment) noexcept {
    if (segment.empty() || segment.size() > 128U) {
        return false;
    }
    if (segment == "." || segment == ".." || segment.find("..") != std::string_view::npos) {
        return false;
    }
    for (const char c : segment) {
        if (!run_scope_safe_char(c)) {
            return false;
        }
    }
    return true;
}

/// @brief Validate a suite run id against the safe-id and 250-byte budgets.
/// @param run_id Candidate run id.
/// @return `true` when a scope can be created from it.
[[nodiscard]] inline bool valid_run_scope_id(std::string_view run_id) noexcept {
    constexpr std::size_t prefix_bytes = std::string_view("Nexigen/").size();
    constexpr std::size_t reserved_bytes = std::string_view("/RecorderStatusEvent").size();
    return run_scope_safe_segment(run_id) &&
           prefix_bytes + run_id.size() + reserved_bytes <= k_run_scope_max_service_bytes;
}

/// @brief Validate a relative nested stream path.
/// @param path Candidate stream path.
/// @return `true` when every segment is safe and no duplicated root appears.
[[nodiscard]] inline bool valid_run_scope_path(std::string_view path) noexcept {
    if (path.empty() || path.front() == '/' || path.back() == '/') {
        return false;
    }
    std::size_t start = 0;
    while (start <= path.size()) {
        const std::size_t slash = path.find('/', start);
        const std::size_t end = slash == std::string_view::npos ? path.size() : slash;
        const std::string_view segment = path.substr(start, end - start);
        if (!run_scope_safe_segment(segment) || (start == 0 && segment == "Nexigen")) {
            return false;
        }
        if (slash == std::string_view::npos) {
            return true;
        }
        start = slash + 1;
    }
    return true;
}

/// @brief Derive `Nexigen/<run_id>/<stream_path>` or return empty on error.
/// @param run_id Validated run id.
/// @param stream_path Relative stream path.
/// @return Derived name, or empty string on invalid inputs.
[[nodiscard]] inline std::string run_scoped_channel(std::string_view run_id,
                                                    std::string_view stream_path) {
    if (!valid_run_scope_id(run_id) || !valid_run_scope_path(stream_path)) {
        return {};
    }
    std::string name = "Nexigen/";
    name.append(run_id);
    name.push_back('/');
    name.append(stream_path);
    if (name.size() > k_run_scope_max_service_bytes) {
        return {};
    }
    return name;
}

/// @brief Whether an explicit service name lies inside one run scope.
/// @param run_id Suite run id.
/// @param service_name Candidate absolute service name.
/// @return `true` for a valid `Nexigen/<run_id>/...` name.
[[nodiscard]] inline bool run_scoped_service_in_scope(std::string_view run_id,
                                                      std::string_view service_name) noexcept {
    if (!valid_run_scope_id(run_id) || service_name.size() > k_run_scope_max_service_bytes) {
        return false;
    }
    const std::size_t run_start = std::string_view("Nexigen/").size();
    if (!service_name.starts_with("Nexigen/") ||
        service_name.size() <= run_start + run_id.size() + 1U ||
        service_name.substr(run_start, run_id.size()) != run_id ||
        service_name[run_start + run_id.size()] != '/') {
        return false;
    }
    return valid_run_scope_path(service_name.substr(run_start + run_id.size() + 1U));
}

} // namespace nexigen::exec::detail
