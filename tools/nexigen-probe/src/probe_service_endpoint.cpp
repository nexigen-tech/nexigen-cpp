// nexigen::tools::probe — endpoint preparation, polling, session IO and hello handling.
#include "probe_service_impl.hpp"

namespace nexigen::tools::probe {

namespace {

std::uint16_t read_le16(const std::uint8_t* data) noexcept {
    return static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8U);
}

std::string parent_directory(const std::string& path) {
    const std::size_t slash = path.rfind('/');
    if (slash == std::string::npos) return ".";
    if (slash == 0) return "/";
    return path.substr(0, slash);
}

bool endpoint_directory_ok(const std::string& dir) noexcept {
    struct stat dir_info{};
    if (::lstat(dir.c_str(), &dir_info) != 0) {
        if (errno != ENOENT) return false;
        const std::string grand = parent_directory(dir);
        struct stat grand_info{};
        if (::lstat(grand.c_str(), &grand_info) == 0) {
            if ((grand_info.st_mode & 0002) != 0) return false;
            if (grand_info.st_uid != ::geteuid() && grand_info.st_uid != 0) return false;
        }
        if (::mkdir(dir.c_str(), 0750) != 0) return false;
        return ::chmod(dir.c_str(), 0750) == 0;
    }
    if (!S_ISDIR(dir_info.st_mode)) return false;
    if ((dir_info.st_mode & 0022) != 0) return false;
    return dir_info.st_uid == ::geteuid() || dir_info.st_uid == 0;
}

bool endpoint_target_ok(const std::string& path) noexcept {
    struct stat target_info{};
    if (::lstat(path.c_str(), &target_info) == 0) {
        return S_ISSOCK(target_info.st_mode) && target_info.st_uid == ::geteuid();
    }
    return errno == ENOENT;
}

bool clear_endpoint_target(const std::string& path) noexcept {
    struct stat target_info{};
    if (::lstat(path.c_str(), &target_info) == 0) {
        if (!S_ISSOCK(target_info.st_mode)) return false;
        if (target_info.st_uid != ::geteuid()) return false;
        return ::unlink(path.c_str()) == 0;
    }
    return errno == ENOENT;
}

template <class Flag> int wait_startup_flag(const Flag& flag, const std::atomic<bool>& stop_flag) {
    while (flag.load(std::memory_order_acquire) == 0 &&
           !stop_flag.load(std::memory_order_acquire)) {
        struct timespec ts{0, 1'000'000};
        static_cast<void>(::nanosleep(&ts, nullptr));
    }
    return static_cast<int>(flag.load(std::memory_order_acquire));
}

} // namespace

bool ProbeService::Impl::send_direct_error(int fd, std::uint64_t request_id,
                                           proto::ProbeErrorCode error) noexcept {
    proto::ProbeResponse response{};
    response.request_id = request_id;
    response.error = error;
    response.payload_size = 0;
    std::array<std::uint8_t, 128> payload{};
    if (!proto::encode_probe_response(
            std::span<std::uint8_t>(payload.data(), proto::probe_response_encoded_size),
            response)) {
        return true;
    }
    proto::ProbeFrameHeader header{};
    header.magic = proto::probe_frame_magic;
    header.kind = static_cast<std::uint16_t>(proto::ProbeMessageKind::Response);
    header.schema_version = proto::probe_schema_version;
    header.request_id = request_id;
    header.payload_size = static_cast<std::uint32_t>(proto::probe_response_encoded_size);
    std::array<std::uint8_t, 256> frame{};
    const std::size_t total = 32U + proto::probe_response_encoded_size;
    if (!proto::encode_frame(
            std::span<std::uint8_t>(frame.data(), total), header,
            std::span<const std::uint8_t>(payload.data(), proto::probe_response_encoded_size),
            config != nullptr ? config->ipc.max_payload_bytes : 65536U)) {
        return true;
    }
    ssize_t sent = 0;
    do {
        sent = ::send(fd, frame.data(), total, MSG_NOSIGNAL | MSG_DONTWAIT);
    } while (sent < 0 && errno == EINTR);
    if (sent < 0) return errno != EAGAIN;
    return static_cast<std::size_t>(sent) == total || sent > 0;
}

bool ProbeService::Impl::validate_endpoint_path(const std::string& path) noexcept {
    if (path.empty() || path.size() >= sizeof(sockaddr_un::sun_path)) return false;
    const std::string dir = parent_directory(path);
    return endpoint_directory_ok(dir) && endpoint_target_ok(path);
}

bool ProbeService::Impl::prepare_endpoint(const std::string& path) noexcept {
    if (!validate_endpoint_path(path) || !clear_endpoint_target(path)) return false;
    const int fd = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) return false;
    struct sockaddr_un address{};
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
    if (::bind(fd, reinterpret_cast<struct sockaddr*>(&address), sizeof(address)) != 0) {
        static_cast<void>(::close(fd));
        return false;
    }
    if (config->ipc.client_group != 0U &&
        ::chown(path.c_str(), static_cast<uid_t>(-1),
                static_cast<gid_t>(config->ipc.client_group)) != 0) {
        static_cast<void>(::close(fd));
        static_cast<void>(::unlink(path.c_str()));
        return false;
    }
    if (::chmod(path.c_str(), 0660) != 0 ||
        ::listen(fd, static_cast<int>(config->ipc.max_clients)) != 0) {
        static_cast<void>(::close(fd));
        static_cast<void>(::unlink(path.c_str()));
        return false;
    }
    listen_fd = fd;
    socket_path = path;
    return true;
}

void ProbeService::Impl::accept_clients() noexcept {
    while (true) {
        struct sockaddr_un peer{};
        socklen_t length = sizeof(peer);
        const int fd = ::accept4(listen_fd, reinterpret_cast<struct sockaddr*>(&peer), &length,
                                 SOCK_CLOEXEC | SOCK_NONBLOCK);
        if (fd < 0) {
            if (errno == EAGAIN) return;
            if (errno == EINTR) continue;
            return;
        }
        struct ucred credentials{};
        socklen_t cred_len = sizeof(credentials);
        if (::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &credentials, &cred_len) != 0) {
            static_cast<void>(::close(fd));
            continue;
        }
        bool allowed = false;
        for (const std::uint32_t uid : config->ipc.allowed_peer_uids) {
            if (uid == credentials.uid) {
                allowed = true;
                break;
            }
        }
        if (!allowed) {
            static_cast<void>(::close(fd));
            continue;
        }
        const int slot = open_session_slot();
        if (slot < 0) {
            static_cast<void>(::close(fd));
            continue;
        }
        auto& session = sessions[static_cast<std::size_t>(slot)];
        session.fd = fd;
        session.peer_pid = static_cast<std::uint32_t>(credentials.pid);
        session.peer_uid = static_cast<std::uint32_t>(credentials.uid);
        session.peer_gid = static_cast<std::uint32_t>(credentials.gid);
        session.connected_since_ns = now_mono();
        session.handshake_deadline_ns =
            now_mono() +
            static_cast<std::uint64_t>(config->ipc.handshake_timeout_ms) * 1'000'000ULL;
    }
}

void ProbeService::Impl::fill_poll_fds(std::array<struct pollfd, probe_max_clients_hard + 1>& fds,
                                       std::array<int, probe_max_clients_hard>& session_of_fd,
                                       std::size_t& count) noexcept {
    count = 0;
    if (listen_fd >= 0) {
        fds[count].fd = listen_fd;
        fds[count].events = POLLIN;
        ++count;
    }
    for (std::size_t i = 0; i < sessions.size(); ++i) {
        auto& s = sessions[i];
        if (!s.active.load(std::memory_order_acquire) || s.fd < 0) continue;
        fds[count].fd = s.fd;
        fds[count].events = POLLIN;
        if (s.queue.depth() > 0) fds[count].events |= POLLOUT;
        session_of_fd[count] = static_cast<int>(i);
        ++count;
    }
}

void ProbeService::Impl::process_poll_events(
    const std::array<struct pollfd, probe_max_clients_hard + 1>& fds,
    const std::array<int, probe_max_clients_hard>& session_of_fd, std::size_t count,
    int ready) noexcept {
    if (ready <= 0) return;
    if (fds[0].fd == listen_fd && (fds[0].revents & POLLIN) != 0) accept_clients();
    for (std::size_t p = (listen_fd >= 0 ? 1U : 0U); p < count; ++p) {
        if ((fds[p].revents & (POLLIN | POLLHUP | POLLERR)) == 0) continue;
        const auto index = static_cast<std::size_t>(session_of_fd[p]);
        if (!handle_session_read(index)) reset_session(index);
    }
}

void ProbeService::Impl::tick_sessions() noexcept {
    const std::uint64_t now = now_mono();
    for (std::size_t i = 0; i < sessions.size(); ++i) {
        auto& s = sessions[i];
        if (!s.active.load(std::memory_order_acquire)) continue;
        if (!s.ready.load(std::memory_order_acquire)) {
            if (now > s.handshake_deadline_ns) reset_session(i);
            continue;
        }
        if (!flush_session(i)) {
            reset_session(i);
            continue;
        }
        const bool overflow_closing = s.queue.close_requested();
        const bool closing =
            overflow_closing || s.close_after_drain.load(std::memory_order_acquire);
        if (closing && s.queue.depth() == 0U) {
            if (overflow_closing &&
                !send_direct_error(s.fd, 0, proto::ProbeErrorCode::Overloaded)) {
                continue;
            }
            reset_session(i);
        }
    }
}

void ProbeService::Impl::endpoint_loop() noexcept {
    proto::ProbePlacementStatus placement{};
    const core::Status applied = apply_role_placement(
        *platform, config->placement, ProbeThreadRole::Endpoint, "probe-endpoint", placement);
    const bool role_ok = applied.has_value() && (placement.failed_roles_mask &
                                                 probe_role_bit(ProbeThreadRole::Endpoint)) == 0;
    if (health != nullptr) {
        health->mark_placement_role(probe_role_bit(ProbeThreadRole::Endpoint), role_ok);
    }
    if (!applied) {
        endpoint_startup.store(2, std::memory_order_release);
        return;
    }
    endpoint_startup.store(1, std::memory_order_release);
    std::array<struct pollfd, probe_max_clients_hard + 1> fds{};
    std::array<int, probe_max_clients_hard> session_of_fd{};
    while (!stop->load(std::memory_order_acquire)) {
        std::size_t count = 0;
        fill_poll_fds(fds, session_of_fd, count);
        const int ready = ::poll(fds.data(), static_cast<nfds_t>(count), 10);
        process_poll_events(fds, session_of_fd, count, ready);
        tick_sessions();
    }
    for (std::size_t i = 0; i < sessions.size(); ++i) {
        if (sessions[i].active.load(std::memory_order_acquire)) reset_session(i);
    }
}

bool ProbeService::Impl::flush_session(std::size_t index) noexcept {
    auto& s = sessions[index];
    for (int budget = 0; budget < 16; ++budget) {
        std::size_t slot_size = 0;
        const std::uint8_t* slot = s.queue.peek_slot(slot_size);
        if (slot == nullptr) return true;
        const ssize_t sent = ::send(s.fd, slot, slot_size, MSG_NOSIGNAL | MSG_DONTWAIT);
        if (sent < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN) return true;
            return false;
        }
        if (static_cast<std::size_t>(sent) != slot_size) return false;
        const std::uint16_t kind = read_le16(slot + 4);
        s.queue.commit_pop(slot_size);
        const int reg = s.registry_index.load(std::memory_order_acquire);
        registry.record_sent(reg, slot_size,
                             kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Batch),
                             now_mono());
        if (health != nullptr) {
            if (kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Batch)) {
                health->add_client_batches_sent(1U);
            }
            health->add_client_bytes_sent(slot_size);
        }
        registry.set_queue_depth(reg, static_cast<std::uint16_t>(s.queue.depth()));
    }
    return true;
}

bool ProbeService::Impl::handle_hello(std::size_t index,
                                      std::span<const std::uint8_t> payload) noexcept {
    auto& s = sessions[index];
    const std::size_t hello_size = proto::probe_hello_encoded_size;
    if (payload.size() < hello_size + 2U) {
        send_direct_error(s.fd, 0, proto::ProbeErrorCode::InvalidPayload);
        return false;
    }
    proto::ProbeHello hello{};
    if (!proto::decode_probe_hello(payload.first(hello_size), hello)) {
        send_direct_error(s.fd, 0, proto::ProbeErrorCode::InvalidPayload);
        return false;
    }
    const std::uint16_t token_len = read_le16(payload.data() + hello_size);
    if (token_len > 4096U || payload.size() != hello_size + 2U + token_len) {
        send_direct_error(s.fd, 0, proto::ProbeErrorCode::InvalidPayload);
        return false;
    }
    const auto* token_bytes = payload.data() + hello_size + 2U;
    const std::string_view presented(reinterpret_cast<const char*>(token_bytes), token_len);
    const bool token_ok = proto::constant_time_token_equal(presented, token);
    // Zero the received credential bytes regardless of comparison result.
    auto mutable_token =
        std::span<char>(reinterpret_cast<char*>(const_cast<std::uint8_t*>(token_bytes)), token_len);
    proto::zeroize_token(mutable_token);
    if (!token_ok) {
        send_direct_error(s.fd, 0, proto::ProbeErrorCode::Unauthorized);
        return false;
    }
    if (hello.version.major != 1U) {
        send_direct_error(s.fd, 0, proto::ProbeErrorCode::VersionMismatch);
        return false;
    }
    const std::uint16_t negotiated_minor = std::min<std::uint16_t>(hello.version.minor, 0U);
    const int reg = registry.register_session(hello.client_id, s.peer_pid, s.peer_uid, s.peer_gid,
                                              s.connected_since_ns,
                                              static_cast<std::uint16_t>(s.queue.capacity()));
    if (reg < 0) {
        send_direct_error(s.fd, 0, proto::ProbeErrorCode::Overloaded);
        return false;
    }
    s.registry_index.store(reg, std::memory_order_release);
    s.has_registry.store(true, std::memory_order_release);
    std::memcpy(s.client_id, hello.client_id, sizeof(s.client_id) - 1);
    s.client_id[sizeof(s.client_id) - 1] = '\0';
    proto::ProbeHelloAck ack{};
    ack.version.major = 1;
    ack.version.minor = negotiated_minor;
    ack.instance_id = static_cast<std::uint64_t>(platform->getpid());
    ack.session_id = static_cast<std::uint64_t>(reg + 1);
    ack.supported_source_mask = enabled_mask;
    ack.max_payload_bytes = static_cast<std::uint16_t>(config->ipc.max_payload_bytes);
    ack.max_queued_batches = static_cast<std::uint16_t>(config->ipc.max_queued_batches);
    ack.max_points_per_envelope = static_cast<std::uint16_t>(config->ipc.max_points_per_envelope);
    ack.max_series_per_batch = static_cast<std::uint16_t>(config->ipc.max_series_per_batch);
    ack.sampling_interval_ms = config->sampling_interval_ms;
    std::array<std::uint8_t, proto::probe_hello_ack_encoded_size> ack_payload{};
    if (!proto::encode_probe_hello_ack(ack_payload, ack)) {
        return false;
    }
    proto::ProbeFrameHeader header{};
    header.magic = proto::probe_frame_magic;
    header.kind = static_cast<std::uint16_t>(proto::ProbeMessageKind::HelloAck);
    header.schema_version = proto::probe_schema_version;
    header.payload_size = static_cast<std::uint32_t>(ack_payload.size());
    header.sequence = s.frame_sequence.fetch_add(1U, std::memory_order_relaxed);
    if (!s.queue.try_enqueue(header, ack_payload)) {
        return false;
    }
    s.ready.store(true, std::memory_order_release);
    if (health != nullptr) {
        health->set_connected_clients(registry.connected_total());
    }
    return true;
}

ProbeService::Impl::DatagramState
ProbeService::Impl::receive_session_datagram(std::size_t index, std::size_t& got_out) noexcept {
    auto& s = sessions[index];
    while (true) {
        struct msghdr msg{};
        struct iovec iov{};
        iov.iov_base = s.recv_buffer.data();
        iov.iov_len = s.recv_buffer.size();
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        const ssize_t got = ::recvmsg(s.fd, &msg, MSG_DONTWAIT | MSG_TRUNC);
        if (got < 0) {
            if (errno == EINTR) continue;
            return errno == EAGAIN ? DatagramState::Again : DatagramState::Failed;
        }
        if (got == 0) return DatagramState::Failed;
        const bool truncated = (msg.msg_flags & MSG_TRUNC) != 0;
        if (truncated || static_cast<std::size_t>(got) > s.recv_buffer.size() ||
            static_cast<std::size_t>(got) > 32U + config->ipc.max_payload_bytes) {
            send_direct_error(s.fd, 0, proto::ProbeErrorCode::InvalidPayload);
            return DatagramState::Failed;
        }
        got_out = static_cast<std::size_t>(got);
        return DatagramState::Processed;
    }
}

bool ProbeService::Impl::process_session_datagram(std::size_t index, std::size_t got) noexcept {
    auto& s = sessions[index];
    proto::ProbeFrameHeader header{};
    std::size_t payload_size = 0;
    const auto decoded = proto::decode_frame(
        std::span<const std::uint8_t>(s.recv_buffer.data(), got), config->ipc.max_payload_bytes,
        header, std::span<std::uint8_t>(payload_scratch.data(), payload_scratch.size()),
        payload_size);
    proto::zeroize_token(std::span<char>(reinterpret_cast<char*>(s.recv_buffer.data()),
                                         std::min(got, s.recv_buffer.size())));
    if (!decoded) {
        send_direct_error(s.fd, header.request_id, proto::ProbeErrorCode::InvalidPayload);
        return false;
    }
    const auto payload = std::span<const std::uint8_t>(payload_scratch.data(), payload_size);
    if (!s.ready.load(std::memory_order_acquire)) {
        if (header.kind != static_cast<std::uint16_t>(proto::ProbeMessageKind::Hello)) {
            send_direct_error(s.fd, header.request_id, proto::ProbeErrorCode::InvalidPayload);
            return false;
        }
        return handle_hello(index, payload);
    }
    const int reg = s.registry_index.load(std::memory_order_acquire);
    registry.mark_activity(reg, now_mono());
    if (header.kind != static_cast<std::uint16_t>(proto::ProbeMessageKind::Request)) {
        send_direct_error(s.fd, header.request_id, proto::ProbeErrorCode::Unsupported);
        return true;
    }
    PendingRequest pending{};
    pending.request_id = header.request_id;
    pending.session = static_cast<std::uint16_t>(index);
    if (!proto::decode_probe_request(payload, pending.request)) pending.decode_error = true;
    if (!push_request(pending)) {
        send_direct_error(s.fd, header.request_id, proto::ProbeErrorCode::Overloaded);
    }
    return true;
}

bool ProbeService::Impl::handle_session_read(std::size_t index) noexcept {
    while (true) {
        std::size_t got = 0;
        const DatagramState state = receive_session_datagram(index, got);
        if (state == DatagramState::Again) return true;
        if (state == DatagramState::Failed) return false;
        if (!process_session_datagram(index, got)) return false;
    }
}

void* ProbeService::Impl::endpoint_thread_entry(void* arg) {
    auto* thread_arg = static_cast<ThreadArg*>(arg);
    thread_arg->impl->endpoint_loop();
    return nullptr;
}

core::Result<void, std::string> ProbeService::Impl::wait_service_startup() {
    if (wait_startup_flag(dispatcher_startup, *stop) != 1 ||
        (endpoint_started && wait_startup_flag(endpoint_startup, *stop) != 1)) {
        return std::unexpected("placement.dispatcher/endpoint: required placement failed");
    }
    for (std::size_t i = 0; i < 5U; ++i) {
        if (source_started[i] && wait_startup_flag(source_startup[i], *stop) != 1) {
            return std::unexpected("placement.source: required placement failed");
        }
    }
    return {};
}

} // namespace nexigen::tools::probe
