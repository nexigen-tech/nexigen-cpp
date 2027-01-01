// nexigen::observe — private HTTP request parsing, routing and response formatting.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "nexigen/observe/http_server.hpp"
#include "nexigen/observe/live_model.hpp"
#include "nexigen/observe/observe_config.hpp"
#include "nexigen/observe/observe_log.hpp"

namespace nexigen::observe::detail {

inline constexpr std::size_t kMaxRequestLine = 4096U;
inline constexpr std::size_t kMaxHeaders = 8192U;
inline constexpr std::size_t kMaxUrl = 2048U;
inline constexpr std::size_t kMaxHttpClients = 32U;
inline constexpr std::size_t kMaxSseClients = 8U;
inline constexpr std::size_t kMaxOutputBuffer = 65536U;

using HeaderList = std::vector<std::pair<std::string, std::string>>;

struct QueryParams {
    std::map<std::string, std::string> values{};
};

struct DispatchResult {
    int status{200};
    HeaderList headers{};
    std::string body{};
    bool sse{false};
    bool close{false};
};

std::string trim(std::string_view text);
std::string header_value(const HeaderList& headers, std::string_view name);
bool parse_u64(std::string_view text, std::uint64_t& out) noexcept;
DispatchResult error_response(int status, std::string code, std::string message);
void add_security_headers(HeaderList& headers, bool csp);
std::string format_response(const DispatchResult& response, bool keep_alive);
bool parse_request_head(const std::string& block, std::string& method, std::string& target,
                        std::string& version, HeaderList& headers);
bool compute_keep_alive(const std::string& version, const HeaderList& headers);

/// @brief Socket-free request router over the read-only model and observe log.
class HttpRouter {
public:
    HttpRouter(const ObserveConfig& config, LiveModel& model, ObserveLog& log) noexcept;
    DispatchResult dispatch(std::string_view method, std::string_view target,
                            const HeaderList& headers, bool allow_sse) const;
    HttpTestResponse
    dispatch_for_test(std::string_view method, std::string_view target,
                      const std::vector<std::pair<std::string, std::string>>& headers) const;

private:
    bool authorized(const HeaderList& headers) const noexcept;
    DispatchResult handle_basic_routes(std::string_view path) const;
    DispatchResult handle_logs_route(const QueryParams& query) const;
    DispatchResult handle_observe_logs_route(const QueryParams& query) const;
    DispatchResult handle_log_routes(std::string_view path, const QueryParams& query) const;
    DispatchResult handle_suite_routes(std::string_view path) const;
    DispatchResult handle_session_routes(std::string_view path) const;
    DispatchResult handle_metric_routes(std::string_view path) const;

    const ObserveConfig& config_;
    LiveModel& model_;
    ObserveLog& log_;
};

} // namespace nexigen::observe::detail
