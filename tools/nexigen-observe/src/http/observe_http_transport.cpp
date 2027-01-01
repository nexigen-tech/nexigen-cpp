// nexigen::observe — private HTTP listener, TLS and fd transport helpers.
#include "observe_http_transport.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

#include "nexigen/observe/observe_security.hpp"

namespace nexigen::observe::detail {

namespace {

bool try_bind_entry(const addrinfo* entry, int& out_fd, std::uint16_t& bound_port,
                    std::string& error) {
    const int fd = ::socket(entry->ai_family, entry->ai_socktype | SOCK_NONBLOCK | SOCK_CLOEXEC,
                            entry->ai_protocol);
    if (fd < 0) {
        return false;
    }
    int yes = 1;
    static_cast<void>(::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)));
    if (::bind(fd, entry->ai_addr, entry->ai_addrlen) != 0) {
        error = "bind failed: " + std::string(std::strerror(errno));
        ::close(fd);
        return false;
    }
    if (::listen(fd, 64) != 0) {
        error = "listen failed";
        ::close(fd);
        return false;
    }
    sockaddr_storage actual{};
    socklen_t actual_length = sizeof(actual);
    if (::getsockname(fd, reinterpret_cast<sockaddr*>(&actual), &actual_length) == 0) {
        if (actual.ss_family == AF_INET) {
            bound_port = ntohs(reinterpret_cast<const sockaddr_in*>(&actual)->sin_port);
        } else if (actual.ss_family == AF_INET6) {
            bound_port = ntohs(reinterpret_cast<const sockaddr_in6*>(&actual)->sin6_port);
        }
    }
    out_fd = fd;
    return true;
}

} // namespace

int create_bound_socket(const ObserveConfig& config, std::uint16_t& bound_port,
                        std::string& error) {
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;
    addrinfo* results = nullptr;
    const std::string port = std::to_string(config.listen_port);
    if (::getaddrinfo(config.listen_host.c_str(), port.c_str(), &hints, &results) != 0 ||
        results == nullptr) {
        error = "cannot resolve listen address";
        return -1;
    }
    int fd = -1;
    error = "bind failed";
    for (addrinfo* entry = results; entry != nullptr && fd < 0; entry = entry->ai_next) {
        static_cast<void>(try_bind_entry(entry, fd, bound_port, error));
    }
    ::freeaddrinfo(results);
    return fd;
}

bool initialize_epoll(int listen_fd, int& epoll_fd, std::string& error) {
    epoll_fd = ::epoll_create1(EPOLL_CLOEXEC);
    if (epoll_fd < 0) {
        error = "epoll_create1 failed";
        return false;
    }
    epoll_event event{};
    event.events = EPOLLIN;
    event.data.fd = listen_fd;
    if (::epoll_ctl(epoll_fd, EPOLL_CTL_ADD, listen_fd, &event) != 0) {
        error = "epoll_ctl failed";
        return false;
    }
    return true;
}

core::Status prepare_tls_context(const ObserveConfig& config, SslContext*& tls_ctx,
                                 std::string& error) {
    if (const core::Status tls = validate_tls_pair(config.tls_cert, config.tls_key, error); !tls) {
        return tls;
    }
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
    if (!config.tls_cert.empty()) {
        tls_ctx = SSL_CTX_new(TLS_server_method());
        const bool valid =
            tls_ctx != nullptr &&
            SSL_CTX_use_certificate_chain_file(tls_ctx, config.tls_cert.c_str()) == 1 &&
            SSL_CTX_use_PrivateKey_file(tls_ctx, config.tls_key.c_str(), SSL_FILETYPE_PEM) == 1 &&
            SSL_CTX_check_private_key(tls_ctx) == 1;
        if (!valid) {
            error = "invalid or mismatched TLS certificate/key files";
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
    }
#else
    static_cast<void>(tls_ctx);
#endif
    return {};
}

int accept_client_socket(int listen_fd) noexcept {
    for (;;) {
        sockaddr_storage address{};
        socklen_t length = sizeof(address);
        const int fd = ::accept4(listen_fd, reinterpret_cast<sockaddr*>(&address), &length,
                                 SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) {
            if (errno == EAGAIN) {
                return -1;
            }
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        return fd;
    }
}

bool add_epoll_client(int epoll_fd, int fd) noexcept {
    epoll_event event{};
    event.events = EPOLLIN | EPOLLOUT;
    event.data.fd = fd;
    return ::epoll_ctl(epoll_fd, EPOLL_CTL_ADD, fd, &event) == 0;
}

void detach_epoll_fd(int epoll_fd, int fd) noexcept {
    if (epoll_fd >= 0) {
        static_cast<void>(::epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, nullptr));
    }
}

ssize_t socket_read(int fd, SslStream* ssl, bool tls_handshake, char* buffer,
                    std::size_t capacity) noexcept {
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
    if (ssl != nullptr) {
        if (tls_handshake) {
            return -2;
        }
        const int got = SSL_read(ssl, buffer, static_cast<int>(capacity));
        if (got > 0) {
            return got;
        }
        const int error = SSL_get_error(ssl, got);
        return (error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE) ? -3 : -1;
    }
#else
    static_cast<void>(ssl);
    static_cast<void>(tls_handshake);
#endif
    const ssize_t got = ::read(fd, buffer, capacity);
    if (got < 0 && (errno == EAGAIN || errno == EINTR)) {
        return 0;
    }
    return got;
}

ssize_t socket_write(int fd, SslStream* ssl, bool tls_handshake, const char* data,
                     std::size_t size) noexcept {
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
    if (ssl != nullptr) {
        if (tls_handshake) {
            return -2;
        }
        const int sent = SSL_write(ssl, data, static_cast<int>(size));
        if (sent > 0) {
            return sent;
        }
        const int error = SSL_get_error(ssl, sent);
        return (error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE) ? -3 : -1;
    }
#else
    static_cast<void>(ssl);
    static_cast<void>(tls_handshake);
#endif
    const ssize_t sent = ::send(fd, data, size, MSG_NOSIGNAL);
    if (sent < 0 && (errno == EAGAIN || errno == EINTR)) {
        return 0;
    }
    return sent;
}

bool tls_accept(SslStream* ssl, bool& tls_handshake) noexcept {
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
    if (ssl == nullptr) {
        return true;
    }
    const int result = SSL_accept(ssl);
    if (result == 1) {
        tls_handshake = false;
        return true;
    }
    const int error = SSL_get_error(ssl, result);
    return error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE;
#else
    static_cast<void>(ssl);
    static_cast<void>(tls_handshake);
    return true;
#endif
}

bool create_client_tls_stream(SslContext* tls_ctx, int fd, SslStream*& ssl) noexcept {
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
    if (tls_ctx == nullptr) {
        return true;
    }
    ssl = SSL_new(tls_ctx);
    if (ssl == nullptr) {
        return false;
    }
    SSL_set_fd(ssl, fd);
    return true;
#else
    static_cast<void>(tls_ctx);
    static_cast<void>(fd);
    static_cast<void>(ssl);
    return true;
#endif
}

void close_socket_fd(int& fd) noexcept {
    if (fd >= 0) {
        ::close(fd);
        fd = -1;
    }
}

void destroy_tls_stream(SslStream*& ssl) noexcept {
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
    if (ssl != nullptr) {
        SSL_shutdown(ssl);
        SSL_free(ssl);
        ssl = nullptr;
    }
#else
    static_cast<void>(ssl);
#endif
}

void destroy_tls_context(SslContext*& tls_ctx) noexcept {
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
    if (tls_ctx != nullptr) {
        SSL_CTX_free(tls_ctx);
        tls_ctx = nullptr;
    }
#else
    static_cast<void>(tls_ctx);
#endif
}

} // namespace nexigen::observe::detail
