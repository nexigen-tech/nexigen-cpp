// nexigen::tools::probe — unprivileged protocol client session helpers.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/core/serialization_mandate.hpp>
#include <nexigen/tools/probe/protocol/probe_hello_ack.hpp>
#include <nexigen/tools/probe/protocol/probe_frame_header.hpp>
#include <nexigen/tools/probe/protocol/probe_health_status.hpp>
#include <nexigen/tools/probe/protocol/probe_request.hpp>
#include <nexigen/tools/probe/protocol/probe_response.hpp>

namespace nexigen::tools::probe {

/// @brief Typed unprivileged client availability state.
enum class ProbeClientAvailability : std::uint8_t {
    Absent,          ///< No probe binary/socket.
    Disabled,        ///< Probe disabled.
    Unauthorized,    ///< Token rejected.
    VersionMismatch, ///< Incompatible protocol major version.
    Unavailable,     ///< Socket/permission/transport unavailable.
    Degraded,        ///< Connected but at least one source degraded.
    Connected        ///< Connected with healthy sources.
};

/// @brief Canonical name of a client availability state.
[[nodiscard]] constexpr std::string_view to_string(ProbeClientAvailability value) noexcept {
    switch (value) {
        case ProbeClientAvailability::Absent:          return "absent";
        case ProbeClientAvailability::Disabled:        return "disabled";
        case ProbeClientAvailability::Unauthorized:    return "unauthorized";
        case ProbeClientAvailability::VersionMismatch: return "version_mismatch";
        case ProbeClientAvailability::Unavailable:     return "unavailable";
        case ProbeClientAvailability::Degraded:        return "degraded";
        case ProbeClientAvailability::Connected:       return "connected";
    }
    return "unavailable";
}

/// @brief Parse a canonical availability name.
[[nodiscard]] inline bool from_string(std::string_view name,
                                      ProbeClientAvailability& out) noexcept {
    if (name == "absent") {
        out = ProbeClientAvailability::Absent;
        return true;
    }
    if (name == "disabled") {
        out = ProbeClientAvailability::Disabled;
        return true;
    }
    if (name == "unauthorized") {
        out = ProbeClientAvailability::Unauthorized;
        return true;
    }
    if (name == "version_mismatch") {
        out = ProbeClientAvailability::VersionMismatch;
        return true;
    }
    if (name == "unavailable") {
        out = ProbeClientAvailability::Unavailable;
        return true;
    }
    if (name == "degraded") {
        out = ProbeClientAvailability::Degraded;
        return true;
    }
    if (name == "connected") {
        out = ProbeClientAvailability::Connected;
        return true;
    }
    return false;
}

/// @brief ADL JSON writer for availability.
void to_json(nlohmann::json& j, ProbeClientAvailability value);
/// @brief ADL JSON reader for availability.
void from_json(const nlohmann::json& j, ProbeClientAvailability& value) noexcept;

/// @brief Mapping from protocol/connect errors to availability.
/// @param error Error code to classify.
/// @return Typed availability state.
[[nodiscard]] ProbeClientAvailability
probe_availability_from_error(protocol::ProbeErrorCode error) noexcept;

/// @brief Bounded reconnection backoff (milliseconds).
/// @param attempt Zero-based attempt counter.
/// @return Backoff in 100..5000 ms.
[[nodiscard]] std::uint32_t probe_reconnect_backoff_ms(std::uint32_t attempt) noexcept;

/// @brief Client connection configuration.
struct ProbeClientConfig {
    std::string socket_path{"/run/nexigen-probe/probe.sock"}; ///< Unix socket path.
    std::string token_file{};                                 ///< Auth token file path.
    std::string client_id{"nexigen-probe-cli"};               ///< Client id.
    std::uint32_t timeout_ms = 2000; ///< Connect/handshake/request timeout.
    std::uint16_t version_major = 1; ///< Requested protocol major.
    std::uint16_t version_minor = 0; ///< Requested protocol minor.
};

/// @brief Client-side codec/session helper (used by CLI and bridge contract).
class ProbeClientSession {
public:
    ProbeClientSession() = default;
    ~ProbeClientSession();
    ProbeClientSession(const ProbeClientSession&) = delete;
    ProbeClientSession& operator=(const ProbeClientSession&) = delete;

    /// @brief Connect and perform the authenticated handshake.
    /// @param config Connection settings.
    /// @return Handshake acknowledgement or typed protocol error.
    [[nodiscard]] nexigen::core::Result<protocol::ProbeHelloAck, protocol::ProbeErrorCode>
    connect(const ProbeClientConfig& config);

    /// @brief Close the connection.
    void close() noexcept;

    /// @brief Current availability state.
    [[nodiscard]] ProbeClientAvailability availability() const noexcept { return availability_; }
    /// @brief Update availability from a decoded probe health snapshot.
    /// @param health Latest health status received from the probe.
    void update_availability_from_health(const protocol::ProbeHealthStatus& health) noexcept;
    /// @brief Whether the socket transport is still open.
    [[nodiscard]] bool is_open() const noexcept { return fd_ >= 0; }
    /// @brief Negotiated handshake acknowledgement.
    [[nodiscard]] const protocol::ProbeHelloAck& ack() const noexcept { return ack_; }

    /// @brief Send a request and wait for its correlated response.
    /// @param request Request (request_id auto-assigned when zero).
    /// @param cold_payload Destination for optional cold response payload bytes.
    /// @return Correlated response header or protocol error.
    [[nodiscard]] nexigen::core::Result<protocol::ProbeResponse, protocol::ProbeErrorCode>
    request(protocol::ProbeRequest request, std::vector<std::uint8_t>& cold_payload);

    /// @brief Receive one server-pushed frame.
    /// @param timeout_ms Poll timeout in milliseconds.
    /// @param payload Destination payload bytes.
    /// @return Frame header or protocol error.
    [[nodiscard]] nexigen::core::Result<protocol::ProbeFrameHeader, protocol::ProbeErrorCode>
    receive(std::uint32_t timeout_ms, std::vector<std::uint8_t>& payload);

    /// @brief Send a read-only Bye request.
    [[nodiscard]] nexigen::core::Result<void, protocol::ProbeErrorCode> bye();

private:
    int fd_ = -1;
    ProbeClientAvailability availability_ = ProbeClientAvailability::Unavailable;
    protocol::ProbeHelloAck ack_{};
    std::uint32_t max_payload_bytes_ = 65536;
    std::uint64_t next_request_id_ = 1;
    std::uint64_t next_sequence_ = 1;
};

} // namespace nexigen::tools::probe

template <>
struct std::formatter<nexigen::tools::probe::ProbeClientAvailability>
    : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(nexigen::tools::probe::ProbeClientAvailability value, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::tools::probe::to_string(value),
                                                        ctx);
    }
};
