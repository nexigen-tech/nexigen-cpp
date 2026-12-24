// nexigen::tools::probe — unprivileged protocol client session helpers.
#include "nexigen/tools/probe/probe_client.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <optional>
#include <poll.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/json_field.hpp>
#include <nexigen/tools/probe/protocol/probe_auth.hpp>
#include <nexigen/tools/probe/protocol/probe_codec.hpp>
#include <nexigen/tools/probe/protocol/probe_message_kind.hpp>

namespace nexigen::tools::probe {

namespace {
namespace proto = protocol;

bool send_all(int fd, const std::uint8_t* data, std::size_t size) noexcept {
    std::size_t offset = 0;
    while (offset < size) {
        const ssize_t sent = ::send(fd, data + offset, size - offset, MSG_NOSIGNAL);
        if (sent < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (sent == 0) return false;
        offset += static_cast<std::size_t>(sent);
    }
    return true;
}

std::uint64_t generate_client_nonce() noexcept {
    std::uint64_t nonce = 0;
    if (::getrandom(&nonce, sizeof(nonce), GRND_NONBLOCK) == static_cast<ssize_t>(sizeof(nonce)) &&
        nonce != 0) {
        return nonce;
    }
    struct timespec ts{};
    static_cast<void>(::clock_gettime(CLOCK_MONOTONIC, &ts));
    nonce =
        (static_cast<std::uint64_t>(ts.tv_sec) << 32U) ^ static_cast<std::uint64_t>(ts.tv_nsec) ^
        (static_cast<std::uint64_t>(::getpid()) << 16U) ^ static_cast<std::uint64_t>(::geteuid());
    return nonce != 0 ? nonce : 1ULL;
}

bool wait_fd(int fd, short events, std::uint32_t timeout_ms) noexcept {
    struct pollfd pfd{};
    pfd.fd = fd;
    pfd.events = events;
    int result = 0;
    do {
        result = ::poll(&pfd, 1, static_cast<int>(timeout_ms));
    } while (result < 0 && errno == EINTR);
    return result > 0 && (pfd.revents & events) != 0;
}

bool read_token_file(const std::string& path, std::string& token,
                     ProbeClientAvailability& availability) {
    const int token_fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (token_fd < 0) {
        availability = ProbeClientAvailability::Unavailable;
        return false;
    }
    std::array<char, 4097> token_buffer{};
    const ssize_t token_read = ::read(token_fd, token_buffer.data(), 4096);
    static_cast<void>(::close(token_fd));
    if (token_read <= 0) {
        availability = ProbeClientAvailability::Unauthorized;
        return false;
    }
    token.assign(token_buffer.data(), static_cast<std::size_t>(token_read));
    while (!token.empty() && (token.back() == '\n' || token.back() == '\r' || token.back() == ' ' ||
                              token.back() == '\t')) {
        token.pop_back();
    }
    if (token.empty()) {
        availability = ProbeClientAvailability::Unauthorized;
        return false;
    }
    return true;
}

nexigen::core::Result<int, proto::ProbeErrorCode>
open_client_socket(const std::string& path, ProbeClientAvailability& availability) {
    struct sockaddr_un address{};
    if (path.empty() || path.size() >= sizeof(address.sun_path)) {
        availability = ProbeClientAvailability::Unavailable;
        return std::unexpected(proto::ProbeErrorCode::Unavailable);
    }
    const int fd = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        availability = ProbeClientAvailability::Unavailable;
        return std::unexpected(proto::ProbeErrorCode::Unavailable);
    }
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
    if (::connect(fd, reinterpret_cast<struct sockaddr*>(&address), sizeof(address)) != 0) {
        static_cast<void>(::close(fd));
        availability = (errno == ENOENT || errno == ECONNREFUSED)
                           ? ProbeClientAvailability::Absent
                           : ProbeClientAvailability::Unavailable;
        return std::unexpected(proto::ProbeErrorCode::Unavailable);
    }
    return fd;
}

bool send_client_hello(int fd, const ProbeClientConfig& config, std::string& token) {
    proto::ProbeHello hello{};
    hello.version.major = config.version_major;
    hello.version.minor = config.version_minor;
    for (std::size_t i = 0; i < sizeof(hello.client_id) - 1 && i < config.client_id.size(); ++i) {
        hello.client_id[i] = config.client_id[i];
    }
    hello.nonce = generate_client_nonce();
    std::vector<std::uint8_t> payload(proto::probe_hello_encoded_size + 2U + token.size(), 0);
    if (!proto::encode_probe_hello(
            std::span<std::uint8_t>(payload.data(), proto::probe_hello_encoded_size), hello)) {
        proto::zeroize_token(std::span<char>(token.data(), token.size()));
        return false;
    }
    payload[proto::probe_hello_encoded_size] = static_cast<std::uint8_t>(token.size() & 0xFFU);
    payload[proto::probe_hello_encoded_size + 1] =
        static_cast<std::uint8_t>((token.size() >> 8U) & 0xFFU);
    std::memcpy(payload.data() + proto::probe_hello_encoded_size + 2U, token.data(), token.size());
    proto::zeroize_token(std::span<char>(token.data(), token.size()));
    proto::ProbeFrameHeader header{};
    header.magic = proto::probe_frame_magic;
    header.kind = static_cast<std::uint16_t>(proto::ProbeMessageKind::Hello);
    header.schema_version = 1;
    header.payload_size = static_cast<std::uint32_t>(payload.size());
    header.sequence = 1;
    std::vector<std::uint8_t> frame(32U + payload.size(), 0);
    const bool ok = proto::encode_frame(frame, header, payload, 65536U) &&
                    send_all(fd, frame.data(), frame.size());
    proto::zeroize_token(std::span<char>(reinterpret_cast<char*>(payload.data()), payload.size()));
    proto::zeroize_token(std::span<char>(reinterpret_cast<char*>(frame.data()), frame.size()));
    return ok;
}

nexigen::core::Result<proto::ProbeHelloAck, proto::ProbeErrorCode>
receive_handshake_ack(int fd, std::uint32_t timeout_ms, ProbeClientAvailability& availability) {
    if (!wait_fd(fd, POLLIN, timeout_ms)) {
        availability = ProbeClientAvailability::Unavailable;
        return std::unexpected(proto::ProbeErrorCode::Unavailable);
    }
    std::vector<std::uint8_t> frame_in(32U + 4096U + 64U, 0);
    struct msghdr handshake_msg{};
    struct iovec handshake_iov{};
    handshake_iov.iov_base = frame_in.data();
    handshake_iov.iov_len = frame_in.size();
    handshake_msg.msg_iov = &handshake_iov;
    handshake_msg.msg_iovlen = 1;
    const ssize_t handshake_got = ::recvmsg(fd, &handshake_msg, MSG_TRUNC);
    if (handshake_got <= 0 || (handshake_msg.msg_flags & MSG_TRUNC) != 0 ||
        static_cast<std::size_t>(handshake_got) > frame_in.size()) {
        availability = ProbeClientAvailability::Unavailable;
        return std::unexpected(proto::ProbeErrorCode::Unavailable);
    }
    const auto frame_bytes =
        std::span<const std::uint8_t>(frame_in.data(), static_cast<std::size_t>(handshake_got));
    if (frame_bytes.size() < proto::probe_frame_header_size) {
        availability = ProbeClientAvailability::Unavailable;
        return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
    }
    const auto header_result =
        proto::decode_frame_header(frame_bytes.first(proto::probe_frame_header_size), 4096U);
    if (!header_result ||
        frame_bytes.size() != proto::probe_frame_header_size + header_result->payload_size) {
        availability = ProbeClientAvailability::Unavailable;
        return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
    }
    proto::ProbeFrameHeader decoded_header = *header_result;
    std::size_t decoded_payload_size = 0;
    std::vector<std::uint8_t> response_payload(decoded_header.payload_size, 0);
    const auto decoded_frame = proto::decode_frame(frame_bytes, 4096U, decoded_header,
                                                   response_payload, decoded_payload_size);
    if (!decoded_frame) {
        availability = ProbeClientAvailability::Unavailable;
        return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
    }
    response_payload.resize(decoded_payload_size);
    if (decoded_header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::HelloAck)) {
        proto::ProbeHelloAck ack{};
        if (!proto::decode_probe_hello_ack(response_payload, ack)) {
            availability = ProbeClientAvailability::Unavailable;
            return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
        }
        return ack;
    }
    if (decoded_header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Response) &&
        response_payload.size() >= proto::probe_response_encoded_size) {
        proto::ProbeResponse response{};
        proto::decode_probe_response(
            std::span<const std::uint8_t>(response_payload.data(),
                                          proto::probe_response_encoded_size),
            response);
        availability = probe_availability_from_error(response.error);
        return std::unexpected(response.error);
    }
    availability = ProbeClientAvailability::Unavailable;
    return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
}

core::Result<std::optional<proto::ProbeResponse>, proto::ProbeErrorCode>
process_response_frame(ProbeClientSession& session, std::uint64_t request_id,
                       proto::ProbeRequestKind request_kind,
                       std::vector<std::uint8_t>& cold_payload) {
    if (cold_payload.size() < proto::probe_response_encoded_size) {
        return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
    }
    proto::ProbeResponse response{};
    if (!proto::decode_probe_response(
            std::span<const std::uint8_t>(cold_payload.data(), proto::probe_response_encoded_size),
            response)) {
        return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
    }
    if (response.request_id != request_id) {
        return std::optional<proto::ProbeResponse>{};
    }
    std::vector<std::uint8_t> cold(cold_payload.begin() + proto::probe_response_encoded_size,
                                   cold_payload.end());
    cold_payload = std::move(cold);
    if (response.payload_size > cold_payload.size()) {
        return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
    }
    cold_payload.resize(response.payload_size);
    if (response.error != proto::ProbeErrorCode::Ok) {
        return std::unexpected(response.error);
    }
    if (request_kind == proto::ProbeRequestKind::Status &&
        cold_payload.size() >= proto::probe_health_status_encoded_size) {
        proto::ProbeHealthStatus health{};
        if (proto::decode_probe_health_status(
                std::span<const std::uint8_t>(cold_payload.data(),
                                              proto::probe_health_status_encoded_size),
                health)) {
            session.update_availability_from_health(health);
        }
    }
    return std::optional<proto::ProbeResponse>{response};
}

} // namespace

void to_json(nlohmann::json& j, ProbeClientAvailability value) {
    j = std::string(to_string(value));
}

void from_json(const nlohmann::json& j, ProbeClientAvailability& value) noexcept {
    if (!j.is_string()) return;
    const auto* name = j.get_ptr<const nlohmann::json::string_t*>();
    if (name == nullptr) return;
    auto tmp = value;
    if (from_string(std::string_view(*name), tmp)) value = tmp;
}

ProbeClientAvailability probe_availability_from_error(proto::ProbeErrorCode error) noexcept {
    switch (error) {
        case proto::ProbeErrorCode::Unauthorized: return ProbeClientAvailability::Unauthorized;
        case proto::ProbeErrorCode::VersionMismatch:
            return ProbeClientAvailability::VersionMismatch;
        case proto::ProbeErrorCode::Unavailable:    return ProbeClientAvailability::Unavailable;
        case proto::ProbeErrorCode::InvalidRequest:
        case proto::ProbeErrorCode::Unsupported:
        case proto::ProbeErrorCode::InvalidPayload:
        case proto::ProbeErrorCode::Overloaded:
        case proto::ProbeErrorCode::InternalError:  return ProbeClientAvailability::Unavailable;
        case proto::ProbeErrorCode::Ok:             return ProbeClientAvailability::Connected;
    }
    return ProbeClientAvailability::Unavailable;
}

void ProbeClientSession::update_availability_from_health(
    const proto::ProbeHealthStatus& health) noexcept {
    if (health.lifecycle == proto::ProbeLifecycleState::Disabled) {
        availability_ = ProbeClientAvailability::Disabled;
        return;
    }
    if (health.lifecycle == proto::ProbeLifecycleState::Degraded) {
        availability_ = ProbeClientAvailability::Degraded;
        return;
    }
    if (health.lifecycle == proto::ProbeLifecycleState::Running ||
        health.lifecycle == proto::ProbeLifecycleState::Starting) {
        for (const auto& source : health.sources) {
            if (source.state == proto::ProbeSourceState::Degraded ||
                source.state == proto::ProbeSourceState::Unavailable) {
                availability_ = ProbeClientAvailability::Degraded;
                return;
            }
        }
        availability_ = ProbeClientAvailability::Connected;
        return;
    }
    availability_ = ProbeClientAvailability::Unavailable;
}

std::uint32_t probe_reconnect_backoff_ms(std::uint32_t attempt) noexcept {
    std::uint32_t delay = 100;
    for (std::uint32_t i = 0; i < attempt && delay < 5000; ++i) {
        delay *= 2U;
    }
    return std::min<std::uint32_t>(delay, 5000U);
}

ProbeClientSession::~ProbeClientSession() {
    close();
}

void ProbeClientSession::close() noexcept {
    if (fd_ >= 0) {
        static_cast<void>(::close(fd_));
        fd_ = -1;
    }
}

core::Result<proto::ProbeHelloAck, proto::ProbeErrorCode>
ProbeClientSession::connect(const ProbeClientConfig& config) {
    close();
    availability_ = ProbeClientAvailability::Absent;
    if (config.socket_path.empty() || config.token_file.empty()) {
        availability_ = ProbeClientAvailability::Unavailable;
        return std::unexpected(proto::ProbeErrorCode::Unavailable);
    }
    std::string token;
    if (!read_token_file(config.token_file, token, availability_)) {
        return std::unexpected(availability_ == ProbeClientAvailability::Unauthorized
                                   ? proto::ProbeErrorCode::Unauthorized
                                   : proto::ProbeErrorCode::Unavailable);
    }
    const auto fd = open_client_socket(config.socket_path, availability_);
    if (!fd) {
        proto::zeroize_token(std::span<char>(token.data(), token.size()));
        return std::unexpected(fd.error());
    }
    if (!send_client_hello(*fd, config, token)) {
        static_cast<void>(::close(*fd));
        availability_ = ProbeClientAvailability::Unavailable;
        return std::unexpected(proto::ProbeErrorCode::Unavailable);
    }
    const auto ack = receive_handshake_ack(*fd, config.timeout_ms, availability_);
    if (!ack) {
        static_cast<void>(::close(*fd));
        return std::unexpected(ack.error());
    }
    fd_ = *fd;
    ack_ = *ack;
    max_payload_bytes_ = ack_.max_payload_bytes;
    availability_ = ack_.supported_source_mask == 0U ? ProbeClientAvailability::Disabled
                                                     : ProbeClientAvailability::Connected;
    return ack_;
}

core::Result<proto::ProbeResponse, proto::ProbeErrorCode>
ProbeClientSession::request(proto::ProbeRequest request, std::vector<std::uint8_t>& cold_payload) {
    cold_payload.clear();
    if (fd_ < 0) {
        return std::unexpected(proto::ProbeErrorCode::Unavailable);
    }
    const auto request_kind = request.kind;
    if (request.request_id == 0) {
        request.request_id = next_request_id_++;
    }
    std::vector<std::uint8_t> payload(proto::probe_request_encoded_size, 0);
    if (!proto::encode_probe_request(payload, request)) {
        return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
    }
    proto::ProbeFrameHeader header{};
    header.magic = proto::probe_frame_magic;
    header.kind = static_cast<std::uint16_t>(proto::ProbeMessageKind::Request);
    header.schema_version = 1;
    header.payload_size = static_cast<std::uint32_t>(payload.size());
    header.sequence = next_sequence_++;
    header.request_id = request.request_id;
    std::vector<std::uint8_t> frame(32U + payload.size(), 0);
    if (!proto::encode_frame(frame, header, payload, max_payload_bytes_) ||
        !send_all(fd_, frame.data(), frame.size())) {
        availability_ = ProbeClientAvailability::Unavailable;
        return std::unexpected(proto::ProbeErrorCode::Unavailable);
    }
    while (true) {
        auto received = receive(2000U, cold_payload);
        if (!received) {
            return std::unexpected(received.error());
        }
        if (received->kind != static_cast<std::uint16_t>(proto::ProbeMessageKind::Response)) {
            continue;
        }
        auto processed =
            process_response_frame(*this, request.request_id, request_kind, cold_payload);
        if (!processed) {
            return std::unexpected(processed.error());
        }
        if (processed->has_value()) {
            return **processed;
        }
    }
}

core::Result<proto::ProbeFrameHeader, proto::ProbeErrorCode>
ProbeClientSession::receive(std::uint32_t timeout_ms, std::vector<std::uint8_t>& payload) {
    payload.clear();
    if (fd_ < 0) {
        return std::unexpected(proto::ProbeErrorCode::Unavailable);
    }
    if (!wait_fd(fd_, POLLIN, timeout_ms)) {
        return std::unexpected(proto::ProbeErrorCode::Unavailable);
    }
    std::vector<std::uint8_t> frame(32U + max_payload_bytes_ + 1U, 0);
    struct msghdr msg{};
    struct iovec iov{};
    iov.iov_base = frame.data();
    iov.iov_len = frame.size();
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    const ssize_t got = ::recvmsg(fd_, &msg, MSG_TRUNC);
    if (got <= 0) {
        close();
        availability_ = ProbeClientAvailability::Unavailable;
        return std::unexpected(proto::ProbeErrorCode::Unavailable);
    }
    if ((msg.msg_flags & MSG_TRUNC) != 0 ||
        static_cast<std::size_t>(got) > 32U + max_payload_bytes_) {
        return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
    }
    const auto frame_bytes =
        std::span<const std::uint8_t>(frame.data(), static_cast<std::size_t>(got));
    if (frame_bytes.size() < proto::probe_frame_header_size) {
        return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
    }
    const auto header_result = proto::decode_frame_header(
        frame_bytes.first(proto::probe_frame_header_size), max_payload_bytes_);
    if (!header_result ||
        frame_bytes.size() != proto::probe_frame_header_size + header_result->payload_size) {
        return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
    }
    proto::ProbeFrameHeader header = *header_result;
    payload.resize(header.payload_size);
    std::size_t payload_size = 0;
    const auto decoded =
        proto::decode_frame(frame_bytes, max_payload_bytes_, header, payload, payload_size);
    if (!decoded || payload_size != header.payload_size) {
        payload.clear();
        return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
    }
    if (header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Health) &&
        payload.size() >= proto::probe_health_status_encoded_size) {
        proto::ProbeHealthStatus health{};
        if (proto::decode_probe_health_status(
                std::span<const std::uint8_t>(payload.data(),
                                              proto::probe_health_status_encoded_size),
                health)) {
            update_availability_from_health(health);
        }
    }
    return header;
}

core::Result<void, proto::ProbeErrorCode> ProbeClientSession::bye() {
    proto::ProbeRequest request{};
    request.kind = proto::ProbeRequestKind::Bye;
    request.schema_version = 1;
    std::vector<std::uint8_t> payload;
    const auto response = this->request(request, payload);
    if (!response) {
        return std::unexpected(response.error());
    }
    return {};
}

} // namespace nexigen::tools::probe
