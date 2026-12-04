// nexigen::tracing — small cold-path text helpers shared by sink formatting.
#pragma once

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <system_error>

namespace nexigen::tracing::detail {

/// @brief Append a zero-padded decimal into bounded caller storage.
///
/// Cold-path helper for fixed-width timestamps/labels. It never writes past
/// `capacity`; if the padded field does not fit, the value is truncated to the
/// available bytes and `len` equals `capacity`.
///
/// @param out Caller-owned buffer.
/// @param capacity Writable bytes at `out`.
/// @param len In/out current length.
/// @param value Signed value to render.
/// @param width Minimum field width (zero padding).
inline void append_padded_decimal(char* out, std::size_t capacity, std::size_t& len,
                                  std::int64_t value, std::size_t width) noexcept {
    char digits[24];
    const auto result = std::to_chars(digits, digits + sizeof(digits), value);
    if (result.ec != std::errc{}) {
        return;
    }
    const std::size_t digits_len = static_cast<std::size_t>(result.ptr - digits);
    for (std::size_t i = digits_len; i < width && len < capacity; ++i) {
        out[len++] = '0';
    }
    for (std::size_t i = 0; i < digits_len && len < capacity; ++i) {
        out[len++] = digits[i];
    }
}

} // namespace nexigen::tracing::detail
