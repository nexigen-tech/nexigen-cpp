// nexigen::logging — cold-path bounded-text helpers shared by the file and
// iceoryx2 logger configuration gates (change
// dedupe-logging-internals-and-sync-docs; design D1).
//
// These used to be private copies (`FileLogger::valid_path`,
// `FileLogger::valid_optional_text`, `Iceoryx2Logger::valid_text` and their
// `copy_into` twins). The two loggers keep identical validation rules, so the
// rules live here once: non-empty/optional bounded text without embedded NUL,
// and a truncating copy into a caller-owned fixed buffer.
//
// Cold-path scope: this header is consumed only by `initialize(Config)` gates
// and configuration staging, never by a producer or consumer hot path. Every
// function is inline, allocation-free and operates on caller-owned buffers.
#pragma once

#include <cstddef>
#include <cstring>
#include <string_view>

namespace nexigen::logging::detail {

/// @brief Validate a required, non-empty bounded text field.
///
/// @param value Candidate text (path component, service name or application
///        id).
/// @param max Largest accepted length in bytes, excluding the terminator.
/// @return `true` when `value` is non-empty, fits in `max` bytes and contains
///         no embedded NUL.
[[nodiscard]] inline bool valid_required_text(std::string_view value, std::size_t max) noexcept {
    return !value.empty() && value.size() <= max && value.find('\0') == std::string_view::npos;
}

/// @brief Validate an optional bounded text field (emptiness is allowed).
///
/// @param value Candidate text, typically the application name.
/// @param max Largest accepted length in bytes, excluding the terminator.
/// @return `true` when `value` fits in `max` bytes and contains no embedded
///         NUL; an empty view is valid.
[[nodiscard]] inline bool valid_optional_text(std::string_view value, std::size_t max) noexcept {
    return value.size() <= max && value.find('\0') == std::string_view::npos;
}

/// @brief Copy a string view into a fixed buffer, NUL-terminating it.
///
/// @tparam N Capacity of the destination buffer in bytes; must be non-zero.
/// @param src Source text; may be longer than the buffer, in which case the
///        copy is truncated to `N - 1` bytes.
/// @param dst Destination buffer of exactly `N` bytes.
/// @param len_out Receives the number of copied bytes (excluding the
///        terminator).
template <std::size_t N>
void copy_into(std::string_view src, char (&dst)[N], std::size_t& len_out) noexcept {
    static_assert(N > 0, "copy_into requires a destination buffer of at least one byte");
    const std::size_t take = src.size() < N ? src.size() : N - 1U;
    if (take > 0) {
        std::memcpy(dst, src.data(), take); // NOLINT(bugprone-suspicious-stringview-data-usage)
    }
    dst[take] = '\0';
    len_out = take;
}

} // namespace nexigen::logging::detail
