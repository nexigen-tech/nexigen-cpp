// nexigen::core::integrity — verified file load (change add-integrity-primitives).
//
// Reads a file once, hashes exactly the bytes it returns, and refuses to return
// them when the expected digest differs, so a file swap between "hash" and
// "read" cannot bypass the check.
#pragma once
#include <cstddef>
#include <cstdint>

#include <string>
#include <string_view>

#include <nexigen/core/integrity/sha256.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/settings_io.hpp>

// nexigen::core::integrity — constant-time digest comparison (change
// add-integrity-primitives).
//
// Traverses the full length regardless of where the first difference sits. The
// helper is not advertised as a security boundary; it exists so callers do not
// write an early-exit memcmp by accident.

namespace nexigen::core::integrity {

/// @brief Compare two hex digests without an early exit.
///
/// @param left First digest.
/// @param right Second digest.
/// @return `true` when the lengths are equal and every character matches,
///         comparing case-insensitively for hexadecimal letters.
/// @note Spec `core/integrity`, requirement "Constant-time digest comparison".
[[nodiscard]] inline bool digests_equal(std::string_view left, std::string_view right) noexcept {
    if (left.size() != right.size()) {
        return false;
    }
    const auto fold_hex = [](unsigned char value) constexpr noexcept {
        return (value >= 'A' && value <= 'F') ? static_cast<unsigned char>(value + 32U) : value;
    };
    unsigned char difference = 0;
    for (std::size_t i = 0; i < left.size(); ++i) {
        difference |= static_cast<unsigned char>(fold_hex(static_cast<unsigned char>(left[i])) ^
                                                 fold_hex(static_cast<unsigned char>(right[i])));
    }
    return difference == 0;
}

} // namespace nexigen::core::integrity

namespace nexigen::core::integrity {

/// @brief Read a file and verify it against an expected SHA-256.
///
/// @param path File to read.
/// @param expected_sha256_hex Expected lowercase or uppercase hex digest.
/// @return The exact bytes that were hashed, or `SecurityError` on a digest
///         mismatch, `InvalidArgument` when the file is absent, and
///         `SystemError` when it cannot be read.
/// @note Spec `core/integrity`, requirement "Verified file load": the returned
///       buffer is the one that was hashed, so there is no second read.
[[nodiscard]] inline Result<std::string>
read_verified(std::string_view path, std::string_view expected_sha256_hex) noexcept {
    std::string text;
    const settings_io::FileRead read = settings_io::read_text_file(path, text);
    if (read != settings_io::FileRead::Ok) {
        return std::unexpected(read == settings_io::FileRead::Absent ? ErrorCode::InvalidArgument
                                                                     : ErrorCode::SystemError);
    }
    if (!digests_equal(sha256_hex(text), expected_sha256_hex)) {
        return std::unexpected(ErrorCode::SecurityError);
    }
    return text;
}

} // namespace nexigen::core::integrity
