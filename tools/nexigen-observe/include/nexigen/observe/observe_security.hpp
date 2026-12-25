// nexigen::observe — loopback/auth/TLS security helpers.
#pragma once

#include <string>
#include <string_view>

#include <nexigen/core/result.hpp>

namespace nexigen::observe {

/// @brief Whether `host` names a loopback interface (`localhost`, `::1`, `127.0.0.0/8`).
[[nodiscard]] bool is_loopback_host(std::string_view host) noexcept;
/// @brief Constant-time token comparison (length and byte differences accumulated).
[[nodiscard]] bool constant_time_equal(std::string_view lhs, std::string_view rhs) noexcept;
/// @brief Whether this build includes the OpenSSL 3 TLS adapter.
[[nodiscard]] bool tls_available() noexcept;
/// @brief Validate TLS certificate/key pairing at startup before binding.
[[nodiscard]] core::Status validate_tls_pair(const std::string& cert_path,
                                             const std::string& key_path, std::string& error);

} // namespace nexigen::observe
