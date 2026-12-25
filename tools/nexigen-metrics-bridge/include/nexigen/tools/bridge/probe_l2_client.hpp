// nexigen::tools::bridge — unprivileged probe L2 client
// (change nexigen-metrics-bridge; design D5; spec observe/probe-protocol).
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/core/result.hpp>
#include <nexigen/tools/probe/protocol/probe_batch.hpp>
#include <nexigen/tools/probe/protocol/probe_frame_header.hpp>
#include <nexigen/tools/probe/protocol/probe_error_code.hpp>
#include <nexigen/tools/probe/protocol/probe_gap_marker.hpp>
#include <nexigen/tools/probe/protocol/probe_health_status.hpp>
#include <nexigen/tools/probe/protocol/probe_hello_ack.hpp>
#include <nexigen/tools/probe/protocol/probe_request.hpp>

namespace nexigen::tools::bridge {

namespace protocol = ::nexigen::tools::probe::protocol;

/// @brief Typed L2 probe availability state.
enum class L2Availability : std::uint8_t {
    Disabled,        ///< No probe socket configured.
    Absent,          ///< Socket absent/refused.
    Unauthorized,    ///< Token file missing/rejected.
    VersionMismatch, ///< Incompatible protocol major.
    Unavailable,     ///< Transport/permission/read failure.
    Degraded,        ///< Connected with degraded source health.
    Connected,       ///< Connected and subscribed.
};

/// @brief Decoded event received from the probe stream.
struct ProbeEvent {
    enum class Kind : std::uint8_t { None, Batch, Health, Gap, Other };
    Kind kind{Kind::None};
    protocol::ProbeBatch batch{};
    protocol::ProbeHealthStatus health{};
    protocol::ProbeGapMarker gap{};
};

/// @brief Client-side probe connection over a read-only Unix socket.
class ProbeL2Client {
public:
    /// @brief Configure connection endpoints.
    /// @param socket_path Probe Unix socket; empty disables L2.
    /// @param token_file Token file path (read-only, never logged).
    /// @param client_id Bounded client identity.
    ProbeL2Client(std::string socket_path, std::string token_file,
                  std::string client_id = "nexigen-metrics-bridge");

    ProbeL2Client(const ProbeL2Client&) = delete;
    ProbeL2Client& operator=(const ProbeL2Client&) = delete;
    ~ProbeL2Client();

    /// @brief Whether L2 is configured (non-empty socket path).
    [[nodiscard]] bool configured() const noexcept { return !socket_path_.empty(); }
    /// @brief Whether the socket transport is open and subscribed.
    [[nodiscard]] bool connected() const noexcept { return subscribed_ && fd_ >= 0; }
    /// @brief Current availability state.
    [[nodiscard]] L2Availability availability() const noexcept { return availability_; }
    /// @brief Last handshake acknowledgement when connected.
    [[nodiscard]] const protocol::ProbeHelloAck& acknowledgement() const noexcept { return ack_; }

    /// @brief Connect, authenticate, negotiate version, and subscribe.
    /// @return Success when subscribed; `InvalidArgument` for unsupported
    ///         configuration, or a mapped transport/authentication error.
    [[nodiscard]] core::Status connect_and_subscribe() noexcept;

    /// @brief Close the connection (best-effort Bye when subscribed).
    void disconnect() noexcept;

    /// @brief Receive at most one decoded probe event.
    /// @param timeout_ms Poll timeout in milliseconds.
    /// @param out Destination decoded event.
    /// @return Success (including `Kind::None` on timeout), or an error after
    ///         closing the connection on transport/protocol failure.
    [[nodiscard]] core::Status receive(std::uint32_t timeout_ms, ProbeEvent& out) noexcept;

    /// @brief Bounded reconnect backoff in milliseconds.
    /// @param attempt Zero-based attempt number.
    /// @return Backoff in 100..5000 ms.
    [[nodiscard]] static std::uint32_t reconnect_backoff_ms(std::uint32_t attempt) noexcept;

    /// @brief Canonical name of an availability state.
    [[nodiscard]] static std::string_view availability_name(L2Availability value) noexcept;

    /// @brief Cold-path diagnostic rendering with token path redacted.
    [[nodiscard]] std::string to_string() const;

private:
    [[nodiscard]] core::Status open_and_connect(std::string& token) noexcept;
    [[nodiscard]] core::Status prepare_hello_frame(const std::string& token,
                                                   std::vector<std::uint8_t>& frame) noexcept;
    [[nodiscard]] core::Status send_hello_frame(const std::uint8_t* data,
                                                std::size_t size) noexcept;
    [[nodiscard]] core::Status
    handle_hello_response(const protocol::ProbeFrameHeader& header,
                          const std::vector<std::uint8_t>& payload) noexcept;
    [[nodiscard]] core::Status handle_hello_ack(const std::vector<std::uint8_t>& payload) noexcept;
    [[nodiscard]] core::Status
    handle_error_response(const std::vector<std::uint8_t>& payload) noexcept;
    [[nodiscard]] core::Status perform_handshake() noexcept;
    [[nodiscard]] core::Status subscribe() noexcept;
    [[nodiscard]] core::Status send_all(const std::uint8_t* data, std::size_t size) noexcept;
    [[nodiscard]] core::Result<protocol::ProbeFrameHeader, protocol::ProbeErrorCode>
    receive_frame(std::uint32_t timeout_ms, std::vector<std::uint8_t>& payload) noexcept;

    std::string socket_path_{};
    std::string token_file_{};
    std::string client_id_{"nexigen-metrics-bridge"};
    int fd_{-1};
    bool subscribed_{false};
    L2Availability availability_{L2Availability::Disabled};
    protocol::ProbeHelloAck ack_{};
    std::uint32_t max_payload_bytes_{65536U};
    std::uint64_t next_request_id_{1};
    std::uint64_t next_sequence_{1};
    std::vector<std::uint8_t> rx_frame_{};
    std::vector<std::uint8_t> rx_payload_{};
};

} // namespace nexigen::tools::bridge
