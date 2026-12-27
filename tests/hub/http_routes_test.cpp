// Split from hub_test.cpp: socket-free HTTP routing/response seam tests.

#include "hub_test_support.hpp"

#include <cstddef>
#include <string>
#include <string_view>

#include <nexigen/hub/http_server.hpp>

#include "http_router.hpp"

namespace {

using hub::detail::HttpResponse;
using hub::detail::RequestFrameStatus;
using hub::detail::RouteKind;
using hub::detail::RouteResult;

std::string request_text(std::string_view method, std::string_view path,
                         std::string_view extra_headers = {}) {
    return std::string(method) + " " + std::string(path) + " HTTP/1.1\r\nHost: localhost\r\n" +
           std::string(extra_headers) + "\r\n";
}

std::size_t count_occurrences(std::string_view text, std::string_view needle) {
    std::size_t count = 0;
    std::size_t position = 0;
    while ((position = text.find(needle, position)) != std::string_view::npos) {
        ++count;
        position += needle.size();
    }
    return count;
}

std::string encoded_id(const std::string& id) {
    std::string encoded;
    for (const char c : id) {
        if (c == ':') {
            encoded += "%3A";
        } else {
            encoded.push_back(c);
        }
    }
    return encoded;
}

void test_http_request_frames() {
    NX_CHECK(hub::detail::http_limits::max_request_line_bytes == 4096);
    NX_CHECK(hub::detail::http_limits::max_header_bytes == 8192);
    NX_CHECK(hub::detail::http_limits::max_request_bytes == 4096 + 8192 + 4);
    NX_CHECK(hub::detail::http_limits::max_client_output_bytes == 1024 * 1024);
    NX_CHECK(hub::detail::http_limits::max_clients == 64);
    NX_CHECK(hub::detail::http_limits::heartbeat_interval_ns == 15ULL * 1'000'000'000ULL);
    NX_CHECK(hub::detail::http_limits::refresh_interval_ns == 1ULL * 1'000'000'000ULL);

    const auto incomplete = hub::detail::inspect_request_frame("GET / HTTP/1.1\r\nHost: x\r\n");
    NX_CHECK(incomplete.status == RequestFrameStatus::Incomplete);

    const std::string complete = "GET /api/health HTTP/1.1\r\nHost: localhost\r\n\r\n";
    const std::string pipelined = complete + "GET / HTTP/1.1\r\n\r\n";
    const auto ready = hub::detail::inspect_request_frame(pipelined);
    NX_CHECK(ready.status == RequestFrameStatus::Ready);
    NX_CHECK(ready.frame_bytes == complete.size());
    // @scenario hub/http-api#Multiple pipelined requests are processed in order
    const auto next_frame =
        hub::detail::inspect_request_frame(std::string_view(pipelined).substr(ready.frame_bytes));
    NX_CHECK(next_frame.status == RequestFrameStatus::Ready);
    NX_CHECK(next_frame.frame_bytes == pipelined.size() - complete.size());

    const std::string too_long_line =
        "GET /" + std::string(hub::detail::http_limits::max_request_line_bytes, 'a') +
        " HTTP/1.1\r\n\r\n";
    const auto line_error = hub::detail::inspect_request_frame(too_long_line);
    // @scenario hub/http-api#Request line exceeds its limit
    NX_CHECK(line_error.status == RequestFrameStatus::RequestLineTooLarge);

    const std::string too_many_headers =
        "GET /api/health HTTP/1.1\r\nX: " +
        std::string(hub::detail::http_limits::max_header_bytes, 'x') + "\r\n\r\n";
    const auto header_error = hub::detail::inspect_request_frame(too_many_headers);
    NX_CHECK(header_error.status == RequestFrameStatus::HeadersTooLarge);
}

void test_http_route_responses(const Fixture& fixture, const hub::Discovery& discovery,
                               const hub::StreamManager& streaming) {
    const std::string id = stream_id(fixture, "app");

    const RouteResult health =
        hub::detail::route_request(discovery, streaming, request_text("GET", "/api/health"));
    // @scenario hub/http-api#Health reports readiness
    NX_CHECK(health.kind == RouteKind::Response);
    NX_CHECK(health.response.status == 200);
    NX_CHECK(health.response.reason == "OK");
    NX_CHECK(health.response.content_type == "application/json");
    NX_CHECK(health.response.keep_alive);
    NX_CHECK(health.response.body == "{\"status\":\"ok\",\"version\":\"nexigen-hub\"}");
    std::string wire;
    hub::detail::append_response(wire, health.response);
    const std::string expected_head =
        std::format("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: {}\r\n"
                    "Cache-Control: no-store\r\nConnection: keep-alive\r\n\r\n",
                    health.response.body.size());
    NX_CHECK(wire == expected_head + health.response.body);

    const RouteResult close_health = hub::detail::route_request(
        discovery, streaming, request_text("GET", "/api/health", "Connection: CLOSE\r\n"));
    NX_CHECK(close_health.response.status == 200);
    NX_CHECK(!close_health.response.keep_alive);
    std::string close_wire;
    hub::detail::append_response(close_wire, close_health.response);
    NX_CHECK(contains(close_wire, "Connection: close\r\n\r\n"));

    const RouteResult queried_health =
        hub::detail::route_request(discovery, streaming, request_text("GET", "/api/health?x=1"));
    NX_CHECK(queried_health.response.status == 200);

    const RouteResult tree =
        hub::detail::route_request(discovery, streaming, request_text("GET", "/api/tree"));
    // @scenario hub/http-api#Tree is returned
    NX_CHECK(tree.response.status == 200);
    NX_CHECK(contains(tree.response.body, "\"suite_id\":\"hil\""));

    const RouteResult streams =
        hub::detail::route_request(discovery, streaming, request_text("GET", "/api/streams"));
    // @scenario hub/http-api#Stream list is returned
    NX_CHECK(streams.response.status == 200);
    NX_CHECK(contains(streams.response.body, id));
    NX_CHECK(contains(streams.response.body, "["));

    auto recent = [&](std::string_view suffix) {
        return hub::detail::route_request(
            discovery, streaming,
            request_text("GET", "/api/streams/" + id + "/recent" + std::string(suffix)));
    };
    const RouteResult all_recent = recent("");
    NX_CHECK(all_recent.response.status == 200);
    NX_CHECK(count_occurrences(all_recent.response.body, "\"sequence\"") == 2);
    NX_CHECK(contains(all_recent.response.body, "\"records\":["));

    const RouteResult one_recent = recent("?limit=1");
    // @scenario hub/http-api#Recent records are limited
    NX_CHECK(one_recent.response.status == 200);
    NX_CHECK(count_occurrences(one_recent.response.body, "\"sequence\"") == 1);
    NX_CHECK(contains(one_recent.response.body, "\"sequence\":2"));
    NX_CHECK(!contains(one_recent.response.body, "\"sequence\":1"));

    for (const std::string_view suffix : {"?limit=0", "?limit=abc", "?limit=", "?limit=999999"}) {
        const RouteResult fallback = recent(suffix);
        NX_CHECK(fallback.response.status == 200);
        NX_CHECK(count_occurrences(fallback.response.body, "\"sequence\"") == 2);
    }

    const RouteResult encoded_recent = hub::detail::route_request(
        discovery, streaming, request_text("GET", "/api/streams/" + encoded_id(id) + "/recent"));
    NX_CHECK(encoded_recent.response.status == 200);

    // @scenario hub/http-api#Unknown stream is not found
    for (const std::string_view path : {"/api/streams/unknown/recent", "/api/streams/%zz/recent"}) {
        const RouteResult unknown =
            hub::detail::route_request(discovery, streaming, request_text("GET", path));
        NX_CHECK(unknown.response.status == 404);
        NX_CHECK(unknown.response.reason == "Not Found");
        NX_CHECK(unknown.response.body == "{\"error\":\"unknown stream\"}");
        NX_CHECK(!unknown.response.keep_alive);
    }

    const RouteResult short_recent = hub::detail::route_request(
        discovery, streaming, request_text("GET", "/api/streams//recent"));
    NX_CHECK(short_recent.response.status == 404);
    NX_CHECK(short_recent.response.body == "{\"error\":\"not found\"}");

    for (const std::string_view path :
         {std::string_view("/api/streams/app"), std::string_view("/zz")}) {
        const RouteResult missing =
            hub::detail::route_request(discovery, streaming, request_text("GET", path));
        // @scenario hub/http-api#Unknown path is not found
        NX_CHECK(missing.response.status == 404);
        NX_CHECK(missing.response.body == "{\"error\":\"not found\"}");
    }

    // @scenario hub/http-api#Index is served
    const RouteResult index_route =
        hub::detail::route_request(discovery, streaming, request_text("GET", "/"));
    NX_CHECK(index_route.response.status == 200);
    NX_CHECK(index_route.response.content_type == "text/html; charset=utf-8");
    NX_CHECK(index_route.response.body == hub::index_html());

    struct AssetCase {
        std::string_view route;
        std::string_view content_type;
        std::string_view body;
    };
    const AssetCase assets[] = {
        {"/", "text/html; charset=utf-8", hub::index_html()},
        {"/index.html", "text/html; charset=utf-8", hub::index_html()},
        {"/app.js", "text/javascript; charset=utf-8", hub::app_js()},
        {"/style.css", "text/css; charset=utf-8", hub::style_css()},
    };
    // @scenario hub/http-api#Assets are served
    for (const AssetCase& asset : assets) {
        const RouteResult served =
            hub::detail::route_request(discovery, streaming, request_text("GET", asset.route));
        NX_CHECK(served.response.status == 200);
        NX_CHECK(served.response.reason == "OK");
        NX_CHECK(served.response.content_type == asset.content_type);
        NX_CHECK(served.response.body == asset.body);
        NX_CHECK(served.response.keep_alive);
    }
}

void test_http_route_sse_and_errors(const hub::Discovery& discovery,
                                    const hub::StreamManager& streaming) {
    const RouteResult sse =
        hub::detail::route_request(discovery, streaming,
                                   request_text("GET", "/api/events?tree=1&stream=a%3Ab&since=7",
                                                "Last-Event-ID:    stream:5  \r\n"));
    NX_CHECK(sse.kind == RouteKind::Sse);
    NX_CHECK(sse.sse.tree_topic == "1");
    NX_CHECK(sse.sse.stream == "a:b");
    NX_CHECK(sse.sse.since == "7");
    NX_CHECK(sse.sse.last_event_id == "stream:5");

    const RouteResult cursor = hub::detail::route_request(
        discovery, streaming, request_text("GET", "/api/events", "last-event-id: id:3\r\n"));
    NX_CHECK(cursor.kind == RouteKind::Sse);
    NX_CHECK(cursor.sse.tree_topic.empty());
    NX_CHECK(cursor.sse.stream.empty());
    NX_CHECK(cursor.sse.since.empty());
    NX_CHECK(cursor.sse.last_event_id == "id:3");

    const RouteResult bare =
        hub::detail::route_request(discovery, streaming, request_text("GET", "/api/events"));
    NX_CHECK(bare.kind == RouteKind::Sse);
    NX_CHECK(bare.sse.tree_topic.empty());
    NX_CHECK(bare.sse.stream.empty());
    NX_CHECK(bare.sse.since.empty());
    NX_CHECK(bare.sse.last_event_id.empty());

    const RouteResult bad_request = hub::detail::route_request(discovery, streaming, "GET\r\n\r\n");
    // @scenario hub/http-api#Request line has no target
    NX_CHECK(bad_request.response.status == 400);
    NX_CHECK(bad_request.response.reason == "Bad Request");
    NX_CHECK(bad_request.response.body == "{\"error\":\"bad request\"}");
    NX_CHECK(!bad_request.response.keep_alive);

    const RouteResult bad_version = hub::detail::route_request(
        discovery, streaming, "GET /api/health HTTP/2.0\r\nHost: localhost\r\n\r\n");
    // @scenario hub/http-api#HTTP version is unsupported
    NX_CHECK(bad_version.response.status == 400);
    NX_CHECK(bad_version.response.reason == "Bad Request");
    NX_CHECK(bad_version.response.body == "{\"error\":\"bad version\"}");
    NX_CHECK(!bad_version.response.keep_alive);

    const RouteResult method =
        hub::detail::route_request(discovery, streaming, request_text("POST", "/api/tree"));
    // @scenario hub/http-api#Unsupported method is rejected
    NX_CHECK(method.response.status == 405);
    NX_CHECK(method.response.reason == "Method Not Allowed");
    NX_CHECK(method.response.body == "{\"error\":\"read only\"}");
    NX_CHECK(!method.response.keep_alive);

    const HttpResponse error =
        hub::detail::json_error_response(400, "Bad Request", "request too large");
    NX_CHECK(error.status == 400);
    NX_CHECK(error.reason == "Bad Request");
    NX_CHECK(error.content_type == "application/json");
    NX_CHECK(error.body == "{\"error\":\"request too large\"}");
    NX_CHECK(!error.keep_alive);
    std::string error_wire;
    hub::detail::append_response(error_wire, error);
    NX_CHECK(contains(error_wire, "HTTP/1.1 400 Bad Request\r\n"));
    NX_CHECK(contains(error_wire, "Connection: close\r\n\r\n{\"error\":\"request too large\"}"));
}

void test_http_seams_and_budgets() {
    const std::string router = read_repository_source("src/hub/http_router.cpp");
    const std::string sse_hub = read_repository_source("src/hub/http_sse_hub.cpp");
    const std::string transport = read_repository_source("src/hub/http_transport.cpp");
    const std::string server = read_repository_source("src/hub/http_server.cpp");
    const std::string hub_cmake = read_repository_source("src/hub/CMakeLists.txt");
    const std::string ratchet = read_repository_source("quality/ratchet.tsv");

    // @scenario hub/http-api#Application ticks are untouched
    NX_CHECK(hub_cmake.find("nexigen_app") == std::string::npos);
    NX_CHECK(server.find("telemetry_core") == std::string::npos);
    NX_CHECK(server.find("TelemetryCore") == std::string::npos);

    // @scenario hub/http-api#IPv6 dual-stack binding is isolated
    NX_CHECK(server.find("detail::bind_listen_socket(") != std::string::npos);
    NX_CHECK(transport.find("IPV6_V6ONLY") != std::string::npos);
    NX_CHECK(transport.find("const int v6_only = dual_stack ? 0 : 1;") != std::string::npos);

    // @scenario hub/http-api#Listen/read/write/error events are dispatched uniformly
    NX_CHECK(server.find("fd == listen_fd") != std::string::npos);
    NX_CHECK(server.find("fd == event_fd") != std::string::npos);
    NX_CHECK(server.find("fd == discovery.inotify_fd()") != std::string::npos);
    NX_CHECK(server.find("EPOLLIN") != std::string::npos);
    NX_CHECK(server.find("EPOLLOUT") != std::string::npos);
    NX_CHECK(server.find("EPOLLERR | EPOLLHUP | EPOLLRDHUP") != std::string::npos);

    // @scenario hub/http-api#Routing seam is socket-free and directly tested
    NX_CHECK(router.find("sys/socket.h") == std::string::npos);
    NX_CHECK(router.find("sys/epoll.h") == std::string::npos);
    NX_CHECK(router.find("unistd.h") == std::string::npos);
    NX_CHECK(router.find("route_request(") != std::string::npos);

    // @scenario hub/http-api#SSE seam owns session protocol without sockets
    NX_CHECK(sse_hub.find("sys/socket.h") == std::string::npos);
    NX_CHECK(sse_hub.find("sys/epoll.h") == std::string::npos);
    NX_CHECK(sse_hub.find("SseHub::open(") != std::string::npos);
    NX_CHECK(sse_hub.find("SseHub::dispatch_live(") != std::string::npos);

    // @scenario hub/http-api#Transport behavior and budgets are preserved
    NX_CHECK(source_line_count(server) <= 401U);
    NX_CHECK(ratchet.find("coverage.module\thub\t97.5\t") != std::string::npos);
    std::size_t public_headers = 0U;
    for (const auto& entry :
         std::filesystem::directory_iterator(hub_repository_root() / "include/nexigen/hub")) {
        if (entry.is_regular_file() && entry.path().extension() == ".hpp") {
            ++public_headers;
        }
    }
    NX_CHECK(public_headers == 13U);
    NX_CHECK(hub_cmake.find("add_library(nexigen_hub STATIC") != std::string::npos);
}

void test_http_routes() {
    Fixture fixture("http_routes");
    hub::Discovery discovery;
    std::vector<std::string> roots{fixture.root};
    NX_CHECK(discovery.initialize(roots).has_value());
    hub::StreamManager streaming;
    NX_CHECK(streaming.sync(discovery.tree()).has_value());
    streaming.poll();

    test_http_request_frames();
    test_http_route_responses(fixture, discovery, streaming);
    test_http_route_sse_and_errors(discovery, streaming);
    test_http_seams_and_budgets();
}

} // namespace

void run_hub_http_sse_hub_suites();

void run_hub_http_internals_suites() {
    run_suite("http_routes", test_http_routes);
    run_hub_http_sse_hub_suites();
}
