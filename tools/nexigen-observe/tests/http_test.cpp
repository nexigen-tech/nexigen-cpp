// nexigen-observe — HTTP/SSE API, auth, static serving, queue tests.
#include <arpa/inet.h>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <netinet/in.h>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <sys/time.h>
#include <thread>
#include <unistd.h>
#include <vector>

#include <nlohmann/json.hpp>
#include "../../../tests/support/schema_example.hpp"

#include <nexigen/core/result.hpp>
#include <nexigen/contracts/metric_labels.hpp>
#include <nexigen/exec/suite/suite_status_snapshot.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/observe/http_server.hpp>
#include <nexigen/observe/live_model.hpp>
#include <nexigen/observe/observe_config.hpp>
#include <nexigen/observe/observe_log.hpp>
#include <nexigen/observe/observe_security.hpp>
#include <nexigen/observe/sse_queue.hpp>
#include <nexigen/runtime/worker_thread.hpp>

namespace observe = nexigen::observe;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

using HeaderList = std::vector<std::pair<std::string, std::string>>;

std::string header(const observe::HttpTestResponse& response, std::string_view name) {
    for (const auto& [key, value] : response.headers) {
        if (key == name) {
            return value;
        }
    }
    return {};
}

bool have_header(const observe::HttpTestResponse& response, std::string_view name) {
    for (const auto& [key, value] : response.headers) {
        static_cast<void>(value);
        if (key == name) {
            return true;
        }
    }
    return false;
}

int connect_local(std::uint16_t port) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        return -1;
    }
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        ::close(fd);
        return -1;
    }
    timeval timeout{};
    timeout.tv_sec = 3;
    static_cast<void>(::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)));
    return fd;
}

bool send_all(int fd, std::string_view text) {
    std::size_t offset = 0U;
    while (offset < text.size()) {
        const ssize_t sent = ::send(fd, text.data() + offset, text.size() - offset, 0);
        if (sent <= 0) {
            return false;
        }
        offset += static_cast<std::size_t>(sent);
    }
    return true;
}

struct ParsedResponse {
    int status{0};
    HeaderList headers{};
    std::string body{};
};

bool read_until(int fd, std::string& buffer, std::string_view marker) {
    char chunk[1024];
    while (buffer.find(marker) == std::string::npos) {
        const ssize_t got = ::recv(fd, chunk, sizeof(chunk), 0);
        if (got <= 0) {
            return false;
        }
        buffer.append(chunk, static_cast<std::size_t>(got));
    }
    return true;
}

bool read_response(int fd, std::string& buffer, ParsedResponse& response) {
    if (!read_until(fd, buffer, "\r\n\r\n")) {
        return false;
    }
    const std::size_t header_end = buffer.find("\r\n\r\n");
    const std::string header_block = buffer.substr(0U, header_end);
    buffer.erase(0U, header_end + 4U);
    const std::size_t line_end = header_block.find("\r\n");
    const std::string status_line =
        line_end == std::string::npos ? header_block : header_block.substr(0U, line_end);
    const std::size_t first_space = status_line.find(' ');
    response.status = std::atoi(status_line.c_str() + first_space + 1U);
    const std::size_t second_space = status_line.find(' ', first_space + 1U);
    static_cast<void>(second_space);
    std::size_t position = line_end == std::string::npos ? header_block.size() : line_end + 2U;
    std::size_t content_length = 0U;
    while (position < header_block.size()) {
        const std::size_t next = header_block.find("\r\n", position);
        const std::string line = header_block.substr(
            position, next == std::string::npos ? std::string::npos : next - position);
        const std::size_t colon = line.find(':');
        if (colon != std::string::npos) {
            const std::string key = line.substr(0U, colon);
            const std::string value = line.substr(colon + 1U);
            response.headers.emplace_back(key, value);
            if (key == "Content-Length") {
                content_length = std::strtoull(value.c_str(), nullptr, 10);
            }
        }
        if (next == std::string::npos) {
            break;
        }
        position = next + 2U;
    }
    while (buffer.size() < content_length) {
        char chunk[1024];
        const ssize_t got = ::recv(fd, chunk, sizeof(chunk), 0);
        if (got <= 0) {
            return false;
        }
        buffer.append(chunk, static_cast<std::size_t>(got));
    }
    response.body = buffer.substr(0U, content_length);
    buffer.erase(0U, content_length);
    return true;
}

HeaderList auth_headers(std::string_view token) {
    return {{"Authorization", "Bearer " + std::string(token)}};
}

nexigen::exec::SuiteStatusSnapshot make_em(std::string_view phase, std::uint64_t stamp) {
    nexigen::exec::SuiteStatusSnapshot em{};
    em.version = nexigen::exec::kSuiteStatusVersion;
    em.app_count = 1;
    em.set_run_id("run1");
    em.mono_ns = stamp;
    em.suite_state = nexigen::exec::SuiteState::Running;
    em.apps[0].set_app("app1");
    em.apps[0].set_instance("app1");
    em.apps[0].state = nexigen::contracts::AppState::Running;
    em.apps[0].phase = phase == "Terminating" ? nexigen::contracts::ApplicationPhase::Terminating
                                              : nexigen::contracts::ApplicationPhase::Running;
    em.apps[0].set_phase_reported(true);
    return em;
}

nexigen::metrics::MetricFrame make_metric_frame(std::string_view metric, std::uint64_t stamp) {
    nexigen::metrics::MetricFrame frame{};
    std::memcpy(frame.app_id, "app1", 4U);
    frame.pid = 123;
    frame.timestamp_ns = static_cast<std::int64_t>(stamp);
    const auto copy_name = [](char (&dst)[64], std::string_view text) {
        const std::size_t n = std::min(text.size(), std::size_t{63});
        std::memcpy(dst, text.data(), n);
        dst[n] = '\0';
    };
    copy_name(frame.record.identity.meter_name, "host");
    copy_name(frame.record.identity.meter_version, "1");
    copy_name(frame.record.identity.metric_name, metric);
    copy_name(frame.record.identity.unit, "count");
    frame.record.kind = nexigen::metrics::MetricKind::Gauge;
    frame.record.scalar_value().is_double = true;
    frame.record.scalar_value().gauge_double = 1.5;
    return frame;
}

void test_sse_queue() {
    // @scenario observe/http-api#Slow client does not block others
    // @scenario observe/http-api#Source gap is signaled to each client
    static_assert(sizeof(observe::SseQueueSlot) == 16384U);
    static_assert(observe::SseClientQueue::layout_bytes() == 524544U);
    observe::SseClientQueue queue{};
    const std::string payload = "event-data";
    const auto bytes = std::as_bytes(std::span(payload.data(), payload.size()));
    for (int i = 0; i < 32; ++i) {
        NX_CHECK(queue.push(static_cast<std::uint32_t>(i), bytes));
    }
    NX_CHECK(!queue.push(1, bytes));
    NX_CHECK(queue.dropped() == 1U);
    NX_CHECK(queue.consume_resync());
    NX_CHECK(!queue.consume_resync());
    observe::SseQueueBatch batch{};
    NX_CHECK(queue.peek(batch));
    NX_CHECK(batch.kind == 0U);
    NX_CHECK(batch.len == payload.size());
    NX_CHECK(std::string_view(reinterpret_cast<const char*>(batch.payload), batch.len) == payload);
    queue.advance();
    NX_CHECK(queue.peek(batch));
    NX_CHECK(batch.kind == 1U);
    NX_CHECK(queue.pending() == 31U);
    NX_CHECK(!observe::sse_heartbeat_due(14999U, 0U));
    NX_CHECK(observe::sse_heartbeat_due(15000U, 0U));
    NX_CHECK(observe::sse_heartbeat_due(30000U, 15000U));
}

struct DispatchFixture {
    observe::ObserveConfig config{};
    std::unique_ptr<observe::ObserveLog> log{};
    std::unique_ptr<observe::LiveModel> model{};
    std::unique_ptr<observe::ObserveHttpServer> server{};
    std::filesystem::path root{};

    DispatchFixture() {
        static std::atomic<unsigned> fixture_counter{0U};
        root = std::filesystem::temp_directory_path() /
               ("nexigen-observe-http-test-" + std::to_string(++fixture_counter));
        std::error_code code;
        std::filesystem::remove_all(root, code);
        std::filesystem::create_directories(root, code);
        config.listen_host = "127.0.0.1";
        config.listen_port = 0;
        config.auth_token = "secret-token";
        config.logging.directory = (root / "logs").string();
        log = std::make_unique<observe::ObserveLog>();
        std::string error;
        NX_CHECK(log->initialize(config.logging, config.threads, "", "", false, error).has_value());
        model = std::make_unique<observe::LiveModel>(config);
        model->configure_context("run1", "suite1", "", "", "live");
        model->set_ready(true);
        server = std::make_unique<observe::ObserveHttpServer>(config, *model, *log);
    }
};

using nexigen::test_support::load_schema_example;
using nexigen::test_support::schema_shape_matches;

int hex_digit_value(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

bool parse_hex_size(std::string_view text, std::size_t& out) {
    if (text.empty()) return false;
    std::size_t size = 0U;
    for (const char ch : text) {
        const int digit = hex_digit_value(ch);
        if (digit < 0) return false;
        size = size * 16U + static_cast<std::size_t>(digit);
    }
    out = size;
    return true;
}

std::string decode_chunked_body(std::string_view raw) {
    std::string out;
    std::size_t pos = 0U;
    while (pos < raw.size()) {
        const std::size_t line_end = raw.find("\r\n", pos);
        if (line_end == std::string_view::npos) break;
        std::size_t size = 0U;
        if (!parse_hex_size(raw.substr(pos, line_end - pos), size) || size == 0U) break;
        pos = line_end + 2U;
        if (pos + size > raw.size()) {
            out.append(raw.substr(pos));
            break;
        }
        out.append(raw.substr(pos, size));
        pos += size;
        if (pos + 2U <= raw.size() && raw.substr(pos, 2U) == "\r\n") pos += 2U;
    }
    return out;
}

void check_sse_examples(std::string_view buffer) {
    // @scenario quality/json-schema-contracts#SSE events match schema
    const std::size_t header_end = buffer.find("\r\n\r\n");
    NX_CHECK(header_end != std::string_view::npos);
    if (header_end == std::string_view::npos) {
        return;
    }
    const std::string decoded = decode_chunked_body(buffer.substr(header_end + 4U));
    const char* const names[] = {"entity_delta", "metric_batch", "log_batch", "event",
                                 "app_phase",    "observe_log",  "gap",       "resync_required"};
    for (const char* name : names) {
        const std::string marker = std::string("event: ") + name + "\n";
        const std::size_t event_pos = decoded.find(marker);
        NX_CHECK(event_pos != std::string::npos);
        if (event_pos == std::string::npos) {
            continue;
        }
        const std::size_t data_pos = decoded.find("data: ", event_pos + marker.size());
        NX_CHECK(data_pos != std::string::npos);
        if (data_pos == std::string::npos) {
            continue;
        }
        const std::size_t data_end = decoded.find('\n', data_pos);
        const std::string data =
            decoded.substr(data_pos + 6U, data_end == std::string::npos ? std::string::npos
                                                                        : data_end - data_pos - 6U);
        nlohmann::json payload = nlohmann::json::parse(data, nullptr, false);
        NX_CHECK(payload.is_object());
        if (!payload.is_object()) {
            continue;
        }
        payload["event"] = name;
        const nlohmann::json golden =
            load_schema_example(std::string("observe-sse-events/valid/") + name + ".json");
        NX_CHECK(!golden.is_discarded());
        NX_CHECK(schema_shape_matches(payload, golden));
    }
}

void test_dispatch_routes_and_auth() {
    // @scenario observe/http-api#Successful JSON responses carry the envelope
    // @scenario tools/nexigen-observe#Traces are deferred
    // @scenario tools/nexigen-observe#Non-GET methods are rejected
    // @scenario tools/nexigen-observe#No control endpoint exists
    // @scenario tools/nexigen-observe#Missing published status stays unavailable
    // @scenario tools/nexigen-observe#Missing or invalid token is rejected
    // @scenario observe/web-ui#Same-origin security headers apply
    // @scenario observe/web-ui#Assets are served with correct types
    // @scenario observe/http-api#Unready observer reports 503
    // @scenario observe/http-api#Source summary stays read-only and golden
    // @scenario observe/http-api#Snapshot and cursor pagination return records
    // @scenario observe/http-api#Ready observer reports healthy or degraded
    // @scenario observe/http-api#Observe log route uses shared authentication
    // @scenario observe/http-api#Not-found and method errors use the error shape
    // @scenario observe/http-api#Metrics endpoint is absent
    // @scenario observe/http-api#Malformed query returns a bounded error
    // @scenario observe/http-api#Level filter and malformed query are bounded
    // @scenario observe/http-api#Invalid or capped pagination parameters
    // @scenario observe/http-api#Absent, stale, and offline sources stay explicit
    // @scenario observe/http-api#Overwritten cursor reports a gap
    // @scenario observe/http-api#Metrics scrape path is absent
    // @scenario observe/http-api#Non-GET methods are rejected
    // @scenario observe/http-api#Unknown or control paths are not found
    // @scenario observe/http-api#Health route exists
    // @scenario observe/http-api#Overview lists all configured sources
    // @scenario observe/http-api#Valid token works on JSON and SSE
    // @scenario observe/http-api#Missing or wrong token is rejected
    // @scenario observe/http-api#Client limit is enforced
    DispatchFixture fixture{};
    const auto unauthorized = fixture.server->dispatch_for_test("GET", "/healthz", {});
    NX_CHECK(unauthorized.status == 401);
    NX_CHECK(header(unauthorized, "WWW-Authenticate") == "Bearer");
    NX_CHECK(unauthorized.body.find("secret-token") == std::string::npos);
    const auto wrong = fixture.server->dispatch_for_test("GET", "/healthz", auth_headers("nope"));
    NX_CHECK(wrong.status == 401);
    fixture.model->set_ready(false);
    const auto unready =
        fixture.server->dispatch_for_test("GET", "/healthz", auth_headers("secret-token"));
    NX_CHECK(unready.status == 503);
    fixture.model->set_ready(true);
    const auto health =
        fixture.server->dispatch_for_test("GET", "/healthz", auth_headers("secret-token"));
    NX_CHECK(health.status == 200);
    NX_CHECK(header(health, "Cache-Control") == "no-store");
    NX_CHECK(header(health, "X-Content-Type-Options") == "nosniff");
    const nlohmann::json health_json = nlohmann::json::parse(health.body, nullptr, false);
    NX_CHECK(health_json.is_object());
    NX_CHECK(health_json["schema_version"] == "observe.v1");
    NX_CHECK(health_json["time_base"].is_object());
    NX_CHECK(health_json["status"] == "healthy" || health_json["status"] == "degraded");
    NX_CHECK(health_json.contains("checks"));
    NX_CHECK(health.body.find("secret-token") == std::string::npos);

    const auto overview =
        fixture.server->dispatch_for_test("GET", "/api/v1/overview", auth_headers("secret-token"));
    NX_CHECK(overview.status == 200);
    const nlohmann::json overview_json = nlohmann::json::parse(overview.body, nullptr, false);
    NX_CHECK(overview_json["sources"].is_array());
    NX_CHECK(overview_json["sources"].size() == 9U);
    NX_CHECK(overview_json["sources"][0]["id"] == "EM");
    NX_CHECK(overview_json["sources"][0]["state"] == "unavailable");
    NX_CHECK(overview_json["sources"][0]["last_update_utc_ns"].is_null());
    NX_CHECK(overview_json["sources"][0].contains("ttl_ns"));
    NX_CHECK(overview_json["sources"][0].contains("age_ns"));
    NX_CHECK(overview_json["sources"][0]["read_only"] == true);

    const auto metrics =
        fixture.server->dispatch_for_test("GET", "/metrics", auth_headers("secret-token"));
    NX_CHECK(metrics.status == 404);
    const nlohmann::json metrics_json = nlohmann::json::parse(metrics.body, nullptr, false);
    NX_CHECK(metrics_json["status"] == 404);
    NX_CHECK(metrics_json["code"] == "not_found");
    NX_CHECK(metrics.body.find("# HELP") == std::string::npos);
    NX_CHECK(metrics.body.find("openmetrics") == std::string::npos);

    const auto post =
        fixture.server->dispatch_for_test("POST", "/api/v1/overview", auth_headers("secret-token"));
    NX_CHECK(post.status == 405);
    NX_CHECK(header(post, "Allow") == "GET");
    const auto put =
        fixture.server->dispatch_for_test("PUT", "/anything", auth_headers("secret-token"));
    NX_CHECK(put.status == 405);
    const auto unknown = fixture.server->dispatch_for_test("GET", "/api/v1/start/suite",
                                                           auth_headers("secret-token"));
    NX_CHECK(unknown.status == 404);
    const auto unknown2 =
        fixture.server->dispatch_for_test("GET", "/api/v1", auth_headers("secret-token"));
    NX_CHECK(unknown2.status == 404);

    fixture.log->log(observe::ObserveRole::Main, nexigen::core::LogLevel::Info, 10,
                     "first console record");
    fixture.log->log(observe::ObserveRole::Http, nexigen::core::LogLevel::Warning, 20,
                     "second console record");
    const auto logs = fixture.server->dispatch_for_test(
        "GET", "/api/v1/observe/logs?limit=10&level=info", auth_headers("secret-token"));
    NX_CHECK(logs.status == 200);
    const nlohmann::json logs_json = nlohmann::json::parse(logs.body, nullptr, false);
    NX_CHECK(logs_json["records"].size() == 2U);
    NX_CHECK(logs_json.contains("next_seq"));
    NX_CHECK(logs_json.contains("dropped"));
    NX_CHECK(logs_json.contains("gap"));
    // @scenario quality/json-schema-contracts#Observe API envelope and routes match schema
    {
        const nlohmann::json golden_health =
            load_schema_example("observe-http-api/valid/health.json");
        const nlohmann::json golden_overview =
            load_schema_example("observe-http-api/valid/overview.json");
        const nlohmann::json golden_log =
            load_schema_example("observe-http-api/valid/observe-log.json");
        const nlohmann::json golden_error =
            load_schema_example("observe-http-api/valid/error.json");
        NX_CHECK(!golden_health.is_discarded() && !golden_overview.is_discarded());
        NX_CHECK(!golden_log.is_discarded() && !golden_error.is_discarded());
        NX_CHECK(schema_shape_matches(health_json, golden_health));
        NX_CHECK(schema_shape_matches(overview_json, golden_overview));
        NX_CHECK(schema_shape_matches(logs_json, golden_log));
        NX_CHECK(schema_shape_matches(metrics_json, golden_error));
    }
    const auto filtered = fixture.server->dispatch_for_test(
        "GET", "/api/v1/observe/logs?level=warning", auth_headers("secret-token"));
    NX_CHECK(filtered.status == 200);
    const nlohmann::json filtered_json = nlohmann::json::parse(filtered.body, nullptr, false);
    NX_CHECK(filtered_json["records"].size() == 1U);
    NX_CHECK(filtered_json["records"][0]["message"] == "second console record");
    const auto malformed_limit = fixture.server->dispatch_for_test(
        "GET", "/api/v1/observe/logs?limit=abc", auth_headers("secret-token"));
    NX_CHECK(malformed_limit.status == 400);
    NX_CHECK(malformed_limit.body.find("ApiError") != std::string::npos ||
             nlohmann::json::parse(malformed_limit.body, nullptr, false)["status"] == 400);
    const auto malformed_level = fixture.server->dispatch_for_test(
        "GET", "/api/v1/observe/logs?level=loud", auth_headers("secret-token"));
    NX_CHECK(malformed_level.status == 400);
    const auto malformed_cursor = fixture.server->dispatch_for_test(
        "GET", "/api/v1/observe/logs?after_seq=abc", auth_headers("secret-token"));
    NX_CHECK(malformed_cursor.status == 400);
    const auto capped = fixture.server->dispatch_for_test("GET", "/api/v1/observe/logs?limit=5000",
                                                          auth_headers("secret-token"));
    NX_CHECK(capped.status == 200);
    const auto next_page = fixture.server->dispatch_for_test(
        "GET", "/api/v1/observe/logs?after_seq=1", auth_headers("secret-token"));
    NX_CHECK(next_page.status == 200);
    const nlohmann::json next_json = nlohmann::json::parse(next_page.body, nullptr, false);
    NX_CHECK(next_json["records"].size() == 1U);
    const auto traces =
        fixture.server->dispatch_for_test("GET", "/api/v1/traces", auth_headers("secret-token"));
    NX_CHECK(traces.status == 404);
    const auto bad_since = fixture.server->dispatch_for_test("GET", "/api/v1/logs?since=nope",
                                                             auth_headers("secret-token"));
    NX_CHECK(bad_since.status == 400);
    const auto capped_logs = fixture.server->dispatch_for_test("GET", "/api/v1/logs?limit=5000",
                                                               auth_headers("secret-token"));
    NX_CHECK(capped_logs.status == 200);
    for (int i = 0; i < 300; ++i) {
        fixture.log->log(observe::ObserveRole::Main, nexigen::core::LogLevel::Info,
                         static_cast<std::uint32_t>(100 + i), "ring overflow record");
    }
    const auto overwritten = fixture.server->dispatch_for_test(
        "GET", "/api/v1/observe/logs?after_seq=1", auth_headers("secret-token"));
    const nlohmann::json overwritten_json = nlohmann::json::parse(overwritten.body, nullptr, false);
    NX_CHECK(overwritten.status == 200);
    NX_CHECK(overwritten_json["gap"].get<bool>());
    const auto logs_no_auth = fixture.server->dispatch_for_test("GET", "/api/v1/observe/logs", {});
    NX_CHECK(logs_no_auth.status == 401);
    NX_CHECK(logs_no_auth.body.find("console record") == std::string::npos);

    const auto host = fixture.server->dispatch_for_test("GET", "/api/v1/host/interrupts",
                                                        auth_headers("secret-token"));
    NX_CHECK(host.status == 200);
    const auto scheduling = fixture.server->dispatch_for_test("GET", "/api/v1/scheduling",
                                                              auth_headers("secret-token"));
    NX_CHECK(scheduling.status == 200);
    NX_CHECK(scheduling.body.find("CFS only") != std::string::npos);
    const auto suites =
        fixture.server->dispatch_for_test("GET", "/api/v1/suites", auth_headers("secret-token"));
    NX_CHECK(suites.status == 200);
    const auto sessions =
        fixture.server->dispatch_for_test("GET", "/api/v1/sessions", auth_headers("secret-token"));
    NX_CHECK(sessions.status == 200);
    const auto missing_suite = fixture.server->dispatch_for_test("GET", "/api/v1/suites/missing",
                                                                 auth_headers("secret-token"));
    NX_CHECK(missing_suite.status == 404);

    const auto index = fixture.server->dispatch_for_test("GET", "/", auth_headers("secret-token"));
    NX_CHECK(index.status == 200);
    NX_CHECK(have_header(index, "Content-Security-Policy"));
    NX_CHECK(header(index, "Content-Security-Policy").find("default-src 'self'") !=
             std::string::npos);
    NX_CHECK(index.body.find("theme-init.js") != std::string::npos);
    NX_CHECK(index.body.find("<script>") == std::string::npos);
    const auto app =
        fixture.server->dispatch_for_test("GET", "/app.js", auth_headers("secret-token"));
    NX_CHECK(app.status == 200);
    NX_CHECK(app.content_type.find("javascript") != std::string::npos);
    const auto uplot = fixture.server->dispatch_for_test("GET", "/vendor/uplot/uPlot.iife.min.js",
                                                         auth_headers("secret-token"));
    NX_CHECK(uplot.status == 200);
    NX_CHECK(uplot.content_type.find("javascript") != std::string::npos);
    NX_CHECK(have_header(uplot, "ETag"));
}

void test_dispatch_extra_routes_and_errors() {
    DispatchFixture fixture{};
    const auto auth = auth_headers("secret-token");
    NX_CHECK(fixture.server->dispatch_for_test("GET", "/api/v1/host", auth).status == 200);
    NX_CHECK(fixture.server->dispatch_for_test("GET", "/api/%76%31/overview", auth).status == 200);
    NX_CHECK(fixture.server->dispatch_for_test("GET", "/api/%z1/overview", auth).status == 404);
    NX_CHECK(fixture.server->dispatch_for_test("GET", "/api/%1z/overview", auth).status == 404);
    NX_CHECK(fixture.server->dispatch_for_test("GET", "bad-target", auth).status == 400);
    NX_CHECK(fixture.server->dispatch_for_test("GET", "/../secret", auth).status == 404);

    NX_CHECK(
        fixture.server->dispatch_for_test("GET", "/api/v1/logs?since=1&until=2", auth).status ==
        200);
    NX_CHECK(fixture.server->dispatch_for_test("GET", "/api/v1/logs?limit=0", auth).status == 400);
    for (const char* level : {"verbose", "debug", "info", "warning", "error", "fatal"}) {
        const auto response = fixture.server->dispatch_for_test(
            "GET", std::string("/api/v1/observe/logs?level=") + level, auth);
        NX_CHECK(response.status == 200);
    }

    // Suite -> app route, including a populated app row and not-found shapes.
    NX_CHECK(
        fixture.server->dispatch_for_test("GET", "/api/v1/suites/missing/apps/app1", auth).status ==
        404);
    NX_CHECK(
        fixture.server->dispatch_for_test("GET", "/api/v1/suites/suite1/apps/app1", auth).status ==
        404);
    fixture.model->ingest_em(make_em("Running", 1000000000ULL), 1000000000ULL);
    fixture.model->refresh(1000000000ULL);
    const auto app_route =
        fixture.server->dispatch_for_test("GET", "/api/v1/suites/suite1/apps/app1", auth);
    NX_CHECK(app_route.status == 200);
    const auto app_section =
        fixture.server->dispatch_for_test("GET", "/api/v1/suites/suite1/apps/app1/attempts", auth);
    NX_CHECK(app_section.status == 200);

    // Session routes: missing, history, unknown suffix and a real session dir.
    NX_CHECK(fixture.server->dispatch_for_test("GET", "/api/v1/sessions/missing", auth).status ==
             404);
    NX_CHECK(
        fixture.server->dispatch_for_test("GET", "/api/v1/sessions/missing/history", auth).status ==
        404);
    NX_CHECK(
        fixture.server->dispatch_for_test("GET", "/api/v1/sessions/missing/bogus", auth).status ==
        404);
    const std::filesystem::path sessions = fixture.root / "sessions";
    std::filesystem::create_directories(sessions / "s1");
    {
        std::ofstream manifest(sessions / "s1/session.json");
        manifest << R"({"id":"s1"})";
    }
    fixture.model->configure_context("run1", "suite1", (fixture.root / "run").string(),
                                     sessions.string(), "live");
    const auto session = fixture.server->dispatch_for_test("GET", "/api/v1/sessions/s1", auth);
    NX_CHECK(session.status == 200);
    const auto history =
        fixture.server->dispatch_for_test("GET", "/api/v1/sessions/s1/history", auth);
    NX_CHECK(history.status == 200);
    NX_CHECK(fixture.server->dispatch_for_test("GET", "/api/v1/sessions", auth).status == 200);

    // Metric routes: index, missing and live series payloads.
    NX_CHECK(fixture.server->dispatch_for_test("GET", "/api/v1/metrics", auth).status == 200);
    NX_CHECK(fixture.server->dispatch_for_test("GET", "/api/v1/metrics/missing", auth).status ==
             404);
    fixture.model->ingest_metric_frame(make_metric_frame("cpu.usage", 2000000000ULL),
                                       2000000000ULL);
    fixture.model->refresh(2000000000ULL);
    const auto series = fixture.server->dispatch_for_test("GET", "/api/v1/metrics/cpu.usage", auth);
    NX_CHECK(series.status == 200);
}

void test_tls_validation() {
    std::string error;
    if (observe::tls_available()) {
        NX_CHECK(!observe::validate_tls_pair("/nonexistent/cert.pem", "/nonexistent/key.pem", error)
                      .has_value());
        NX_CHECK(!error.empty());
    } else {
        NX_CHECK(!observe::validate_tls_pair("/tmp/cert", "/tmp/key", error).has_value());
        NX_CHECK(error.find("OpenSSL") != std::string::npos);
    }
    NX_CHECK(!observe::validate_tls_pair("/tmp/only-cert", "", error).has_value());
    NX_CHECK(observe::validate_tls_pair("", "", error).has_value());
    NX_CHECK(observe::is_loopback_host("127.0.0.1"));
    NX_CHECK(observe::is_loopback_host("localhost"));
    NX_CHECK(observe::is_loopback_host("::1"));
    NX_CHECK(!observe::is_loopback_host("0.0.0.0"));
    NX_CHECK(observe::constant_time_equal("abc", "abc"));
    NX_CHECK(!observe::constant_time_equal("abc", "abd"));
    NX_CHECK(!observe::constant_time_equal("abc", "abcd"));
}

struct ServerBody {
    observe::ObserveHttpServer* server;
    nexigen::core::Status on_start() noexcept { return {}; }
    void run(std::stop_token stop) noexcept { server->run(stop); }
};

void check_oversized_and_keepalive(std::uint16_t port) {
    const int oversized = connect_local(port);
    if (oversized >= 0) {
        std::string huge =
            "GET /" + std::string(5000, 'a') + " HTTP/1.1\r\nHost: localhost\r\n\r\n";
        static_cast<void>(send_all(oversized, huge));
        char raw[256];
        const ssize_t got = ::recv(oversized, raw, sizeof(raw), 0);
        NX_CHECK(got > 0 && std::string_view(raw, static_cast<std::size_t>(got)).find("400") !=
                                std::string_view::npos);
        ::close(oversized);
    }
    auto expect_bad_request = [&](const std::string& raw) {
        const int bad_fd = connect_local(port);
        NX_CHECK(bad_fd >= 0);
        if (bad_fd < 0) return;
        static_cast<void>(send_all(bad_fd, raw));
        char response[512];
        const ssize_t got = ::recv(bad_fd, response, sizeof(response), 0);
        NX_CHECK(got > 0 && std::string_view(response, static_cast<std::size_t>(got)).find("400") !=
                                std::string_view::npos);
        ::close(bad_fd);
    };
    expect_bad_request("GET /healthz HTTP/2.0\r\nHost: localhost\r\n\r\n");
    expect_bad_request("GET /healthz HTTP/1.1\r\nX: " + std::string(9000, 'x') + "\r\n\r\n");
    expect_bad_request("GET /healthz HTTP/1.1\r\nX: " + std::string(9000, 'x'));
    expect_bad_request("GET /healthz HTTP/1.1\r\nX: " + std::string(20000, 'x') + "\r\n\r\n");
    // Unauthorized network response renders the 401 status text.
    const int unauth = connect_local(port);
    if (unauth >= 0) {
        static_cast<void>(send_all(unauth, "GET /healthz HTTP/1.1\r\nHost: localhost\r\n"
                                           "Connection: close\r\n\r\n"));
        char response[512];
        const ssize_t got = ::recv(unauth, response, sizeof(response), 0);
        NX_CHECK(
            got > 0 &&
            std::string_view(response, static_cast<std::size_t>(got)).find("401 Unauthorized") !=
                std::string_view::npos);
        ::close(unauth);
    }
    const int fd = connect_local(port);
    NX_CHECK(fd >= 0);
    if (fd < 0) return;
    const std::string request =
        "GET /healthz HTTP/1.1\r\nHost: localhost\r\nAuthorization: Bearer secret-token\r\n"
        "Connection: keep-alive\r\n\r\n";
    NX_CHECK(send_all(fd, request));
    std::string buffer;
    ParsedResponse first{};
    NX_CHECK(read_response(fd, buffer, first));
    NX_CHECK(first.status == 200);
    NX_CHECK(first.body.find("observe.v1") != std::string::npos);
    NX_CHECK(send_all(fd, request));
    ParsedResponse second{};
    NX_CHECK(read_response(fd, buffer, second));
    NX_CHECK(second.status == 200);
    ::close(fd);
    DispatchFixture second_server{};
    second_server.config.listen_port = port;
    std::string bind_error;
    NX_CHECK(!second_server.server->bind_listener(bind_error).has_value());
}

bool recv_until_event(int fd, std::string& buffer, std::string_view marker, int attempts) {
    char chunk[2048];
    for (int attempt = 0; attempt < attempts; ++attempt) {
        if (buffer.find(marker) != std::string::npos) return true;
        const ssize_t got = ::recv(fd, chunk, sizeof(chunk), 0);
        if (got <= 0) break;
        buffer.append(chunk, static_cast<std::size_t>(got));
    }
    return buffer.find(marker) != std::string::npos;
}

void check_sse_stream(DispatchFixture& fixture, std::uint16_t port) {
    const int sse = connect_local(port);
    NX_CHECK(sse >= 0);
    if (sse < 0) return;
    const std::string request =
        "GET /api/v1/stream HTTP/1.1\r\nHost: localhost\r\nAuthorization: Bearer "
        "secret-token\r\nLast-Event-ID: bogus\r\n\r\n";
    NX_CHECK(send_all(sse, request));
    std::string buffer;
    NX_CHECK(read_until(sse, buffer, "\r\n\r\n"));
    NX_CHECK(buffer.find("200 OK") != std::string::npos);
    NX_CHECK(buffer.find("Content-Type: text/event-stream") != std::string::npos);
    NX_CHECK(buffer.find("Transfer-Encoding: chunked") != std::string::npos);
    NX_CHECK(buffer.find("Content-Length") == std::string::npos);
    NX_CHECK(recv_until_event(sse, buffer, "event: event", 10));
    NX_CHECK(buffer.find("schema_version") != std::string::npos);
    NX_CHECK(recv_until_event(sse, buffer, "event: resync_required", 10));
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    fixture.model->ingest_em(make_em("Running", 1000000000ULL), 1000000000ULL);
    fixture.model->refresh(1000000000ULL);
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    fixture.model->ingest_em(make_em("Terminating", 2000000000ULL), 2000000000ULL);
    fixture.model->refresh(2000000000ULL);
    NX_CHECK(recv_until_event(sse, buffer, "event: entity_delta", 60));
    NX_CHECK(recv_until_event(sse, buffer, "event: app_phase", 60));
    fixture.model->ingest_metric_frame(make_metric_frame("cpu.usage", 3000000000ULL),
                                       3000000000ULL);
    fixture.model->refresh(3000000000ULL);
    NX_CHECK(recv_until_event(sse, buffer, "event: metric_batch", 60));
    {
        std::ofstream append(fixture.root / "run/execution_manager.jsonl", std::ios::app);
        append << "{\"event\":\"two\"}\n";
    }
    NX_CHECK(recv_until_event(sse, buffer, "event: log_batch", 60));
    NX_CHECK(recv_until_event(sse, buffer, ": heartbeat", 60));
    fixture.log->log(observe::ObserveRole::Main, nexigen::core::LogLevel::Info, 99,
                     "sse-live-record");
    NX_CHECK(recv_until_event(sse, buffer, "event: observe_log", 30));
    NX_CHECK(buffer.find("sse-live-record") != std::string::npos);
    NX_CHECK(buffer.find("id:") != std::string::npos);
    for (int i = 0; i < 2050; ++i) {
        fixture.model->ring().publish_event(1U, 0U, static_cast<std::uint64_t>(i), 0U, {});
    }
    NX_CHECK(recv_until_event(sse, buffer, "event: gap", 60));
    const int send_slow = connect_local(port);
    if (send_slow >= 0) {
        static_cast<void>(send_all(send_slow, request));
        for (int i = 0; i < 100; ++i) {
            fixture.log->log(observe::ObserveRole::Main, nexigen::core::LogLevel::Info, 100,
                             "slow-client-record");
        }
        const int health = connect_local(port);
        if (health >= 0) {
            static_cast<void>(send_all(health,
                                       "GET /healthz HTTP/1.1\r\nHost: localhost\r\nAuthorization: "
                                       "Bearer secret-token\r\nConnection: close\r\n\r\n"));
            std::string health_buffer;
            ParsedResponse response{};
            NX_CHECK(read_response(health, health_buffer, response));
            NX_CHECK(response.status == 200);
            ::close(health);
        }
        ::close(send_slow);
    }
    check_sse_examples(buffer);
    ::close(sse);
}

void check_sse_client_limit(std::uint16_t port) {
    std::vector<int> sse_fds;
    const std::string request =
        "GET /api/v1/stream HTTP/1.1\r\nHost: localhost\r\nAuthorization: Bearer secret-token\r\n\r\n";
    for (int i = 0; i < 8; ++i) {
        const int fd = connect_local(port);
        if (fd < 0) break;
        if (!send_all(fd, request)) break;
        std::string buffer;
        if (!read_until(fd, buffer, "\r\n\r\n")) break;
        sse_fds.push_back(fd);
    }
    NX_CHECK(sse_fds.size() == 8U);
    const int extra = connect_local(port);
    if (extra >= 0) {
        static_cast<void>(send_all(extra, request));
        std::string response;
        NX_CHECK(read_until(extra, response, "\r\n\r\n"));
        NX_CHECK(response.find("503") != std::string::npos);
        ::close(extra);
    }
    for (const int fd : sse_fds)
        ::close(fd);
}

void check_client_limit(std::uint16_t port) {
    std::vector<int> idle_fds;
    for (int i = 0; i < 32; ++i) {
        const int idle = connect_local(port);
        if (idle >= 0) idle_fds.push_back(idle);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    const int extra = connect_local(port);
    if (extra >= 0) {
        static_cast<void>(send_all(extra, "GET /healthz HTTP/1.1\r\nHost: localhost\r\n\r\n"));
        char response[512];
        const ssize_t got = ::recv(extra, response, sizeof(response), 0);
        NX_CHECK(got > 0 && std::string_view(response, static_cast<std::size_t>(got)).find("503") !=
                                std::string_view::npos);
        ::close(extra);
    }
    for (const int idle : idle_fds)
        ::close(idle);
}

void test_live_socket_keepalive_and_sse() {
    // @scenario tools/nexigen-observe#One backend per host
    // @scenario tools/nexigen-observe#Default listener is loopback
    // @scenario observe/http-api#Resync uses a fresh cursor
    // @scenario observe/http-api#Oversized request is rejected
    // @scenario observe/http-api#SSE headers are correct
    // @scenario observe/http-api#Every event type is emitted with JSON data
    // @scenario observe/http-api#Idle connection receives a heartbeat comment
    // @scenario observe/http-api#Keep-alive handles sequential GETs
    // @scenario observe/http-api#Invalid resume header is ignored safely
    DispatchFixture fixture{};
    std::filesystem::create_directories(fixture.root / "run");
    {
        std::ofstream first(fixture.root / "run/execution_manager.jsonl");
        first << "{\"event\":\"one\"}\n";
    }
    fixture.model->configure_context("run1", "suite1", (fixture.root / "run").string(), "", "live");
    fixture.server->set_heartbeat_interval_ms_for_test(100U);
    std::string error;
    NX_CHECK(fixture.server->bind_listener(error).has_value());
    fixture.model->set_ready(true);
    nexigen::runtime::WorkerThread<ServerBody> worker;
    NX_CHECK(
        worker.start(nexigen::runtime::ThreadSpec{}, ServerBody{fixture.server.get()}).has_value());
    const std::uint16_t port = fixture.server->bound_port();
    NX_CHECK(port != 0U);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    check_oversized_and_keepalive(port);
    check_sse_stream(fixture, port);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    check_sse_client_limit(port);
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    check_client_limit(port);
    worker.stop();
    fixture.server->close();
}

void test_concurrent_live_reads() {
    DispatchFixture fixture{};
    std::string error;
    NX_CHECK(fixture.server->bind_listener(error).has_value());
    fixture.model->set_ready(true);
    nexigen::runtime::WorkerThread<ServerBody> worker;
    NX_CHECK(
        worker.start(nexigen::runtime::ThreadSpec{}, ServerBody{fixture.server.get()}).has_value());
    const std::uint16_t port = fixture.server->bound_port();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    std::atomic<bool> stop{false};
    std::thread writer([&]() {
        std::uint64_t seq = 1;
        while (!stop.load(std::memory_order_relaxed)) {
            nexigen::exec::SuiteStatusSnapshot em{};
            em.version = nexigen::exec::kSuiteStatusVersion;
            em.app_count = 1;
            em.set_run_id("run1");
            em.mono_ns = seq * 1000000000ULL;
            em.suite_state = nexigen::exec::SuiteState::Running;
            em.pid = 0;
            em.apps[0].set_app("app1");
            em.apps[0].set_instance("app1");
            em.apps[0].state = nexigen::contracts::AppState::Running;
            em.apps[0].phase = nexigen::contracts::ApplicationPhase::Running;
            em.apps[0].set_phase_reported(true);
            fixture.model->ingest_em(em, seq * 1000000000ULL);
            fixture.model->refresh(seq * 1000000000ULL);
            ++seq;
        }
    });
    for (int i = 0; i < 12; ++i) {
        const int fd = connect_local(port);
        if (fd < 0) continue;
        const std::string request =
            "GET /api/v1/overview HTTP/1.1\r\nHost: localhost\r\nAuthorization: Bearer "
            "secret-token\r\nConnection: close\r\n\r\n";
        NX_CHECK(send_all(fd, request));
        std::string buffer;
        ParsedResponse response{};
        NX_CHECK(read_response(fd, buffer, response));
        NX_CHECK(response.status == 200);
        ::close(fd);
    }
    stop.store(true, std::memory_order_relaxed);
    writer.join();
    worker.stop();
    fixture.server->close();
}

} // namespace

int main() {
    test_sse_queue();
    test_dispatch_routes_and_auth();
    test_dispatch_extra_routes_and_errors();
    test_tls_validation();
    test_live_socket_keepalive_and_sse();
    test_concurrent_live_reads();
    if (g_failures != 0) {
        std::fprintf(stderr, "observe_http_tests: %d/%d checks failed\n", g_failures, g_checks);
        return 1;
    }
    std::printf("observe_http_tests: %d checks passed\n", g_checks);
    return 0;
}
