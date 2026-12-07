// nexigen::com — shared identifier validator (change video-streams).
//
// The project uses one identifier vocabulary for every value that is embedded
// in a service name or a file name: ASCII alphanumerics plus '.', '_' and '-',
// non-empty, no "..", bounded length. `app` owns the original run/instance
// identity check; this header promotes the same contract to `com` so a video
// producer fails before it opens a service whose stream name cannot be
// addressed unambiguously.
#pragma once

#include <cstddef>
#include <string_view>

namespace nexigen::com {

/// @brief Maximum accepted length of a `safe_id` in bytes.
///
/// Matches the `app` identity contract (`NEXIGEN_RUN_ID` and instance ids).
inline constexpr std::size_t kSafeIdMaxBytes = 128U;

/// @brief Whether one character is allowed in a `safe_id`.
/// @param c Character to test.
/// @return `true` for ASCII alphanumerics, '.', '_' and '-'.
[[nodiscard]] constexpr bool is_safe_id_char(char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
           c == '_' || c == '-';
}

/// @brief Validate an identifier embedded in a service or file path.
///
/// A `safe_id` is non-empty, at most `kSafeIdMaxBytes` bytes, contains only
/// `[A-Za-z0-9._-]`, is not `.` or `..`, and contains no `..` substring. The
/// alphabet excludes `/`, so the value embeds in `Nexigen/<run_id>/Video/<name>`
/// without ambiguity.
///
/// @param id Candidate identifier.
/// @return `true` when `id` satisfies the contract.
/// @note Header-only and allocation-free; usable on the cold service-creation
///       path.
[[nodiscard]] constexpr bool is_safe_id(std::string_view id) noexcept {
    if (id.empty() || id.size() > kSafeIdMaxBytes) {
        return false;
    }
    if (id == "." || id == ".." || id.find("..") != std::string_view::npos) {
        return false;
    }
    for (const char c : id) {
        if (!is_safe_id_char(c)) {
            return false;
        }
    }
    return true;
}

/// @brief Validate a video stream name.
///
/// Stream names use exactly the shared `safe_id` vocabulary; the alias exists
/// so call sites read as what they validate.
///
/// @param name Candidate stream name.
/// @return `true` when `name` is a valid `safe_id`.
[[nodiscard]] constexpr bool is_safe_stream_name(std::string_view name) noexcept {
    return is_safe_id(name);
}

} // namespace nexigen::com
