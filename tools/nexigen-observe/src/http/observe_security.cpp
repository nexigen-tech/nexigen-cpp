// nexigen::observe — loopback/auth/TLS security helpers implementation.
#include "nexigen/observe/observe_security.hpp"

#include <cstddef>
#include <string>

#if defined(NEXIGEN_OBSERVE_HAS_TLS)
#include <openssl/err.h>
#include <openssl/ssl.h>
#endif

namespace nexigen::observe {

bool is_loopback_host(std::string_view host) noexcept {
    if (host == "localhost" || host == "::1") {
        return true;
    }
    return host.starts_with("127.");
}

bool constant_time_equal(std::string_view lhs, std::string_view rhs) noexcept {
    const std::size_t max_size = lhs.size() > rhs.size() ? lhs.size() : rhs.size();
    volatile unsigned char diff = static_cast<unsigned char>(lhs.size() != rhs.size() ? 1U : 0U);
    for (std::size_t i = 0; i < max_size; ++i) {
        const unsigned char a = i < lhs.size() ? static_cast<unsigned char>(lhs[i]) : 0U;
        const unsigned char b = i < rhs.size() ? static_cast<unsigned char>(rhs[i]) : 0U;
        diff = static_cast<unsigned char>(diff | (a ^ b));
    }
    return diff == 0U;
}

bool tls_available() noexcept {
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
    return true;
#else
    return false;
#endif
}

core::Status validate_tls_pair(const std::string& cert_path, const std::string& key_path,
                               std::string& error) {
    if (cert_path.empty() && key_path.empty()) {
        return {};
    }
    if (cert_path.empty() || key_path.empty()) {
        error = "tls cert and key must be configured together";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
#if !defined(NEXIGEN_OBSERVE_HAS_TLS)
    error = "TLS requested but OpenSSL 3 support is unavailable in this build";
    static_cast<void>(cert_path);
    static_cast<void>(key_path);
    return std::unexpected(core::ErrorCode::UnsupportedFormat);
#else
    SSL_CTX* context = SSL_CTX_new(TLS_server_method());
    if (context == nullptr) {
        error = "cannot initialize TLS context";
        return std::unexpected(core::ErrorCode::SystemError);
    }
    const bool cert_ok = SSL_CTX_use_certificate_chain_file(context, cert_path.c_str()) == 1;
    const bool key_ok =
        cert_ok && SSL_CTX_use_PrivateKey_file(context, key_path.c_str(), SSL_FILETYPE_PEM) == 1;
    const bool match_ok = key_ok && SSL_CTX_check_private_key(context) == 1;
    SSL_CTX_free(context);
    if (!match_ok) {
        error = "invalid or mismatched TLS certificate/key files";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
#endif
}

} // namespace nexigen::observe
