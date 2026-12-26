// nexigen::tools::bridge — probe L2 client classification and transport tests.
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <cstring>
#include <fstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <nexigen/tools/probe/protocol/probe_codec.hpp>
#include <nexigen/tools/probe/protocol/probe_hello.hpp>
#include <nexigen/tools/probe/protocol/probe_hello_ack.hpp>
#include <nexigen/tools/probe/protocol/probe_message_kind.hpp>
#include <nexigen/tools/probe/protocol/probe_request.hpp>
#include <nexigen/tools/probe/protocol/probe_response.hpp>

#include "allocation_trap.hpp"
#include "nexigen/tools/bridge/metric_catalog.hpp"
#include "nexigen/tools/bridge/probe_l2_client.hpp"

namespace nexigen::tools::bridge::test_support {

std::atomic<bool> g_allocation_trap{false};
std::atomic<std::size_t> g_allocation_count{0};

void note_test_allocation() noexcept {
    if (g_allocation_trap.load(std::memory_order_relaxed)) {
        g_allocation_count.fetch_add(1U, std::memory_order_relaxed);
    }
}

void* test_allocate_or_abort(std::size_t size) noexcept {
    void* pointer = std::malloc(size == 0U ? 1U : size);
    if (pointer == nullptr) {
        std::abort();
    }
    return pointer;
}

void arm_allocation_trap() noexcept {
    g_allocation_count.store(0U, std::memory_order_relaxed);
    g_allocation_trap.store(true, std::memory_order_relaxed);
}

std::size_t disarm_allocation_trap() noexcept {
    g_allocation_trap.store(false, std::memory_order_relaxed);
    return g_allocation_count.load(std::memory_order_relaxed);
}

std::size_t allocation_count() noexcept {
    return g_allocation_count.load(std::memory_order_relaxed);
}

} // namespace nexigen::tools::bridge::test_support

void* operator new(std::size_t size) {
    nexigen::tools::bridge::test_support::note_test_allocation();
    return nexigen::tools::bridge::test_support::test_allocate_or_abort(size);
}

void* operator new[](std::size_t size) {
    nexigen::tools::bridge::test_support::note_test_allocation();
    return nexigen::tools::bridge::test_support::test_allocate_or_abort(size);
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    nexigen::tools::bridge::test_support::note_test_allocation();
    return std::malloc(size == 0U ? 1U : size);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    nexigen::tools::bridge::test_support::note_test_allocation();
    return std::malloc(size == 0U ? 1U : size);
}

void* operator new(std::size_t size, std::align_val_t alignment) {
    nexigen::tools::bridge::test_support::note_test_allocation();
    const std::size_t align = static_cast<std::size_t>(alignment);
    void* pointer = nullptr;
    if (::posix_memalign(&pointer, align < sizeof(void*) ? sizeof(void*) : align,
                         size == 0U ? 1U : size) != 0) {
        std::abort();
    }
    return pointer;
}

void* operator new[](std::size_t size, std::align_val_t alignment) {
    return ::operator new(size, alignment);
}

void operator delete(void* pointer) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer) noexcept {
    std::free(pointer);
}
void operator delete(void* pointer, std::size_t) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::size_t) noexcept {
    std::free(pointer);
}
void operator delete(void* pointer, std::align_val_t) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::align_val_t) noexcept {
    std::free(pointer);
}
void operator delete(void* pointer, std::size_t, std::align_val_t) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::size_t, std::align_val_t) noexcept {
    std::free(pointer);
}

namespace bridge = nexigen::tools::bridge;
namespace protocol = nexigen::tools::probe::protocol;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
            ++g_failures;                                                                          \
        }                                                                                          \
    } while (false)

void send_raw(int fd, std::span<const std::uint8_t> payload, std::uint16_t kind,
              std::uint64_t request_id = 0) noexcept {
    protocol::ProbeFrameHeader header{};
    header.magic = protocol::probe_frame_magic;
    header.kind = kind;
    header.schema_version = 1U;
    header.payload_size = static_cast<std::uint32_t>(payload.size());
    header.sequence = 1U;
    header.request_id = request_id;
    std::vector<std::uint8_t> frame(32U + payload.size(), 0U);
    if (protocol::encode_frame(frame, header, payload, 65536U).has_value()) {
        static_cast<void>(::send(fd, frame.data(), frame.size(), MSG_NOSIGNAL));
    }
}

bool receive_frame(int fd, protocol::ProbeFrameHeader& header,
                   std::vector<std::uint8_t>& payload) noexcept {
    struct pollfd pfd{};
    pfd.fd = fd;
    pfd.events = POLLIN;
    if (::poll(&pfd, 1, 3000) <= 0) {
        return false;
    }
    std::vector<std::uint8_t> frame(65600U, 0U);
    const ssize_t got = ::recv(fd, frame.data(), frame.size(), 0);
    if (got <= 0) {
        return false;
    }
    const auto bytes = std::span<const std::uint8_t>(frame.data(), static_cast<std::size_t>(got));
    const auto decoded_header =
        protocol::decode_frame_header(bytes.first(protocol::probe_frame_header_size), 65536U);
    if (!decoded_header ||
        bytes.size() != protocol::probe_frame_header_size + decoded_header->payload_size) {
        return false;
    }
    header = *decoded_header;
    payload.resize(header.payload_size);
    std::size_t decoded_size = 0U;
    return protocol::decode_frame(bytes, 65536U, header, payload, decoded_size).has_value() &&
           decoded_size == header.payload_size;
}

struct MockProbe {
    enum class Mode { Ok, VersionMismatch };
    std::string path;
    std::string token;
    Mode mode{Mode::Ok};
    std::atomic<bool> stop{false};
    std::atomic<bool> done{false};
    std::atomic<bool> ready{false};
    std::atomic<bool> sent{false};
    std::thread thread;

    MockProbe(std::string socket_path, Mode behavior)
        : path(std::move(socket_path)), mode(behavior) {
        ::unlink(path.c_str());
        token = path + ".token";
        std::ofstream out(token, std::ios::binary);
        out << "secret-token\n";
    }
    ~MockProbe() {
        stop.store(true);
        if (thread.joinable()) {
            thread.join();
        }
        ::unlink(path.c_str());
        ::unlink(token.c_str());
    }
    void start() {
        thread = std::thread([this] { serve(); });
    }
    void send_ack(int client) noexcept {
        protocol::ProbeFrameHeader header{};
        std::vector<std::uint8_t> payload;
        if (!receive_frame(client, header, payload)) {
            return;
        }
        protocol::ProbeHelloAck ack{};
        ack.version.major = mode == Mode::VersionMismatch ? 2U : 1U;
        ack.version.minor = 0U;
        ack.instance_id = 1U;
        ack.session_id = 1U;
        ack.supported_source_mask = 0x1FU;
        ack.max_payload_bytes = 65536U;
        ack.max_queued_batches = 8U;
        ack.max_points_per_envelope = 64U;
        ack.max_series_per_batch = 8U;
        ack.sampling_interval_ms = 1000U;
        std::array<std::uint8_t, protocol::probe_hello_ack_encoded_size> ack_payload{};
        if (protocol::encode_probe_hello_ack(ack_payload, ack).has_value()) {
            send_raw(client, ack_payload,
                     static_cast<std::uint16_t>(protocol::ProbeMessageKind::HelloAck));
        }
    }

    void send_ok_stream(int client) noexcept {
        protocol::ProbeFrameHeader header{};
        std::vector<std::uint8_t> payload;
        if (!receive_frame(client, header, payload)) {
            return;
        }
        protocol::ProbeRequest request{};
        if (payload.size() >= protocol::probe_request_encoded_size) {
            protocol::decode_probe_request(
                std::span<const std::uint8_t>(payload.data(), protocol::probe_request_encoded_size),
                request);
        }
        protocol::ProbeResponse response{};
        response.request_id = request.request_id;
        response.error = protocol::ProbeErrorCode::Ok;
        std::array<std::uint8_t, protocol::probe_response_encoded_size> response_payload{};
        if (protocol::encode_probe_response(response_payload, response).has_value()) {
            send_raw(client, response_payload,
                     static_cast<std::uint16_t>(protocol::ProbeMessageKind::Response),
                     request.request_id);
        }
        protocol::ProbeBatch batch{};
        batch.schema_version = 1U;
        batch.series_count = 1U;
        batch.batch_seq = 7U;
        protocol::ProbeSeriesEnvelope& envelope = batch.series[0];
        envelope.schema_version = 1U;
        envelope.point_count = 2U;
        envelope.labels.source = protocol::ProbeSourceKind::Pmu;
        std::strcpy(envelope.labels.entity, "cpu0");
        std::strcpy(envelope.labels.metric, "pmu.cycles");
        std::strcpy(envelope.labels.unit, "count");
        envelope.t_mono_ns[0] = 1'000'000;
        envelope.t_mono_ns[1] = 2'000'000;
        envelope.t_utc_ns[0] = 999'000'000; // ignored in v1
        envelope.utc_valid_bits = 3U;       // ignored in v1
        envelope.values[0] = 100.0;
        envelope.values[1] = 200.0;
        std::vector<std::uint8_t> batch_payload(protocol::probe_batch_encoded_size, 0U);
        if (protocol::encode_probe_batch(batch_payload, batch).has_value()) {
            send_raw(client, batch_payload,
                     static_cast<std::uint16_t>(protocol::ProbeMessageKind::Batch));
        }
        protocol::ProbeHealthStatus health{};
        health.lifecycle = protocol::ProbeLifecycleState::Running;
        for (std::size_t i = 0U; i < 5U; ++i) {
            health.sources[i].source = static_cast<protocol::ProbeSourceKind>(i);
            health.sources[i].state = i == 0U ? protocol::ProbeSourceState::Available
                                              : protocol::ProbeSourceState::Unavailable;
        }
        std::vector<std::uint8_t> health_payload(protocol::probe_health_status_encoded_size, 0U);
        if (protocol::encode_probe_health_status(health_payload, health).has_value()) {
            send_raw(client, health_payload,
                     static_cast<std::uint16_t>(protocol::ProbeMessageKind::Health));
        }
    }

    void serve() noexcept {
        const int listener = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        if (listener < 0) {
            done.store(true);
            return;
        }
        struct sockaddr_un address{};
        address.sun_family = AF_UNIX;
        std::memcpy(address.sun_path, path.c_str(), path.size() + 1U);
        if (::bind(listener, reinterpret_cast<struct sockaddr*>(&address), sizeof(address)) != 0 ||
            ::listen(listener, 4) != 0) {
            static_cast<void>(::close(listener));
            done.store(true);
            return;
        }
        ready.store(true, std::memory_order_release);
        const int client = ::accept4(listener, nullptr, nullptr, SOCK_CLOEXEC);
        if (client < 0) {
            static_cast<void>(::close(listener));
            done.store(true);
            return;
        }
        send_ack(client);
        if (mode == Mode::Ok) {
            send_ok_stream(client);
            sent.store(true, std::memory_order_release);
        }
        while (!stop.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        static_cast<void>(::close(client));
        static_cast<void>(::close(listener));
        done.store(true);
    }
};

void test_classification_and_gap_mapping() {
    // @scenario tools/nexigen-metrics-bridge#L1 and probe timestamps preserve the canonical domain
    protocol::ProbeSeriesLabels labels{};
    labels.source = protocol::ProbeSourceKind::Pmu;
    std::strcpy(labels.metric, "pmu.cycles");
    const auto cycles = bridge::classify_probe_metric(labels);
    NX_CHECK(cycles.has_value() &&
             cycles->kind == bridge::BridgeMetricKind::ObservableCounterDouble);
    labels.source = protocol::ProbeSourceKind::Gpu;
    std::strcpy(labels.metric, "gpu.utilization_percent");
    const auto gpu = bridge::classify_probe_metric(labels);
    NX_CHECK(gpu.has_value() && gpu->kind == bridge::BridgeMetricKind::Statistics);
    std::strcpy(labels.metric, "unknown.metric");
    NX_CHECK(!bridge::classify_probe_metric(labels).has_value());

    NX_CHECK(bridge::probe_source_lowercase(protocol::ProbeSourceKind::Resctrl) == "resctrl");
    NX_CHECK(bridge::probe_source_lowercase(protocol::ProbeSourceKind::Ebpf) == "ebpf");
    NX_CHECK(bridge::probe_source_lowercase(protocol::ProbeSourceKind::Nvme) == "nvme");
    NX_CHECK(bridge::probe_source_lowercase(protocol::ProbeSourceKind::Gpu) == "gpu");
    NX_CHECK(bridge::map_probe_gap_reason(protocol::ProbeGapReason::BufferOverflow) ==
             nexigen::metrics::MetricGapReason::BufferOverflow);
    NX_CHECK(bridge::map_probe_gap_reason(protocol::ProbeGapReason::SourceUnavailable) ==
             nexigen::metrics::MetricGapReason::SourceUnavailable);
    NX_CHECK(bridge::map_probe_gap_reason(protocol::ProbeGapReason::CounterReset) ==
             nexigen::metrics::MetricGapReason::CounterReset);
    NX_CHECK(bridge::map_probe_gap_reason(protocol::ProbeGapReason::Backpressure) ==
             nexigen::metrics::MetricGapReason::Backpressure);
    NX_CHECK(bridge::map_probe_gap_reason(protocol::ProbeGapReason::Resync) ==
             nexigen::metrics::MetricGapReason::Resync);
    NX_CHECK(bridge::ProbeL2Client::reconnect_backoff_ms(0) == 100U);
    NX_CHECK(bridge::ProbeL2Client::reconnect_backoff_ms(1) == 200U);
    NX_CHECK(bridge::ProbeL2Client::reconnect_backoff_ms(10) == 5000U);
    NX_CHECK(bridge::ProbeL2Client::availability_name(bridge::L2Availability::Connected) ==
             "connected");
}

void test_absent_and_missing_token() {
    const std::string path = "/tmp/nxbridge-absent-" + std::to_string(::getpid()) + ".sock";
    ::unlink(path.c_str());
    bridge::ProbeL2Client disabled("", "");
    NX_CHECK(!disabled.configured());
    NX_CHECK(disabled.availability() == bridge::L2Availability::Disabled);
    bridge::ProbeEvent event{};
    NX_CHECK(!disabled.receive(0, event).has_value());

    bridge::ProbeL2Client absent(path, path + ".token");
    NX_CHECK(absent.configured());
    NX_CHECK(!absent.connect_and_subscribe().has_value());
    NX_CHECK(absent.availability() == bridge::L2Availability::Unauthorized);
    NX_CHECK(absent.to_string().find(".token") == std::string::npos ||
             absent.to_string().find("<redacted>") != std::string::npos);
}

void test_mock_probe_batch_and_health() {
    const std::string path = "/tmp/nxbridge-ok-" + std::to_string(::getpid()) + ".sock";
    MockProbe server(path, MockProbe::Mode::Ok);
    server.start();
    while (!server.ready.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    bridge::ProbeL2Client client(path, server.token);
    for (int attempt = 0; attempt < 100; ++attempt) {
        if (client.connect_and_subscribe().has_value()) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    NX_CHECK(client.connected());
    NX_CHECK(client.availability() == bridge::L2Availability::Connected);
    NX_CHECK(client.acknowledgement().supported_source_mask == 0x1FU);

    while (!server.sent.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    bool saw_batch = false;
    bool saw_health = false;
    bridge::test_support::arm_allocation_trap();
    for (int tries = 0; tries < 50 && !(saw_batch && saw_health); ++tries) {
        bridge::ProbeEvent event{};
        const auto received = client.receive(100U, event);
        NX_CHECK(received.has_value());
        if (!received.has_value()) {
            break;
        }
        if (event.kind == bridge::ProbeEvent::Kind::Batch) {
            saw_batch = true;
            NX_CHECK(event.batch.series_count == 1U);
            NX_CHECK(event.batch.series[0].point_count == 2U);
            NX_CHECK(event.batch.series[0].values[1] == 200.0);
            NX_CHECK(std::strcmp(event.batch.series[0].labels.metric, "pmu.cycles") == 0);
        } else if (event.kind == bridge::ProbeEvent::Kind::Health) {
            saw_health = true;
            NX_CHECK(event.health.lifecycle == protocol::ProbeLifecycleState::Running);
            NX_CHECK(event.health.sources[0].state == protocol::ProbeSourceState::Available);
        }
    }
    const std::size_t allocations = bridge::test_support::disarm_allocation_trap();
    NX_CHECK(allocations == 0U);
    NX_CHECK(saw_batch);
    NX_CHECK(saw_health);
    client.disconnect();
    server.stop.store(true);
    server.thread.join();
    NX_CHECK(server.done.load());
}

void test_version_mismatch() {
    const std::string path = "/tmp/nxbridge-ver-" + std::to_string(::getpid()) + ".sock";
    MockProbe server(path, MockProbe::Mode::VersionMismatch);
    server.start();
    while (!server.ready.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    bridge::ProbeL2Client client(path, server.token);
    for (int attempt = 0; attempt < 100; ++attempt) {
        if (!client.connect_and_subscribe().has_value()) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    NX_CHECK(!client.connected());
    NX_CHECK(client.availability() == bridge::L2Availability::VersionMismatch);
    server.stop.store(true);
    server.thread.join();
}

class OneShotServer {
public:
    template <typename Handler>
    OneShotServer(std::string socket_path, Handler handler) : path_(std::move(socket_path)) {
        ::unlink(path_.c_str());
        thread_ = std::thread([this, handler = std::move(handler)]() mutable {
            const int listener = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
            if (listener < 0) return;
            struct sockaddr_un address{};
            address.sun_family = AF_UNIX;
            std::memcpy(address.sun_path, path_.c_str(), path_.size() + 1U);
            if (::bind(listener, reinterpret_cast<struct sockaddr*>(&address), sizeof(address)) !=
                    0 ||
                ::listen(listener, 1) != 0) {
                static_cast<void>(::close(listener));
                return;
            }
            ready_.store(true, std::memory_order_release);
            const int client = ::accept4(listener, nullptr, nullptr, SOCK_CLOEXEC);
            if (client >= 0) {
                handler(client);
                static_cast<void>(::close(client));
            }
            static_cast<void>(::close(listener));
        });
    }
    ~OneShotServer() {
        if (thread_.joinable()) thread_.join();
        ::unlink(path_.c_str());
    }
    void wait_ready() const {
        while (!ready_.load(std::memory_order_acquire)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    const std::string& path() const noexcept { return path_; }

private:
    std::string path_;
    std::atomic<bool> ready_{false};
    std::thread thread_;
};

std::string unique_socket_name(std::string_view tag) {
    static std::atomic<unsigned> counter{0};
    return "/tmp/nxbridge-" + std::string(tag) + "-" + std::to_string(::getpid()) + "-" +
           std::to_string(++counter) + ".sock";
}

void write_token_for(const std::string& socket_path, std::string_view text = "secret-token\n") {
    std::ofstream out(socket_path + ".token", std::ios::binary | std::ios::trunc);
    out << text;
}

bool read_hello_and_send_ack(int fd, std::uint16_t mask = 0x1FU,
                             std::uint32_t max_payload = 65536U) noexcept {
    protocol::ProbeFrameHeader header{};
    std::vector<std::uint8_t> payload;
    if (!receive_frame(fd, header, payload)) return false;
    protocol::ProbeHelloAck ack{};
    ack.version = {1, 0};
    ack.instance_id = 1;
    ack.session_id = 1;
    ack.supported_source_mask = mask;
    ack.max_payload_bytes = max_payload;
    ack.max_queued_batches = 8;
    ack.max_points_per_envelope = 64;
    ack.max_series_per_batch = 8;
    ack.sampling_interval_ms = 1000;
    std::array<std::uint8_t, protocol::probe_hello_ack_encoded_size> ack_payload{};
    if (!protocol::encode_probe_hello_ack(ack_payload, ack).has_value()) return false;
    send_raw(fd, ack_payload, static_cast<std::uint16_t>(protocol::ProbeMessageKind::HelloAck));
    return true;
}

protocol::ProbeRequest read_subscribe_request(int fd) noexcept {
    protocol::ProbeFrameHeader header{};
    std::vector<std::uint8_t> payload;
    protocol::ProbeRequest request{};
    if (!receive_frame(fd, header, payload) ||
        payload.size() < protocol::probe_request_encoded_size) {
        return request;
    }
    protocol::decode_probe_request(
        std::span<const std::uint8_t>(payload.data(), protocol::probe_request_encoded_size),
        request);
    return request;
}

void send_ok_response(int fd, std::uint64_t request_id) noexcept {
    protocol::ProbeResponse response{};
    response.request_id = request_id;
    response.error = protocol::ProbeErrorCode::Ok;
    std::array<std::uint8_t, protocol::probe_response_encoded_size> payload{};
    if (protocol::encode_probe_response(payload, response).has_value()) {
        send_raw(fd, payload, static_cast<std::uint16_t>(protocol::ProbeMessageKind::Response),
                 request_id);
    }
}

void test_availability_and_handshake_error_mapping() {
    NX_CHECK(bridge::ProbeL2Client::availability_name(bridge::L2Availability::Disabled) ==
             "disabled");
    NX_CHECK(bridge::ProbeL2Client::availability_name(bridge::L2Availability::Absent) == "absent");
    NX_CHECK(bridge::ProbeL2Client::availability_name(bridge::L2Availability::Unauthorized) ==
             "unauthorized");
    NX_CHECK(bridge::ProbeL2Client::availability_name(bridge::L2Availability::VersionMismatch) ==
             "version_mismatch");
    NX_CHECK(bridge::ProbeL2Client::availability_name(bridge::L2Availability::Unavailable) ==
             "unavailable");
    NX_CHECK(bridge::ProbeL2Client::availability_name(bridge::L2Availability::Degraded) ==
             "degraded");
    NX_CHECK(bridge::ProbeL2Client::availability_name(static_cast<bridge::L2Availability>(99)) ==
             "unavailable");

    bridge::ProbeL2Client disabled("", "");
    const auto disabled_status = disabled.connect_and_subscribe();
    NX_CHECK(!disabled_status.has_value());
    NX_CHECK(disabled.availability() == bridge::L2Availability::Disabled);

    struct Case {
        protocol::ProbeErrorCode error;
        nexigen::core::ErrorCode expected;
        bridge::L2Availability availability;
    };
    const Case cases[] = {
        {protocol::ProbeErrorCode::Unauthorized, nexigen::core::ErrorCode::SecurityError,
         bridge::L2Availability::Unauthorized},
        {protocol::ProbeErrorCode::VersionMismatch, nexigen::core::ErrorCode::Conflict,
         bridge::L2Availability::VersionMismatch},
        {protocol::ProbeErrorCode::Overloaded, nexigen::core::ErrorCode::ResourceExhausted,
         bridge::L2Availability::Unavailable},
        {protocol::ProbeErrorCode::Unavailable, nexigen::core::ErrorCode::SystemError,
         bridge::L2Availability::Unavailable},
        {protocol::ProbeErrorCode::InvalidRequest, nexigen::core::ErrorCode::InvalidArgument,
         bridge::L2Availability::Unavailable},
        {protocol::ProbeErrorCode::InvalidPayload, nexigen::core::ErrorCode::InvalidArgument,
         bridge::L2Availability::Unavailable},
        {protocol::ProbeErrorCode::Unsupported, nexigen::core::ErrorCode::UnsupportedFormat,
         bridge::L2Availability::Unavailable},
        {protocol::ProbeErrorCode::InternalError, nexigen::core::ErrorCode::SystemError,
         bridge::L2Availability::Unavailable},
    };
    for (const Case& test_case : cases) {
        const std::string path = unique_socket_name("err");
        write_token_for(path);
        OneShotServer server(path, [test_case](int fd) {
            protocol::ProbeFrameHeader header{};
            std::vector<std::uint8_t> payload;
            if (!receive_frame(fd, header, payload)) return;
            protocol::ProbeResponse response{};
            response.request_id = header.request_id;
            response.error = test_case.error;
            std::array<std::uint8_t, protocol::probe_response_encoded_size> encoded{};
            if (protocol::encode_probe_response(encoded, response).has_value()) {
                send_raw(fd, encoded,
                         static_cast<std::uint16_t>(protocol::ProbeMessageKind::Response),
                         response.request_id);
            }
        });
        server.wait_ready();
        bridge::ProbeL2Client client(path, path + ".token");
        const auto status = client.connect_and_subscribe();
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == test_case.expected);
        }
        NX_CHECK(client.availability() == test_case.availability);
    }
    // Ok error response during handshake maps to Ok and still fails the handshake.
    {
        const std::string path = unique_socket_name("err_ok");
        write_token_for(path);
        OneShotServer server(path, [](int fd) {
            protocol::ProbeFrameHeader header{};
            std::vector<std::uint8_t> payload;
            if (!receive_frame(fd, header, payload)) return;
            send_ok_response(fd, header.request_id);
        });
        server.wait_ready();
        bridge::ProbeL2Client client(path, path + ".token");
        const auto status = client.connect_and_subscribe();
        NX_CHECK(!status.has_value());
    }

    // Unsupported acknowledgement mask disables L2.
    {
        const std::string path = unique_socket_name("nomask");
        write_token_for(path);
        OneShotServer server(path,
                             [](int fd) { static_cast<void>(read_hello_and_send_ack(fd, 0U)); });
        server.wait_ready();
        bridge::ProbeL2Client client(path, path + ".token");
        const auto status = client.connect_and_subscribe();
        NX_CHECK(!status.has_value());
        NX_CHECK(client.availability() == bridge::L2Availability::Disabled);
    }
    // Malformed HelloAck payload and unexpected handshake kind.
    {
        const std::string path = unique_socket_name("badack");
        write_token_for(path);
        OneShotServer server(path, [](int fd) {
            protocol::ProbeFrameHeader header{};
            std::vector<std::uint8_t> payload;
            if (!receive_frame(fd, header, payload)) return;
            const std::array<std::uint8_t, 3> junk{1, 2, 3};
            send_raw(fd, junk, static_cast<std::uint16_t>(protocol::ProbeMessageKind::HelloAck));
        });
        server.wait_ready();
        bridge::ProbeL2Client client(path, path + ".token");
        const auto status = client.connect_and_subscribe();
        NX_CHECK(!status.has_value());
        NX_CHECK(client.availability() == bridge::L2Availability::Unavailable);
    }
    {
        const std::string path = unique_socket_name("badkind");
        write_token_for(path);
        OneShotServer server(path, [](int fd) {
            protocol::ProbeFrameHeader header{};
            std::vector<std::uint8_t> payload;
            if (!receive_frame(fd, header, payload)) return;
            const std::array<std::uint8_t, 2> junk{1, 2};
            send_raw(fd, junk, static_cast<std::uint16_t>(protocol::ProbeMessageKind::Response));
        });
        server.wait_ready();
        bridge::ProbeL2Client client(path, path + ".token");
        const auto status = client.connect_and_subscribe();
        NX_CHECK(!status.has_value());
        NX_CHECK(client.availability() == bridge::L2Availability::Unavailable);
    }
    // Server closes after hello: receive error path maps to SystemError.
    {
        const std::string path = unique_socket_name("close_handshake");
        write_token_for(path);
        OneShotServer server(path, [](int fd) {
            protocol::ProbeFrameHeader header{};
            std::vector<std::uint8_t> payload;
            static_cast<void>(receive_frame(fd, header, payload));
        });
        server.wait_ready();
        bridge::ProbeL2Client client(path, path + ".token");
        const auto status = client.connect_and_subscribe();
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == nexigen::core::ErrorCode::SystemError);
        }
        NX_CHECK(client.availability() == bridge::L2Availability::Unavailable);
    }
}

void probe_l2_connect_failure_edges(const std::string& dir, const std::string& token) {
    {
        bridge::ProbeL2Client empty_token(unique_socket_name("empty_token"),
                                          unique_socket_name("empty_token_file"));
        {
            std::ofstream out(empty_token.to_string().find("empty_token_file") != std::string::npos
                                  ? std::string{}
                                  : std::string{});
            static_cast<void>(out);
        }
        const std::string empty_file = dir + "/empty_token";
        { std::ofstream out(empty_file); }
        bridge::ProbeL2Client client(unique_socket_name("empty_token"), empty_file);
        NX_CHECK(!client.connect_and_subscribe().has_value());
        NX_CHECK(client.availability() == bridge::L2Availability::Unauthorized);
    }
    {
        const std::string long_path(200U, 'a');
        bridge::ProbeL2Client client(long_path, token);
        const auto status = client.connect_and_subscribe();
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == nexigen::core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(client.availability() == bridge::L2Availability::Unavailable);
    }
    {
        bridge::ProbeL2Client client(dir + "/absent.sock", token);
        const auto status = client.connect_and_subscribe();
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == nexigen::core::ErrorCode::NotFound);
        }
        NX_CHECK(client.availability() == bridge::L2Availability::Absent);
    }
    {
        const std::string blocker = dir + "/blocker";
        {
            std::ofstream out(blocker);
            out << "x";
        }
        bridge::ProbeL2Client client(blocker + "/socket", token);
        const auto status = client.connect_and_subscribe();
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == nexigen::core::ErrorCode::SystemError);
        }
        NX_CHECK(client.availability() == bridge::L2Availability::Unavailable);
    }
}

void probe_l2_subscribe_protocol_edges() {
    // Subscribe protocol edge cases.
    auto run_subscribe_case = [&](auto handler) {
        const std::string path = unique_socket_name("sub");
        write_token_for(path);
        OneShotServer server(path, handler);
        server.wait_ready();
        bridge::ProbeL2Client client(path, path + ".token");
        const auto status = client.connect_and_subscribe();
        return std::make_pair(status.has_value(), client.availability());
    };
    {
        const auto result = run_subscribe_case([](int fd) {
            if (!read_hello_and_send_ack(fd)) return;
            const auto request = read_subscribe_request(fd);
            const std::array<std::uint8_t, 1> hello{0};
            send_raw(fd, hello, static_cast<std::uint16_t>(protocol::ProbeMessageKind::Hello));
            send_ok_response(fd, request.request_id);
        });
        NX_CHECK(result.first);
        NX_CHECK(result.second == bridge::L2Availability::Connected);
    }
    {
        const auto result = run_subscribe_case([](int fd) {
            if (!read_hello_and_send_ack(fd)) return;
            const auto request = read_subscribe_request(fd);
            send_ok_response(fd, request.request_id + 100U);
            send_ok_response(fd, request.request_id);
        });
        NX_CHECK(result.first);
    }
    {
        const auto result = run_subscribe_case([](int fd) {
            if (!read_hello_and_send_ack(fd)) return;
            static_cast<void>(read_subscribe_request(fd));
            const std::array<std::uint8_t, 2> junk{1, 2};
            send_raw(fd, junk, static_cast<std::uint16_t>(protocol::ProbeMessageKind::Response));
        });
        NX_CHECK(!result.first);
    }
    {
        const auto result = run_subscribe_case([](int fd) {
            if (!read_hello_and_send_ack(fd)) return;
            const auto request = read_subscribe_request(fd);
            protocol::ProbeResponse response{};
            response.request_id = request.request_id;
            response.error = protocol::ProbeErrorCode::Unauthorized;
            std::array<std::uint8_t, protocol::probe_response_encoded_size> payload{};
            if (protocol::encode_probe_response(payload, response).has_value()) {
                send_raw(fd, payload,
                         static_cast<std::uint16_t>(protocol::ProbeMessageKind::Response),
                         request.request_id);
            }
        });
        NX_CHECK(!result.first);
    }
    {
        const auto result = run_subscribe_case([](int fd) {
            if (!read_hello_and_send_ack(fd)) return;
            static_cast<void>(read_subscribe_request(fd));
            const std::array<std::uint8_t, 1> hello{0};
            for (int i = 0; i < 4; ++i) {
                send_raw(fd, hello, static_cast<std::uint16_t>(protocol::ProbeMessageKind::Hello));
            }
        });
        NX_CHECK(!result.first);
    }
    {
        const auto result = run_subscribe_case([](int fd) {
            if (!read_hello_and_send_ack(fd)) return;
            // Close without sending a subscribe response.
        });
        NX_CHECK(!result.first);
    }
}

void probe_l2_receive_error_edges() {
    // Receiving from a closed/disconnected client and malformed receive frames.
    {
        const std::string path = unique_socket_name("recv_disconnected");
        write_token_for(path);
        OneShotServer server(path, [](int fd) {
            if (!read_hello_and_send_ack(fd)) return;
            const auto request = read_subscribe_request(fd);
            send_ok_response(fd, request.request_id);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        });
        server.wait_ready();
        bridge::ProbeL2Client client(path, path + ".token");
        NX_CHECK(client.connect_and_subscribe().has_value());
        bridge::ProbeEvent event{};
        NX_CHECK(client.receive(5U, event).has_value());
        NX_CHECK(event.kind == bridge::ProbeEvent::Kind::None);
        client.disconnect();
        const auto status = client.receive(0U, event);
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == nexigen::core::ErrorCode::SystemError);
        }
    }
    auto run_receive_frames = [&](auto frames_sender, auto verify) {
        const std::string path = unique_socket_name("events");
        write_token_for(path);
        OneShotServer server(path, [frames_sender](int fd) {
            if (!read_hello_and_send_ack(fd)) return;
            const auto request = read_subscribe_request(fd);
            send_ok_response(fd, request.request_id);
            frames_sender(fd);
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
        });
        server.wait_ready();
        bridge::ProbeL2Client client(path, path + ".token");
        NX_CHECK(client.connect_and_subscribe().has_value());
        verify(client);
    };
    run_receive_frames(
        [](int fd) {
            protocol::ProbeGapMarker gap{};
            gap.lost_count = 2;
            std::array<std::uint8_t, protocol::probe_gap_marker_encoded_size> payload{};
            if (protocol::encode_probe_gap_marker(payload, gap).has_value()) {
                send_raw(fd, payload, static_cast<std::uint16_t>(protocol::ProbeMessageKind::Gap));
            }
            protocol::ProbeHealthStatus health{};
            health.lifecycle = protocol::ProbeLifecycleState::Degraded;
            std::array<std::uint8_t, protocol::probe_health_status_encoded_size> health_payload{};
            if (protocol::encode_probe_health_status(health_payload, health).has_value()) {
                send_raw(fd, health_payload,
                         static_cast<std::uint16_t>(protocol::ProbeMessageKind::Health));
            }
            const std::array<std::uint8_t, 1> other{0};
            send_raw(fd, other, static_cast<std::uint16_t>(protocol::ProbeMessageKind::Hello));
        },
        [](bridge::ProbeL2Client& client) {
            bridge::ProbeEvent event{};
            NX_CHECK(client.receive(500U, event).has_value());
            NX_CHECK(event.kind == bridge::ProbeEvent::Kind::Gap);
            NX_CHECK(event.gap.lost_count == 2U);
            NX_CHECK(client.receive(500U, event).has_value());
            NX_CHECK(event.kind == bridge::ProbeEvent::Kind::Health);
            NX_CHECK(client.availability() == bridge::L2Availability::Degraded);
            NX_CHECK(client.receive(500U, event).has_value());
            NX_CHECK(event.kind == bridge::ProbeEvent::Kind::Other);
        });
    // Malformed batch/health/gap payloads.
    for (const auto kind : {protocol::ProbeMessageKind::Batch, protocol::ProbeMessageKind::Health,
                            protocol::ProbeMessageKind::Gap}) {
        run_receive_frames(
            [kind](int fd) {
                const std::array<std::uint8_t, 1> short_payload{1};
                send_raw(fd, short_payload, static_cast<std::uint16_t>(kind));
            },
            [](bridge::ProbeL2Client& client) {
                bridge::ProbeEvent event{};
                const auto status = client.receive(500U, event);
                NX_CHECK(!status.has_value());
                if (!status.has_value()) {
                    NX_CHECK(status.error() == nexigen::core::ErrorCode::InvalidArgument);
                }
            });
    }
    // Short raw frame bytes and header/body size mismatch.
    run_receive_frames(
        [](int fd) {
            const std::array<std::uint8_t, 5> junk{};
            static_cast<void>(::send(fd, junk.data(), junk.size(), MSG_NOSIGNAL));
        },
        [](bridge::ProbeL2Client& client) {
            bridge::ProbeEvent event{};
            const auto status = client.receive(500U, event);
            NX_CHECK(!status.has_value());
            if (!status.has_value()) {
                NX_CHECK(status.error() == nexigen::core::ErrorCode::InvalidArgument);
            }
        });
    run_receive_frames(
        [](int fd) {
            protocol::ProbeFrameHeader header{};
            header.magic = protocol::probe_frame_magic;
            header.kind = static_cast<std::uint16_t>(protocol::ProbeMessageKind::Batch);
            header.schema_version = 1U;
            header.payload_size = 4U;
            std::vector<std::uint8_t> frame(36U, 0U);
            const std::array<std::uint8_t, 4> body{1, 2, 3, 4};
            if (protocol::encode_frame(frame, header, body, 65536U).has_value()) {
                static_cast<void>(::send(fd, frame.data(), 32U, MSG_NOSIGNAL));
            }
        },
        [](bridge::ProbeL2Client& client) {
            bridge::ProbeEvent event{};
            const auto status = client.receive(500U, event);
            NX_CHECK(!status.has_value());
            if (!status.has_value()) {
                NX_CHECK(status.error() == nexigen::core::ErrorCode::InvalidArgument);
            }
        });
    // Closed connection during receive.
    {
        const std::string path = unique_socket_name("recv_close");
        write_token_for(path);
        OneShotServer server(path, [](int fd) {
            if (!read_hello_and_send_ack(fd)) return;
            const auto request = read_subscribe_request(fd);
            send_ok_response(fd, request.request_id);
        });
        server.wait_ready();
        bridge::ProbeL2Client client(path, path + ".token");
        NX_CHECK(client.connect_and_subscribe().has_value());
        bridge::ProbeEvent event{};
        for (int i = 0; i < 20; ++i) {
            const auto status = client.receive(20U, event);
            if (!status.has_value()) {
                NX_CHECK(status.error() == nexigen::core::ErrorCode::SystemError);
                break;
            }
        }
    }
}

void test_connection_failures_and_receive_errors() {
    const std::string dir = "/tmp/nxbridge-fail-" + std::to_string(::getpid());
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    const std::string token = dir + "/token";
    {
        std::ofstream out(token);
        out << "secret-token\n";
    }
    probe_l2_connect_failure_edges(dir, token);
    probe_l2_subscribe_protocol_edges();
    probe_l2_receive_error_edges();
    std::filesystem::remove_all(dir, error);
}

} // namespace

int main() {
    test_classification_and_gap_mapping();
    test_absent_and_missing_token();
    test_mock_probe_batch_and_health();
    test_version_mismatch();
    test_availability_and_handshake_error_mapping();
    test_connection_failures_and_receive_errors();
    std::printf("probe_l2_test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
