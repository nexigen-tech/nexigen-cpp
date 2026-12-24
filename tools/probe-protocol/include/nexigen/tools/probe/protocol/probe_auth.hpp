// nexigen::tools::probe::protocol — handshake token comparison and redaction.
#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace nexigen::tools::probe::protocol {

/// @brief Constant-time comparison of two token byte views.
/// @param left First token.
/// @param right Second token.
/// @return `true` only when lengths match and every byte matches.
[[nodiscard]] bool constant_time_token_equal(std::string_view left,
                                             std::string_view right) noexcept;

/// @brief Redact authentication material for diagnostics.
/// @param secret Token value to redact.
/// @return Always `"<redacted>"` with length independent of the secret.
[[nodiscard]] std::string_view redact_probe_secret(std::string_view secret) noexcept;

/// @brief Zeroize a mutable byte span after use.
/// @param data Mutable token storage.
void zeroize_token(std::span<char> data) noexcept;

} // namespace nexigen::tools::probe::protocol
