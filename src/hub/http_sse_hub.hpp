// nexigen::hub — socket-free SSE session/protocol hub
// (change hub-http-server-decompose; spec hub/http-api).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>

#include "http_router.hpp"

namespace nexigen::hub {

class Discovery;
class StreamManager;

namespace detail {

/// @brief Whether an SSE session must stay open or be closed by transport.
enum class SseDecision : std::uint8_t {
    Keep,  ///< Session remains healthy.
    Close, ///< Overflow or backpressure requires the transport to close it.
};

/// @brief Outcome of opening an `/api/events` session.
enum class SseOpenStatus : std::uint8_t {
    Opened,        ///< Session created and headers/initial frames appended.
    UnknownStream, ///< Requested stream id is absent; transport answers 404.
};

/// @brief Session identifier plus open outcome.
struct SseOpenResult {
    SseOpenStatus status{SseOpenStatus::UnknownStream}; ///< Open outcome.
    std::uint64_t session{0};                           ///< Non-zero session id when opened.
};

/// @brief Owns SSE sessions, replay framing, live delivery and heartbeats.
///
/// The hub never sees sockets, epoll or client fd state: callers pass an
/// in-memory output string and act on the returned close/keep decision.
class SseHub {
public:
    /// @brief Bind the hub to the control-plane objects it reads/subscribes.
    SseHub(Discovery& discovery, StreamManager& streaming) noexcept;

    /// @brief Unsubscribe any remaining sessions.
    ~SseHub();

    /// @brief Deleted: the hub owns subscriber registrations.
    SseHub(const SseHub&) = delete;

    /// @brief Deleted: the hub owns subscriber registrations.
    SseHub& operator=(const SseHub&) = delete;

    /// @brief Open an SSE session, validate the stream and append initial frames.
    [[nodiscard]] SseOpenResult open(const SseRequest& request, std::string& output) noexcept;

    /// @brief Deliver tree changes or live records for one session.
    [[nodiscard]] SseDecision dispatch_live(std::uint64_t session, std::string& output) noexcept;

    /// @brief Append a heartbeat when the session's interval elapsed.
    void heartbeat(std::uint64_t session, std::uint64_t now_ns, std::string& output) noexcept;

    /// @brief Unsubscribe and remove one session; unknown ids are ignored.
    void close(std::uint64_t session) noexcept;

    /// @brief Number of live SSE sessions.
    [[nodiscard]] std::size_t session_count() const noexcept { return sessions_.size(); }

private:
    /// @brief Per-connection SSE protocol state.
    struct Session {
        bool tree_topic{false};              ///< Follow discovery tree changes.
        std::uint64_t subscriber{0};         ///< StreamManager subscriber id (0 for tree).
        std::uint64_t last_tree_revision{0}; ///< Last pushed tree revision.
        std::uint64_t last_heartbeat_ns{0};  ///< Last heartbeat timestamp.
    };

    Discovery& discovery_;
    StreamManager& streaming_;
    std::unordered_map<std::uint64_t, Session> sessions_{};
    std::uint64_t next_session_{1};
};

} // namespace detail

} // namespace nexigen::hub
