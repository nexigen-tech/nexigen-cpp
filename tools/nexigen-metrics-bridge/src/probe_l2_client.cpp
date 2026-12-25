// nexigen::tools::bridge — unprivileged probe L2 client implementation.
#include "nexigen/tools/bridge/probe_l2_client.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <string_view>
#include <utility>

#include <fcntl.h>
#include <poll.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <nexigen/tools/probe/protocol/probe_auth.hpp>
#include <nexigen/tools/probe/protocol/probe_codec.hpp>
#include <nexigen/tools/probe/protocol/probe_error_code.hpp>
#include <nexigen/tools/probe/protocol/probe_hello.hpp>
#include <nexigen/tools/probe/protocol/probe_hello_ack.hpp>
#include <nexigen/tools/probe/protocol/probe_message_kind.hpp>
#include <nexigen/tools/probe/protocol/probe_response.hpp>

namespace nexigen::tools::bridge {

namespace proto = ::nexigen::tools::probe::protocol;

namespace {

bool send_all_bytes(int fd, const std::uint8_t* data, std::size_t size) noexcept {
    std::size_t offset = 0U;
    while (offset < size) {
        const ssize_t sent = ::send(fd, data + offset, size - offset, MSG_NOSIGNAL);
        if (sent < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (sent == 0) {
            return false;
        }
        offset += static_cast<std::size_t>(sent);
    }
    return true;
}

bool wait_for_fd(int fd, short events, std::uint32_t timeout_ms) noexcept {
    struct pollfd pfd{};
    pfd.fd = fd;
    pfd.events = events;
    int result = 0;
    do {
        result = ::poll(&pfd, 1, static_cast<int>(timeout_ms));
    } while (result < 0 && errno == EINTR);
    return result > 0 && (pfd.revents & events) != 0;
}

std::uint64_t generate_nonce() noexcept {
    std::uint64_t nonce = 0U;
    if (::getrandom(&nonce, sizeof(nonce), GRND_NONBLOCK) == static_cast<ssize_t>(sizeof(nonce)) &&
        nonce != 0U) {
        return nonce;
    }
    nonce = static_cast<std::uint64_t>(::getpid()) << 32U;
    nonce ^= reinterpret_cast<std::uintptr_t>(&nonce);
    return nonce != 0U ? nonce : 1ULL;
}

bool read_token_file(const std::string& path, std::string& token) noexcept {
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    std::array<char, 4097> buffer{};
    const ssize_t got = ::read(fd, buffer.data(), 4096);
    static_cast<void>(::close(fd));
    if (got <= 0) {
        return false;
    }
    token.assign(buffer.data(), static_cast<std::size_t>(got));
    while (!token.empty() && (token.back() == '\n' || token.back() == '\r' || token.back() == ' ' ||
                              token.back() == '\t')) {
        token.pop_back();
    }
    return !token.empty();
}

core::ErrorCode map_proto_error(proto::ProbeErrorCode error) noexcept {
    switch (error) {
        case proto::ProbeErrorCode::Unauthorized:    return core::ErrorCode::SecurityError;
        case proto::ProbeErrorCode::VersionMismatch: return core::ErrorCode::Conflict;
        case proto::ProbeErrorCode::Overloaded:      return core::ErrorCode::ResourceExhausted;
        case proto::ProbeErrorCode::Unavailable:     return core::ErrorCode::SystemError;
        case proto::ProbeErrorCode::InvalidRequest:
        case proto::ProbeErrorCode::InvalidPayload:  return core::ErrorCode::InvalidArgument;
        case proto::ProbeErrorCode::Unsupported:     return core::ErrorCode::UnsupportedFormat;
        case proto::ProbeErrorCode::InternalError:   return core::ErrorCode::SystemError;
        case proto::ProbeErrorCode::Ok:              return core::ErrorCode::Ok;
    }
    return core::ErrorCode::SystemError;
}

} // namespace

ProbeL2Client::ProbeL2Client(std::string socket_path, std::string token_file, std::string client_id)
    : socket_path_(std::move(socket_path)), token_file_(std::move(token_file)),
      client_id_(std::move(client_id)) {
    availability_ = socket_path_.empty() ? L2Availability::Disabled : L2Availability::Absent;
}

ProbeL2Client::~ProbeL2Client() {
    disconnect();
}

std::uint32_t ProbeL2Client::reconnect_backoff_ms(std::uint32_t attempt) noexcept {
    std::uint32_t delay = 100U;
    for (std::uint32_t i = 0U; i < attempt && delay < 5000U; ++i) {
        delay *= 2U;
    }
    return std::min(delay, 5000U);
}

std::string_view ProbeL2Client::availability_name(L2Availability value) noexcept {
    switch (value) {
        case L2Availability::Disabled:        return "disabled";
        case L2Availability::Absent:          return "absent";
        case L2Availability::Unauthorized:    return "unauthorized";
        case L2Availability::VersionMismatch: return "version_mismatch";
        case L2Availability::Unavailable:     return "unavailable";
        case L2Availability::Degraded:        return "degraded";
        case L2Availability::Connected:       return "connected";
    }
    return "unavailable";
}

std::string ProbeL2Client::to_string() const {
    return "ProbeL2Client(socket=" + socket_path_ + ", token_file=" +
           (token_file_.empty() ? std::string("disabled") : std::string("<redacted>")) +
           ", availability=" + std::string(availability_name(availability_)) +
           ", connected=" + (connected() ? "true" : "false") + ")";
}

core::Status ProbeL2Client::send_all(const std::uint8_t* data, std::size_t size) noexcept {
    return send_all_bytes(fd_, data, size)
               ? core::Status{}
               : core::Status{std::unexpected(core::ErrorCode::SystemError)};
}

void ProbeL2Client::disconnect() noexcept {
    if (fd_ >= 0) {
        if (subscribed_) {
            proto::ProbeRequest request{};
            request.request_id = next_request_id_++;
            request.kind = proto::ProbeRequestKind::Bye;
            request.schema_version = 1U;
            std::array<std::uint8_t, proto::probe_request_encoded_size> payload{};
            if (proto::encode_probe_request(payload, request)) {
                proto::ProbeFrameHeader header{};
                header.magic = proto::probe_frame_magic;
                header.kind = static_cast<std::uint16_t>(proto::ProbeMessageKind::Request);
                header.schema_version = 1U;
                header.payload_size = static_cast<std::uint32_t>(payload.size());
                header.sequence = next_sequence_++;
                header.request_id = request.request_id;
                std::array<std::uint8_t, 32U + proto::probe_request_encoded_size> frame{};
                if (proto::encode_frame(frame, header, payload, max_payload_bytes_)) {
                    static_cast<void>(send_all_bytes(fd_, frame.data(), frame.size()));
                }
            }
        }
        static_cast<void>(::close(fd_));
        fd_ = -1;
    }
    subscribed_ = false;
    if (!socket_path_.empty()) {
        availability_ = L2Availability::Absent;
    }
}

core::Status ProbeL2Client::open_and_connect(std::string& token) noexcept {
    if (token_file_.empty() || !read_token_file(token_file_, token)) {
        availability_ = L2Availability::Unauthorized;
        return std::unexpected(core::ErrorCode::SecurityError);
    }
    struct sockaddr_un address{};
    if (socket_path_.size() >= sizeof(address.sun_path)) {
        proto::zeroize_token(std::span<char>(token.data(), token.size()));
        availability_ = L2Availability::Unavailable;
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    fd_ = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (fd_ < 0) {
        proto::zeroize_token(std::span<char>(token.data(), token.size()));
        availability_ = L2Availability::Unavailable;
        return std::unexpected(core::ErrorCode::SystemError);
    }
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, socket_path_.c_str(), socket_path_.size() + 1U);
    if (::connect(fd_, reinterpret_cast<struct sockaddr*>(&address), sizeof(address)) != 0) {
        const int error = errno;
        static_cast<void>(::close(fd_));
        fd_ = -1;
        proto::zeroize_token(std::span<char>(token.data(), token.size()));
        if (error == ENOENT || error == ECONNREFUSED) {
            availability_ = L2Availability::Absent;
            return std::unexpected(core::ErrorCode::NotFound);
        }
        availability_ = L2Availability::Unavailable;
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

core::Status ProbeL2Client::prepare_hello_frame(const std::string& token,
                                                std::vector<std::uint8_t>& frame) noexcept {
    proto::ProbeHello hello{};
    hello.version.major = 1U;
    hello.version.minor = 0U;
    for (std::size_t i = 0U; i + 1U < sizeof(hello.client_id) && i < client_id_.size(); ++i) {
        hello.client_id[i] = client_id_[i];
    }
    hello.nonce = generate_nonce();
    std::vector<std::uint8_t> payload(proto::probe_hello_encoded_size + 2U + token.size(), 0U);
    const bool ok =
        proto::encode_probe_hello(
            std::span<std::uint8_t>(payload.data(), proto::probe_hello_encoded_size), hello)
            .has_value();
    payload[proto::probe_hello_encoded_size] = static_cast<std::uint8_t>(token.size() & 0xFFU);
    payload[proto::probe_hello_encoded_size + 1U] =
        static_cast<std::uint8_t>((token.size() >> 8U) & 0xFFU);
    if (ok) {
        std::memcpy(payload.data() + proto::probe_hello_encoded_size + 2U, token.data(),
                    token.size());
    }
    if (!ok) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    proto::ProbeFrameHeader header{};
    header.magic = proto::probe_frame_magic;
    header.kind = static_cast<std::uint16_t>(proto::ProbeMessageKind::Hello);
    header.schema_version = 1U;
    header.payload_size = static_cast<std::uint32_t>(payload.size());
    header.sequence = next_sequence_++;
    frame.assign(32U + payload.size(), 0U);
    if (!proto::encode_frame(frame, header, payload, 65536U)) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

core::Status ProbeL2Client::send_hello_frame(const std::uint8_t* data, std::size_t size) noexcept {
    if (!send_all_bytes(fd_, data, size)) {
        disconnect();
        availability_ = L2Availability::Unavailable;
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

core::Status ProbeL2Client::handle_hello_ack(const std::vector<std::uint8_t>& payload) noexcept {
    proto::ProbeHelloAck ack{};
    if (!proto::decode_probe_hello_ack(payload, ack)) {
        disconnect();
        availability_ = L2Availability::Unavailable;
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (ack.version.major != 1U) {
        disconnect();
        availability_ = L2Availability::VersionMismatch;
        return std::unexpected(core::ErrorCode::Conflict);
    }
    ack_ = ack;
    if (ack.max_payload_bytes >= 32U &&
        ack.max_payload_bytes <= proto::probe_hard_max_payload_bytes) {
        max_payload_bytes_ = ack.max_payload_bytes;
    }
    if (ack.supported_source_mask == 0U) {
        disconnect();
        availability_ = L2Availability::Disabled;
        return std::unexpected(core::ErrorCode::UnsupportedFormat);
    }
    availability_ = L2Availability::Connected;
    return {};
}

core::Status
ProbeL2Client::handle_error_response(const std::vector<std::uint8_t>& payload) noexcept {
    proto::ProbeResponse response{};
    proto::decode_probe_response(
        std::span<const std::uint8_t>(payload.data(), proto::probe_response_encoded_size),
        response);
    disconnect();
    if (response.error == proto::ProbeErrorCode::Unauthorized) {
        availability_ = L2Availability::Unauthorized;
    } else if (response.error == proto::ProbeErrorCode::VersionMismatch) {
        availability_ = L2Availability::VersionMismatch;
    } else {
        availability_ = L2Availability::Unavailable;
    }
    return std::unexpected(map_proto_error(response.error));
}

core::Status
ProbeL2Client::handle_hello_response(const proto::ProbeFrameHeader& header,
                                     const std::vector<std::uint8_t>& payload) noexcept {
    if (header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::HelloAck)) {
        return handle_hello_ack(payload);
    }
    if (header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Response) &&
        payload.size() >= proto::probe_response_encoded_size) {
        return handle_error_response(payload);
    }
    disconnect();
    availability_ = L2Availability::Unavailable;
    return std::unexpected(core::ErrorCode::InvalidArgument);
}

core::Status ProbeL2Client::perform_handshake() noexcept {
    std::string token;
    if (const core::Status connected = open_and_connect(token); !connected) {
        return connected;
    }
    std::vector<std::uint8_t> frame;
    const core::Status prepared = prepare_hello_frame(token, frame);
    proto::zeroize_token(std::span<char>(token.data(), token.size()));
    if (!prepared) {
        disconnect();
        availability_ = L2Availability::Unavailable;
        return prepared;
    }
    if (const core::Status sent = send_hello_frame(frame.data(), frame.size()); !sent) {
        return sent;
    }
    std::vector<std::uint8_t> response_payload;
    const auto received = receive_frame(2000U, response_payload);
    if (!received) {
        disconnect();
        availability_ = L2Availability::Unavailable;
        return std::unexpected(map_proto_error(received.error()));
    }
    return handle_hello_response(*received, response_payload);
}

core::Result<proto::ProbeFrameHeader, proto::ProbeErrorCode>
ProbeL2Client::receive_frame(std::uint32_t timeout_ms,
                             std::vector<std::uint8_t>& payload) noexcept {
    payload.clear();
    if (fd_ < 0) {
        return std::unexpected(proto::ProbeErrorCode::Unavailable);
    }
    if (!wait_for_fd(fd_, POLLIN, timeout_ms)) {
        return std::unexpected(proto::ProbeErrorCode::Unavailable);
    }
    const std::size_t capacity = 32U + max_payload_bytes_ + 1U;
    if (rx_frame_.size() < capacity) {
        rx_frame_.resize(capacity, 0U);
    }
    struct msghdr message{};
    struct iovec iov{};
    iov.iov_base = rx_frame_.data();
    iov.iov_len = rx_frame_.size();
    message.msg_iov = &iov;
    message.msg_iovlen = 1;
    const ssize_t got = ::recvmsg(fd_, &message, MSG_TRUNC);
    if (got <= 0) {
        static_cast<void>(::close(fd_));
        fd_ = -1;
        subscribed_ = false;
        availability_ = L2Availability::Unavailable;
        return std::unexpected(proto::ProbeErrorCode::Unavailable);
    }
    if ((message.msg_flags & MSG_TRUNC) != 0U || static_cast<std::size_t>(got) > capacity - 1U) {
        return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
    }
    const auto bytes =
        std::span<const std::uint8_t>(rx_frame_.data(), static_cast<std::size_t>(got));
    if (bytes.size() < proto::probe_frame_header_size) {
        return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
    }
    const auto header_result =
        proto::decode_frame_header(bytes.first(proto::probe_frame_header_size), max_payload_bytes_);
    if (!header_result ||
        bytes.size() != proto::probe_frame_header_size + header_result->payload_size) {
        return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
    }
    proto::ProbeFrameHeader header = *header_result;
    payload.resize(header.payload_size);
    std::size_t decoded_size = 0U;
    const auto decoded =
        proto::decode_frame(bytes, max_payload_bytes_, header, payload, decoded_size);
    if (!decoded || decoded_size != header.payload_size) {
        payload.clear();
        return std::unexpected(proto::ProbeErrorCode::InvalidPayload);
    }
    return header;
}

core::Status ProbeL2Client::subscribe() noexcept {
    proto::ProbeRequest request{};
    request.request_id = next_request_id_++;
    request.kind = proto::ProbeRequestKind::Subscribe;
    request.schema_version = 1U;
    request.source_mask = 0x1FU;
    std::array<std::uint8_t, proto::probe_request_encoded_size> payload{};
    if (!proto::encode_probe_request(payload, request)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    proto::ProbeFrameHeader header{};
    header.magic = proto::probe_frame_magic;
    header.kind = static_cast<std::uint16_t>(proto::ProbeMessageKind::Request);
    header.schema_version = 1U;
    header.payload_size = static_cast<std::uint32_t>(payload.size());
    header.sequence = next_sequence_++;
    header.request_id = request.request_id;
    std::array<std::uint8_t, 32U + proto::probe_request_encoded_size> frame{};
    if (!proto::encode_frame(frame, header, payload, max_payload_bytes_) ||
        !send_all_bytes(fd_, frame.data(), frame.size())) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    for (unsigned attempt = 0U; attempt < 4U; ++attempt) {
        std::vector<std::uint8_t> response_payload;
        const auto received = receive_frame(2000U, response_payload);
        if (!received) {
            return std::unexpected(map_proto_error(received.error()));
        }
        if (received->kind != static_cast<std::uint16_t>(proto::ProbeMessageKind::Response)) {
            continue;
        }
        if (response_payload.size() < proto::probe_response_encoded_size) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        proto::ProbeResponse response{};
        proto::decode_probe_response(
            std::span<const std::uint8_t>(response_payload.data(),
                                          proto::probe_response_encoded_size),
            response);
        if (response.request_id != request.request_id) {
            continue;
        }
        if (response.error != proto::ProbeErrorCode::Ok) {
            return std::unexpected(map_proto_error(response.error));
        }
        subscribed_ = true;
        availability_ = L2Availability::Connected;
        return {};
    }
    return std::unexpected(core::ErrorCode::SystemError);
}

core::Status ProbeL2Client::connect_and_subscribe() noexcept {
    disconnect();
    if (socket_path_.empty()) {
        availability_ = L2Availability::Disabled;
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    if (const core::Status handshake = perform_handshake(); !handshake) {
        const L2Availability available = availability_;
        disconnect();
        availability_ = available;
        return handshake;
    }
    if (const core::Status subscribed = subscribe(); !subscribed) {
        const L2Availability available = availability_;
        disconnect();
        availability_ = available;
        return subscribed;
    }
    rx_frame_.reserve(32U + max_payload_bytes_ + 1U);
    rx_frame_.resize(32U + max_payload_bytes_ + 1U, 0U);
    rx_payload_.reserve(max_payload_bytes_);
    return {};
}

core::Status ProbeL2Client::receive(std::uint32_t timeout_ms, ProbeEvent& out) noexcept {
    out = ProbeEvent{};
    if (!configured()) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    if (fd_ < 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    if (!wait_for_fd(fd_, POLLIN, timeout_ms)) {
        return {};
    }
    auto received = receive_frame(0U, rx_payload_);
    if (!received) {
        return std::unexpected(map_proto_error(received.error()));
    }
    const std::vector<std::uint8_t>& payload = rx_payload_;
    const std::uint16_t kind = received->kind;
    if (kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Batch)) {
        proto::ProbeBatch batch{};
        if (payload.size() < proto::probe_batch_encoded_size ||
            !proto::decode_probe_batch(
                std::span<const std::uint8_t>(payload.data(), proto::probe_batch_encoded_size),
                batch)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        out.kind = ProbeEvent::Kind::Batch;
        out.batch = batch;
        return {};
    }
    if (kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Health)) {
        proto::ProbeHealthStatus health{};
        if (payload.size() < proto::probe_health_status_encoded_size ||
            !proto::decode_probe_health_status(
                std::span<const std::uint8_t>(payload.data(),
                                              proto::probe_health_status_encoded_size),
                health)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        availability_ = health.lifecycle == proto::ProbeLifecycleState::Degraded
                            ? L2Availability::Degraded
                            : L2Availability::Connected;
        out.kind = ProbeEvent::Kind::Health;
        out.health = health;
        return {};
    }
    if (kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Gap)) {
        proto::ProbeGapMarker gap{};
        if (payload.size() < proto::probe_gap_marker_encoded_size ||
            !proto::decode_probe_gap_marker(
                std::span<const std::uint8_t>(payload.data(), proto::probe_gap_marker_encoded_size),
                gap)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        out.kind = ProbeEvent::Kind::Gap;
        out.gap = gap;
        return {};
    }
    out.kind = ProbeEvent::Kind::Other;
    return {};
}

} // namespace nexigen::tools::bridge
