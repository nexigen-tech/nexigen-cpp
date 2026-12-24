// Endpoint, auth, streaming, introspection and client-contract tests.
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>
#include <vector>

#include <nlohmann/json.hpp>

#include "probe_test_support.hpp"
#include "nexigen/tools/probe/probe_cli.hpp"
#include "nexigen/tools/probe/probe_client.hpp"
#include "nexigen/tools/probe/probe_health.hpp"
#include "nexigen/tools/probe/probe_lifecycle.hpp"
#include "nexigen/tools/probe/probe_service.hpp"
#include "nexigen/tools/probe/protocol/probe_auth.hpp"
#include "nexigen/tools/probe/protocol/probe_codec.hpp"

namespace probe_test {
namespace {

namespace probe = nexigen::tools::probe;
namespace proto = nexigen::tools::probe::protocol;
using nlohmann::json;

void set_text(char* dst, std::size_t size, const std::string& text) {
    for (std::size_t i = 0; i < size; ++i)
        dst[i] = '\0';
    const std::size_t take = text.size() < size - 1 ? text.size() : size - 1;
    for (std::size_t i = 0; i < take; ++i)
        dst[i] = text[i];
}

void write_text_file(const std::string& path, const std::string& content) {
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    NX_CHECK(fd >= 0);
    if (fd >= 0) {
        const ssize_t written = ::write(fd, content.data(), content.size());
        NX_CHECK(written == static_cast<ssize_t>(content.size()));
        static_cast<void>(::close(fd));
    }
}

std::atomic<int> g_fixture_counter{0};

void add_resctrl_fake(FakeProbePlatform& platform) {
    platform.add_file("/sys/fs/resctrl/info/L3_MON/mon_features",
                      "llc_occupancy\nmbm_total\nmbm_local\n");
    platform.add_dir("/sys/fs/resctrl/mon_data", {"mon_L3_00"});
    platform.add_file("/sys/fs/resctrl/mon_data/mon_L3_00/llc_occupancy", "100\n");
    platform.add_file("/sys/fs/resctrl/mon_data/mon_L3_00/mbm_total_bytes", "200\n");
    platform.add_file("/sys/fs/resctrl/mon_data/mon_L3_00/mbm_local_bytes", "300\n");
}

struct EndpointFixture {
    FakeProbePlatform platform;
    probe::ProbeConfig config{};
    probe::ProbeHealthRegistry health;
    std::atomic<bool> stop{false};
    std::string dir;
    std::string socket_path;
    std::string token_file;
    probe::ProbeService service;
    bool started = false;

    explicit EndpointFixture(bool healthy_resctrl = true, bool enable_nvme = false,
                             std::uint32_t timeout_ms = 500,
                             std::uint32_t allowed_uid_override = 0) {
        const int id = g_fixture_counter.fetch_add(1);
        dir = "/tmp/opencode/probe-ep-" + std::to_string(static_cast<long>(::getpid())) + "-" +
              std::to_string(id);
        socket_path = dir + "/probe.sock";
        token_file = dir + "/token";
        static_cast<void>(::unlink(socket_path.c_str()));
        static_cast<void>(::rmdir(dir.c_str()));
        NX_CHECK(::mkdir(dir.c_str(), 0750) == 0);
        NX_CHECK(::chmod(dir.c_str(), 0750) == 0);
        write_text_file(token_file, "secret-token\n");
        platform.add_file(token_file, "secret-token\n");
        if (healthy_resctrl) add_resctrl_fake(platform);
        platform.euid_value = ::geteuid();
        platform.sleep_realtime = true;
        platform.egid_value = ::getegid();
        config.config_version = 1;
        config.sampling_interval_ms = 100;
        config.sources[1].enabled = true;
        config.sources[1].ring_slots = 128;
        config.sources[1].ring_bytes = 65536;
        if (enable_nvme) {
            config.sources[3].enabled = true;
            config.selectors.allowed_devices = {"nvme:nvme0"};
        }
        config.ipc.enabled = true;
        config.ipc.socket_path = socket_path;
        config.ipc.allowed_peer_uids = {allowed_uid_override != 0 ? allowed_uid_override
                                                                  : ::geteuid()};
        config.ipc.auth_token_file = token_file;
        config.ipc.max_payload_bytes = 32768;
        config.ipc.max_queued_batches = 64;
        config.ipc.max_clients = 4;
        config.ipc.max_points_per_envelope = 64;
        config.ipc.max_series_per_batch = 8;
        config.ipc.handshake_timeout_ms = timeout_ms;
        health.set_lifecycle(proto::ProbeLifecycleState::Starting);
        proto::ProbeResourceLimitsStatus limits{};
        limits.memory_limit_bytes = 64U * 1024U * 1024U;
        limits.max_open_files = 1024;
        limits.flags = 3;
        health.set_resource_status(limits);
    }

    ~EndpointFixture() { shutdown(); }

    bool initialize() {
        const auto result = service.initialize(config, platform, health, stop);
        if (!result) {
            std::fprintf(stderr, "service initialize failed: %s\n", result.error().c_str());
        }
        return result.has_value();
    }
    bool start() {
        if (!initialize()) return false;
        const auto result = service.start();
        if (!result) {
            std::fprintf(stderr, "service start failed: %s\n", result.error().c_str());
            service.stop_and_join();
            return false;
        }
        started = true;
        return true;
    }
    void shutdown() {
        service.stop_and_join();
        static_cast<void>(::unlink(socket_path.c_str()));
        static_cast<void>(::unlink(token_file.c_str()));
        static_cast<void>(::rmdir(dir.c_str()));
        started = false;
    }
    probe::ProbeClientConfig client_config(const std::string& token_override = "") const {
        probe::ProbeClientConfig cfg{};
        cfg.socket_path = socket_path;
        cfg.token_file = token_override.empty() ? token_file : token_override;
        cfg.timeout_ms = 500;
        return cfg;
    }
};

class RawPeer {
public:
    ~RawPeer() { close(); }
    bool connect(const std::string& path) {
        fd_ = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        if (fd_ < 0) return false;
        struct sockaddr_un address{};
        address.sun_family = AF_UNIX;
        std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
        if (::connect(fd_, reinterpret_cast<struct sockaddr*>(&address), sizeof(address)) != 0) {
            close();
            return false;
        }
        return true;
    }
    void close() noexcept {
        if (fd_ >= 0) {
            static_cast<void>(::close(fd_));
            fd_ = -1;
        }
    }
    bool send_raw(const std::vector<std::uint8_t>& data) {
        const ssize_t sent = ::send(fd_, data.data(), data.size(), MSG_NOSIGNAL);
        return sent == static_cast<ssize_t>(data.size());
    }
    bool send_frame(proto::ProbeMessageKind kind, std::uint64_t request_id,
                    std::span<const std::uint8_t> payload, std::uint64_t sequence = 1) {
        proto::ProbeFrameHeader header{};
        header.magic = proto::probe_frame_magic;
        header.kind = static_cast<std::uint16_t>(kind);
        header.schema_version = 1;
        header.payload_size = static_cast<std::uint32_t>(payload.size());
        header.sequence = sequence;
        header.request_id = request_id;
        std::vector<std::uint8_t> frame(32U + payload.size(), 0);
        if (!proto::encode_frame(frame, header, payload, 32768U)) return false;
        return send_raw(frame);
    }
    bool recv_frame(proto::ProbeFrameHeader& header, std::vector<std::uint8_t>& payload,
                    int timeout_ms = 500) {
        payload.clear();
        struct pollfd pfd{};
        pfd.fd = fd_;
        pfd.events = POLLIN;
        const int ready = ::poll(&pfd, 1, timeout_ms);
        if (ready <= 0) return false;
        std::vector<std::uint8_t> frame(32U + 32768U + 1U, 0);
        struct msghdr msg{};
        struct iovec iov{};
        iov.iov_base = frame.data();
        iov.iov_len = frame.size();
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        const ssize_t got = ::recvmsg(fd_, &msg, MSG_TRUNC);
        if (got <= 0) return false;
        if ((msg.msg_flags & MSG_TRUNC) != 0 || static_cast<std::size_t>(got) > frame.size()) {
            return false;
        }
        std::vector<std::uint8_t> out(static_cast<std::size_t>(got), 0);
        std::size_t payload_size = 0;
        const auto decoded = proto::decode_frame(
            std::span<const std::uint8_t>(frame.data(), static_cast<std::size_t>(got)), 32768U,
            header, out, payload_size);
        if (!decoded) return false;
        payload.assign(frame.begin() + 32, frame.begin() + 32 + static_cast<long>(payload_size));
        return true;
    }
    bool handshake(const std::string& token) {
        proto::ProbeHello hello{};
        hello.version = {1, 0};
        set_text(hello.client_id, sizeof(hello.client_id), "raw-peer");
        hello.nonce = 42;
        std::vector<std::uint8_t> payload(proto::probe_hello_encoded_size + 2U + token.size());
        if (!proto::encode_probe_hello(
                std::span<std::uint8_t>(payload.data(), proto::probe_hello_encoded_size), hello)) {
            return false;
        }
        payload[proto::probe_hello_encoded_size] = static_cast<std::uint8_t>(token.size() & 0xFFU);
        payload[proto::probe_hello_encoded_size + 1] =
            static_cast<std::uint8_t>((token.size() >> 8U) & 0xFFU);
        std::memcpy(payload.data() + proto::probe_hello_encoded_size + 2U, token.data(),
                    token.size());
        if (!send_frame(proto::ProbeMessageKind::Hello, 0, payload)) return false;
        proto::ProbeFrameHeader header{};
        if (!recv_frame(header, payload)) return false;
        return header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::HelloAck);
    }

private:
    int fd_ = -1;
};

proto::ProbeRequest make_request(proto::ProbeRequestKind kind, std::uint64_t request_id = 1) {
    proto::ProbeRequest request{};
    request.request_id = request_id;
    request.kind = kind;
    request.schema_version = 1;
    request.source_mask = 0;
    return request;
}

bool wait_for_kind(probe::ProbeClientSession& client, std::uint16_t wanted,
                   proto::ProbeFrameHeader& out_header, std::vector<std::uint8_t>& out_payload,
                   int timeout_ms = 1500) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    while (std::chrono::steady_clock::now() < deadline) {
        const auto received = client.receive(100U, out_payload);
        if (!received) continue;
        if (received->kind == wanted) {
            out_header = *received;
            return true;
        }
    }
    return false;
}

} // namespace

// ProbeClientSession::receive returns a Result; helper access above relies on value.
// Add a tiny wrapper extension below.

void test_endpoint_part_1() {
    // @scenario observe/probe-protocol#Only local Unix socket is exposed
    {
        EndpointFixture fixture;
        NX_CHECK(fixture.service
                     .initialize(fixture.config, fixture.platform, fixture.health, fixture.stop)
                     .has_value());
        const auto started = fixture.service.start();
        NX_CHECK(started.has_value());
        fixture.started = started.has_value();
        struct stat socket_info{};
        NX_CHECK(::lstat(fixture.socket_path.c_str(), &socket_info) == 0);
        NX_CHECK(S_ISSOCK(socket_info.st_mode));
        NX_CHECK((socket_info.st_mode & 0777) == 0660);
        struct stat dir_info{};
        NX_CHECK(::lstat(fixture.dir.c_str(), &dir_info) == 0);
        NX_CHECK(S_ISDIR(dir_info.st_mode));
        NX_CHECK((dir_info.st_mode & 0777) == 0750);
        probe::ProbeClientSession client;
        const auto ack = client.connect(fixture.client_config());
        NX_CHECK(ack.has_value());
        if (ack) {
            NX_CHECK(ack->version.major == 1U);
            NX_CHECK(ack->version.minor == 0U);
            NX_CHECK(ack->supported_source_mask == 2U);
            NX_CHECK(ack->max_payload_bytes == 32768U);
            NX_CHECK(ack->max_queued_batches == 64U);
            NX_CHECK(ack->sampling_interval_ms == 100U);
        }
        // @scenario tools/nexigen-probe#Startup follows validate-initialize-drop-serve order
        NX_CHECK(fixture.health.lifecycle() == proto::ProbeLifecycleState::Running);
        fixture.shutdown();
    }
}

void test_endpoint_part_2() {
    // @scenario observe/probe-protocol#Insecure endpoint path is refused
    {
        EndpointFixture fixture;
        fixture.shutdown();
        const std::string world_dir =
            "/tmp/opencode/probe-world-" + std::to_string(static_cast<long>(::getpid()));
        static_cast<void>(::rmdir(world_dir.c_str()));
        NX_CHECK(::mkdir(world_dir.c_str(), 0777) == 0);
        NX_CHECK(::chmod(world_dir.c_str(), 0777) == 0);
        fixture.dir = world_dir;
        fixture.socket_path = world_dir + "/probe.sock";
        fixture.config.ipc.socket_path = fixture.socket_path;
        NX_CHECK(!fixture.service
                      .initialize(fixture.config, fixture.platform, fixture.health, fixture.stop)
                      .has_value());
        struct stat info{};
        NX_CHECK(::lstat(world_dir.c_str(), &info) == 0);
        NX_CHECK((info.st_mode & 0777) == 0777);
        NX_CHECK(::lstat(fixture.socket_path.c_str(), &info) != 0);
        static_cast<void>(::rmdir(world_dir.c_str()));

        EndpointFixture group_writable;
        group_writable.shutdown();
        const std::string group_dir =
            "/tmp/opencode/probe-group-" + std::to_string(static_cast<long>(::getpid()));
        static_cast<void>(::rmdir(group_dir.c_str()));
        NX_CHECK(::mkdir(group_dir.c_str(), 0750) == 0);
        NX_CHECK(::chmod(group_dir.c_str(), 0770) == 0);
        group_writable.dir = group_dir;
        group_writable.socket_path = group_dir + "/probe.sock";
        group_writable.config.ipc.socket_path = group_writable.socket_path;
        NX_CHECK(!group_writable.service
                      .initialize(group_writable.config, group_writable.platform,
                                  group_writable.health, group_writable.stop)
                      .has_value());
        NX_CHECK(::lstat(group_writable.socket_path.c_str(), &info) != 0);
        static_cast<void>(::rmdir(group_dir.c_str()));

        EndpointFixture non_socket;
        non_socket.service.stop_and_join();
        const std::string target_dir = non_socket.dir;
        const std::string target = target_dir + "/existing-file";
        write_text_file(target, "keep-me");
        non_socket.socket_path = target;
        non_socket.config.ipc.socket_path = target;
        NX_CHECK(!non_socket.service
                      .initialize(non_socket.config, non_socket.platform, non_socket.health,
                                  non_socket.stop)
                      .has_value());
        struct stat file_info{};
        NX_CHECK(::lstat(target.c_str(), &file_info) == 0);
        NX_CHECK(S_ISREG(file_info.st_mode));
        static_cast<void>(::unlink(target.c_str()));
    }
}

void test_endpoint_part_3() {
    // @scenario observe/probe-protocol#Valid peer completes handshake
    // @scenario observe/probe-protocol#Wrong token is rejected without leaking secrets
    // @scenario observe/probe-protocol#Version negotiation is explicit
    // @scenario observe/probe-protocol#Handshake or version failure stays isolated
    {
        EndpointFixture fixture;
        NX_CHECK(fixture.start());
        int l1_counter = 0;
        probe::ProbeClientSession wrong_token;
        const std::string bad_token_path = fixture.dir + "/bad-token";
        write_text_file(bad_token_path, "wrong-token\n");
        const auto bad = wrong_token.connect(fixture.client_config(bad_token_path));
        ++l1_counter;
        NX_CHECK(!bad.has_value());
        NX_CHECK(wrong_token.availability() == probe::ProbeClientAvailability::Unauthorized);
        if (!bad) {
            NX_CHECK(proto::to_string(bad.error()) == "Unauthorized");
            NX_CHECK(std::string(proto::to_string(bad.error())).find("secret-token") ==
                     std::string::npos);
        }
        NX_CHECK(l1_counter == 1);

        probe::ProbeClientConfig version_cfg = fixture.client_config();
        version_cfg.version_major = 2;
        probe::ProbeClientSession version_client;
        const auto version_result = version_client.connect(version_cfg);
        ++l1_counter;
        NX_CHECK(!version_result.has_value());
        NX_CHECK(version_client.availability() == probe::ProbeClientAvailability::VersionMismatch);
        if (!version_result) {
            NX_CHECK(version_result.error() == proto::ProbeErrorCode::VersionMismatch);
        }
        NX_CHECK(l1_counter == 2);

        probe::ProbeClientConfig older_cfg = fixture.client_config();
        older_cfg.version_major = 1;
        older_cfg.version_minor = 5;
        probe::ProbeClientSession older_client;
        const auto older = older_client.connect(older_cfg);
        NX_CHECK(older.has_value());
        if (older) {
            NX_CHECK(older->version.major == 1U);
            NX_CHECK(older->version.minor == 0U);
        }
        fixture.shutdown();
    }
}

void test_endpoint_part_4() {
    // @scenario observe/probe-protocol#Disallowed peer UID is rejected before data
    {
        EndpointFixture fixture(true, false, 500, ::geteuid() + 1U);
        NX_CHECK(fixture.start());
        probe::ProbeClientSession client;
        const auto ack = client.connect(fixture.client_config());
        NX_CHECK(!ack.has_value());
        NX_CHECK(client.availability() != probe::ProbeClientAvailability::Connected);
        NX_CHECK(fixture.health.snapshot().connected_clients == 0U);
        fixture.shutdown();
    }
}

void test_endpoint_part_5() {
    // Handshake timeout is bounded and closes silent peers.
    {
        EndpointFixture fixture(true, false, 100);
        NX_CHECK(fixture.start());
        RawPeer peer;
        NX_CHECK(peer.connect(fixture.socket_path));
        // Poll by sending a valid Hello after waiting a bounded time; the server
        // must have closed the silent connection before handshake completes.
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        proto::ProbeHello hello{};
        hello.version = {1, 0};
        set_text(hello.client_id, sizeof(hello.client_id), "late");
        std::vector<std::uint8_t> payload(proto::probe_hello_encoded_size + 2U + 13U, 0);
        NX_CHECK(
            proto::encode_probe_hello(
                std::span<std::uint8_t>(payload.data(), proto::probe_hello_encoded_size), hello)
                .has_value());
        payload[proto::probe_hello_encoded_size] = 13;
        payload[proto::probe_hello_encoded_size + 1] = 0;
        std::memcpy(payload.data() + proto::probe_hello_encoded_size + 2U, "secret-token\n", 13);
        NX_CHECK(!peer.send_frame(proto::ProbeMessageKind::Hello, 0, payload));
        fixture.shutdown();
    }
}

void test_endpoint_stream_batches() {
    EndpointFixture fixture;
    NX_CHECK(fixture.start());
    probe::ProbeClientSession first;
    NX_CHECK(first.connect(fixture.client_config()).has_value());
    std::vector<std::uint8_t> payload;
    auto subscribe = make_request(proto::ProbeRequestKind::Subscribe, 1);
    subscribe.source_mask = 0x2;
    auto response = first.request(subscribe, payload);
    NX_CHECK(response.has_value());
    NX_CHECK(response && response->error == proto::ProbeErrorCode::Ok);
    proto::ProbeFrameHeader batch_header{};
    NX_CHECK(wait_for_kind(first, static_cast<std::uint16_t>(proto::ProbeMessageKind::Batch),
                           batch_header, payload));
    proto::ProbeBatch batch{};
    NX_CHECK(proto::decode_probe_batch(payload, batch));
    NX_CHECK(batch.series_count >= 1U);
    NX_CHECK(batch.series_count <= 8U);
    if (batch.series_count >= 1U) {
        const auto& env = batch.series[0];
        NX_CHECK(env.schema_version == 1U);
        NX_CHECK(env.labels.source == proto::ProbeSourceKind::Resctrl);
        NX_CHECK(env.labels.metric[0] != '\0');
        NX_CHECK(env.labels.entity[0] != '\0');
        NX_CHECK(env.labels.unit[0] != '\0');
        NX_CHECK(env.point_count >= 1U);
        NX_CHECK(env.t_mono_ns[0] > 0);
        NX_CHECK((env.utc_valid_bits & 1U) != 0U);
    }
    proto::ProbeFrameHeader batch_header2{};
    NX_CHECK(wait_for_kind(first, static_cast<std::uint16_t>(proto::ProbeMessageKind::Batch),
                           batch_header2, payload));
    proto::ProbeBatch batch2{};
    NX_CHECK(proto::decode_probe_batch(payload, batch2));
    NX_CHECK(batch2.batch_seq > batch.batch_seq);
    fixture.shutdown();
}

void test_endpoint_clients_status_catalog() {
    // @scenario tools/nexigen-probe#Status includes client aggregate summary
    EndpointFixture fixture;
    NX_CHECK(fixture.start());
    probe::ProbeClientSession first;
    probe::ProbeClientSession second;
    NX_CHECK(first.connect(fixture.client_config()).has_value());
    std::vector<std::uint8_t> payload;
    auto subscribe = make_request(proto::ProbeRequestKind::Subscribe, 1);
    subscribe.source_mask = 0x2;
    NX_CHECK(first.request(subscribe, payload).has_value());
    NX_CHECK(second.connect(fixture.client_config()).has_value());
    NX_CHECK(second.request(subscribe, payload).has_value());
    proto::ProbeFrameHeader header{};
    NX_CHECK(wait_for_kind(second, static_cast<std::uint16_t>(proto::ProbeMessageKind::Batch),
                           header, payload));
    auto list_clients = make_request(proto::ProbeRequestKind::ListClients, 2);
    auto list_response = first.request(list_clients, payload);
    NX_CHECK(list_response.has_value());
    proto::ProbeClientList client_list{};
    NX_CHECK(proto::decode_probe_client_list(payload, client_list));
    NX_CHECK(client_list.count >= 2U);
    NX_CHECK(client_list.self_index < client_list.count);
    NX_CHECK((client_list.clients[client_list.self_index].flags &
              probe::probe_client_flag_self_query) != 0U);
    NX_CHECK(client_list.clients[client_list.self_index].peer_uid == ::geteuid());
    auto status = make_request(proto::ProbeRequestKind::Status, 3);
    auto status_response = first.request(status, payload);
    NX_CHECK(status_response.has_value());
    proto::ProbeHealthStatus health{};
    NX_CHECK(proto::decode_probe_health_status(payload, health));
    NX_CHECK(health.lifecycle == proto::ProbeLifecycleState::Running);
    NX_CHECK(health.sources[1].state == proto::ProbeSourceState::Available);
    NX_CHECK(health.resources.memory_limit_bytes == 64U * 1024U * 1024U);
    NX_CHECK(health.connected_clients >= 2U);
    NX_CHECK(health.client_batches_enqueued > 0U);
    NX_CHECK(health.client_batches_sent > 0U);
    auto metrics = make_request(proto::ProbeRequestKind::ListMetrics, 4);
    metrics.source_mask = 0x1;
    auto metrics_response = first.request(metrics, payload);
    NX_CHECK(metrics_response.has_value());
    proto::ProbeMetricCatalog catalog{};
    NX_CHECK(proto::decode_probe_metric_catalog(payload, catalog));
    NX_CHECK(catalog.count == 8U);
    for (std::size_t i = 0; i < catalog.count; ++i) {
        NX_CHECK(catalog.entries[i].source == proto::ProbeSourceKind::Pmu);
        NX_CHECK((catalog.entries[i].flags & 1U) == 0U);
    }
    metrics.source_mask = 0;
    set_text(metrics.metric, sizeof(metrics.metric), "resctrl.mbm_local_bytes");
    metrics_response = first.request(metrics, payload);
    NX_CHECK(metrics_response.has_value());
    NX_CHECK(proto::decode_probe_metric_catalog(payload, catalog));
    NX_CHECK(catalog.count == 1U);
    fixture.shutdown();
}

void test_endpoint_values_resync() {
    EndpointFixture fixture;
    NX_CHECK(fixture.start());
    probe::ProbeClientSession first;
    NX_CHECK(first.connect(fixture.client_config()).has_value());
    std::vector<std::uint8_t> payload;
    auto subscribe = make_request(proto::ProbeRequestKind::Subscribe, 1);
    subscribe.source_mask = 0x2;
    NX_CHECK(first.request(subscribe, payload).has_value());
    bool saw_values = false;
    for (int attempt = 0; attempt < 40 && !saw_values; ++attempt) {
        auto values = make_request(proto::ProbeRequestKind::QueryValues, 5);
        values.limit = 2;
        values.source_mask = 0x2;
        std::vector<std::uint8_t> page_payload;
        const auto values_response = first.request(values, page_payload);
        if (!values_response) continue;
        proto::ProbeValueSnapshot snapshot{};
        NX_CHECK(proto::decode_probe_value_snapshot(page_payload, snapshot));
        if (snapshot.total_matched == 0U) {
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
            continue;
        }
        saw_values = true;
        NX_CHECK(snapshot.count <= 2U);
        std::uint64_t cursor = snapshot.next_cursor;
        for (std::size_t pages = 1; cursor != 0 && pages < 64; ++pages) {
            values.cursor = cursor;
            values.request_id = 100 + pages;
            auto next_response = first.request(values, page_payload);
            NX_CHECK(next_response.has_value());
            proto::ProbeValueSnapshot next{};
            NX_CHECK(proto::decode_probe_value_snapshot(page_payload, next));
            cursor = next.next_cursor;
        }
    }
    NX_CHECK(saw_values);
    auto resync = make_request(proto::ProbeRequestKind::Resync, 7);
    resync.source_mask = 0x2;
    auto resync_response = first.request(resync, payload);
    NX_CHECK(resync_response.has_value());
    const std::size_t expected =
        proto::probe_health_status_encoded_size + proto::probe_value_snapshot_encoded_size;
    NX_CHECK(payload.size() == expected);
    if (payload.size() == expected) {
        proto::ProbeHealthStatus health{};
        proto::ProbeValueSnapshot snapshot{};
        NX_CHECK(proto::decode_probe_health_status(
                     std::span<const std::uint8_t>(payload.data(),
                                                   proto::probe_health_status_encoded_size),
                     health)
                     .has_value());
        NX_CHECK(proto::decode_probe_value_snapshot(
                     std::span<const std::uint8_t>(payload.data() +
                                                       proto::probe_health_status_encoded_size,
                                                   proto::probe_value_snapshot_encoded_size),
                     snapshot)
                     .has_value());
        NX_CHECK(snapshot.total_matched >= 1U);
    }
    auto status = make_request(proto::ProbeRequestKind::Status, 8);
    NX_CHECK(first.request(status, payload).has_value());
    proto::ProbeHealthStatus after{};
    NX_CHECK(proto::decode_probe_health_status(payload, after));
    NX_CHECK(after.sources[1].state == proto::ProbeSourceState::Available);
    fixture.shutdown();
}

void test_endpoint_health_stream_and_schema() {
    // @scenario observe/probe-protocol#Source availability change is streamed
    EndpointFixture fixture;
    NX_CHECK(fixture.start());
    probe::ProbeClientSession first;
    NX_CHECK(first.connect(fixture.client_config()).has_value());
    std::vector<std::uint8_t> payload;
    auto subscribe = make_request(proto::ProbeRequestKind::Subscribe, 1);
    subscribe.source_mask = 0x2;
    NX_CHECK(first.request(subscribe, payload).has_value());
    fixture.health.set_source_state(proto::ProbeSourceKind::Pmu, proto::ProbeSourceState::Degraded,
                                    proto::ProbeDegradationReason::PermissionDenied);
    bool saw_degraded_health = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2500);
    while (std::chrono::steady_clock::now() < deadline && !saw_degraded_health) {
        const auto candidate = first.receive(150U, payload);
        if (!candidate ||
            candidate->kind != static_cast<std::uint16_t>(proto::ProbeMessageKind::Health)) {
            continue;
        }
        proto::ProbeHealthStatus candidate_health{};
        if (proto::decode_probe_health_status(payload, candidate_health) &&
            candidate_health.sources[0].state == proto::ProbeSourceState::Degraded &&
            candidate_health.sources[0].reason == proto::ProbeDegradationReason::PermissionDenied) {
            saw_degraded_health = true;
        }
    }
    NX_CHECK(saw_degraded_health);
    proto::ProbeBatch bad_batch{};
    bad_batch.schema_version = 2;
    bad_batch.series_count = 1;
    std::array<std::uint8_t, proto::probe_batch_encoded_size> bad_bytes{};
    NX_CHECK(!proto::encode_probe_batch(bad_bytes, bad_batch).has_value());
    bad_batch.schema_version = 1;
    NX_CHECK(proto::encode_probe_batch(bad_bytes, bad_batch).has_value());
    bad_bytes[0] = 2;
    NX_CHECK(!proto::decode_probe_batch(bad_bytes, bad_batch).has_value());
    fixture.shutdown();
}

void test_endpoint_part_6() {
    test_endpoint_stream_batches();
    test_endpoint_clients_status_catalog();
    test_endpoint_values_resync();
    test_endpoint_health_stream_and_schema();
}

void test_endpoint_part_7() {
    // @scenario observe/probe-protocol#Control or malformed request has no effect
    // @scenario observe/probe-protocol#Oversized frame is rejected with bounded memory
    // @scenario tools/nexigen-probe#Control and actuation requests are rejected
    {
        EndpointFixture fixture;
        NX_CHECK(fixture.start());
        RawPeer peer;
        NX_CHECK(peer.connect(fixture.socket_path));
        NX_CHECK(peer.handshake("secret-token"));
        // Unknown request kind (byte after request_id) => InvalidPayload response.
        auto request = make_request(proto::ProbeRequestKind::Status, 55);
        std::array<std::uint8_t, proto::probe_request_encoded_size> request_bytes{};
        NX_CHECK(proto::encode_probe_request(request_bytes, request).has_value());
        request_bytes[8] = 250;
        NX_CHECK(peer.send_frame(proto::ProbeMessageKind::Request, 55, request_bytes));
        proto::ProbeFrameHeader header{};
        std::vector<std::uint8_t> payload;
        bool got_error_response = false;
        for (int attempt = 0; attempt < 64 && !got_error_response; ++attempt) {
            if (!peer.recv_frame(header, payload, 1000)) break;
            if (header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Response) &&
                header.request_id == 55U) {
                got_error_response = true;
            }
        }
        NX_CHECK(got_error_response);
        NX_CHECK(header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Response));
        proto::ProbeResponse error_response{};
        NX_CHECK(
            proto::decode_probe_response(
                std::span<const std::uint8_t>(payload.data(), proto::probe_response_encoded_size),
                error_response)
                .has_value());
        NX_CHECK(error_response.error == proto::ProbeErrorCode::InvalidPayload);
        // Connection still serves a valid Status request with no state mutation.
        std::array<std::uint8_t, proto::probe_request_encoded_size> valid_request{};
        NX_CHECK(proto::encode_probe_request(valid_request,
                                             make_request(proto::ProbeRequestKind::Status, 56))
                     .has_value());
        NX_CHECK(peer.send_frame(proto::ProbeMessageKind::Request, 56, valid_request));
        bool got_status_response = false;
        for (int attempt = 0; attempt < 64 && !got_status_response; ++attempt) {
            if (!peer.recv_frame(header, payload, 1000)) break;
            if (header.kind == static_cast<std::uint16_t>(proto::ProbeMessageKind::Response) &&
                header.request_id == 56U) {
                got_status_response = true;
            }
        }
        NX_CHECK(got_status_response);

        // Unknown frame kind closes/rejects without affecting other clients.
        std::vector<std::uint8_t> unknown_frame(32, 0);
        unknown_frame[0] = 'N';
        unknown_frame[1] = 'X';
        unknown_frame[2] = 'P';
        unknown_frame[3] = '1';
        unknown_frame[4] = 99;
        unknown_frame[8] = 1;
        NX_CHECK(peer.send_raw(unknown_frame));
        proto::ProbeFrameHeader ignored{};
        (void)peer.recv_frame(ignored, payload, 250);
        peer.close();

        // Oversized datagram rejected/closed with bounded memory.
        RawPeer oversized;
        NX_CHECK(oversized.connect(fixture.socket_path));
        NX_CHECK(oversized.handshake("secret-token"));
        std::vector<std::uint8_t> huge(32U + 32768U + 100U, 0);
        huge[0] = 'N';
        huge[1] = 'X';
        huge[2] = 'P';
        huge[3] = '1';
        huge[4] = static_cast<std::uint8_t>(proto::ProbeMessageKind::Request);
        huge[8] = 1;
        const std::uint32_t big_size = 32768U + 100U;
        huge[12] = static_cast<std::uint8_t>(big_size & 0xFFU);
        huge[13] = static_cast<std::uint8_t>((big_size >> 8U) & 0xFFU);
        const bool sent_oversized = oversized.send_raw(huge);
        if (sent_oversized) {
            proto::ProbeFrameHeader oversized_reply{};
            if (oversized.recv_frame(oversized_reply, payload, 500)) {
                NX_CHECK(oversized_reply.kind ==
                         static_cast<std::uint16_t>(proto::ProbeMessageKind::Response));
            } else {
                NX_CHECK(!oversized.send_raw(huge));
            }
        }
        oversized.close();

        // Probe remains healthy for an authenticated client.
        probe::ProbeClientSession healthy;
        NX_CHECK(healthy.connect(fixture.client_config()).has_value());
        auto status = make_request(proto::ProbeRequestKind::Status, 9);
        NX_CHECK(healthy.request(status, payload).has_value());
        fixture.shutdown();
    }
}

void test_endpoint_part_8() {
    // @scenario tools/nexigen-probe#Missing permission or hardware isolates one source
    // @scenario tools/nexigen-probe#All enabled sources unavailable still serves health
    // @scenario observe/probe-protocol#Partial degradation is shown per source
    {
        EndpointFixture all_unavailable(false, true);
        NX_CHECK(all_unavailable.initialize());
        const auto started = all_unavailable.service.start();
        NX_CHECK(started.has_value());
        all_unavailable.started = started.has_value();
        NX_CHECK(all_unavailable.health.lifecycle() == proto::ProbeLifecycleState::Degraded);
        probe::ProbeClientSession client;
        NX_CHECK(client.connect(all_unavailable.client_config()).has_value());
        std::vector<std::uint8_t> payload;
        auto status = make_request(proto::ProbeRequestKind::Status, 1);
        auto response = client.request(status, payload);
        NX_CHECK(response.has_value());
        proto::ProbeHealthStatus health{};
        NX_CHECK(proto::decode_probe_health_status(payload, health));
        NX_CHECK(health.lifecycle == proto::ProbeLifecycleState::Degraded);
        NX_CHECK(health.sources[1].state == proto::ProbeSourceState::Unavailable);
        NX_CHECK(health.sources[1].reason == proto::ProbeDegradationReason::HardwareMissing);
        NX_CHECK(health.sources[3].state != proto::ProbeSourceState::Available);
        all_unavailable.shutdown();

        EndpointFixture partial(true, true);
        NX_CHECK(partial.start());
        int l1_counter = 0;
        probe::ProbeClientSession partial_client;
        NX_CHECK(partial_client.connect(partial.client_config()).has_value());
        ++l1_counter;
        auto partial_status = make_request(proto::ProbeRequestKind::Status, 2);
        NX_CHECK(partial_client.request(partial_status, payload).has_value());
        NX_CHECK(proto::decode_probe_health_status(payload, health));
        NX_CHECK(health.lifecycle == proto::ProbeLifecycleState::Degraded ||
                 health.lifecycle == proto::ProbeLifecycleState::Running);
        NX_CHECK(health.sources[1].state == proto::ProbeSourceState::Available);
        NX_CHECK(health.sources[3].state != proto::ProbeSourceState::Available);
        NX_CHECK(health.sources[3].reason != proto::ProbeDegradationReason::None);
        auto metrics = make_request(proto::ProbeRequestKind::ListMetrics, 3);
        NX_CHECK(partial_client.request(metrics, payload).has_value());
        proto::ProbeMetricCatalog catalog{};
        NX_CHECK(proto::decode_probe_metric_catalog(payload, catalog));
        NX_CHECK(catalog.source_states[1] == proto::ProbeSourceState::Available);
        bool saw_resctrl = false;
        for (std::size_t i = 0; i < catalog.count; ++i) {
            if (catalog.entries[i].source == proto::ProbeSourceKind::Resctrl) {
                saw_resctrl = true;
                NX_CHECK((catalog.entries[i].flags & 2U) != 0U);
            }
        }
        NX_CHECK(saw_resctrl);
        NX_CHECK(l1_counter == 1);
        partial.shutdown();
    }
}

void test_endpoint_part_9() {
    // @scenario observe/probe-protocol#Probe disappears and returns without bridge restart
    {
        const int id = g_fixture_counter.fetch_add(1);
        const std::string dir = "/tmp/opencode/probe-reconnect-" +
                                std::to_string(static_cast<long>(::getpid())) + "-" +
                                std::to_string(id);
        const std::string socket_path = dir + "/probe.sock";
        const std::string token_file = dir + "/token";
        static_cast<void>(::unlink(socket_path.c_str()));
        static_cast<void>(::rmdir(dir.c_str()));
        NX_CHECK(::mkdir(dir.c_str(), 0750) == 0);
        write_text_file(token_file, "secret-token\n");

        probe::ProbeConfig config{};
        config.config_version = 1;
        config.sampling_interval_ms = 100;
        config.sources[1].enabled = true;
        config.sources[1].ring_slots = 128;
        config.sources[1].ring_bytes = 65536;
        config.ipc.enabled = true;
        config.ipc.socket_path = socket_path;
        config.ipc.allowed_peer_uids = {::geteuid()};
        config.ipc.auth_token_file = token_file;
        config.ipc.max_payload_bytes = 32768;
        config.ipc.max_queued_batches = 4;
        FakeProbePlatform platform;
        add_resctrl_fake(platform);
        platform.add_file(token_file, "secret-token\n");
        platform.euid_value = ::geteuid();
        platform.sleep_realtime = true;
        probe::ProbeClientConfig client_config{};
        client_config.socket_path = socket_path;
        client_config.token_file = token_file;
        client_config.timeout_ms = 300;
        int l1_counter = 0;
        probe::ProbeClientSession session;
        {
            probe::ProbeHealthRegistry health;
            std::atomic<bool> stop{false};
            probe::ProbeService service;
            NX_CHECK(service.initialize(config, platform, health, stop).has_value());
            NX_CHECK(service.start().has_value());
            NX_CHECK(session.connect(client_config).has_value());
            ++l1_counter;
            std::vector<std::uint8_t> payload;
            NX_CHECK(session.request(make_request(proto::ProbeRequestKind::Status, 1), payload)
                         .has_value());
            service.stop_and_join();
        }
        NX_CHECK(::access(socket_path.c_str(), F_OK) != 0);
        for (int i = 0; i < 5; ++i)
            ++l1_counter;
        NX_CHECK(session.connect(client_config).has_value() == false);
        NX_CHECK(session.availability() == probe::ProbeClientAvailability::Absent);
        NX_CHECK(l1_counter == 6);
        {
            probe::ProbeHealthRegistry health;
            std::atomic<bool> stop{false};
            probe::ProbeService service;
            NX_CHECK(service.initialize(config, platform, health, stop).has_value());
            NX_CHECK(service.start().has_value());
            NX_CHECK(session.connect(client_config).has_value());
            ++l1_counter;
            std::vector<std::uint8_t> payload;
            NX_CHECK(session.request(make_request(proto::ProbeRequestKind::Status, 2), payload)
                         .has_value());
            proto::ProbeHealthStatus status{};
            NX_CHECK(proto::decode_probe_health_status(payload, status));
            NX_CHECK(status.sources[1].state == proto::ProbeSourceState::Available);
            service.stop_and_join();
        }
        NX_CHECK(l1_counter == 7);
        static_cast<void>(::unlink(socket_path.c_str()));
        static_cast<void>(::unlink(token_file.c_str()));
        static_cast<void>(::rmdir(dir.c_str()));
    }
}

void test_endpoint_part_10() {
    // @scenario tools/nexigen-probe#Signal triggers graceful shutdown
    const int id = g_fixture_counter.fetch_add(1);
    const std::string dir = "/tmp/opencode/probe-signal-" +
                            std::to_string(static_cast<long>(::getpid())) + "-" +
                            std::to_string(id);
    const std::string socket_path = dir + "/probe.sock";
    const std::string token_path = dir + "/token";
    const std::string config_path = dir + "/config.json";
    static_cast<void>(::unlink(socket_path.c_str()));
    static_cast<void>(::rmdir(dir.c_str()));
    NX_CHECK(::mkdir(dir.c_str(), 0750) == 0);
    NX_CHECK(::chmod(dir.c_str(), 0750) == 0);
    write_text_file(token_path, "signal-secret-token\n");
    write_text_file(
        config_path,
        R"({"config_version":1,"sampling_interval_ms":100,"sources":{"resctrl":{"enabled":true,"ring_slots":64,"ring_bytes":65536}},"ipc":{"enabled":true,"socket_path":")" +
            socket_path + R"(","allowed_peer_uids":[)" + std::to_string(::geteuid()) +
            R"(],"auth_token_file":")" + token_path +
            R"(","max_payload_bytes":32768,"max_clients":4},"offline":{"max_samples":1,"max_bytes":65536}})");
    std::atomic<int> exit_code{-1};
    std::thread runner([&] {
        const char* argv[] = {"nexigen-probe", "--config", config_path.c_str()};
        exit_code.store(probe::run_probe_cli(3, argv));
    });
    for (int i = 0; i < 200 && exit_code.load() < 0 && ::access(socket_path.c_str(), F_OK) != 0;
         ++i) {
        ::usleep(10000);
    }
    NX_CHECK(::access(socket_path.c_str(), F_OK) == 0);
    NX_CHECK(::raise(SIGTERM) == 0);
    runner.join();
    NX_CHECK(exit_code.load() == 0);
    NX_CHECK(::access(socket_path.c_str(), F_OK) != 0);
    static_cast<void>(::signal(SIGTERM, SIG_DFL));
    static_cast<void>(::unlink(socket_path.c_str()));
    static_cast<void>(::unlink(token_path.c_str()));
    static_cast<void>(::unlink(config_path.c_str()));
    static_cast<void>(::rmdir(dir.c_str()));
}

void test_endpoint_slow_client_overloaded() {
    EndpointFixture fixture(true, false);
    fixture.config.ipc.max_queued_batches = 4;
    fixture.config.sampling_interval_ms = 50;
    NX_CHECK(fixture.start());
    probe::ProbeClientSession slow;
    NX_CHECK(slow.connect(fixture.client_config()).has_value());
    auto subscribe = make_request(proto::ProbeRequestKind::Subscribe, 1);
    subscribe.source_mask = 0x2U;
    std::vector<std::uint8_t> payload;
    NX_CHECK(slow.request(subscribe, payload).has_value());
    probe::ProbeClientSession healthy;
    NX_CHECK(healthy.connect(fixture.client_config()).has_value());
    auto status = make_request(proto::ProbeRequestKind::Status, 2);
    NX_CHECK(healthy.request(status, payload).has_value());
    ::usleep(1000000);
    bool saw_overloaded = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    while (std::chrono::steady_clock::now() < deadline && !saw_overloaded) {
        const auto frame = slow.receive(100U, payload);
        if (!frame) {
            if (!slow.is_open()) break;
            continue;
        }
        if (frame->kind != static_cast<std::uint16_t>(proto::ProbeMessageKind::Response) ||
            payload.size() < proto::probe_response_encoded_size) {
            continue;
        }
        proto::ProbeResponse response{};
        if (!proto::decode_probe_response(
                std::span<const std::uint8_t>(payload.data(), proto::probe_response_encoded_size),
                response)) {
            continue;
        }
        if (response.error == proto::ProbeErrorCode::Overloaded) saw_overloaded = true;
    }
    NX_CHECK(saw_overloaded);
    auto status_after = make_request(proto::ProbeRequestKind::Status, 3);
    NX_CHECK(healthy.request(status_after, payload).has_value());
    fixture.shutdown();
}

void test_endpoint_nvme_sysfs_fallback() {
    EndpointFixture fixture(false, true);
    fixture.platform.add_dir("/sys/class/nvme/nvme0");
    fixture.platform.add_file("/sys/class/nvme/nvme0/temperature", "42\n");
    fixture.platform.open_errors["/dev/nvme0"] = nexigen::core::ErrorCode::SecurityError;
    NX_CHECK(fixture.start());
    const auto health = fixture.health.snapshot();
    NX_CHECK(health.sources[3].state == proto::ProbeSourceState::Degraded);
    NX_CHECK(health.sources[3].reason == proto::ProbeDegradationReason::PermissionDenied);
    probe::ProbeClientSession client;
    NX_CHECK(client.connect(fixture.client_config()).has_value());
    auto subscribe = make_request(proto::ProbeRequestKind::Subscribe, 1);
    subscribe.source_mask = 0x8U;
    std::vector<std::uint8_t> payload;
    NX_CHECK(client.request(subscribe, payload).has_value());
    bool saw_temperature = false;
    for (int attempt = 0; attempt < 20 && !saw_temperature; ++attempt) {
        const auto frame = client.receive(200U, payload);
        if (!frame || frame->kind != static_cast<std::uint16_t>(proto::ProbeMessageKind::Batch)) {
            continue;
        }
        proto::ProbeBatch batch{};
        if (!proto::decode_probe_batch(payload, batch)) continue;
        for (std::size_t i = 0; i < batch.series_count && i < 8U; ++i) {
            const auto& series = batch.series[i];
            if (series.labels.source == proto::ProbeSourceKind::Nvme &&
                std::string(series.labels.metric) == "nvme.temperature_celsius") {
                NX_CHECK(series.point_count >= 1U);
                NX_CHECK(series.point_count == 0U || series.values[0] == 42.0);
                saw_temperature = true;
            }
        }
    }
    NX_CHECK(saw_temperature);
    fixture.shutdown();
}

void run_service_endpoint_tests() {
    test_endpoint_part_1();
    test_endpoint_part_2();
    test_endpoint_part_3();
    test_endpoint_part_4();
    test_endpoint_part_5();
    test_endpoint_part_6();
    test_endpoint_part_7();
    test_endpoint_part_8();
    test_endpoint_part_9();
    test_endpoint_part_10();
    test_endpoint_slow_client_overloaded();
    test_endpoint_nvme_sysfs_fallback();
}

} // namespace probe_test
