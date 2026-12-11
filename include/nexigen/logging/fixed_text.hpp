// nexigen::logging — cold-path bounded-text helpers shared by the file and
// iceoryx2 logger configuration gates (change
// dedupe-logging-internals-and-sync-docs; design D1) and by the console sink's
// UTF-8-safe truncation (change harden-logging-edge-cases; design D2).
//
// These used to be private copies (`FileLogger::valid_path`,
// `FileLogger::valid_optional_text`, `Iceoryx2Logger::valid_text` and their
// `copy_into` twins). The two loggers keep identical validation rules, so the
// rules live here once: non-empty/optional bounded text without embedded NUL,
// and a truncating copy into a caller-owned fixed buffer.
//
// Cold-path scope: the validation and copy helpers are consumed only by
// `initialize(Config)` gates and configuration staging; `utf8_safe_prefix()`
// runs only on the console worker when a buffer fills. Every function is
// inline, allocation-free and operates on caller-owned buffers.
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

/// @brief Return a prefix length that ends on a UTF-8 code-point boundary.
///
/// Bounded appenders use this so a truncated console line never ends with a
/// partial multi-byte sequence. The helper is best-effort on already-invalid
/// UTF-8 (it treats an unrecognized lead byte as a one-byte code point) and
/// never reads outside `text`.
///
/// @param text Source bytes, normally valid UTF-8.
/// @param limit Largest prefix length the caller can accept, in bytes.
/// @return Length `<= limit` and `<= text.size()` that excludes any code point
///         crossing the limit. When `limit >= text.size()` the whole text is
///         returned unless the text itself ends mid-sequence, in which case
///         the trailing incomplete code point is trimmed.
[[nodiscard]] inline std::size_t utf8_safe_prefix(std::string_view text,
                                                  std::size_t limit) noexcept {
    const std::size_t size = text.size();
    const auto byte_at = [text](std::size_t index) noexcept {
        return static_cast<unsigned char>(text[index]);
    };
    const auto is_continuation = [](unsigned char byte) noexcept {
        return (byte & 0xC0U) == 0x80U;
    };
    const auto sequence_length = [](unsigned char lead) noexcept -> std::size_t {
        if ((lead & 0x80U) == 0U) {
            return 1U;
        }
        if ((lead & 0xE0U) == 0xC0U) {
            return 2U;
        }
        if ((lead & 0xF0U) == 0xE0U) {
            return 3U;
        }
        if ((lead & 0xF8U) == 0xF0U) {
            return 4U;
        }
        return 1U; // invalid lead (stray continuation or 0xF8..0xFF)
    };

    if (limit > size) {
        return size; // more room than text; the caller appends it whole
    }
    if (limit < size) {
        std::size_t cut = limit;
        // Walk back over continuation bytes so the cut lands before the lead
        // byte that would cross the limit.
        while (cut > 0 && is_continuation(byte_at(cut))) {
            --cut;
        }
        return cut;
    }
    // The buffer is filled exactly by the text: it may itself end mid-sequence.
    std::size_t lead = size;
    while (lead > 0 && is_continuation(byte_at(lead - 1U))) {
        --lead;
    }
    if (lead == 0) {
        return size; // all continuation bytes: nothing safe to trim to
    }
    const std::size_t start = lead - 1U;
    const std::size_t need = sequence_length(byte_at(start));
    if (need > 1U && (size - start) < need) {
        return start; // exclude the incomplete trailing code point
    }
    return size;
}

} // namespace nexigen::logging::detail
