// nexigen::observe — bounded epoll HTTP/1.1 + SSE server implementation.
#include "nexigen/observe/http_server.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <map>
#include <memory>
#include <netdb.h>
#include <netinet/in.h>
#include <sstream>
#include <string>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#include <vector>

#if defined(NEXIGEN_OBSERVE_HAS_TLS)
#include <openssl/err.h>
#include <openssl/ssl.h>
#endif

#include "nexigen/observe/api_error.hpp"
#include "nexigen/observe/assets.hpp"
#include "nexigen/observe/json_helpers.hpp"
#include "nexigen/observe/observe_envelope.hpp"
#include "nexigen/observe/observe_security.hpp"
#include "nexigen/observe/sse_queue.hpp"
#include "nexigen/observe/sse_event_type.hpp"
#include "observe_http_router.hpp"
#include "observe_http_sse.hpp"
#include "observe_http_transport.hpp"

namespace nexigen::observe {

using namespace detail;

namespace {

std::uint64_t monotonic_ms() noexcept {
    timespec now{};
    static_cast<void>(::clock_gettime(CLOCK_MONOTONIC, &now));
    return static_cast<std::uint64_t>(now.tv_sec) * 1000ULL +
           static_cast<std::uint64_t>(now.tv_nsec) / 1000000ULL;
}

} // namespace

struct ObserveHttpServer::Impl {
    struct Client {
        int fd{-1};
        std::string in{};
        std::string out{};
        bool is_sse{false};
        bool close_after_write{false};
        bool headers_done{false};
        bool tls_handshake{false};
        std::uint64_t sse_cursor{0};
        std::uint64_t observe_seq{0};
        std::uint64_t last_write_ms{0};
        std::uint64_t last_progress_ms{0};
        SseClientQueue queue{};
        std::uint64_t delivered_cursor{0};
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
        SslStream* ssl{nullptr};
#endif
    };

    const ObserveConfig& config;
    LiveModel& model;
    ObserveLog& log;
    HttpRouter router;
    int listen_fd{-1};
    int epoll_fd{-1};
    std::uint16_t bound_port{0};
    std::atomic<bool> stopped{false};
    std::string error_text{};
    std::vector<std::unique_ptr<Client>> clients{};
    std::size_t sse_clients{0};
    std::uint64_t sse_cursor{0};
    std::uint64_t last_tick_ms{0};
    std::uint64_t heartbeat_interval_ms{15000U};
    std::uint64_t last_ring_dropped{0};
    std::uint64_t last_ring_epoch{0};
    std::string last_overview_dump{};
    std::string last_metrics_dump{};
    std::string last_logs_dump{};
    std::map<std::string, std::string> last_phases{};
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
    SslContext* tls_ctx{nullptr};
#endif

    Impl(const ObserveConfig& c, LiveModel& m, ObserveLog& l)
        : config(c), model(m), log(l), router(c, m, l) {}
    ~Impl() { close_all(); }

    void send_sse_event(Client& client, SseEventType type, nlohmann::json payload) {
        detail::send_sse_event(client.queue, client.close_after_write, sse_cursor,
                               client.sse_cursor, client.delivered_cursor, type, std::move(payload),
                               model);
    }

    void broadcast_sse(SseEventType type, nlohmann::json payload) {
        for (const auto& client : clients) {
            if (client->is_sse) {
                send_sse_event(*client, type, payload);
            }
        }
    }

    bool update_dump(const std::string& dump, std::string& last) {
        const bool changed = !last.empty() && dump != last;
        last = dump;
        return changed;
    }

    void emit_phase_changes(const nlohmann::json& overview) {
        const auto apps = overview.find("apps");
        if (apps == overview.end() || !apps->is_array()) {
            return;
        }
        for (const auto& app : *apps) {
            if (!app.is_object() || !app.contains("subject")) {
                continue;
            }
            const std::string subject = app["subject"].get<std::string>();
            const std::string phase = app.contains("application_phase")
                                          ? app["application_phase"].get<std::string>()
                                          : "unknown";
            const auto previous = last_phases.find(subject);
            if (previous != last_phases.end() && previous->second != phase) {
                broadcast_sse(SseEventType::AppPhase,
                              nlohmann::json{{"app", subject}, {"phase", phase}});
            }
            last_phases[subject] = phase;
        }
    }

    void emit_model_events() {
        if (sse_clients == 0U) {
            return;
        }
        const std::uint64_t dropped = model.ring().header().dropped.load(std::memory_order_acquire);
        const std::uint64_t epoch =
            model.ring().header().resync_epoch.load(std::memory_order_acquire);
        if (dropped > last_ring_dropped || epoch > last_ring_epoch) {
            const std::uint64_t delta =
                dropped > last_ring_dropped ? dropped - last_ring_dropped : 0U;
            last_ring_dropped = dropped;
            last_ring_epoch = epoch;
            broadcast_sse(SseEventType::Gap,
                          nlohmann::json{{"reason", "LiveRingOverflow"}, {"dropped", delta}});
        }
        const nlohmann::json overview = model.overview_json();
        if (update_dump(overview.dump(), last_overview_dump)) {
            broadcast_sse(SseEventType::EntityDelta, nlohmann::json{{"overview", overview}});
        }
        const nlohmann::json metrics = model.metrics_json();
        if (update_dump(metrics.dump(), last_metrics_dump)) {
            broadcast_sse(
                SseEventType::MetricBatch,
                nlohmann::json{{"points", metrics["series"].size()}, {"metrics", metrics}});
        }
        const nlohmann::json logs = model.logs_json(50, "", "");
        if (update_dump(logs.dump(), last_logs_dump)) {
            broadcast_sse(SseEventType::LogBatch, logs);
        }
        emit_phase_changes(overview);
    }

    void emit_observe_logs() {
        if (sse_clients == 0U) {
            return;
        }
        for (const auto& client : clients) {
            if (!client->is_sse) {
                continue;
            }
            const ObserveConsoleBatch batch =
                log.read_after(client->observe_seq, core::LogLevel::Verbose, 64U);
            if (batch.records.empty() && !batch.gap) {
                continue;
            }
            nlohmann::json records = nlohmann::json::array();
            for (const ObserveLogRecord& record : batch.records) {
                records.push_back(record);
            }
            nlohmann::json payload{{"records", records},
                                   {"next_seq", batch.next_seq},
                                   {"dropped", batch.dropped},
                                   {"gap", batch.gap}};
            send_sse_event(*client, SseEventType::ObserveLog, std::move(payload));
            if (batch.gap) {
                send_sse_event(*client, SseEventType::Gap,
                               nlohmann::json{{"reason", "ClientResync"},
                                              {"last_cursor", client->sse_cursor}});
                send_sse_event(*client, SseEventType::ResyncRequired,
                               nlohmann::json{{"last_cursor", client->sse_cursor}});
            }
            client->observe_seq = batch.next_seq;
        }
    }

    void tick_sse() {
        const std::uint64_t now = monotonic_ms();
        emit_model_events();
        emit_observe_logs();
        for (const auto& client : clients) {
            if (!client->is_sse) {
                continue;
            }
            if (heartbeat_due(now, client->last_write_ms, heartbeat_interval_ms,
                              client->out.size())) {
                append_heartbeat(client->out, client->queue);
                client->last_write_ms = now;
            }
            drain_sse_queue(client->queue, client->out, sse_cursor, client->sse_cursor, model);
        }
    }

    void close_client(Client& client) noexcept {
        if (client.fd >= 0) {
            if (client.is_sse && sse_clients > 0U) {
                --sse_clients;
            }
            detach_epoll_fd(epoll_fd, client.fd);
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
            destroy_tls_stream(client.ssl);
#endif
            close_socket_fd(client.fd);
        }
    }

    void close_all() noexcept {
        for (const auto& client : clients) {
            close_client(*client);
        }
        clients.clear();
        sse_clients = 0U;
        if (listen_fd >= 0) {
            detach_epoll_fd(epoll_fd, listen_fd);
            close_socket_fd(listen_fd);
        }
        close_socket_fd(epoll_fd);
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
        destroy_tls_context(tls_ctx);
#endif
    }

    ssize_t socket_read(Client& client, char* buffer, std::size_t capacity) noexcept {
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
        return detail::socket_read(client.fd, client.ssl, client.tls_handshake, buffer, capacity);
#else
        return detail::socket_read(client.fd, nullptr, client.tls_handshake, buffer, capacity);
#endif
    }

    ssize_t socket_write(Client& client, const char* data, std::size_t size) noexcept {
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
        return detail::socket_write(client.fd, client.ssl, client.tls_handshake, data, size);
#else
        return detail::socket_write(client.fd, nullptr, client.tls_handshake, data, size);
#endif
    }

    bool tls_accept(Client& client) noexcept {
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
        return detail::tls_accept(client.ssl, client.tls_handshake);
#else
        static_cast<void>(client);
        return true;
#endif
    }

    bool attach_tls_stream(Client& client, int fd) noexcept {
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
        if (!create_client_tls_stream(tls_ctx, fd, client.ssl)) {
            return false;
        }
        if (tls_ctx != nullptr) {
            client.tls_handshake = true;
        }
        return true;
#else
        static_cast<void>(client);
        static_cast<void>(fd);
        return true;
#endif
    }

    void flush_client(Client& client) noexcept {
        if (client.fd < 0) {
            return;
        }
        if (client.tls_handshake && !tls_accept(client)) {
            close_client(client);
            return;
        }
        if (client.tls_handshake) {
            return;
        }
        while (!client.out.empty()) {
            const ssize_t sent = socket_write(client, client.out.data(), client.out.size());
            if (sent > 0) {
                client.out.erase(0U, static_cast<std::size_t>(sent));
                client.last_progress_ms = monotonic_ms();
                continue;
            }
            if (sent == 0) {
                return;
            }
            if (sent == -3) {
                return;
            }
            close_client(client);
            return;
        }
        if (client.close_after_write) {
            if (client.is_sse) {
                static_cast<void>(::epoll_ctl(epoll_fd, EPOLL_CTL_DEL, client.fd, nullptr));
            }
            close_client(client);
        }
    }

    void append_response(Client& client, const DispatchResult& response, bool keep_alive) {
        client.out.append(format_response(response, keep_alive));
    }

    bool handle_sse_upgrade(Client& client, const HeaderList& headers) {
        if (sse_clients >= kMaxSseClients) {
            DispatchResult refusal = error_response(503, "sse_limit", "SSE client limit reached");
            append_response(client, refusal, false);
            client.close_after_write = true;
            return false;
        }
        DispatchResult response{};
        response.sse = true;
        response.status = 200;
        response.headers.emplace_back("Content-Type", "text/event-stream");
        response.headers.emplace_back("Cache-Control", "no-store");
        add_security_headers(response.headers, false);
        append_response(client, response, true);
        client.is_sse = true;
        ++sse_clients;
        client.last_write_ms = monotonic_ms();
        client.last_progress_ms = client.last_write_ms;
        std::uint64_t cursor = sse_cursor;
        std::uint64_t observe_seq = 0U;
        static_cast<void>(make_sse_initial(headers, sse_cursor, cursor, observe_seq));
        client.delivered_cursor = cursor;
        client.observe_seq = observe_seq;
        send_sse_event(client, SseEventType::Event,
                       nlohmann::json{{"snapshot", model.overview_json()}});
        if (cursor != sse_cursor) {
            send_sse_event(client, SseEventType::ResyncRequired,
                           nlohmann::json{{"last_cursor", cursor}});
        }
        drain_sse_queue(client.queue, client.out, sse_cursor, client.sse_cursor, model);
        return true;
    }

    void reject_request(Client& client, const char* message) {
        DispatchResult error = error_response(400, "bad_request", message);
        append_response(client, error, false);
        client.close_after_write = true;
        flush_client(client);
    }

    bool process_request_block(Client& client) {
        const std::size_t end = client.in.find("\r\n\r\n");
        if (end == std::string::npos) {
            if (client.in.size() > kMaxHeaders) {
                reject_request(client, "request headers too large");
            }
            return false;
        }
        if (end > kMaxHeaders) {
            reject_request(client, "request headers too large");
            return false;
        }
        const std::string block = client.in.substr(0U, end);
        client.in.erase(0U, end + 4U);
        std::string method;
        std::string target;
        std::string version;
        HeaderList headers;
        if (!parse_request_head(block, method, target, version, headers)) {
            reject_request(client, "malformed request");
            return false;
        }
        if (version != "HTTP/1.1" && version != "HTTP/1.0") {
            reject_request(client, "unsupported HTTP version");
            return false;
        }
        const bool keep_alive = compute_keep_alive(version, headers);
        const DispatchResult response = router.dispatch(method, target, headers, true);
        if (response.sse) {
            if (!handle_sse_upgrade(client, headers)) {
                return false;
            }
            flush_client(client);
            return false;
        }
        append_response(client, response, keep_alive);
        if (!keep_alive || response.close) {
            client.close_after_write = true;
        }
        flush_client(client);
        return client.fd >= 0 && !client.close_after_write;
    }

    void read_client_input(Client& client) {
        char buffer[4096];
        const ssize_t got = socket_read(client, buffer, sizeof(buffer));
        if (got == -1) {
            close_client(client);
            return;
        }
        if (got <= 0) {
            return;
        }
        client.in.append(buffer, static_cast<std::size_t>(got));
        if (client.in.size() > kMaxHeaders + kMaxRequestLine + 4096U) {
            reject_request(client, "request too large");
        }
    }

    void handle_client_data(Client& client) {
        read_client_input(client);
        while (client.fd >= 0 && !client.is_sse && !client.close_after_write) {
            if (!process_request_block(client)) {
                break;
            }
        }
    }

    void accept_clients() noexcept {
        for (;;) {
            const int fd = accept_client_socket(listen_fd);
            if (fd < 0) {
                return;
            }
            if (clients.size() >= kMaxHttpClients) {
                const std::string body =
                    R"({"status":503,"code":"client_limit","message":"client limit reached"})";
                const std::string raw = "HTTP/1.1 503 Service Unavailable\r\nContent-Type: "
                                        "application/json\r\nContent-Length: " +
                                        std::to_string(body.size()) +
                                        "\r\nConnection: close\r\n\r\n" + body;
                static_cast<void>(::send(fd, raw.data(), raw.size(), MSG_NOSIGNAL));
                ::close(fd);
                continue;
            }
            auto client = std::make_unique<Client>();
            client->fd = fd;
            client->last_write_ms = monotonic_ms();
            client->last_progress_ms = client->last_write_ms;
            if (!attach_tls_stream(*client, fd)) {
                ::close(fd);
                continue;
            }
            if (!add_epoll_client(epoll_fd, fd)) {
                close_client(*client);
                continue;
            }
            clients.push_back(std::move(client));
        }
    }

    void remove_closed_clients() {
        for (auto it = clients.begin(); it != clients.end();) {
            if ((*it)->fd < 0) {
                it = clients.erase(it);
            } else {
                ++it;
            }
        }
    }

    Client* find_client(int fd) noexcept {
        for (const auto& client : clients) {
            if (client->fd == fd) {
                return client.get();
            }
        }
        return nullptr;
    }

    void handle_client_event(Client& client, std::uint32_t events) {
        if ((events & (EPOLLERR | EPOLLHUP)) != 0) {
            close_client(client);
            return;
        }
        if ((events & EPOLLOUT) != 0) {
            flush_client(client);
        }
        if (client.fd >= 0 && (events & EPOLLIN) != 0) {
            handle_client_data(client);
        }
        if (client.fd >= 0) {
            flush_client(client);
        }
    }

    void handle_epoll_events(epoll_event* events, int count) {
        for (int i = 0; i < count; ++i) {
            const int fd = events[i].data.fd;
            if (fd == listen_fd) {
                accept_clients();
                continue;
            }
            Client* found = find_client(fd);
            if (found != nullptr) {
                handle_client_event(*found, events[i].events);
            }
        }
    }

    void periodic_tick() {
        const std::uint64_t now = monotonic_ms();
        if (now - last_tick_ms < 150U) {
            return;
        }
        last_tick_ms = now;
        tick_sse();
        for (const auto& client : clients) {
            flush_client(*client);
        }
        remove_closed_clients();
    }

    void run_loop(std::stop_token stop) noexcept {
        epoll_event events[64];
        while (!stop.stop_requested() && !stopped.load(std::memory_order_acquire)) {
            const int count = ::epoll_wait(epoll_fd, events, 64, 100);
            if (count > 0) {
                handle_epoll_events(events, count);
            }
            periodic_tick();
        }
    }
};

ObserveHttpServer::ObserveHttpServer(const ObserveConfig& config, LiveModel& model, ObserveLog& log)
    : impl_(std::make_unique<Impl>(config, model, log)) {}

ObserveHttpServer::~ObserveHttpServer() = default;

core::Status ObserveHttpServer::bind_listener(std::string& error) {
    if (impl_->listen_fd >= 0) {
        error = "listener already bound";
        return std::unexpected(core::ErrorCode::Conflict);
    }
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
    if (const core::Status tls = prepare_tls_context(impl_->config, impl_->tls_ctx, error); !tls) {
        return tls;
    }
#else
    SslContext* unused_tls_ctx = nullptr;
    if (const core::Status tls = prepare_tls_context(impl_->config, unused_tls_ctx, error); !tls) {
        return tls;
    }
#endif
    const int fd = create_bound_socket(impl_->config, impl_->bound_port, error);
    if (fd < 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    impl_->listen_fd = fd;
    if (!initialize_epoll(fd, impl_->epoll_fd, error)) {
        impl_->close_all();
        return std::unexpected(core::ErrorCode::SystemError);
    }
    impl_->last_tick_ms = monotonic_ms();
    impl_->last_ring_dropped = impl_->model.ring().header().dropped.load(std::memory_order_acquire);
    impl_->last_ring_epoch =
        impl_->model.ring().header().resync_epoch.load(std::memory_order_acquire);
    return {};
}

std::uint16_t ObserveHttpServer::bound_port() const noexcept {
    return impl_->bound_port;
}

void ObserveHttpServer::run(std::stop_token stop) noexcept {
    impl_->run_loop(stop);
}

void ObserveHttpServer::set_heartbeat_interval_ms_for_test(std::uint64_t ms) noexcept {
    impl_->heartbeat_interval_ms = ms;
}

void ObserveHttpServer::request_stop() noexcept {
    impl_->stopped = true;
}

void ObserveHttpServer::close() noexcept {
    impl_->close_all();
}

HttpTestResponse ObserveHttpServer::dispatch_for_test(
    std::string_view method, std::string_view target,
    const std::vector<std::pair<std::string, std::string>>& headers) const {
    return impl_->router.dispatch_for_test(method, target, headers);
}

} // namespace nexigen::observe
