// nexigen::hub — listen-address parsing and low-level socket/epoll helpers
// extracted from HttpServer (quality-tail-cleanup; P3-30;
// hub-http-server-decompose).
#pragma once

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <nexigen/core/result.hpp>

namespace nexigen::hub::detail {

/// @brief Parsed `--listen` target.
struct ListenAddress {
    std::string host{};
    std::uint16_t port{0};
    bool ipv6{false};
};

/// @brief Parse `host:port`, `[ipv6]:port`, or a bare `addr:port` form.
[[nodiscard]] bool parse_listen(std::string_view listen, ListenAddress& out) noexcept;

/// @brief Bind and listen a non-blocking TCP socket for the parsed target.
[[nodiscard]] core::Status bind_listen_socket(std::string_view host, std::uint16_t requested_port,
                                              bool ipv6, int& listen_fd) noexcept;

/// @brief Read back the locally bound port (kernel-chosen when requested as 0).
[[nodiscard]] std::uint16_t capture_bound_port(int listen_fd) noexcept;

/// @brief Create the epoll and eventfd descriptors; closes `listen_fd` on failure.
[[nodiscard]] core::Status create_epoll_set(int& listen_fd, int& epoll_fd, int& event_fd) noexcept;

/// @brief Register the listening socket, eventfd and optional inotify source.
void register_poll_sources(int epoll_fd, int listen_fd, int event_fd, int inotify_fd) noexcept;

/// @brief Update a client's epoll interest (read/error plus optional write).
void update_interest(int epoll_fd, int fd, bool has_output) noexcept;

/// @brief Flush buffered client output; false means the peer failed.
[[nodiscard]] bool flush_client_output(int fd, std::string& output) noexcept;

/// @brief Accept all pending clients, enforcing `max_clients`, adding a client record
/// from `make_client(fd)` and registering the fd for read/error events.
template <class Map, class MakeClient>
void accept_clients(int listen_fd, int epoll_fd, std::size_t max_clients, Map& clients,
                    MakeClient&& make_client) noexcept {
    for (;;) {
        const int fd = ::accept4(listen_fd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (clients.size() >= max_clients) {
            static_cast<void>(::close(fd));
            continue;
        }
        clients.emplace(fd, make_client(fd));
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
        epoll_event event{};
        event.events = EPOLLIN | EPOLLRDHUP;
        event.data.fd = fd;
        static_cast<void>(::epoll_ctl(epoll_fd, EPOLL_CTL_ADD, fd, &event));
#pragma GCC diagnostic pop
    }
}

/// @brief Wait for epoll events with the caller's timeout.
[[nodiscard]] int wait_epoll_events(int epoll_fd, epoll_event* events, int max_events,
                                    int timeout_ms) noexcept;

} // namespace nexigen::hub::detail
