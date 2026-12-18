// nexigen::hub — socket-free HTTP routing and response construction
// (change hub-http-server-decompose; spec hub/http-api).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace nexigen::hub {

class Discovery;
class StreamManager;

namespace detail {

/// @brief Shared HTTP request, client and timer limits.
namespace http_limits {

inline constexpr std::size_t max_request_line_bytes = std::size_t{4} * 1024U;
inline constexpr std::size_t max_header_bytes = std::size_t{8} * 1024U;
inline constexpr std::size_t max_request_bytes = max_request_line_bytes + max_header_bytes + 4U;
inline constexpr std::size_t max_client_output_bytes = std::size_t{1} * 1024U * 1024U;
inline constexpr std::size_t max_clients = 64;
inline constexpr std::uint64_t heartbeat_interval_ns = 15ULL * 1'000'000'000ULL;
inline constexpr std::uint64_t refresh_interval_ns = 1ULL * 1'000'000'000ULL;

} // namespace http_limits

/// @brief Result of checking one buffered request frame's size bounds.
enum class RequestFrameStatus : std::uint8_t {
    Incomplete,          ///< Header terminator not received yet.
    Ready,               ///< A bounded complete request header block is present.
    RequestLineTooLarge, ///< Request line exceeds `max_request_line_bytes`.
    HeadersTooLarge,     ///< Header block exceeds `max_header_bytes`.
};

/// @brief Frame inspection outcome for the transport read buffer.
struct RequestFrame {
    RequestFrameStatus status{RequestFrameStatus::Incomplete}; ///< Bounded framing outcome.
    std::size_t frame_bytes{0}; ///< Bytes to consume when `status == Ready`.
};

/// @brief Inspect the buffered request for the first complete header block.
[[nodiscard]] RequestFrame inspect_request_frame(std::string_view input) noexcept;

/// @brief Formatting-ready HTTP response value; no socket or client state.
struct HttpResponse {
    int status{200};                 ///< Status code.
    std::string_view reason{};       ///< Reason phrase.
    std::string_view content_type{}; ///< Content-Type value.
    std::string body{};              ///< Response body bytes.
    bool keep_alive{false};          ///< Whether the connection stays open.
};

/// @brief Construct a bounded JSON error response.
[[nodiscard]] HttpResponse json_error_response(int status, std::string_view reason,
                                               std::string_view error) noexcept;

/// @brief Append a complete HTTP/1.1 response (headers and body) to `output`.
void append_response(std::string& output, const HttpResponse& response);

/// @brief SSE request descriptor extracted from `/api/events`.
struct SseRequest {
    std::string tree_topic{};    ///< Decoded `tree` query value.
    std::string stream{};        ///< Decoded `stream` query value.
    std::string since{};         ///< Decoded `since` query value.
    std::string last_event_id{}; ///< Trimmed `Last-Event-ID` header value.
};

/// @brief Whether a route produced a complete response or an SSE request.
enum class RouteKind : std::uint8_t {
    Response, ///< `response` is populated.
    Sse,      ///< `sse` is populated; the SSE hub owns session handling.
};

/// @brief Outcome of matching and handling one HTTP request.
struct RouteResult {
    RouteKind kind{RouteKind::Response}; ///< Which member is populated.
    HttpResponse response{};             ///< Non-SSE response.
    SseRequest sse{};                    ///< SSE start descriptor.
};

/// @brief Parse and route one complete request without sockets or epoll.
///
/// Non-SSE handlers read `discovery`/`streaming` in read-only fashion and
/// return the response to be written by the transport. `/api/events` returns
/// an `SseRequest` descriptor for the SSE hub; query/header semantics and
/// keep-alive parsing stay byte-identical to the original server.
[[nodiscard]] RouteResult route_request(const Discovery& discovery, const StreamManager& streaming,
                                        std::string_view request) noexcept;

} // namespace detail

} // namespace nexigen::hub
