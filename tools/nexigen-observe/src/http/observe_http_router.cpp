// nexigen::observe — private HTTP request parsing, routing and response formatting.
#include "observe_http_router.hpp"

#include <cctype>
#include <cstdint>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nexigen/observe/api_error.hpp>
#include <nexigen/observe/assets.hpp>
#include <nexigen/observe/json_helpers.hpp>
#include <nexigen/observe/observe_envelope.hpp>
#include <nexigen/observe/observe_security.hpp>

namespace nexigen::observe::detail {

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

bool parse_query_values(std::string_view raw, QueryParams& query) {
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
    return parse_query_values(target.substr(question + 1U), query);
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

std::string format_response(const DispatchResult& response, bool keep_alive) {
    std::string raw =
        "HTTP/1.1 " + std::to_string(response.status) + " " + status_text(response.status) + "\r\n";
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
    return raw;
}

bool parse_request_head(const std::string& block, std::string& method, std::string& target,
                        std::string& version, HeaderList& headers) {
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

bool compute_keep_alive(const std::string& version, const HeaderList& headers) {
    const std::string connection = lower(header_value(headers, "Connection"));
    if (connection.find("close") != std::string::npos) {
        return false;
    }
    if (connection.find("keep-alive") != std::string::npos) {
        return true;
    }
    return version == "HTTP/1.1";
}

HttpRouter::HttpRouter(const ObserveConfig& config, LiveModel& model, ObserveLog& log) noexcept
    : config_(config), model_(model), log_(log) {}

bool HttpRouter::authorized(const HeaderList& headers) const noexcept {
    if (config_.auth_token.empty()) {
        return true;
    }
    const std::string auth = header_value(headers, "Authorization");
    const std::string prefix = "Bearer ";
    if (auth.size() <= prefix.size() || auth.compare(0U, prefix.size(), prefix) != 0) {
        return false;
    }
    return constant_time_equal(std::string_view(auth).substr(prefix.size()), config_.auth_token);
}

DispatchResult HttpRouter::handle_basic_routes(std::string_view path) const {
    DispatchResult none{};
    none.status = 0;
    if (path == "/healthz") {
        const nlohmann::json payload = model_.health_json();
        const int status = model_.ready() ? 200 : 503;
        return json_response(status, payload, model_);
    }
    if (path == "/metrics") {
        return error_response(404, "not_found", "route not found");
    }
    if (path == "/api/v1/overview") {
        return json_response(200, model_.overview_json(), model_);
    }
    if (path == "/api/v1/host") {
        return json_response(200, model_.host_json(), model_);
    }
    if (path == "/api/v1/host/interrupts" || path == "/api/v1/host/sensors" ||
        path == "/api/v1/host/inventory") {
        return json_response(200, model_.host_json(), model_);
    }
    if (path == "/api/v1/scheduling") {
        return json_response(200, model_.scheduling_json(), model_);
    }
    return none;
}

DispatchResult HttpRouter::handle_logs_route(const QueryParams& query) const {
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
    return json_response(200, model_.logs_json(limit, level, source, since_ns, until_ns), model_);
}

DispatchResult HttpRouter::handle_observe_logs_route(const QueryParams& query) const {
    std::uint64_t after_seq = 0U;
    if (query.values.contains("after_seq") && !parse_u64(query.values.at("after_seq"), after_seq)) {
        return error_response(400, "bad_request", "invalid after_seq");
    }
    core::LogLevel min_level = core::LogLevel::Verbose;
    if (query.values.contains("level") && !parse_min_level(query.values.at("level"), min_level)) {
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
        model_.observe_logs_json(log_, after_seq, min_level, static_cast<std::uint32_t>(limit)),
        model_);
}

DispatchResult HttpRouter::handle_log_routes(std::string_view path,
                                             const QueryParams& query) const {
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

DispatchResult HttpRouter::handle_suite_routes(std::string_view path) const {
    DispatchResult none{};
    none.status = 0;
    if (path == "/api/v1/suites") {
        return json_response(200, model_.suites_json(), model_);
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
        const nlohmann::json payload = model_.suite_json(rest);
        return payload.empty() ? error_response(404, "not_found", "suite not found")
                               : json_response(200, payload, model_);
    }
    const std::string suite = rest.substr(0U, apps_pos);
    const std::string app_rest = rest.substr(apps_pos + 6U);
    const std::size_t slash = app_rest.find('/');
    const std::string app = slash == std::string::npos ? app_rest : app_rest.substr(0U, slash);
    const std::string section = slash == std::string::npos ? "" : app_rest.substr(slash + 1U);
    const nlohmann::json payload = model_.app_json(suite, app, section);
    return payload.empty() ? error_response(404, "not_found", "application not found")
                           : json_response(200, payload, model_);
}

DispatchResult HttpRouter::handle_session_routes(std::string_view path) const {
    DispatchResult none{};
    none.status = 0;
    if (path == "/api/v1/sessions") {
        return json_response(200, model_.sessions_json(), model_);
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
        payload = model_.session_json(id);
    } else if (suffix == "history") {
        payload = model_.session_history_json(id);
    } else {
        return error_response(404, "not_found", "route not found");
    }
    return payload.empty() ? error_response(404, "not_found", "session not found")
                           : json_response(200, payload, model_);
}

DispatchResult HttpRouter::handle_metric_routes(std::string_view path) const {
    DispatchResult none{};
    none.status = 0;
    if (path == "/api/v1/metrics") {
        return json_response(200, model_.metrics_json(), model_);
    }
    const std::string prefix = "/api/v1/metrics/";
    if (path.rfind(prefix, 0U) != 0U) {
        return none;
    }
    const nlohmann::json payload = model_.metric_series_json(path.substr(prefix.size()));
    return payload.empty() ? error_response(404, "not_found", "series not found")
                           : json_response(200, payload, model_);
}

DispatchResult HttpRouter::dispatch(std::string_view method, std::string_view target,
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
    const DispatchResult handlers[] = {handle_basic_routes(path), handle_log_routes(path, query),
                                       handle_suite_routes(path), handle_session_routes(path),
                                       handle_metric_routes(path)};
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

HttpTestResponse HttpRouter::dispatch_for_test(
    std::string_view method, std::string_view target,
    const std::vector<std::pair<std::string, std::string>>& headers) const {
    HeaderList list;
    for (const auto& [key, value] : headers) {
        list.emplace_back(key, value);
    }
    const DispatchResult result = dispatch(method, target, list, false);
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

} // namespace nexigen::observe::detail
