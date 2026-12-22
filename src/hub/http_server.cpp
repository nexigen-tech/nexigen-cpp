// nexigen::hub — minimal HTTP/1.1 + SSE server
// (change nexigen-hub; spec hub/http-api).
#include <array>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/core/fault_injection.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/hub/discovery.hpp>
#include <nexigen/hub/http_server.hpp>
#include <nexigen/hub/streaming.hpp>

#include "http_router.hpp"
#include "http_sse_hub.hpp"
#include "http_transport.hpp"

namespace nexigen::hub {

namespace {

[[nodiscard]] inline std::uint64_t monotonic_now_ns() noexcept {
    const auto now = nexigen::chrono::Timestamp::now();
    return now ? now->nanoseconds() : 0U;
}
namespace http_limits = detail::http_limits;

} // namespace

struct HttpServer::Impl {
    struct Client {
        int fd{-1};
        std::string input{};
        std::string output{};
        bool close_after_write{false};
        std::uint64_t sse_session{0};
    };

    Discovery& discovery;
    StreamManager& streaming;
    detail::SseHub sse_hub;
    int listen_fd{-1};
    int epoll_fd{-1};
    int event_fd{-1};
    std::uint16_t port{0};
    std::unordered_map<int, Client> clients{};
    std::uint64_t last_refresh_ns{0};
    DiagnosticSink diagnostic_sink{nullptr};
    void* diagnostic_context{nullptr};

    void set_diagnostic_sink(DiagnosticSink sink, void* context) noexcept {
        diagnostic_sink = sink;
        diagnostic_context = context;
        streaming.set_diagnostic_sink(sink, context);
    }

    void report(std::string_view message) const noexcept {
        if (diagnostic_sink != nullptr) {
            diagnostic_sink(diagnostic_context, message);
        }
    }

    Impl(Discovery& discovery_ref, StreamManager& streaming_ref, DiagnosticSink sink,
         void* context) noexcept
        : discovery(discovery_ref), streaming(streaming_ref),
          sse_hub(discovery_ref, streaming_ref) {
        set_diagnostic_sink(sink, context);
    }

    ~Impl() {
        for (auto& [fd, client] : clients) {
            if (client.sse_session != 0) {
                sse_hub.close(client.sse_session);
            }
            static_cast<void>(::close(fd));
        }
        if (event_fd >= 0) {
            static_cast<void>(::close(event_fd));
        }
        if (listen_fd >= 0) {
            static_cast<void>(::close(listen_fd));
        }
        if (epoll_fd >= 0) {
            static_cast<void>(::close(epoll_fd));
        }
    }

    [[nodiscard]] core::Status initial_sync() noexcept {
        const core::Status synced = streaming.sync(discovery.tree());
        if (!synced) {
            report("event=hub_sync_failed phase=start");
        }
        last_refresh_ns = monotonic_now_ns();
        return {};
    }

    [[nodiscard]] core::Status start(std::string_view listen) noexcept {
        detail::ListenAddress address{};
        if (!detail::parse_listen(listen, address)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        const core::Status bound =
            detail::bind_listen_socket(address.host, address.port, address.ipv6, listen_fd);
        if (!bound) {
            return bound;
        }
        port = detail::capture_bound_port(listen_fd);
        const core::Status created = detail::create_epoll_set(listen_fd, epoll_fd, event_fd);
        if (!created) {
            return created;
        }
        detail::register_poll_sources(epoll_fd, listen_fd, event_fd, discovery.inotify_fd());
        return initial_sync();
    }

    void stop() noexcept {
        if (event_fd >= 0) {
            const std::uint64_t one = 1;
            const ssize_t written = ::write(event_fd, &one, sizeof(one));
            static_cast<void>(written);
        }
    }

    void accept_clients() noexcept {
        detail::accept_clients(listen_fd, epoll_fd, http_limits::max_clients, clients, [](int fd) {
            Client client{};
            client.fd = fd;
            return client;
        });
    }

    void close_client(int fd) noexcept {
        const auto found = clients.find(fd);
        if (found == clients.end()) {
            return;
        }
        if (found->second.sse_session != 0) {
            sse_hub.close(found->second.sse_session);
            static_cast<void>(::send(fd, "0\r\n\r\n", 5, MSG_NOSIGNAL));
        }
        static_cast<void>(::epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, nullptr));
        static_cast<void>(::close(fd));
        clients.erase(found);
    }

    void send_response(Client& client, const detail::HttpResponse& response) noexcept {
        detail::append_response(client.output, response);
        if (!response.keep_alive) {
            client.close_after_write = true;
        }
    }

    void handle_route(Client& client, detail::RouteResult&& result) noexcept {
        if (result.kind == detail::RouteKind::Response) {
            send_response(client, result.response);
            return;
        }
        const detail::SseOpenResult opened = sse_hub.open(result.sse, client.output);
        if (opened.status == detail::SseOpenStatus::Opened) {
            client.sse_session = opened.session;
            client.close_after_write = false;
            return;
        }
        send_response(client, detail::json_error_response(404, "Not Found", "unknown stream"));
    }

    void drain_input(int fd, Client& client, bool& peer_closed) noexcept {
        std::array<char, 4096> buffer{};
        for (;;) {
            const ssize_t count = ::recv(fd, buffer.data(), buffer.size(), 0);
            if (count > 0) {
                client.input.append(buffer.data(), static_cast<std::size_t>(count));
                if (client.input.size() > http_limits::max_request_bytes) {
                    send_response(client, detail::json_error_response(400, "Bad Request",
                                                                      "request too large"));
                    break;
                }
                continue;
            }
            if (count == 0) {
                peer_closed = true;
                break;
            }
            if (errno == EINTR) {
                continue;
            }
            break;
        }
    }

    void process_requests(Client& client) noexcept {
        while (client.sse_session == 0 && !client.close_after_write) {
            const detail::RequestFrame frame = detail::inspect_request_frame(client.input);
            if (frame.status == detail::RequestFrameStatus::Incomplete) {
                break;
            }
            if (frame.status != detail::RequestFrameStatus::Ready) {
                const bool line = frame.status == detail::RequestFrameStatus::RequestLineTooLarge;
                send_response(client, detail::json_error_response(400, "Bad Request",
                                                                  line ? "request line too large"
                                                                       : "headers too large"));
                break;
            }
            const std::string request = client.input.substr(0, frame.frame_bytes);
            client.input.erase(0, frame.frame_bytes);
            handle_route(client, detail::route_request(discovery, streaming, request));
            if (client.sse_session != 0) {
                break;
            }
        }
    }

    void read_client(int fd) noexcept {
        const auto found = clients.find(fd);
        if (found == clients.end()) {
            return;
        }
        Client& client = found->second;
        bool peer_closed = false;
        drain_input(fd, client, peer_closed);
        process_requests(client);
        if (peer_closed) {
            client.close_after_write = true;
        }
        static_cast<void>(detail::flush_client_output(client.fd, client.output));
        if (client.close_after_write && client.output.empty()) {
            close_client(fd);
        }
    }

    void write_client(int fd) noexcept {
        const auto found = clients.find(fd);
        if (found == clients.end()) {
            return;
        }
        if (!detail::flush_client_output(found->second.fd, found->second.output)) {
            close_client(fd);
            return;
        }
        if (found->second.close_after_write && found->second.output.empty()) {
            close_client(fd);
        }
    }

    void dispatch_live() noexcept {
        for (auto it = clients.begin(); it != clients.end();) {
            Client& client = it->second;
            if (client.sse_session == 0) {
                ++it;
                continue;
            }
            if (sse_hub.dispatch_live(client.sse_session, client.output) ==
                detail::SseDecision::Close) {
                const int fd = it->first;
                ++it;
                close_client(fd);
                continue;
            }
            ++it;
        }
    }

    void try_rescan() noexcept {
        const core::Status rescanned = discovery.rescan();
        if (!rescanned) {
            report(std::format("event=discovery_rescan_failed code={}",
                               core::to_string(rescanned.error())));
        }
        const core::Status synced = streaming.sync(discovery.tree());
        if (!synced) {
            report(std::format("event=hub_sync_failed code={}", core::to_string(synced.error())));
        }
    }

    void timers() noexcept {
        const std::uint64_t now = monotonic_now_ns();
        if (now - last_refresh_ns >= http_limits::refresh_interval_ns) {
            last_refresh_ns = now;
            try_rescan();
        }
        if (discovery.dirty()) {
            discovery.clear_dirty();
            try_rescan();
        }
        for (auto& [fd, client] : clients) {
            static_cast<void>(fd);
            if (client.sse_session != 0) {
                sse_hub.heartbeat(client.sse_session, now, client.output);
            }
        }
    }

    [[nodiscard]] bool dispatch_event(const epoll_event& event) noexcept {
        const int fd = event.data.fd;
        if (fd == listen_fd) {
            accept_clients();
            return false;
        }
        if (fd == event_fd) {
            std::uint64_t value = 0;
            const ssize_t read_count = ::read(event_fd, &value, sizeof(value));
            static_cast<void>(read_count);
            return true;
        }
        if (fd == discovery.inotify_fd()) {
            discovery.handle_inotify();
            return false;
        }
        const std::uint32_t events_mask = event.events;
        // EPOLLIN and EPOLLOUT may arrive together; handle them independently
        // so a readable client also drains its pending output this tick. The
        // handlers no-op when the client was already removed, so the error
        // check is safe to run last.
        if ((events_mask & EPOLLIN) != 0U) {
            read_client(fd);
        }
        if ((events_mask & EPOLLOUT) != 0U) {
            write_client(fd);
        }
        if ((events_mask & (EPOLLERR | EPOLLHUP | EPOLLRDHUP)) != 0U) {
            close_client(fd);
        }
        return false;
    }

    void drain_client_outputs() noexcept {
        for (auto& [fd, client] : clients) {
            static_cast<void>(fd);
            if (!detail::flush_client_output(client.fd, client.output)) {
                close_client(fd);
                break;
            }
            if (client.close_after_write && client.output.empty()) {
                close_client(fd);
                break;
            }
            detail::update_interest(epoll_fd, client.fd, !client.output.empty());
        }
    }

    void run(std::atomic<bool>* stop_flag) noexcept {
        std::array<epoll_event, 64> events{};
        bool running = true;
        while (running && (stop_flag == nullptr || !*stop_flag)) {
            const int count = detail::wait_epoll_events(epoll_fd, events.data(),
                                                        static_cast<int>(events.size()), 500);
            if (count < 0) {
                if (errno == EINTR) {
                    continue;
                }
                break;
            }
            for (int index = 0; index < count; ++index) {
                if (dispatch_event(events[static_cast<std::size_t>(index)])) {
                    running = false;
                    break;
                }
            }
            if (!running) {
                break;
            }
            timers();
            streaming.poll();
            dispatch_live();
            drain_client_outputs();
        }
    }
};
HttpServer::HttpServer(Discovery& discovery, StreamManager& streaming, DiagnosticSink sink,
                       void* context)
    : impl_(std::make_unique<Impl>(discovery, streaming, sink, context)) {}
HttpServer::~HttpServer() = default;
void HttpServer::set_diagnostic_sink(DiagnosticSink sink, void* context) noexcept {
    impl_->set_diagnostic_sink(sink, context);
}
core::Status HttpServer::start(std::string_view listen) noexcept {
    return impl_->start(listen);
}
void HttpServer::run(std::atomic<bool>* stop_flag) noexcept {
    impl_->run(stop_flag);
}
void HttpServer::stop() noexcept {
    impl_->stop();
}
std::uint16_t HttpServer::port() const noexcept {
    return impl_->port;
}
std::string HttpServer::to_string() const {
    return std::format("HttpServer(port={}, clients={})", impl_->port, impl_->clients.size());
}
} // namespace nexigen::hub
