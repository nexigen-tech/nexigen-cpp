// nexigen::hub — listen-address parsing and low-level socket/epoll helpers
// (quality-tail-cleanup; P3-30; hub-http-server-decompose).
#include "http_transport.hpp"

#include <cstring>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <nexigen/core/fault_injection.hpp>

namespace nexigen::hub::detail {

namespace {

[[nodiscard]] bool parse_port(std::string_view listen, std::size_t begin,
                              std::uint16_t& out_port) noexcept {
    if (begin >= listen.size()) {
        return false;
    }
    std::uint64_t port_value = 0;
    for (std::size_t index = begin; index < listen.size(); ++index) {
        const char c = listen[index];
        if (c < '0' || c > '9') {
            return false;
        }
        port_value = port_value * std::uint64_t{10} + static_cast<std::uint64_t>(c - '0');
        if (port_value > 65535ULL) {
            return false;
        }
    }
    out_port = static_cast<std::uint16_t>(port_value);
    return true;
}

} // namespace

bool parse_listen(std::string_view listen, ListenAddress& out) noexcept {
    out = ListenAddress{};
    if (listen.empty()) {
        return false;
    }
    if (listen.front() == '[') {
        const std::size_t closing = listen.find(']');
        if (closing == std::string_view::npos || closing + 2 >= listen.size() ||
            listen[closing + 1] != ':') {
            return false;
        }
        out.host = std::string(listen.substr(1, closing - 1));
        out.ipv6 = true;
        return parse_port(listen, closing + 2, out.port);
    }
    const std::size_t colon = listen.find(':');
    if (colon == std::string_view::npos || colon == 0 ||
        listen.find(':', colon + 1) != std::string_view::npos) {
        return false;
    }
    out.host = std::string(listen.substr(0, colon));
    if (out.host == "localhost") {
        out.host = "127.0.0.1";
    }
    out.ipv6 = out.host.find(':') != std::string_view::npos;
    return parse_port(listen, colon + 1, out.port);
}

core::Status open_bound_socket(int family, const sockaddr* address, socklen_t length, int v6_only,
                               int& listen_fd) noexcept {
    if (core::fault_injection::fault(core::fault_injection::FaultPoint::Hub_socket)) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    listen_fd = ::socket(family, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (listen_fd < 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    int enabled = 1;
    if (v6_only >= 0) {
        static_cast<void>(
            ::setsockopt(listen_fd, IPPROTO_IPV6, IPV6_V6ONLY, &v6_only, sizeof(v6_only)));
    }
    static_cast<void>(::setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled)));
    if (core::fault_injection::fault(core::fault_injection::FaultPoint::Hub_bind) ||
        ::bind(listen_fd, address, length) != 0 || ::listen(listen_fd, 128) != 0) {
        static_cast<void>(::close(listen_fd));
        listen_fd = -1;
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

core::Status bind_listen_socket(std::string_view host, std::uint16_t requested_port, bool ipv6,
                                int& listen_fd) noexcept {
    if (ipv6) {
        const bool dual_stack = host == "::";
        const int v6_only = dual_stack ? 0 : 1;
        sockaddr_in6 address{};
        if (::inet_pton(AF_INET6, std::string(host).c_str(), &address.sin6_addr) != 1) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        address.sin6_family = AF_INET6;
        address.sin6_port = htons(requested_port);
        return open_bound_socket(AF_INET6, reinterpret_cast<const sockaddr*>(&address),
                                 sizeof(address), v6_only, listen_fd);
    }
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(requested_port);
    if (::inet_pton(AF_INET, std::string(host).c_str(), &address.sin_addr) != 1) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return open_bound_socket(AF_INET, reinterpret_cast<const sockaddr*>(&address), sizeof(address),
                             -1, listen_fd);
}

std::uint16_t capture_bound_port(int listen_fd) noexcept {
    sockaddr_storage bound{};
    socklen_t bound_length = sizeof(bound);
    if (::getsockname(listen_fd, reinterpret_cast<sockaddr*>(&bound), &bound_length) != 0) {
        return 0;
    }
    if (bound.ss_family == AF_INET6) {
        return ntohs(reinterpret_cast<sockaddr_in6&>(bound).sin6_port);
    }
    if (bound.ss_family == AF_INET) {
        return ntohs(reinterpret_cast<sockaddr_in&>(bound).sin_port);
    }
    return 0;
}

core::Status create_epoll_set(int& listen_fd, int& epoll_fd, int& event_fd) noexcept {
    epoll_fd = core::fault_injection::fault(core::fault_injection::FaultPoint::Hub_epoll)
                   ? -1
                   : ::epoll_create1(EPOLL_CLOEXEC);
    event_fd = core::fault_injection::fault(core::fault_injection::FaultPoint::Hub_eventfd)
                   ? -1
                   : ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (epoll_fd >= 0 && event_fd >= 0) {
        return {};
    }
    static_cast<void>(::close(listen_fd));
    listen_fd = -1;
    if (epoll_fd >= 0) {
        static_cast<void>(::close(epoll_fd));
        epoll_fd = -1;
    }
    if (event_fd >= 0) {
        static_cast<void>(::close(event_fd));
        event_fd = -1;
    }
    return std::unexpected(core::ErrorCode::SystemError);
}

void register_poll_sources(int epoll_fd, int listen_fd, int event_fd, int inotify_fd) noexcept {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
    epoll_event listen_event{};
    listen_event.events = EPOLLIN;
    listen_event.data.fd = listen_fd;
    static_cast<void>(::epoll_ctl(epoll_fd, EPOLL_CTL_ADD, listen_fd, &listen_event));
    epoll_event event_event{};
    event_event.events = EPOLLIN;
    event_event.data.fd = event_fd;
    static_cast<void>(::epoll_ctl(epoll_fd, EPOLL_CTL_ADD, event_fd, &event_event));
    if (inotify_fd >= 0) {
        epoll_event inotify_event{};
        inotify_event.events = EPOLLIN;
        inotify_event.data.fd = inotify_fd;
        static_cast<void>(::epoll_ctl(epoll_fd, EPOLL_CTL_ADD, inotify_fd, &inotify_event));
    }
#pragma GCC diagnostic pop
}

void update_interest(int epoll_fd, int fd, bool has_output) noexcept {
    if (fd < 0) {
        return;
    }
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
    epoll_event event{};
    event.events = EPOLLIN | EPOLLRDHUP;
    if (has_output) {
        event.events |= EPOLLOUT;
    }
    event.data.fd = fd;
    static_cast<void>(::epoll_ctl(epoll_fd, EPOLL_CTL_MOD, fd, &event));
#pragma GCC diagnostic pop
}

bool flush_client_output(int fd, std::string& output) noexcept {
    while (!output.empty()) {
        const ssize_t sent = ::send(fd, output.data(), output.size(), MSG_NOSIGNAL);
        if (sent > 0) {
            output.erase(0, static_cast<std::size_t>(sent));
            continue;
        }
        if (sent < 0 && (errno == EINTR)) {
            continue;
        }
        if (sent < 0 && errno == EAGAIN) {
            return true;
        }
        return false;
    }
    return true;
}

int wait_epoll_events(int epoll_fd, epoll_event* events, int max_events, int timeout_ms) noexcept {
    return ::epoll_wait(epoll_fd, events, max_events, timeout_ms);
}

} // namespace nexigen::hub::detail
