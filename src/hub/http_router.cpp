// nexigen::hub — socket-free HTTP routing and response construction
// (change hub-http-server-decompose; spec hub/http-api).
#include "http_router.hpp"

#include <algorithm>
#include <format>
#include <optional>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/core/http_parse.hpp>
#include <nexigen/hub/discovery.hpp>
#include <nexigen/hub/gap_marker.hpp>
#include <nexigen/hub/hub_tree.hpp>
#include <nexigen/hub/stream_record.hpp>
#include <nexigen/hub/streaming.hpp>
#include <nexigen/hub/http_server.hpp>

#include "http_sse.hpp"

namespace nexigen::hub::detail {

namespace {

using detail::json_text;
using detail::starts_with;

constexpr std::string_view recent_prefix = "/api/streams/";
constexpr std::string_view recent_suffix = "/recent";

[[nodiscard]] HttpResponse json_response(int status, std::string_view reason,
                                         const nlohmann::json& document, bool keep_alive) noexcept {
    return HttpResponse{status, reason, "application/json", json_text(document), keep_alive};
}

[[nodiscard]] HttpResponse error_response(int status, std::string_view reason,
                                          std::string_view error, bool keep_alive) noexcept {
    nlohmann::json document;
    document["error"] = std::string(error);
    return json_response(status, reason, document, keep_alive);
}

[[nodiscard]] std::size_t recent_limit(std::string_view path, std::size_t query_start,
                                       const StreamManager& streaming) noexcept {
    std::size_t limit = streaming.limits().ring_records;
    if (query_start == std::string_view::npos) {
        return limit;
    }
    const std::string limit_text =
        core::http_parse::query_value(path.substr(query_start + 1), "limit");
    if (limit_text.empty()) {
        return limit;
    }
    std::size_t parsed = 0;
    for (const char c : limit_text) {
        if (c < '0' || c > '9') {
            parsed = 0;
            break;
        }
        parsed = parsed * 10U + static_cast<std::size_t>(c - '0');
    }
    if (parsed != 0) {
        limit = std::min(parsed, streaming.limits().ring_records);
    }
    return limit;
}

[[nodiscard]] HttpResponse health_response(bool keep_alive) noexcept {
    return json_response(200, "OK", {{"status", "ok"}, {"version", "nexigen-hub"}}, keep_alive);
}

[[nodiscard]] HttpResponse tree_response(const Discovery& discovery, bool keep_alive) noexcept {
    nlohmann::json document;
    to_json(document, discovery.tree());
    return json_response(200, "OK", document, keep_alive);
}

[[nodiscard]] HttpResponse streams_response(const Discovery& discovery, bool keep_alive) noexcept {
    nlohmann::json document = nlohmann::json::array();
    for (const HubStream& stream : all_streams(discovery.tree())) {
        nlohmann::json entry;
        to_json(entry, stream);
        document.push_back(std::move(entry));
    }
    return json_response(200, "OK", document, keep_alive);
}

[[nodiscard]] HttpResponse recent_response(const Discovery& discovery,
                                           const StreamManager& streaming, std::string_view route,
                                           std::string_view path, std::size_t query_start,
                                           bool keep_alive) noexcept {
    const std::string id = core::http_parse::url_decode(route.substr(
        recent_prefix.size(), route.size() - recent_prefix.size() - recent_suffix.size()));
    const HubStream* const stream = find_stream(discovery.tree(), id);
    if (stream == nullptr) {
        return error_response(404, "Not Found", "unknown stream", false);
    }
    std::vector<StreamRecord> records;
    std::optional<GapMarker> gap;
    streaming.recent(id, recent_limit(path, query_start, streaming), records, gap);
    nlohmann::json document;
    to_json(document, *stream);
    nlohmann::json array = nlohmann::json::array();
    for (const StreamRecord& record : records) {
        nlohmann::json entry;
        to_json(entry, record);
        array.push_back(std::move(entry));
    }
    document["records"] = std::move(array);
    return json_response(200, "OK", document, keep_alive);
}

[[nodiscard]] std::optional<HttpResponse> asset_response(std::string_view route,
                                                         bool keep_alive) noexcept {
    if (route == "/" || route == "/index.html") {
        return HttpResponse{200, "OK", "text/html; charset=utf-8", std::string(index_html()),
                            keep_alive};
    }
    if (route == "/app.js") {
        return HttpResponse{200, "OK", "text/javascript; charset=utf-8", std::string(app_js()),
                            keep_alive};
    }
    if (route == "/style.css") {
        return HttpResponse{200, "OK", "text/css; charset=utf-8", std::string(style_css()),
                            keep_alive};
    }
    return std::nullopt;
}

[[nodiscard]] bool is_recent_route(std::string_view route) noexcept {
    return starts_with(route, recent_prefix) &&
           route.size() > recent_prefix.size() + recent_suffix.size() &&
           route.substr(route.size() - recent_suffix.size()) == recent_suffix;
}

[[nodiscard]] SseRequest make_sse_request(std::string_view request, std::string_view path) {
    const std::size_t query_start = path.find('?');
    const std::string_view query =
        query_start == std::string_view::npos ? std::string_view{} : path.substr(query_start + 1);
    SseRequest sse;
    sse.tree_topic = core::http_parse::query_value(query, "tree");
    sse.stream = core::http_parse::query_value(query, "stream");
    sse.since = core::http_parse::query_value(query, "since");
    sse.last_event_id = std::string(core::http_parse::header_value(request, "Last-Event-ID"));
    return sse;
}

[[nodiscard]] RouteResult response_result(HttpResponse response) noexcept {
    RouteResult result;
    result.kind = RouteKind::Response;
    result.response = std::move(response);
    return result;
}

[[nodiscard]] RouteResult dispatch_route(const Discovery& discovery, const StreamManager& streaming,
                                         std::string_view request, std::string_view path,
                                         bool keep_alive) noexcept {
    const std::size_t query_start = path.find('?');
    const std::string_view route = path.substr(0, query_start);
    if (route == "/api/health") {
        return response_result(health_response(keep_alive));
    }
    if (route == "/api/tree") {
        return response_result(tree_response(discovery, keep_alive));
    }
    if (route == "/api/streams") {
        return response_result(streams_response(discovery, keep_alive));
    }
    if (is_recent_route(route)) {
        return response_result(
            recent_response(discovery, streaming, route, path, query_start, keep_alive));
    }
    if (route == "/api/events") {
        RouteResult result;
        result.kind = RouteKind::Sse;
        result.sse = make_sse_request(request, path);
        return result;
    }
    if (auto asset = asset_response(route, keep_alive); asset.has_value()) {
        return response_result(std::move(*asset));
    }
    return response_result(error_response(404, "Not Found", "not found", false));
}

} // namespace

RequestFrame inspect_request_frame(std::string_view input) noexcept {
    const std::size_t header_end = input.find("\r\n\r\n");
    if (header_end == std::string_view::npos) {
        return RequestFrame{RequestFrameStatus::Incomplete, 0};
    }
    const std::size_t first_line_end = input.find("\r\n");
    if (first_line_end == std::string_view::npos ||
        first_line_end > http_limits::max_request_line_bytes) {
        return RequestFrame{RequestFrameStatus::RequestLineTooLarge, 0};
    }
    const std::size_t header_bytes = header_end + 4U - (first_line_end + 2U);
    if (header_bytes > http_limits::max_header_bytes) {
        return RequestFrame{RequestFrameStatus::HeadersTooLarge, 0};
    }
    return RequestFrame{RequestFrameStatus::Ready, header_end + 4U};
}

HttpResponse json_error_response(int status, std::string_view reason,
                                 std::string_view error) noexcept {
    return error_response(status, reason, error, false);
}

void append_response(std::string& output, const HttpResponse& response) {
    output += std::format("HTTP/1.1 {} {}\r\nContent-Type: {}\r\nContent-Length: {}\r\n"
                          "Cache-Control: no-store\r\nConnection: {}\r\n\r\n",
                          response.status, response.reason, response.content_type,
                          response.body.size(), response.keep_alive ? "keep-alive" : "close");
    output += response.body;
}

RouteResult route_request(const Discovery& discovery, const StreamManager& streaming,
                          std::string_view request) noexcept {
    core::http_parse::RequestLine parsed;
    switch (core::http_parse::parse_request_line(request, parsed)) {
        case core::http_parse::RequestLineError::BadRequest:
            return response_result(error_response(400, "Bad Request", "bad request", false));
        case core::http_parse::RequestLineError::BadVersion:
            return response_result(error_response(400, "Bad Request", "bad version", false));
        case core::http_parse::RequestLineError::MethodNotAllowed:
            return response_result(error_response(405, "Method Not Allowed", "read only", false));
        case core::http_parse::RequestLineError::None: break;
    }
    const bool keep_alive = !core::http_parse::equals_ignore_case(
        core::http_parse::header_value(request, "Connection"), "close");
    return dispatch_route(discovery, streaming, request, parsed.path, keep_alive);
}

} // namespace nexigen::hub::detail
