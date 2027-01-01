// nexigen::observe — private HTTP listener, TLS and fd transport helpers.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <sys/types.h>

#include <nexigen/core/result.hpp>
#include <nexigen/observe/observe_config.hpp>

#if defined(NEXIGEN_OBSERVE_HAS_TLS)
#include <openssl/ssl.h>
#endif

namespace nexigen::observe::detail {

#if defined(NEXIGEN_OBSERVE_HAS_TLS)
using SslStream = SSL;
using SslContext = SSL_CTX;
#else
struct SslStream;
struct SslContext;
#endif

int create_bound_socket(const ObserveConfig& config, std::uint16_t& bound_port, std::string& error);
bool initialize_epoll(int listen_fd, int& epoll_fd, std::string& error);
core::Status prepare_tls_context(const ObserveConfig& config, SslContext*& tls_ctx,
                                 std::string& error);
int accept_client_socket(int listen_fd) noexcept;
bool add_epoll_client(int epoll_fd, int fd) noexcept;
void detach_epoll_fd(int epoll_fd, int fd) noexcept;
ssize_t socket_read(int fd, SslStream* ssl, bool tls_handshake, char* buffer,
                    std::size_t capacity) noexcept;
ssize_t socket_write(int fd, SslStream* ssl, bool tls_handshake, const char* data,
                     std::size_t size) noexcept;
bool tls_accept(SslStream* ssl, bool& tls_handshake) noexcept;
bool create_client_tls_stream(SslContext* tls_ctx, int fd, SslStream*& ssl) noexcept;
void close_socket_fd(int& fd) noexcept;
void destroy_tls_stream(SslStream*& ssl) noexcept;
void destroy_tls_context(SslContext*& tls_ctx) noexcept;

} // namespace nexigen::observe::detail
