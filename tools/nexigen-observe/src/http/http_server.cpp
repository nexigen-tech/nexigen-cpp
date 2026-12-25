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

namespace nexigen::observe {

namespace {

constexpr std::size_t kMaxRequestLine = 4096U;
constexpr std::size_t kMaxHeaders = 8192U;
constexpr std::size_t kMaxUrl = 2048U;
constexpr std::size_t kMaxHttpClients = 32U;
constexpr std::size_t kMaxSseClients = 8U;
constexpr std::size_t kMaxOutputBuffer = 65536U;

std::uint64_t monotonic_ms() noexcept {
    timespec now{};
    static_cast<void>(::clock_gettime(CLOCK_MONOTONIC, &now));
    return static_cast<std::uint64_t>(now.tv_sec) * 1000ULL +
           static_cast<std::uint64_t>(now.tv_nsec) / 1000000ULL;
}

std::string lower(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

std::string trim(std::string_view text) {
    std::size_t start = 0U;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start])) != 0) {
        ++start;
    }
    std::size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1U])) != 0) {
        --end;
    }
    return std::string(text.substr(start, end - start));
}

std::string percent_decode(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2U < text.size()) {
            const auto hex = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                return -1;
            };
            const int hi = hex(text[i + 1U]);
            const int lo = hex(text[i + 2U]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2U;
                continue;
            }
        }
        out.push_back(text[i]);
    }
    return out;
}

using HeaderList = std::vector<std::pair<std::string, std::string>>;

std::string header_value(const HeaderList& headers, std::string_view name) {
    const std::string wanted = lower(name);
    for (const auto& [key, value] : headers) {
        if (lower(key) == wanted) {
            return value;
        }
    }
    return {};
}

std::string status_text(int status) {
    switch (status) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 503: return "Service Unavailable";
        default:  return "Error";
    }
}

void add_security_headers(HeaderList& headers, bool csp) {
    headers.emplace_back("X-Content-Type-Options", "nosniff");
    headers.emplace_back("Referrer-Policy", "no-referrer");
    if (csp) {
        headers.emplace_back("Content-Security-Policy",
                             "default-src 'self'; script-src 'self'; style-src 'self'; "
                             "img-src 'self' data:; connect-src 'self'");
    }
}

struct DispatchResult {
    int status{200};
    HeaderList headers{};
    std::string body{};
    bool sse{false};
    bool close{false};
};

DispatchResult error_response(int status, std::string code, std::string message) {
    ApiError error{status, std::move(code), std::move(message)};
    error.bound_message();
    DispatchResult result{};
    result.status = status;
    result.headers.emplace_back("Content-Type", "application/json; charset=utf-8");
    result.headers.emplace_back("Cache-Control", "no-store");
    if (status == 401) {
        result.headers.emplace_back("WWW-Authenticate", "Bearer");
    }
    if (status == 405) {
        result.headers.emplace_back("Allow", "GET");
    }
    add_security_headers(result.headers, false);
    nlohmann::json body;
    to_json(body, error);
    result.body = body.dump();
    result.close = status == 400;
    return result;
}

DispatchResult json_response(int status, nlohmann::json payload, const LiveModel& model) {
    DispatchResult result{};
    result.status = status;
    result.headers.emplace_back("Content-Type", "application/json; charset=utf-8");
    result.headers.emplace_back("Cache-Control", "no-store");
    add_security_headers(result.headers, false);
    result.body =
        make_envelope_json(observe_mono_now_ns(), model.time_base(), std::move(payload)).dump();
    return result;
}

bool parse_u64(std::string_view text, std::uint64_t& out) noexcept {
    if (text.empty() || text.size() > 20U) {
        return false;
    }
    std::uint64_t value = 0U;
    for (const char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
        value = value * 10U + static_cast<std::uint64_t>(c - '0');
    }
    out = value;
    return true;
}

struct QueryParams {
    std::map<std::string, std::string> values{};
};

bool parse_target(std::string_view target, std::string& path, QueryParams& query) {
    if (target.empty() || target.size() > kMaxUrl) {
        return false;
    }
    const std::size_t question = target.find('?');
    path = percent_decode(question == std::string_view::npos ? target : target.substr(0, question));
    if (path.empty() || path.front() != '/') {
        return false;
    }
    if (question == std::string_view::npos) {
        return true;
    }
    const std::string_view raw = target.substr(question + 1U);
    std::size_t position = 0U;
    while (position <= raw.size()) {
        std::size_t amp = raw.find('&', position);
        if (amp == std::string_view::npos) {
            amp = raw.size();
        }
        const std::string_view item = raw.substr(position, amp - position);
        if (!item.empty()) {
            const std::size_t eq = item.find('=');
            const std::string key =
                percent_decode(eq == std::string_view::npos ? item : item.substr(0U, eq));
            const std::string value = percent_decode(
                eq == std::string_view::npos ? std::string_view{} : item.substr(eq + 1U));
            query.values[key] = value;
        }
        if (amp == raw.size()) {
            break;
        }
        position = amp + 1U;
    }
    return true;
}

bool parse_min_level(std::string_view name, core::LogLevel& level) {
    if (name == "verbose") {
        level = core::LogLevel::Verbose;
        return true;
    }
    if (name == "debug") {
        level = core::LogLevel::Debug;
        return true;
    }
    if (name == "info") {
        level = core::LogLevel::Info;
        return true;
    }
    if (name == "warning") {
        level = core::LogLevel::Warning;
        return true;
    }
    if (name == "error") {
        level = core::LogLevel::Error;
        return true;
    }
    if (name == "fatal") {
        level = core::LogLevel::Fatal;
        return true;
    }
    return false;
}

bool static_asset_allowed(std::string_view path) {
    if (path.find("..") != std::string_view::npos) {
        return false;
    }
    return !path.empty();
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
        SSL* ssl{nullptr};
#endif
    };

    const ObserveConfig& config;
    LiveModel& model;
    ObserveLog& log;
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
    SSL_CTX* tls_ctx{nullptr};
#endif

    Impl(const ObserveConfig& c, LiveModel& m, ObserveLog& l) : config(c), model(m), log(l) {}
    ~Impl() { close_all(); }

    bool authorized(const HeaderList& headers) const noexcept {
        if (config.auth_token.empty()) {
            return true;
        }
        const std::string auth = header_value(headers, "Authorization");
        const std::string prefix = "Bearer ";
        if (auth.size() <= prefix.size() || auth.compare(0U, prefix.size(), prefix) != 0) {
            return false;
        }
        return constant_time_equal(std::string_view(auth).substr(prefix.size()), config.auth_token);
    }

    DispatchResult handle_basic_routes(std::string_view path) const {
        DispatchResult none{};
        none.status = 0;
        if (path == "/healthz") {
            const nlohmann::json payload = model.health_json();
            const int status = model.ready() ? 200 : 503;
            return json_response(status, payload, model);
        }
        if (path == "/metrics") {
            return error_response(404, "not_found", "route not found");
        }
        if (path == "/api/v1/overview") {
            return json_response(200, model.overview_json(), model);
        }
        if (path == "/api/v1/host") {
            return json_response(200, model.host_json(), model);
        }
        if (path == "/api/v1/host/interrupts" || path == "/api/v1/host/sensors" ||
            path == "/api/v1/host/inventory") {
            return json_response(200, model.host_json(), model);
        }
        if (path == "/api/v1/scheduling") {
            return json_response(200, model.scheduling_json(), model);
        }
        return none;
    }

    DispatchResult handle_logs_route(const QueryParams& query) const {
        int limit = 200;
        std::uint64_t since_ns = 0U;
        std::uint64_t until_ns = 0U;
        for (const char* key : {"since", "until"}) {
            std::uint64_t parsed = 0U;
            if (query.values.contains(key)) {
                if (!parse_u64(query.values.at(key), parsed)) {
                    return error_response(400, "bad_request", "invalid time bound");
                }
                if (std::string_view(key) == "since")
                    since_ns = parsed;
                else
                    until_ns = parsed;
            }
        }
        if (query.values.contains("limit")) {
            std::uint64_t parsed = 0U;
            if (!parse_u64(query.values.at("limit"), parsed) || parsed == 0U) {
                return error_response(400, "bad_request", "invalid limit");
            }
            limit = static_cast<int>(parsed > 1000U ? 1000U : parsed);
        }
        const std::string level = query.values.contains("level") ? query.values.at("level") : "";
        const std::string source = query.values.contains("source") ? query.values.at("source") : "";
        return json_response(200, model.logs_json(limit, level, source, since_ns, until_ns), model);
    }

    DispatchResult handle_observe_logs_route(const QueryParams& query) const {
        std::uint64_t after_seq = 0U;
        if (query.values.contains("after_seq") &&
            !parse_u64(query.values.at("after_seq"), after_seq)) {
            return error_response(400, "bad_request", "invalid after_seq");
        }
        core::LogLevel min_level = core::LogLevel::Verbose;
        if (query.values.contains("level") &&
            !parse_min_level(query.values.at("level"), min_level)) {
            return error_response(400, "bad_request", "invalid level");
        }
        std::uint64_t limit = 200U;
        if (query.values.contains("limit")) {
            std::uint64_t parsed = 0U;
            if (!parse_u64(query.values.at("limit"), parsed) || parsed == 0U) {
                return error_response(400, "bad_request", "invalid limit");
            }
            limit = parsed > 1000U ? 1000U : parsed;
        }
        return json_response(
            200,
            model.observe_logs_json(log, after_seq, min_level, static_cast<std::uint32_t>(limit)),
            model);
    }

    DispatchResult handle_log_routes(std::string_view path, const QueryParams& query) const {
        if (path == "/api/v1/logs") {
            return handle_logs_route(query);
        }
        if (path == "/api/v1/observe/logs") {
            return handle_observe_logs_route(query);
        }
        DispatchResult none{};
        none.status = 0;
        return none;
    }

    DispatchResult handle_suite_routes(std::string_view path) const {
        DispatchResult none{};
        none.status = 0;
        if (path == "/api/v1/suites") {
            return json_response(200, model.suites_json(), model);
        }
        const std::string prefix = "/api/v1/suites/";
        if (path.rfind(prefix, 0U) != 0U) {
            return none;
        }
        const std::string rest(path.substr(prefix.size()));
        const std::size_t apps_pos = rest.find("/apps/");
        if (apps_pos == std::string::npos) {
            if (rest.empty() || rest.find('/') != std::string::npos) {
                return error_response(404, "not_found", "route not found");
            }
            const nlohmann::json payload = model.suite_json(rest);
            return payload.empty() ? error_response(404, "not_found", "suite not found")
                                   : json_response(200, payload, model);
        }
        const std::string suite = rest.substr(0U, apps_pos);
        const std::string app_rest = rest.substr(apps_pos + 6U);
        const std::size_t slash = app_rest.find('/');
        const std::string app = slash == std::string::npos ? app_rest : app_rest.substr(0U, slash);
        const std::string section = slash == std::string::npos ? "" : app_rest.substr(slash + 1U);
        const nlohmann::json payload = model.app_json(suite, app, section);
        return payload.empty() ? error_response(404, "not_found", "application not found")
                               : json_response(200, payload, model);
    }

    DispatchResult handle_session_routes(std::string_view path) const {
        DispatchResult none{};
        none.status = 0;
        if (path == "/api/v1/sessions") {
            return json_response(200, model.sessions_json(), model);
        }
        const std::string prefix = "/api/v1/sessions/";
        if (path.rfind(prefix, 0U) != 0U) {
            return none;
        }
        const std::string rest(path.substr(prefix.size()));
        const std::size_t slash = rest.find('/');
        const std::string id = slash == std::string::npos ? rest : rest.substr(0U, slash);
        const std::string suffix = slash == std::string::npos ? "" : rest.substr(slash + 1U);
        nlohmann::json payload{};
        if (suffix.empty()) {
            payload = model.session_json(id);
        } else if (suffix == "history") {
            payload = model.session_history_json(id);
        } else {
            return error_response(404, "not_found", "route not found");
        }
        return payload.empty() ? error_response(404, "not_found", "session not found")
                               : json_response(200, payload, model);
    }

    DispatchResult handle_metric_routes(std::string_view path) const {
        DispatchResult none{};
        none.status = 0;
        if (path == "/api/v1/metrics") {
            return json_response(200, model.metrics_json(), model);
        }
        const std::string prefix = "/api/v1/metrics/";
        if (path.rfind(prefix, 0U) != 0U) {
            return none;
        }
        const nlohmann::json payload = model.metric_series_json(path.substr(prefix.size()));
        return payload.empty() ? error_response(404, "not_found", "series not found")
                               : json_response(200, payload, model);
    }

    DispatchResult dispatch(std::string_view method, std::string_view target,
                            const HeaderList& headers, bool allow_sse) const {
        if (method != "GET") {
            return error_response(405, "method_not_allowed", "only GET is supported");
        }
        std::string path;
        QueryParams query;
        if (!parse_target(target, path, query)) {
            return error_response(400, "bad_request", "malformed request target");
        }
        if (!authorized(headers)) {
            return error_response(401, "unauthorized", "bearer token required");
        }
        if (path == "/api/v1/stream" && allow_sse) {
            DispatchResult result{};
            result.sse = true;
            result.status = 200;
            return result;
        }
        const DispatchResult handlers[] = {
            handle_basic_routes(path), handle_log_routes(path, query), handle_suite_routes(path),
            handle_session_routes(path), handle_metric_routes(path)};
        for (const DispatchResult& result : handlers) {
            if (result.status != 0) {
                return result;
            }
        }
        if (path.rfind("/api/v1/", 0U) == 0U) {
            return error_response(404, "not_found", "route not found");
        }
        std::string asset_path = path == "/" ? "index.html" : path.substr(1U);
        if (!static_asset_allowed(asset_path)) {
            return error_response(404, "not_found", "route not found");
        }
        const EmbeddedAsset* asset = find_embedded_asset(asset_path);
        if (asset == nullptr) {
            return error_response(404, "not_found", "asset not found");
        }
        DispatchResult result{};
        result.status = 200;
        result.headers.emplace_back("Content-Type", asset->content_type);
        result.headers.emplace_back("Cache-Control", "public, max-age=300");
        result.headers.emplace_back("ETag", std::string("\"") + asset->sha256 + "\"");
        add_security_headers(result.headers, true);
        result.body.assign(reinterpret_cast<const char*>(asset->data), asset->size);
        return result;
    }

    std::string format_sse(std::uint64_t cursor, SseEventType type,
                           const nlohmann::json& payload) const {
        std::string out = "id: " + std::to_string(cursor) +
                          "\nevent: " + std::string(to_string(type)) + "\ndata: " + payload.dump() +
                          "\n\n";
        return out;
    }

    nlohmann::json event_payload(nlohmann::json payload) const {
        return make_envelope_json(observe_mono_now_ns(), model.time_base(), std::move(payload));
    }

    bool queue_text(Client& client, std::uint32_t kind, std::string text) {
        std::size_t offset = 0U;
        while (offset < text.size()) {
            const std::size_t take = std::min(text.size() - offset, kSseQueuePayloadBytes);
            const auto bytes = std::span<const std::byte>(
                reinterpret_cast<const std::byte*>(text.data() + offset), take);
            if (!client.queue.push(kind, bytes)) {
                client.close_after_write = false;
                return false;
            }
            offset += take;
        }
        return true;
    }

    void send_sse_event(Client& client, SseEventType type, nlohmann::json payload) {
        const std::uint64_t cursor = ++sse_cursor;
        client.sse_cursor = cursor;
        const std::string text = format_sse(cursor, type, event_payload(std::move(payload)));
        if (!queue_text(client, static_cast<std::uint32_t>(type), text)) {
            client.delivered_cursor = cursor;
        }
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

    void append_chunk(Client& client, std::string_view text) {
        if (client.out.size() + text.size() + 64U > kMaxOutputBuffer) {
            client.queue.push(0U, std::span<const std::byte>{});
            return;
        }
        char header[32];
        const int written = std::snprintf(header, sizeof(header), "%zx\r\n", text.size());
        if (written <= 0) {
            return;
        }
        client.out.append(header, static_cast<std::size_t>(written));
        client.out.append(text);
        client.out.append("\r\n");
    }

    void drain_sse_queue(Client& client) {
        if (client.queue.consume_resync()) {
            const std::string resync =
                format_sse(++sse_cursor, SseEventType::ResyncRequired,
                           event_payload(nlohmann::json{{"last_cursor", client.sse_cursor},
                                                        {"reason", "slow_client"}}));
            append_chunk(client, resync);
        }
        SseQueueBatch batch{};
        while (client.queue.peek(batch)) {
            if (client.out.size() + batch.len + 64U > kMaxOutputBuffer) {
                break;
            }
            append_chunk(client,
                         std::string_view(reinterpret_cast<const char*>(batch.payload), batch.len));
            client.queue.advance();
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
            if (now >= client->last_write_ms &&
                now - client->last_write_ms >= heartbeat_interval_ms &&
                client->out.size() < 60000U) {
                append_chunk(*client, ": heartbeat\n\n");
                client->last_write_ms = now;
            }
            drain_sse_queue(*client);
        }
    }

    DispatchResult make_sse_initial(const HeaderList& headers, std::uint64_t& cursor_out,
                                    std::uint64_t& observe_seq_out) const {
        DispatchResult result{};
        result.sse = true;
        std::string last_id = header_value(headers, "Last-Event-ID");
        std::uint64_t provided = 0U;
        if (!last_id.empty() && parse_u64(trim(last_id), provided)) {
            cursor_out = provided <= sse_cursor ? provided : sse_cursor;
        }
        observe_seq_out = 0U;
        return result;
    }

    void close_client(Client& client) noexcept {
        if (client.fd >= 0) {
            if (client.is_sse && sse_clients > 0U) {
                --sse_clients;
            }
            if (epoll_fd >= 0) {
                static_cast<void>(::epoll_ctl(epoll_fd, EPOLL_CTL_DEL, client.fd, nullptr));
            }
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
            if (client.ssl != nullptr) {
                SSL_shutdown(client.ssl);
                SSL_free(client.ssl);
                client.ssl = nullptr;
            }
#endif
            ::close(client.fd);
            client.fd = -1;
        }
    }

    void close_all() noexcept {
        for (const auto& client : clients) {
            close_client(*client);
        }
        clients.clear();
        sse_clients = 0U;
        if (listen_fd >= 0) {
            if (epoll_fd >= 0) {
                static_cast<void>(::epoll_ctl(epoll_fd, EPOLL_CTL_DEL, listen_fd, nullptr));
            }
            ::close(listen_fd);
            listen_fd = -1;
        }
        if (epoll_fd >= 0) {
            ::close(epoll_fd);
            epoll_fd = -1;
        }
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
        if (tls_ctx != nullptr) {
            SSL_CTX_free(tls_ctx);
            tls_ctx = nullptr;
        }
#endif
    }

    ssize_t socket_read(Client& client, char* buffer, std::size_t capacity) noexcept {
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
        if (client.ssl != nullptr) {
            if (client.tls_handshake) {
                return -2;
            }
            const int got = SSL_read(client.ssl, buffer, static_cast<int>(capacity));
            if (got > 0) {
                return got;
            }
            const int error = SSL_get_error(client.ssl, got);
            return (error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE) ? -3 : -1;
        }
#endif
        const ssize_t got = ::read(client.fd, buffer, capacity);
        if (got < 0 && (errno == EAGAIN || errno == EINTR)) {
            return 0;
        }
        return got;
    }

    ssize_t socket_write(Client& client, const char* data, std::size_t size) noexcept {
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
        if (client.ssl != nullptr) {
            if (client.tls_handshake) {
                return -2;
            }
            const int sent = SSL_write(client.ssl, data, static_cast<int>(size));
            if (sent > 0) {
                return sent;
            }
            const int error = SSL_get_error(client.ssl, sent);
            return (error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE) ? -3 : -1;
        }
#endif
        const ssize_t sent = ::send(client.fd, data, size, MSG_NOSIGNAL);
        if (sent < 0 && (errno == EAGAIN || errno == EINTR)) {
            return 0;
        }
        return sent;
    }

    bool tls_accept(Client& client) noexcept {
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
        if (client.ssl == nullptr) {
            return true;
        }
        const int result = SSL_accept(client.ssl);
        if (result == 1) {
            client.tls_handshake = false;
            return true;
        }
        const int error = SSL_get_error(client.ssl, result);
        return error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE;
#else
        static_cast<void>(client);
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
        std::string raw = "HTTP/1.1 " + std::to_string(response.status) + " " +
                          status_text(response.status) + "\r\n";
        for (const auto& [key, value] : response.headers) {
            raw += key + ": " + value + "\r\n";
        }
        if (!response.sse) {
            raw += "Content-Length: " + std::to_string(response.body.size()) + "\r\n";
            raw += keep_alive ? "Connection: keep-alive\r\n" : "Connection: close\r\n";
            raw += "\r\n";
            raw += response.body;
        } else {
            raw += "Connection: keep-alive\r\n";
            raw += "Transfer-Encoding: chunked\r\n";
            raw += "\r\n";
        }
        client.out.append(raw);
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
        static_cast<void>(make_sse_initial(headers, cursor, observe_seq));
        client.delivered_cursor = cursor;
        client.observe_seq = observe_seq;
        send_sse_event(client, SseEventType::Event,
                       nlohmann::json{{"snapshot", model.overview_json()}});
        if (cursor != sse_cursor) {
            send_sse_event(client, SseEventType::ResyncRequired,
                           nlohmann::json{{"last_cursor", cursor}});
        }
        drain_sse_queue(client);
        return true;
    }

    void reject_request(Client& client, const char* message) {
        DispatchResult error = error_response(400, "bad_request", message);
        append_response(client, error, false);
        client.close_after_write = true;
        flush_client(client);
    }

    bool parse_request_head(const std::string& block, std::string& method, std::string& target,
                            std::string& version, HeaderList& headers) const {
        const std::size_t line_end = block.find("\r\n");
        const std::string request_line =
            line_end == std::string::npos ? block : block.substr(0U, line_end);
        if (request_line.size() > kMaxRequestLine) {
            return false;
        }
        std::istringstream line_stream(request_line);
        if (!(line_stream >> method >> target >> version) || target.size() > kMaxUrl) {
            return false;
        }
        if (line_end == std::string::npos) {
            return true;
        }
        std::istringstream header_stream(block.substr(line_end + 2U));
        std::string line;
        while (std::getline(header_stream, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            const std::size_t colon = line.find(':');
            if (colon != std::string::npos) {
                headers.emplace_back(trim(line.substr(0U, colon)), trim(line.substr(colon + 1U)));
            }
        }
        return true;
    }

    bool compute_keep_alive(const std::string& version, const HeaderList& headers) const {
        const std::string connection = lower(header_value(headers, "Connection"));
        if (connection.find("close") != std::string::npos) {
            return false;
        }
        if (connection.find("keep-alive") != std::string::npos) {
            return true;
        }
        return version == "HTTP/1.1";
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
        const DispatchResult response = dispatch(method, target, headers, true);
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
            sockaddr_storage address{};
            socklen_t length = sizeof(address);
            const int fd = ::accept4(listen_fd, reinterpret_cast<sockaddr*>(&address), &length,
                                     SOCK_NONBLOCK | SOCK_CLOEXEC);
            if (fd < 0) {
                if (errno == EAGAIN) {
                    return;
                }
                if (errno == EINTR) {
                    continue;
                }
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
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
            if (tls_ctx != nullptr) {
                client->ssl = SSL_new(tls_ctx);
                if (client->ssl == nullptr) {
                    ::close(fd);
                    continue;
                }
                SSL_set_fd(client->ssl, fd);
                client->tls_handshake = true;
            }
#endif
            epoll_event event{};
            event.events = EPOLLIN | EPOLLOUT;
            event.data.fd = fd;
            if (::epoll_ctl(epoll_fd, EPOLL_CTL_ADD, fd, &event) != 0) {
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

} // namespace

core::Status ObserveHttpServer::bind_listener(std::string& error) {
    if (impl_->listen_fd >= 0) {
        error = "listener already bound";
        return std::unexpected(core::ErrorCode::Conflict);
    }
    if (const core::Status tls =
            validate_tls_pair(impl_->config.tls_cert, impl_->config.tls_key, error);
        !tls) {
        return tls;
    }
#if defined(NEXIGEN_OBSERVE_HAS_TLS)
    if (!impl_->config.tls_cert.empty()) {
        impl_->tls_ctx = SSL_CTX_new(TLS_server_method());
        const bool valid =
            impl_->tls_ctx != nullptr &&
            SSL_CTX_use_certificate_chain_file(impl_->tls_ctx, impl_->config.tls_cert.c_str()) ==
                1 &&
            SSL_CTX_use_PrivateKey_file(impl_->tls_ctx, impl_->config.tls_key.c_str(),
                                        SSL_FILETYPE_PEM) == 1 &&
            SSL_CTX_check_private_key(impl_->tls_ctx) == 1;
        if (!valid) {
            error = "invalid or mismatched TLS certificate/key files";
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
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
    HeaderList list;
    for (const auto& [key, value] : headers) {
        list.emplace_back(key, value);
    }
    const DispatchResult result = impl_->dispatch(method, target, list, false);
    HttpTestResponse response{};
    response.status = result.status;
    response.body = result.body;
    response.headers = result.headers;
    for (const auto& [key, value] : result.headers) {
        if (key == "Content-Type") {
            response.content_type = value;
        }
    }
    return response;
}

} // namespace nexigen::observe
