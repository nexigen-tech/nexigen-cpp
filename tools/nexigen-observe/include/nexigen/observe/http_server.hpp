// nexigen::observe — tool-local epoll HTTP/1.1 + SSE server.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nexigen/core/result.hpp>
#include <nexigen/observe/live_model.hpp>
#include <nexigen/observe/observe_config.hpp>
#include <nexigen/observe/observe_log.hpp>

namespace nexigen::observe {

/// @brief One synchronous test response produced by the dispatcher.
struct HttpTestResponse {
    int status{500};
    std::string content_type{};
    std::string body{};
    std::vector<std::pair<std::string, std::string>> headers{};
};

/// @brief Whether an idle SSE client is due for a heartbeat comment (15 s).
[[nodiscard]] constexpr bool sse_heartbeat_due(std::uint64_t now_ms,
                                               std::uint64_t last_ms) noexcept {
    return now_ms >= last_ms && now_ms - last_ms >= 15000U;
}

/// @brief Bounded read-only HTTP/SSE server with optional auth and TLS.
class ObserveHttpServer {
public:
    ObserveHttpServer(const ObserveConfig& config, LiveModel& model, ObserveLog& log);
    ~ObserveHttpServer();
    ObserveHttpServer(const ObserveHttpServer&) = delete;
    ObserveHttpServer& operator=(const ObserveHttpServer&) = delete;

    /// @brief Validate TLS pair, bind/listen, and create the epoll loop.
    [[nodiscard]] core::Status bind_listener(std::string& error);
    /// @brief Bound port (valid after bind_listener; supports test port 0).
    [[nodiscard]] std::uint16_t bound_port() const noexcept;
    /// @brief Run the epoll loop until `stop` is requested.
    void run(std::stop_token stop) noexcept;
    /// @brief Signal stop and wake the loop.
    void request_stop() noexcept;
    /// @brief Close listener and all clients.
    void close() noexcept;
    /// @brief Test hook: shorten the SSE heartbeat interval (default 15000 ms).
    void set_heartbeat_interval_ms_for_test(std::uint64_t ms) noexcept;
    /// @brief Synchronous route dispatch for unit tests (no socket).
    [[nodiscard]] HttpTestResponse
    dispatch_for_test(std::string_view method, std::string_view target,
                      const std::vector<std::pair<std::string, std::string>>& headers) const;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace nexigen::observe
