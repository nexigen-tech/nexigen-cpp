// nexigen::tools::probe — local IPC service implementation.
#include "nexigen/tools/probe/probe_service.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <span>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#include <nexigen/tools/probe/probe_ebpf.hpp>
#include <nexigen/tools/probe/probe_gpu.hpp>
#include <nexigen/tools/probe/probe_identity.hpp>
#include <nexigen/tools/probe/probe_config_parse.hpp>
#include <nexigen/tools/probe/probe_resources.hpp>
#include <nexigen/tools/probe/probe_l2_source.hpp>
#include <nexigen/tools/probe/probe_nvme.hpp>
#include <nexigen/tools/probe/probe_pmu.hpp>
#include <nexigen/tools/probe/probe_resctrl.hpp>
#include <nexigen/tools/probe/protocol/probe_auth.hpp>
#include <nexigen/tools/probe/protocol/probe_codec.hpp>

namespace nexigen::tools::probe {

namespace {

namespace proto = protocol;

constexpr std::size_t k_request_ring_capacity = 64;

struct Session {
    int fd = -1;
    std::atomic<bool> active{false};
    std::atomic<bool> ready{false};
    std::atomic<bool> closing{false};
    std::atomic<std::uint32_t> enqueue_guard{0};
    std::atomic<bool> has_registry{false};
    std::atomic<int> registry_index{-1};
    std::atomic<std::uint16_t> source_mask{0};
    std::atomic<bool> close_after_drain{false};
    std::atomic<std::uint64_t> frame_sequence{1};
    ProbeClientQueue queue{};
    std::vector<std::uint8_t> recv_buffer{};
    std::uint64_t handshake_deadline_ns = 0;
    std::uint64_t connected_since_ns = 0;
    std::uint32_t peer_pid = 0;
    std::uint32_t peer_uid = 0;
    std::uint32_t peer_gid = 0;
    char client_id[64]{};
    char filter_entity[64]{};
    char filter_cgroup[128]{};
    char filter_device[64]{};
    char filter_metric[48]{};
};

struct PendingRequest {
    proto::ProbeRequest request{};
    std::uint64_t request_id = 0;
    std::uint16_t session = 0;
    bool decode_error = false;
};

struct SessionProducerState {
    int registry_index = -1;
    std::uint64_t batch_seq = 0;
    bool has_gap = false;
    std::int64_t gap_start = 0;
    std::int64_t gap_end = 0;
    std::uint64_t gap_lost = 0;
};

struct CatalogDef {
    proto::ProbeSourceKind source;
    const char* metric;
    const char* unit;
    std::uint16_t scope_bits;
};

constexpr proto::ProbeSourceKind kPmu = proto::ProbeSourceKind::Pmu;
constexpr proto::ProbeSourceKind kResctrl = proto::ProbeSourceKind::Resctrl;
constexpr proto::ProbeSourceKind kEbpf = proto::ProbeSourceKind::Ebpf;
constexpr proto::ProbeSourceKind kNvme = proto::ProbeSourceKind::Nvme;
constexpr proto::ProbeSourceKind kGpu = proto::ProbeSourceKind::Gpu;

constexpr CatalogDef kCatalog[] = {
    {kPmu, "pmu.l1d_references", "count", 0x0FU},
    {kPmu, "pmu.l1d_misses", "count", 0x0FU},
    {kPmu, "pmu.llc_references", "count", 0x0FU},
    {kPmu, "pmu.llc_misses", "count", 0x0FU},
    {kPmu, "pmu.branch_instructions", "count", 0x0FU},
    {kPmu, "pmu.branch_misses", "count", 0x0FU},
    {kPmu, "pmu.cycles", "count", 0x0FU},
    {kPmu, "pmu.instructions", "count", 0x0FU},
    {kResctrl, "resctrl.llc_occupancy_bytes", "bytes", 0x09U},
    {kResctrl, "resctrl.mbm_total_bytes", "bytes", 0x09U},
    {kResctrl, "resctrl.mbm_local_bytes", "bytes", 0x09U},
    {kEbpf, "ebpf.network_rx_bytes", "bytes", 0x03U},
    {kEbpf, "ebpf.network_tx_bytes", "bytes", 0x03U},
    {kEbpf, "ebpf.block_read_bytes", "bytes", 0x03U},
    {kEbpf, "ebpf.block_write_bytes", "bytes", 0x03U},
    {kEbpf, "ebpf.off_cpu_ns", "ns", 0x03U},
    {kNvme, "nvme.data_units_read", "units", 0x05U},
    {kNvme, "nvme.data_units_written", "units", 0x05U},
    {kNvme, "nvme.host_read_commands", "count", 0x05U},
    {kNvme, "nvme.host_write_commands", "count", 0x05U},
    {kNvme, "nvme.temperature_celsius", "celsius", 0x05U},
    {kNvme, "nvme.percentage_used", "percent", 0x05U},
    {kNvme, "nvme.media_errors", "count", 0x05U},
    {kNvme, "nvme.critical_warning", "bitmask", 0x05U},
    {kGpu, "gpu.utilization_percent", "percent", 0x05U},
    {kGpu, "gpu.memory_used_bytes", "bytes", 0x05U},
    {kGpu, "gpu.memory_total_bytes", "bytes", 0x05U},
    {kGpu, "gpu.temperature_celsius", "celsius", 0x05U},
    {kGpu, "gpu.power_watts", "watts", 0x05U},
};
static_assert(sizeof(kCatalog) / sizeof(kCatalog[0]) <= 64U, "catalog must fit fixed 64 entries");

std::uint16_t read_le16(const std::uint8_t* data) noexcept {
    return static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8U);
}

std::string trim_token(std::string text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ' ||
                             text.back() == '\t')) {
        text.pop_back();
    }
    return text;
}

bool valid_source_mask(std::uint16_t mask) noexcept {
    return (mask & ~0x001FU) == 0U;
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

struct ProbeService::Impl {
    std::unique_ptr<ProbeConfig> config{};
    ProbePlatform* platform = nullptr;
    ProbeHealthRegistry* health = nullptr;
    std::atomic<bool>* stop = nullptr;
    std::uint16_t enabled_mask = 0;

    std::array<ProbeSampleRing, 5> rings{};
    ProbePmuCollector pmu{};
    ProbeResctrlCollector resctrl{};
    ProbeEbpfCollector ebpf{};
    ProbeNvmeCollector nvme{};
    ProbeGpuCollector gpu{};
    ProbeCapabilityAssessment capabilities{};

    ProbeLatestValues latest{};
    ProbeClientRegistry registry{};
    std::array<Session, probe_max_clients_hard> sessions{};
    std::array<SessionProducerState, probe_max_clients_hard> producer{};

    int listen_fd = -1;
    std::string socket_path{};
    std::string token{};
    std::string selector_diagnostics{};

    std::array<PendingRequest, k_request_ring_capacity> request_ring{};
    std::atomic<std::uint64_t> req_head{0};
    std::atomic<std::uint64_t> req_tail{0};

    std::vector<std::uint8_t> payload_scratch{};
    std::vector<std::uint8_t> response_scratch{};
    std::vector<std::uint8_t> batch_scratch{};
    std::vector<std::uint8_t> cold_scratch{};
    proto::ProbeBatch batch_model{};
    proto::ProbeValueSnapshot snapshot_scratch{};
    proto::ProbeHealthStatus health_scratch{};
    proto::ProbeMetricCatalog catalog_scratch{};
    proto::ProbeClientList client_list_scratch{};

    struct SourceTickState {
        Impl* impl = nullptr;
        int source_index = 0;
    };
    std::array<ProbeSourceLoopContext, 5> loops{};
    std::array<SourceTickState, 5> tick_states{};
    std::array<std::atomic<std::uint8_t>, 5> source_startup{};
    struct ThreadArg {
        Impl* impl = nullptr;
        int index = 0;
    };
    std::array<ThreadArg, 7> thread_args{};
    pthread_t dispatcher_thread{};
    pthread_t endpoint_thread{};
    std::array<pthread_t, 5> source_threads{};
    bool dispatcher_started = false;
    bool endpoint_started = false;
    std::array<bool, 5> source_started{};
    std::atomic<int> dispatcher_startup{0};
    std::atomic<int> endpoint_startup{0};
    std::uint64_t last_latest_dropped = 0;
    std::array<std::uint64_t, 5> last_ring_dropped{};
    std::array<std::int64_t, 5> last_source_mono{};
    std::uint64_t next_health_ns = 0;
    bool collectors_ok = true;

    void sync_source_state(int index, proto::ProbeSourceState state,
                           proto::ProbeDegradationReason reason) noexcept {
        if (health != nullptr) {
            health->set_source_state(static_cast<proto::ProbeSourceKind>(index), state, reason);
        }
    }

    bool push_request(const PendingRequest& request) noexcept {
        const std::uint64_t tail = req_tail.load(std::memory_order_relaxed);
        const std::uint64_t head = req_head.load(std::memory_order_acquire);
        if (tail - head >= k_request_ring_capacity) return false;
        request_ring[tail % k_request_ring_capacity] = request;
        req_tail.store(tail + 1U, std::memory_order_release);
        return true;
    }

    bool pop_request(PendingRequest& out) noexcept {
        const std::uint64_t head = req_head.load(std::memory_order_relaxed);
        const std::uint64_t tail = req_tail.load(std::memory_order_acquire);
        if (head == tail) return false;
        out = request_ring[head % k_request_ring_capacity];
        req_head.store(head + 1U, std::memory_order_release);
        return true;
    }

    std::uint64_t now_mono() const noexcept {
        return static_cast<std::uint64_t>(platform->monotonic_raw_ns());
    }

    bool send_direct_error(int fd, std::uint64_t request_id, proto::ProbeErrorCode error) noexcept;

    bool session_accepts_event(std::size_t session_index,
                               const ProbeSampleEvent& event) const noexcept {
        const auto& s = sessions[session_index];
        if (!s.active.load(std::memory_order_acquire) || !s.ready.load(std::memory_order_acquire)) {
            return false;
        }
        if ((s.source_mask.load(std::memory_order_acquire) &
             (1U << static_cast<unsigned>(event.labels.source))) == 0U) {
            return false;
        }
        if (s.filter_entity[0] != '\0' &&
            std::strncmp(s.filter_entity, event.labels.entity, sizeof(s.filter_entity)) != 0) {
            return false;
        }
        if (s.filter_cgroup[0] != '\0' &&
            std::strncmp(s.filter_cgroup, event.labels.cgroup, sizeof(s.filter_cgroup)) != 0) {
            return false;
        }
        if (s.filter_device[0] != '\0' &&
            std::strncmp(s.filter_device, event.labels.device, sizeof(s.filter_device)) != 0) {
            return false;
        }
        if (s.filter_metric[0] != '\0' &&
            std::strncmp(s.filter_metric, event.labels.metric, sizeof(s.filter_metric)) != 0) {
            return false;
        }
        return true;
    }

    void publish_health_if_due() noexcept {
        if (health == nullptr) return;
        const std::uint64_t now = now_mono();
        if (next_health_ns != 0 && now < next_health_ns) return;
        next_health_ns =
            now + static_cast<std::uint64_t>(config->sampling_interval_ms) * 1'000'000ULL;
        health_scratch = health->snapshot();
        std::array<std::uint8_t, proto::probe_health_status_encoded_size> payload{};
        if (!proto::encode_probe_health_status(payload, health_scratch)) return;
        for (std::size_t c = 0; c < sessions.size(); ++c) {
            auto& s = sessions[c];
            if (!s.active.load(std::memory_order_acquire) ||
                !s.ready.load(std::memory_order_acquire)) {
                continue;
            }
            proto::ProbeFrameHeader header{};
            header.magic = proto::probe_frame_magic;
            header.kind = static_cast<std::uint16_t>(proto::ProbeMessageKind::Health);
            header.schema_version = proto::probe_schema_version;
            header.payload_size = static_cast<std::uint32_t>(payload.size());
            header.sequence = s.frame_sequence.fetch_add(1U, std::memory_order_relaxed);
            static_cast<void>(enqueue_frame(c, header, payload, false));
        }
    }

    bool validate_endpoint_path(const std::string& path) noexcept;
    bool prepare_endpoint(const std::string& path) noexcept;

    void fill_catalog_entry(const CatalogDef& def, std::uint16_t bit,
                            proto::ProbeMetricCatalogEntry& entry) const noexcept {
        entry.source = def.source;
        entry.flags = 4U;
        if ((enabled_mask & bit) != 0U) entry.flags |= 1U;
        const auto state = health_scratch.sources[static_cast<std::size_t>(def.source)].state;
        if (state == proto::ProbeSourceState::Available ||
            state == proto::ProbeSourceState::Degraded) {
            entry.flags |= 2U;
        }
        entry.scope_bits = def.scope_bits;
        probe_set_label(entry.metric, def.metric);
        probe_set_label(entry.unit, def.unit);
    }

    bool catalog_def_matches(const CatalogDef& def,
                             const proto::ProbeRequest& request) const noexcept {
        const std::uint16_t bit =
            static_cast<std::uint16_t>(1U << static_cast<unsigned>(def.source));
        if (request.source_mask != 0U && (request.source_mask & bit) == 0U) return false;
        return request.metric[0] == '\0' || std::strncmp(def.metric, request.metric, 48) == 0;
    }

    void close_endpoint() noexcept {
        if (listen_fd >= 0) {
            static_cast<void>(::close(listen_fd));
            listen_fd = -1;
        }
        if (!socket_path.empty()) {
            static_cast<void>(::unlink(socket_path.c_str()));
        }
    }

    void reset_session(std::size_t index) noexcept {
        auto& s = sessions[index];
        s.closing.store(true, std::memory_order_release);
        while (s.enqueue_guard.load(std::memory_order_acquire) != 0U) {
            struct timespec ts{0, 100'000};
            static_cast<void>(::nanosleep(&ts, nullptr));
        }
        if (s.fd >= 0) {
            static_cast<void>(::close(s.fd));
            s.fd = -1;
        }
        s.active.store(false, std::memory_order_release);
        s.ready.store(false, std::memory_order_release);
        if (s.has_registry.load(std::memory_order_acquire)) {
            registry.unregister_session(s.registry_index.load(std::memory_order_relaxed));
        }
        s.has_registry.store(false, std::memory_order_relaxed);
        s.registry_index.store(-1, std::memory_order_relaxed);
        s.close_after_drain.store(false, std::memory_order_relaxed);
        s.queue.reset();
        s.source_mask.store(0, std::memory_order_relaxed);
        std::memset(s.filter_entity, 0, sizeof(s.filter_entity));
        std::memset(s.filter_cgroup, 0, sizeof(s.filter_cgroup));
        std::memset(s.filter_device, 0, sizeof(s.filter_device));
        std::memset(s.filter_metric, 0, sizeof(s.filter_metric));
        if (health != nullptr) {
            health->set_connected_clients(registry.connected_total());
        }
    }

    int open_session_slot() noexcept {
        std::size_t active_count = 0;
        for (const auto& s : sessions) {
            if (s.active.load(std::memory_order_acquire)) ++active_count;
        }
        const std::size_t limit =
            config != nullptr ? std::min<std::size_t>(config->ipc.max_clients, sessions.size())
                              : sessions.size();
        if (active_count >= limit) return -1;
        for (std::size_t i = 0; i < sessions.size(); ++i) {
            bool expected = false;
            if (sessions[i].active.compare_exchange_strong(expected, true,
                                                           std::memory_order_acq_rel)) {
                sessions[i].closing.store(true, std::memory_order_release);
                sessions[i].queue.reset();
                sessions[i].ready.store(false, std::memory_order_relaxed);
                sessions[i].has_registry.store(false, std::memory_order_relaxed);
                sessions[i].registry_index.store(-1, std::memory_order_relaxed);
                sessions[i].close_after_drain.store(false, std::memory_order_relaxed);
                sessions[i].source_mask.store(0, std::memory_order_relaxed);
                sessions[i].frame_sequence.store(1, std::memory_order_relaxed);
                sessions[i].closing.store(false, std::memory_order_release);
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    bool enqueue_frame(std::size_t session_index, const proto::ProbeFrameHeader& header,
                       std::span<const std::uint8_t> payload, bool is_batch,
                       bool is_gap = false) noexcept {
        auto& s = sessions[session_index];
        if (s.closing.load(std::memory_order_acquire)) return false;
        struct InFlightGuard {
            std::atomic<std::uint32_t>& counter;
            explicit InFlightGuard(std::atomic<std::uint32_t>& c) noexcept : counter(c) {
                counter.fetch_add(1U, std::memory_order_acq_rel);
            }
            ~InFlightGuard() { counter.fetch_sub(1U, std::memory_order_release); }
            InFlightGuard(const InFlightGuard&) = delete;
            InFlightGuard& operator=(const InFlightGuard&) = delete;
        } in_flight(s.enqueue_guard);
        if (s.closing.load(std::memory_order_acquire)) return false;
        const bool ok = s.queue.try_enqueue(header, payload);
        const std::uint64_t bytes = 32U + payload.size();
        const int reg = s.registry_index.load(std::memory_order_acquire);
        if (ok) {
            registry.record_enqueued(reg, bytes, is_batch);
            if (is_gap) registry.record_gap(reg);
            if (health != nullptr) {
                if (is_batch) health->add_client_batches_enqueued(1U);
                health->add_client_bytes_sent(0U);
            }
        } else {
            registry.record_dropped(reg, bytes, is_batch);
            if (health != nullptr) {
                if (is_batch) health->add_client_batches_dropped(1U);
                health->add_client_bytes_dropped(bytes);
            }
            if (s.queue.close_requested()) {
                registry.set_flag(reg, probe_client_flag_closing, true);
            }
        }
        registry.set_queue_depth(reg, static_cast<std::uint16_t>(s.queue.depth()));
        return ok;
    }

    bool send_response(std::size_t session_index, std::uint64_t request_id,
                       proto::ProbeErrorCode error,
                       std::span<const std::uint8_t> cold_payload) noexcept {
        auto& s = sessions[session_index];
        const std::size_t resp_size = proto::probe_response_encoded_size;
        std::size_t total =
            resp_size + (error == proto::ProbeErrorCode::Ok ? cold_payload.size() : 0U);
        if (total > config->ipc.max_payload_bytes) {
            error = proto::ProbeErrorCode::Overloaded;
            total = resp_size;
        }
        proto::ProbeResponse response{};
        response.request_id = request_id;
        response.error = error;
        response.flags = 0;
        response.reserved = 0;
        response.payload_size = error == proto::ProbeErrorCode::Ok
                                    ? static_cast<std::uint32_t>(cold_payload.size())
                                    : 0U;
        if (!proto::encode_probe_response(
                std::span<std::uint8_t>(response_scratch.data(), resp_size), response)) {
            return false;
        }
        if (error == proto::ProbeErrorCode::Ok && !cold_payload.empty()) {
            std::memcpy(response_scratch.data() + resp_size, cold_payload.data(),
                        cold_payload.size());
        }
        proto::ProbeFrameHeader header{};
        header.magic = proto::probe_frame_magic;
        header.kind = static_cast<std::uint16_t>(proto::ProbeMessageKind::Response);
        header.flags = 0;
        header.schema_version = proto::probe_schema_version;
        header.payload_size = static_cast<std::uint32_t>(total);
        header.sequence = s.frame_sequence.fetch_add(1U, std::memory_order_relaxed);
        header.request_id = request_id;
        return enqueue_frame(session_index, header,
                             std::span<const std::uint8_t>(response_scratch.data(), total), false);
    }

    void reset_producer_if_needed(std::size_t session_index) noexcept {
        auto& p = producer[session_index];
        const int reg = sessions[session_index].registry_index.load(std::memory_order_acquire);
        if (p.registry_index != reg) {
            p = SessionProducerState{};
            p.registry_index = reg;
        }
    }

    bool enqueue_gap(std::size_t session_index, std::int64_t start, std::int64_t end,
                     std::uint64_t lost,
                     proto::ProbeGapReason reason = proto::ProbeGapReason::Backpressure) noexcept {
        proto::ProbeGapMarker marker{};
        marker.start_mono_ns = start;
        marker.end_mono_ns = end;
        marker.lost_count = lost;
        marker.reason = reason;
        std::array<std::uint8_t, proto::probe_gap_marker_encoded_size> payload{};
        if (!proto::encode_probe_gap_marker(payload, marker)) return false;
        proto::ProbeFrameHeader header{};
        header.magic = proto::probe_frame_magic;
        header.kind = static_cast<std::uint16_t>(proto::ProbeMessageKind::Gap);
        header.flags = proto::probe_frame_flag_resync_required;
        header.schema_version = proto::probe_schema_version;
        header.payload_size = static_cast<std::uint32_t>(payload.size());
        header.sequence =
            sessions[session_index].frame_sequence.fetch_add(1U, std::memory_order_relaxed);
        header.request_id = 0;
        return enqueue_frame(session_index, header, payload, false, true);
    }

    void enqueue_batch_to_session(std::size_t session_index,
                                  const ProbeSampleEvent& event) noexcept {
        auto& s = sessions[session_index];
        if (!s.active.load(std::memory_order_acquire) || !s.ready.load(std::memory_order_acquire)) {
            return;
        }
        reset_producer_if_needed(session_index);
        auto& p = producer[session_index];
        if (p.has_gap) {
            if (!enqueue_gap(session_index, p.gap_start, p.gap_end, p.gap_lost)) {
                ++p.gap_lost;
                if (event.t_mono_ns > p.gap_end) p.gap_end = event.t_mono_ns;
                return;
            }
            p.has_gap = false;
            p.gap_start = 0;
            p.gap_end = 0;
            p.gap_lost = 0;
        }
        batch_model = proto::ProbeBatch{};
        batch_model.schema_version = 1;
        batch_model.series_count = 1;
        batch_model.flags = 0;
        batch_model.batch_seq = p.batch_seq++;
        auto& envelope = batch_model.series[0];
        envelope.schema_version = 1;
        envelope.point_count = 1;
        envelope.labels = event.labels;
        envelope.t_mono_ns[0] = event.t_mono_ns;
        envelope.t_utc_ns[0] = event.t_utc_ns;
        envelope.values[0] = event.value;
        if ((event.flags & probe_sample_flag_utc_valid) != 0) {
            envelope.utc_valid_bits = 1U;
        }
        if ((event.flags & probe_sample_flag_gap) != 0) {
            envelope.gap_count = 1;
            envelope.gaps[0].start_mono_ns = event.t_mono_ns;
            envelope.gaps[0].end_mono_ns = event.t_mono_ns;
            envelope.gaps[0].lost_count = 1;
            envelope.gaps[0].reason = (event.flags & probe_sample_flag_counter_reset) != 0
                                          ? proto::ProbeGapReason::CounterReset
                                          : proto::ProbeGapReason::SourceUnavailable;
        }
        if (!proto::encode_probe_batch(
                std::span<std::uint8_t>(batch_scratch.data(), batch_scratch.size()), batch_model)) {
            return;
        }
        proto::ProbeFrameHeader header{};
        header.magic = proto::probe_frame_magic;
        header.kind = static_cast<std::uint16_t>(proto::ProbeMessageKind::Batch);
        header.flags = 0;
        header.schema_version = proto::probe_schema_version;
        header.payload_size = static_cast<std::uint32_t>(proto::probe_batch_encoded_size);
        header.sequence = s.frame_sequence.fetch_add(1U, std::memory_order_relaxed);
        header.request_id = 0;
        if (!enqueue_frame(session_index, header, batch_scratch, true)) {
            if (!p.has_gap) {
                p.has_gap = true;
                p.gap_start = event.t_mono_ns;
                p.gap_end = event.t_mono_ns;
                p.gap_lost = 1;
            } else {
                if (event.t_mono_ns > p.gap_end) p.gap_end = event.t_mono_ns;
                ++p.gap_lost;
            }
        }
    }

    void publish_ring_drop_gap(std::size_t source, std::uint64_t lost) noexcept {
        const std::int64_t end = rings[source].last_drop_mono_ns();
        std::int64_t start = last_source_mono[source];
        if (start <= 0 || end < start) start = end;
        latest.mark_source_gap(static_cast<proto::ProbeSourceKind>(source), end,
                               proto::ProbeGapReason::BufferOverflow);
        const std::uint16_t bit = static_cast<std::uint16_t>(1U << source);
        for (std::size_t c = 0; c < sessions.size(); ++c) {
            const auto& s = sessions[c];
            if (!s.active.load(std::memory_order_acquire) ||
                !s.ready.load(std::memory_order_acquire)) {
                continue;
            }
            if ((s.source_mask.load(std::memory_order_acquire) & bit) == 0U) continue;
            static_cast<void>(
                enqueue_gap(c, start, end, lost, proto::ProbeGapReason::BufferOverflow));
        }
    }

    void dispatch_rings_once() noexcept {
        std::uint64_t dropped_now = 0;
        for (std::size_t source = 0; source < 5U; ++source) {
            if ((enabled_mask & (1U << source)) == 0U) continue;
            ProbeSampleEvent event{};
            std::size_t budget = 256;
            while (budget-- > 0 && rings[source].try_pop(event)) {
                last_source_mono[source] = event.t_mono_ns;
                latest.update_sample(event);
                for (std::size_t c = 0; c < sessions.size(); ++c) {
                    if (session_accepts_event(c, event)) {
                        enqueue_batch_to_session(c, event);
                    }
                }
            }
            const std::uint64_t dropped = rings[source].dropped();
            if (dropped > last_ring_dropped[source]) {
                const std::uint64_t lost = dropped - last_ring_dropped[source];
                last_ring_dropped[source] = dropped;
                publish_ring_drop_gap(source, lost);
            }
        }
        dropped_now = latest.dropped_total();
        if (dropped_now > last_latest_dropped) {
            const std::uint64_t delta = dropped_now - last_latest_dropped;
            last_latest_dropped = dropped_now;
            if (health != nullptr) {
                for (std::size_t source = 0; source < 5U; ++source) {
                    if ((enabled_mask & (1U << source)) != 0U) {
                        health->add_source_counter(static_cast<proto::ProbeSourceKind>(source),
                                                   ProbeSourceCounter::LatestValuesDropped, delta);
                    }
                }
            }
        }
    }

    proto::ProbeErrorCode build_catalog_payload(const proto::ProbeRequest& request,
                                                std::span<std::uint8_t>& out) noexcept;
    proto::ProbeErrorCode build_clients_payload(std::size_t session_index,
                                                const proto::ProbeRequest& request,
                                                std::span<std::uint8_t>& out) noexcept;
    proto::ProbeErrorCode build_values_payload(const proto::ProbeRequest& request,
                                               std::span<std::uint8_t>& out) noexcept;
    void handle_request(std::size_t session_index, const PendingRequest& pending) noexcept;
    void handle_subscribe(std::size_t session_index, const proto::ProbeRequest& request) noexcept;
    void handle_bye(std::size_t session_index, const proto::ProbeRequest& request) noexcept;
    void handle_status(std::size_t session_index, const proto::ProbeRequest& request) noexcept;
    void handle_list_metrics(std::size_t session_index,
                             const proto::ProbeRequest& request) noexcept;
    void handle_list_clients(std::size_t session_index,
                             const proto::ProbeRequest& request) noexcept;
    void handle_values(std::size_t session_index, const proto::ProbeRequest& request) noexcept;
    void handle_resync(std::size_t session_index, const proto::ProbeRequest& request) noexcept;

    void process_requests_once() noexcept {
        PendingRequest pending{};
        while (pop_request(pending)) {
            handle_request(pending.session, pending);
        }
    }

    static void* source_thread_entry(void* arg);
    static void* dispatcher_thread_entry(void* arg);
    static void* endpoint_thread_entry(void* arg);
    static core::Status source_tick(void* state, ProbePlatform& platform, std::int64_t t_mono_ns,
                                    std::uint64_t t_utc_ns, bool utc_valid, std::uint64_t& sequence,
                                    ProbeSampleEmitter emit, void* emit_context) noexcept;
    void dispatcher_loop() noexcept;
    void endpoint_loop() noexcept;
    void accept_clients() noexcept;
    bool handle_session_read(std::size_t index) noexcept;
    bool handle_hello(std::size_t index, std::span<const std::uint8_t> payload) noexcept;
    bool flush_session(std::size_t index) noexcept;

    enum class DatagramState : std::uint8_t { Again, Processed, Failed };
    DatagramState receive_session_datagram(std::size_t index, std::size_t& got) noexcept;
    bool process_session_datagram(std::size_t index, std::size_t got) noexcept;
    void fill_poll_fds(std::array<struct pollfd, probe_max_clients_hard + 1>& fds,
                       std::array<int, probe_max_clients_hard>& session_of_fd,
                       std::size_t& count) noexcept;
    void process_poll_events(const std::array<struct pollfd, probe_max_clients_hard + 1>& fds,
                             const std::array<int, probe_max_clients_hard>& session_of_fd,
                             std::size_t count, int ready) noexcept;
    void tick_sessions() noexcept;

    core::Result<void, std::string> allocate_service_storage(const ProbeConfig& cfg);
    core::Result<void, std::string> load_service_token(const ProbeConfig& cfg);
    void init_or_block_pmu(const ProbeConfig& cfg, const ProbeResolvedSelectors& selectors);
    void init_or_block_resctrl(const ProbeConfig& cfg);
    void init_or_block_ebpf(const ProbeConfig& cfg, const ProbeResolvedSelectors& selectors);
    void init_or_block_nvme(const ProbeConfig& cfg, const ProbeResolvedSelectors& selectors);
    void init_or_block_gpu(const ProbeConfig& cfg, const ProbeResolvedSelectors& selectors);
    void publish_initial_source_states(const ProbeConfig& cfg);
    void configure_source_loops(const ProbeConfig& cfg, std::atomic<bool>& stop_flag);
    core::Result<void, std::string> apply_main_placement();
    core::Result<void, std::string> spawn_service_threads();
    core::Result<void, std::string> wait_service_startup();
    void publish_service_lifecycle();
};

// ---------------- direct endpoint error ------------------------------------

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

// ---------------- endpoint preparation -------------------------------------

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

// ---------------- catalog/client/values payloads ---------------------------

proto::ProbeErrorCode
ProbeService::Impl::build_catalog_payload(const proto::ProbeRequest& request,
                                          std::span<std::uint8_t>& out) noexcept {
    if (request.cursor != 0U || request.limit > 64U || !valid_source_mask(request.source_mask)) {
        return proto::ProbeErrorCode::InvalidRequest;
    }
    health_scratch = health != nullptr ? health->snapshot() : proto::ProbeHealthStatus{};
    catalog_scratch = proto::ProbeMetricCatalog{};
    catalog_scratch.schema_version = 1;
    for (std::size_t i = 0; i < 5U; ++i) {
        catalog_scratch.source_states[i] = health_scratch.sources[i].state;
        catalog_scratch.source_reasons[i] = health_scratch.sources[i].reason;
    }
    std::uint16_t total = 0;
    for (const auto& def : kCatalog) {
        if (!catalog_def_matches(def, request)) continue;
        ++total;
        if (catalog_scratch.count >= 64U) continue;
        const std::uint16_t bit =
            static_cast<std::uint16_t>(1U << static_cast<unsigned>(def.source));
        auto& entry = catalog_scratch.entries[catalog_scratch.count];
        fill_catalog_entry(def, bit, entry);
        ++catalog_scratch.count;
    }
    catalog_scratch.total = total;
    if (proto::probe_metric_catalog_encoded_size > config->ipc.max_payload_bytes) {
        return proto::ProbeErrorCode::Overloaded;
    }
    out = std::span<std::uint8_t>(cold_scratch.data(), proto::probe_metric_catalog_encoded_size);
    if (!proto::encode_probe_metric_catalog(out, catalog_scratch)) {
        return proto::ProbeErrorCode::InternalError;
    }
    return proto::ProbeErrorCode::Ok;
}

proto::ProbeErrorCode
ProbeService::Impl::build_clients_payload(std::size_t session_index,
                                          const proto::ProbeRequest& request,
                                          std::span<std::uint8_t>& out) noexcept {
    if (request.cursor != 0U || request.limit > 16U || !valid_source_mask(request.source_mask)) {
        return proto::ProbeErrorCode::InvalidRequest;
    }
    if (request.entity[0] != '\0' || request.cgroup[0] != '\0' || request.device[0] != '\0' ||
        request.metric[0] != '\0') {
        return proto::ProbeErrorCode::InvalidRequest;
    }
    const int self = sessions[session_index].registry_index.load(std::memory_order_acquire);
    registry.snapshot(self, client_list_scratch);
    if (proto::probe_client_list_encoded_size > config->ipc.max_payload_bytes) {
        return proto::ProbeErrorCode::Overloaded;
    }
    out = std::span<std::uint8_t>(cold_scratch.data(), proto::probe_client_list_encoded_size);
    if (!proto::encode_probe_client_list(out, client_list_scratch)) {
        return proto::ProbeErrorCode::InternalError;
    }
    return proto::ProbeErrorCode::Ok;
}

proto::ProbeErrorCode
ProbeService::Impl::build_values_payload(const proto::ProbeRequest& request,
                                         std::span<std::uint8_t>& out) noexcept {
    if (!valid_source_mask(request.source_mask)) {
        return proto::ProbeErrorCode::InvalidRequest;
    }
    ProbeLatestValuesFilter filter{};
    filter.source_mask = request.source_mask;
    filter.entity = request.entity;
    filter.cgroup = request.cgroup;
    filter.device = request.device;
    filter.metric = request.metric;
    if (!latest.query(request.cursor, request.limit, filter, snapshot_scratch)) {
        return proto::ProbeErrorCode::InvalidRequest;
    }
    if (proto::probe_value_snapshot_encoded_size > config->ipc.max_payload_bytes) {
        return proto::ProbeErrorCode::Overloaded;
    }
    out = std::span<std::uint8_t>(cold_scratch.data(), proto::probe_value_snapshot_encoded_size);
    if (!proto::encode_probe_value_snapshot(out, snapshot_scratch)) {
        return proto::ProbeErrorCode::InternalError;
    }
    return proto::ProbeErrorCode::Ok;
}

void ProbeService::Impl::handle_subscribe(std::size_t session_index,
                                          const proto::ProbeRequest& request) noexcept {
    if (!valid_source_mask(request.source_mask)) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::InvalidRequest, {}));
        return;
    }
    auto& s = sessions[session_index];
    const std::uint16_t effective_mask =
        request.source_mask != 0U ? request.source_mask : enabled_mask;
    s.source_mask.store(effective_mask, std::memory_order_release);
    std::memcpy(s.filter_entity, request.entity, sizeof(s.filter_entity));
    std::memcpy(s.filter_cgroup, request.cgroup, sizeof(s.filter_cgroup));
    std::memcpy(s.filter_device, request.device, sizeof(s.filter_device));
    std::memcpy(s.filter_metric, request.metric, sizeof(s.filter_metric));
    const int reg = s.registry_index.load(std::memory_order_acquire);
    registry.set_source_mask(reg, effective_mask);
    registry.set_flag(reg, probe_client_flag_subscribed, effective_mask != 0U);
    static_cast<void>(
        send_response(session_index, request.request_id, proto::ProbeErrorCode::Ok, {}));
}

void ProbeService::Impl::handle_bye(std::size_t session_index,
                                    const proto::ProbeRequest& request) noexcept {
    static_cast<void>(
        send_response(session_index, request.request_id, proto::ProbeErrorCode::Ok, {}));
    sessions[session_index].close_after_drain.store(true, std::memory_order_release);
    const int reg = sessions[session_index].registry_index.load(std::memory_order_acquire);
    registry.set_flag(reg, probe_client_flag_closing, true);
}

void ProbeService::Impl::handle_status(std::size_t session_index,
                                       const proto::ProbeRequest& request) noexcept {
    health_scratch = health != nullptr ? health->snapshot() : proto::ProbeHealthStatus{};
    const std::size_t size = proto::probe_health_status_encoded_size;
    if (size > config->ipc.max_payload_bytes) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::Overloaded, {}));
        return;
    }
    std::span<std::uint8_t> payload(cold_scratch.data(), size);
    if (!proto::encode_probe_health_status(payload, health_scratch)) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::InternalError, {}));
        return;
    }
    static_cast<void>(
        send_response(session_index, request.request_id, proto::ProbeErrorCode::Ok, payload));
}

void ProbeService::Impl::handle_list_metrics(std::size_t session_index,
                                             const proto::ProbeRequest& request) noexcept {
    std::span<std::uint8_t> payload;
    const auto error = build_catalog_payload(request, payload);
    static_cast<void>(
        send_response(session_index, request.request_id, error,
                      error == proto::ProbeErrorCode::Ok ? payload : std::span<std::uint8_t>{}));
}

void ProbeService::Impl::handle_list_clients(std::size_t session_index,
                                             const proto::ProbeRequest& request) noexcept {
    std::span<std::uint8_t> payload;
    const auto error = build_clients_payload(session_index, request, payload);
    static_cast<void>(
        send_response(session_index, request.request_id, error,
                      error == proto::ProbeErrorCode::Ok ? payload : std::span<std::uint8_t>{}));
}

void ProbeService::Impl::handle_values(std::size_t session_index,
                                       const proto::ProbeRequest& request) noexcept {
    std::span<std::uint8_t> payload;
    const auto error = build_values_payload(request, payload);
    static_cast<void>(
        send_response(session_index, request.request_id, error,
                      error == proto::ProbeErrorCode::Ok ? payload : std::span<std::uint8_t>{}));
}

void ProbeService::Impl::handle_resync(std::size_t session_index,
                                       const proto::ProbeRequest& request) noexcept {
    if (!valid_source_mask(request.source_mask)) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::InvalidRequest, {}));
        return;
    }
    ProbeLatestValuesFilter filter{};
    filter.source_mask = request.source_mask;
    filter.entity = request.entity;
    filter.cgroup = request.cgroup;
    filter.device = request.device;
    filter.metric = request.metric;
    if (!latest.query(0, 64, filter, snapshot_scratch)) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::InvalidRequest, {}));
        return;
    }
    health_scratch = health != nullptr ? health->snapshot() : proto::ProbeHealthStatus{};
    const std::size_t health_size = proto::probe_health_status_encoded_size;
    const std::size_t snapshot_size = proto::probe_value_snapshot_encoded_size;
    if (health_size + snapshot_size > config->ipc.max_payload_bytes) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::Overloaded, {}));
        return;
    }
    std::span<std::uint8_t> payload(cold_scratch.data(), health_size + snapshot_size);
    if (!proto::encode_probe_health_status(payload.first(health_size), health_scratch) ||
        !proto::encode_probe_value_snapshot(payload.subspan(health_size), snapshot_scratch)) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::InternalError, {}));
        return;
    }
    registry.record_resync(sessions[session_index].registry_index.load(std::memory_order_acquire));
    static_cast<void>(
        send_response(session_index, request.request_id, proto::ProbeErrorCode::Ok, payload));
}

void ProbeService::Impl::handle_request(std::size_t session_index,
                                        const PendingRequest& pending) noexcept {
    if (pending.decode_error) {
        static_cast<void>(send_response(session_index, pending.request_id,
                                        proto::ProbeErrorCode::InvalidPayload, {}));
        return;
    }
    const auto& request = pending.request;
    if (request.schema_version != proto::probe_schema_version) {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::Unsupported, {}));
        return;
    }
    if (request.kind == proto::ProbeRequestKind::Subscribe) {
        handle_subscribe(session_index, request);
    } else if (request.kind == proto::ProbeRequestKind::Bye) {
        handle_bye(session_index, request);
    } else if (request.kind == proto::ProbeRequestKind::Status) {
        handle_status(session_index, request);
    } else if (request.kind == proto::ProbeRequestKind::ListMetrics) {
        handle_list_metrics(session_index, request);
    } else if (request.kind == proto::ProbeRequestKind::ListClients) {
        handle_list_clients(session_index, request);
    } else if (request.kind == proto::ProbeRequestKind::QueryValues) {
        handle_values(session_index, request);
    } else if (request.kind == proto::ProbeRequestKind::Resync) {
        handle_resync(session_index, request);
    } else {
        static_cast<void>(send_response(session_index, request.request_id,
                                        proto::ProbeErrorCode::Unsupported, {}));
    }
}

// ---------------- threads: sources -----------------------------------------

core::Status ProbeService::Impl::source_tick(void* state, ProbePlatform& platform,
                                             std::int64_t t_mono_ns, std::uint64_t t_utc_ns,
                                             bool utc_valid, std::uint64_t& sequence,
                                             ProbeSampleEmitter emit, void* emit_context) noexcept {
    auto* ctx = static_cast<SourceTickState*>(state);
    auto* impl = ctx->impl;
    core::Status status{};
    switch (ctx->source_index) {
        case 0:
            status = pmu_collector_sample(impl->pmu, platform, t_mono_ns, t_utc_ns, utc_valid,
                                          sequence, emit, emit_context);
            impl->sync_source_state(0, impl->pmu.state, impl->pmu.reason);
            break;
        case 1:
            status = resctrl_collector_sample(impl->resctrl, platform, t_mono_ns, t_utc_ns,
                                              utc_valid, sequence, emit, emit_context);
            impl->sync_source_state(1, impl->resctrl.state, impl->resctrl.reason);
            break;
        case 2:
            status = ebpf_collector_sample(impl->ebpf, platform, t_mono_ns, t_utc_ns, utc_valid,
                                           sequence, emit, emit_context);
            impl->sync_source_state(2, impl->ebpf.state, impl->ebpf.reason);
            break;
        case 3:
            status = nvme_collector_sample(impl->nvme, platform, t_mono_ns, t_utc_ns, utc_valid,
                                           sequence, emit, emit_context);
            impl->sync_source_state(3, impl->nvme.state, impl->nvme.reason);
            break;
        case 4:
            status = gpu_collector_sample(impl->gpu, platform, t_mono_ns, t_utc_ns, utc_valid,
                                          sequence, emit, emit_context);
            impl->sync_source_state(4, impl->gpu.state, impl->gpu.reason);
            break;
        default: break;
    }
    return status;
}

void* ProbeService::Impl::source_thread_entry(void* arg) {
    auto* thread_arg = static_cast<ThreadArg*>(arg);
    auto* impl = thread_arg->impl;
    const int index = thread_arg->index;
    auto status = run_probe_source_loop(impl->loops[static_cast<std::size_t>(index)],
                                        &impl->tick_states[static_cast<std::size_t>(index)],
                                        &ProbeService::Impl::source_tick);
    if (!status) {
        impl->source_startup[static_cast<std::size_t>(index)].store(2, std::memory_order_release);
    }
    return nullptr;
}

// ---------------- threads: dispatcher --------------------------------------

void ProbeService::Impl::dispatcher_loop() noexcept {
    proto::ProbePlacementStatus placement{};
    const core::Status applied = apply_role_placement(
        *platform, config->placement, ProbeThreadRole::Dispatcher, "probe-dispatch", placement);
    if (health != nullptr) {
        health->mark_placement_role(
            probe_role_bit(ProbeThreadRole::Dispatcher),
            applied.has_value() &&
                (placement.failed_roles_mask & probe_role_bit(ProbeThreadRole::Dispatcher)) == 0);
    }
    if (!applied) {
        dispatcher_startup.store(2, std::memory_order_release);
        return;
    }
    dispatcher_startup.store(1, std::memory_order_release);
    while (!stop->load(std::memory_order_acquire)) {
        process_requests_once();
        dispatch_rings_once();
        publish_health_if_due();
        if (health != nullptr) {
            health->set_connected_clients(registry.connected_total());
        }
        platform->sleep_until(platform->monotonic_raw_ns() + 5'000'000LL, *stop);
    }
}

void* ProbeService::Impl::dispatcher_thread_entry(void* arg) {
    auto* thread_arg = static_cast<ThreadArg*>(arg);
    thread_arg->impl->dispatcher_loop();
    return nullptr;
}

// ---------------- threads: endpoint ----------------------------------------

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

core::Result<void, std::string>
ProbeService::Impl::allocate_service_storage(const ProbeConfig& cfg) {
    const ProbeResourcePlan plan = compute_probe_resource_plan(cfg);
    static_cast<void>(latest.initialize(static_cast<std::size_t>(plan.latest_values_entries)));
    payload_scratch.resize(cfg.ipc.max_payload_bytes);
    response_scratch.resize(cfg.ipc.max_payload_bytes);
    batch_scratch.resize(proto::probe_batch_encoded_size);
    cold_scratch.resize(cfg.ipc.max_payload_bytes);
    for (std::size_t i = 0; i < 5U; ++i) {
        if (cfg.sources[i].enabled && !rings[i].initialize(cfg.sources[i].ring_slots)) {
            return std::unexpected("service: ring allocation failed");
        }
    }
    for (std::size_t i = 0; i < sessions.size(); ++i) {
        static_cast<void>(
            sessions[i].queue.initialize(cfg.ipc.max_queued_batches, cfg.ipc.max_payload_bytes));
        sessions[i].recv_buffer.resize(cfg.ipc.max_payload_bytes + 32U);
    }
    return {};
}

core::Result<void, std::string> ProbeService::Impl::load_service_token(const ProbeConfig& cfg) {
    if (!cfg.ipc.enabled) return {};
    auto raw_token = platform->read_file(cfg.ipc.auth_token_file, 4096);
    if (!raw_token) {
        return std::unexpected("ipc.auth_token_file: cannot read token file");
    }
    token = trim_token(std::move(*raw_token));
    if (token.empty() || token.size() > 4096U) {
        return std::unexpected("ipc.auth_token_file: token must be 1..4096 bytes");
    }
    return {};
}

void ProbeService::Impl::init_or_block_pmu(const ProbeConfig& cfg,
                                           const ProbeResolvedSelectors& selectors) {
    if ((capabilities.blocked_sources_mask & 1U) != 0U) {
        pmu.state = proto::ProbeSourceState::Degraded;
        pmu.reason = proto::ProbeDegradationReason::CapabilityMissing;
        pmu.diagnostic = capabilities.diagnostic;
        return;
    }
    if (!pmu_collector_initialize(pmu, *platform, cfg, selectors)) collectors_ok = false;
}

void ProbeService::Impl::init_or_block_resctrl(const ProbeConfig& cfg) {
    if ((capabilities.blocked_sources_mask & 2U) != 0U) {
        resctrl.state = proto::ProbeSourceState::Degraded;
        resctrl.reason = proto::ProbeDegradationReason::CapabilityMissing;
        return;
    }
    if (!resctrl_collector_initialize(resctrl, *platform, cfg)) collectors_ok = false;
}

void ProbeService::Impl::init_or_block_ebpf(const ProbeConfig& cfg,
                                            const ProbeResolvedSelectors& selectors) {
    if ((capabilities.blocked_sources_mask & 4U) != 0U) {
        ebpf.state = proto::ProbeSourceState::Degraded;
        ebpf.reason = proto::ProbeDegradationReason::CapabilityMissing;
        ebpf.diagnostic = capabilities.diagnostic;
        return;
    }
    if (!ebpf_collector_initialize(ebpf, *platform, cfg, selectors)) collectors_ok = false;
}

void ProbeService::Impl::init_or_block_nvme(const ProbeConfig& cfg,
                                            const ProbeResolvedSelectors& selectors) {
    if (!nvme_collector_initialize(nvme, *platform, cfg, selectors)) collectors_ok = false;
}

void ProbeService::Impl::init_or_block_gpu(const ProbeConfig& cfg,
                                           const ProbeResolvedSelectors& selectors) {
    if ((capabilities.blocked_sources_mask & 16U) != 0U) {
        gpu.state = proto::ProbeSourceState::Degraded;
        gpu.reason = proto::ProbeDegradationReason::CapabilityMissing;
        return;
    }
    if (!gpu_collector_initialize(gpu, *platform, cfg, selectors)) collectors_ok = false;
}

void ProbeService::Impl::publish_initial_source_states(const ProbeConfig& cfg) {
    const proto::ProbeSourceState states[5] = {pmu.state, resctrl.state, ebpf.state, nvme.state,
                                               gpu.state};
    const proto::ProbeDegradationReason reasons[5] = {pmu.reason, resctrl.reason, ebpf.reason,
                                                      nvme.reason, gpu.reason};
    for (std::size_t i = 0; i < 5U; ++i) {
        const auto kind = static_cast<proto::ProbeSourceKind>(i);
        if ((enabled_mask & (1U << i)) == 0U) {
            health->set_source_state(kind, proto::ProbeSourceState::Disabled,
                                     proto::ProbeDegradationReason::DisabledByConfig);
        } else if ((capabilities.blocked_sources_mask & (1U << i)) != 0U) {
            health->set_source_state(kind, proto::ProbeSourceState::Degraded,
                                     proto::ProbeDegradationReason::CapabilityMissing);
        } else {
            health->set_source_state(kind, states[i], reasons[i]);
        }
        (void)cfg;
    }
}

void ProbeService::Impl::configure_source_loops(const ProbeConfig& cfg,
                                                std::atomic<bool>& stop_flag) {
    for (std::size_t i = 0; i < 5U; ++i) {
        auto& loop = loops[i];
        loop = ProbeSourceLoopContext{};
        loop.platform = platform;
        loop.placement = cfg.placement;
        loop.source_config = cfg.sources[i];
        loop.role = static_cast<ProbeThreadRole>(
            static_cast<std::uint8_t>(ProbeThreadRole::SourcePmu) + static_cast<std::uint8_t>(i));
        loop.source = static_cast<proto::ProbeSourceKind>(i);
        loop.thread_name = "probe-src";
        loop.sampling_interval_ms = cfg.sampling_interval_ms;
        loop.stop = &stop_flag;
        loop.ring = &rings[i];
        loop.health = health;
        loop.startup_result = &source_startup[i];
        source_startup[i].store(0, std::memory_order_relaxed);
        tick_states[i] = Impl::SourceTickState{this, static_cast<int>(i)};
    }
}

core::Result<void, std::string> ProbeService::Impl::apply_main_placement() {
    proto::ProbePlacementStatus placement{};
    const core::Status applied = apply_role_placement(
        *platform, config->placement, ProbeThreadRole::Main, "probe-main", placement);
    const bool role_ok = applied.has_value() &&
                         (placement.failed_roles_mask & probe_role_bit(ProbeThreadRole::Main)) == 0;
    if (health != nullptr) {
        health->mark_placement_role(probe_role_bit(ProbeThreadRole::Main), role_ok);
    }
    if (!applied) return std::unexpected("placement.main: required placement failed");
    return {};
}

core::Result<void, std::string> ProbeService::Impl::spawn_service_threads() {
    thread_args[0] = ThreadArg{this, 0};
    if (pthread_create(&dispatcher_thread, nullptr, &Impl::dispatcher_thread_entry,
                       &thread_args[0]) != 0) {
        return std::unexpected("service: dispatcher thread creation failed");
    }
    dispatcher_started = true;
    if (listen_fd >= 0) {
        thread_args[1] = ThreadArg{this, 1};
        if (pthread_create(&endpoint_thread, nullptr, &Impl::endpoint_thread_entry,
                           &thread_args[1]) != 0) {
            return std::unexpected("service: endpoint thread creation failed");
        }
        endpoint_started = true;
    }
    for (std::size_t i = 0; i < 5U; ++i) {
        if ((enabled_mask & (1U << i)) == 0U) continue;
        thread_args[2 + i] = ThreadArg{this, static_cast<int>(i)};
        if (pthread_create(&source_threads[i], nullptr, &Impl::source_thread_entry,
                           &thread_args[2 + i]) != 0) {
            return std::unexpected("service: source thread creation failed");
        }
        source_started[i] = true;
    }
    return {};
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

void ProbeService::Impl::publish_service_lifecycle() {
    if (health == nullptr) return;
    bool any_degraded = false;
    for (std::size_t i = 0; i < 5U; ++i) {
        if ((enabled_mask & (1U << i)) == 0U) continue;
        const auto state = health->snapshot().sources[i].state;
        if (state == proto::ProbeSourceState::Degraded ||
            state == proto::ProbeSourceState::Unavailable) {
            any_degraded = true;
        }
    }
    health->set_lifecycle(any_degraded ? proto::ProbeLifecycleState::Degraded
                                       : proto::ProbeLifecycleState::Running);
}

// ---------------- ProbeService public API ----------------------------------

ProbeService::ProbeService() : impl_(std::make_unique<Impl>()) {}
ProbeService::~ProbeService() {
    stop_and_join();
}

core::Result<void, std::string> ProbeService::initialize(const ProbeConfig& config,
                                                         ProbePlatform& platform,
                                                         ProbeHealthRegistry& health,
                                                         std::atomic<bool>& stop) {
    Impl& impl = *impl_;
    impl.config = std::make_unique<ProbeConfig>(config);
    impl.platform = &platform;
    impl.health = &health;
    impl.stop = &stop;
    impl.enabled_mask = probe_enabled_source_mask(config);
    if (impl.enabled_mask == 0U) return std::unexpected("service: no enabled source");
    if (auto placement = impl.apply_main_placement(); !placement) return placement;
    const auto assessment = assess_capabilities(platform, config);
    if (!assessment) return std::unexpected("capabilities: probing failed");
    impl.capabilities = *assessment;
    if (auto storage = impl.allocate_service_storage(config); !storage) return storage;
    if (auto token = impl.load_service_token(config); !token) return token;
    std::string unresolved;
    const auto selectors = resolve_probe_selectors(platform, config, unresolved);
    if (!selectors) return std::unexpected("selectors: resolution failed");
    impl.selector_diagnostics = unresolved;
    impl.collectors_ok = true;
    impl.init_or_block_pmu(config, *selectors);
    impl.init_or_block_resctrl(config);
    impl.init_or_block_ebpf(config, *selectors);
    impl.init_or_block_nvme(config, *selectors);
    impl.init_or_block_gpu(config, *selectors);
    if (!impl.collectors_ok) return std::unexpected("collectors: initialization failed");
    impl.publish_initial_source_states(config);
    if (config.ipc.enabled && !impl.validate_endpoint_path(config.ipc.socket_path)) {
        return std::unexpected("ipc.socket_path: endpoint preparation failed");
    }
    impl.configure_source_loops(config, stop);
    impl.dispatcher_startup.store(0, std::memory_order_relaxed);
    impl.endpoint_startup.store(0, std::memory_order_relaxed);
    return {};
}

core::Result<void, std::string> ProbeService::start() {
    Impl& impl = *impl_;
    if (!impl.config) return std::unexpected("service: not initialized");
    if (impl.config->ipc.enabled && impl.listen_fd < 0 &&
        !impl.prepare_endpoint(impl.config->ipc.socket_path)) {
        return std::unexpected("ipc.socket_path: endpoint preparation failed");
    }
    if (auto spawn = impl.spawn_service_threads(); !spawn) {
        stop_and_join();
        return spawn;
    }
    if (auto ready = impl.wait_service_startup(); !ready) {
        stop_and_join();
        return ready;
    }
    impl.publish_service_lifecycle();
    return {};
}

void ProbeService::stop_and_join() noexcept {
    if (!impl_) return;
    Impl& impl = *impl_;
    if (impl.stop != nullptr) {
        impl.stop->store(true, std::memory_order_release);
    }
    if (impl.endpoint_started) {
        static_cast<void>(pthread_join(impl.endpoint_thread, nullptr));
        impl.endpoint_started = false;
    }
    if (impl.dispatcher_started) {
        static_cast<void>(pthread_join(impl.dispatcher_thread, nullptr));
        impl.dispatcher_started = false;
    }
    for (std::size_t i = 0; i < 5U; ++i) {
        if (impl.source_started[i]) {
            static_cast<void>(pthread_join(impl.source_threads[i], nullptr));
            impl.source_started[i] = false;
        }
    }
    if (impl.platform != nullptr) {
        if (impl.pmu.state != proto::ProbeSourceState::Disabled) {
            pmu_collector_shutdown(impl.pmu, *impl.platform);
        }
        ebpf_collector_shutdown(impl.ebpf, *impl.platform);
        nvme_collector_shutdown(impl.nvme, *impl.platform);
    }
    for (std::size_t i = 0; i < impl.sessions.size(); ++i) {
        if (impl.sessions[i].active.load(std::memory_order_acquire)) {
            impl.reset_session(i);
        }
    }
    impl.close_endpoint();
    if (!impl.token.empty()) {
        std::span<char> token_span(impl.token.data(), impl.token.size());
        proto::zeroize_token(token_span);
        impl.token.clear();
    }
}

void ProbeService::set_resource_status(const proto::ProbeResourceLimitsStatus& status) noexcept {
    if (impl_ && impl_->health != nullptr) impl_->health->set_resource_status(status);
}

bool ProbeService::endpoint_ready() const noexcept {
    return impl_ && impl_->listen_fd >= 0;
}

const std::string& ProbeService::socket_path() const noexcept {
    return impl_->socket_path;
}

const std::string& ProbeService::selector_diagnostics() const noexcept {
    return impl_->selector_diagnostics;
}

ProbeLatestValues& ProbeService::latest_values() noexcept {
    return impl_->latest;
}
ProbeClientRegistry& ProbeService::clients() noexcept {
    return impl_->registry;
}

ProbeClientQueue* ProbeService::client_queue(std::size_t session_index) noexcept {
    if (session_index >= impl_->sessions.size()) return nullptr;
    return &impl_->sessions[session_index].queue;
}

void ProbeService::inject_sample_for_test(const ProbeSampleEvent& event) noexcept {
    Impl& impl = *impl_;
    impl.latest.update_sample(event);
    for (std::size_t c = 0; c < impl.sessions.size(); ++c) {
        if (impl.session_accepts_event(c, event)) {
            impl.enqueue_batch_to_session(c, event);
        }
    }
}

bool ProbeService::test_push_source_ring(std::size_t source_index,
                                         const ProbeSampleEvent& event) noexcept {
    if (!impl_ || source_index >= 5U) return false;
    return impl_->rings[source_index].try_push(event);
}

void ProbeService::dispatch_once_for_test() noexcept {
    if (!impl_) return;
    impl_->process_requests_once();
    impl_->dispatch_rings_once();
    impl_->publish_health_if_due();
}

void ProbeService::test_handle_request(std::size_t session_index,
                                       const proto::ProbeRequest& request) {
    Impl& impl = *impl_;
    if (session_index >= impl.sessions.size()) return;
    PendingRequest pending{};
    pending.request = request;
    pending.request_id = request.request_id;
    pending.session = static_cast<std::uint16_t>(session_index);
    pending.decode_error = false;
    impl.handle_request(session_index, pending);
}

int ProbeService::test_add_client(const char* client_id) noexcept {
    Impl& impl = *impl_;
    const int slot = impl.open_session_slot();
    if (slot < 0) return -1;
    auto& s = impl.sessions[static_cast<std::size_t>(slot)];
    const std::uint64_t now = impl.platform != nullptr ? impl.now_mono() : 0;
    const int reg =
        impl.registry.register_session(client_id != nullptr ? client_id : "test-client", 1, 0, 0,
                                       now, static_cast<std::uint16_t>(s.queue.capacity()));
    if (reg < 0) {
        impl.reset_session(static_cast<std::size_t>(slot));
        return -1;
    }
    s.registry_index.store(reg, std::memory_order_release);
    s.has_registry.store(true, std::memory_order_release);
    s.ready.store(true, std::memory_order_release);
    if (client_id != nullptr) {
        for (std::size_t c = 0; c < sizeof(s.client_id) - 1 && client_id[c] != '\0'; ++c) {
            s.client_id[c] = client_id[c];
        }
        s.client_id[sizeof(s.client_id) - 1] = '\0';
    }
    if (impl.health != nullptr) {
        impl.health->set_connected_clients(impl.registry.connected_total());
    }
    return slot;
}

bool ProbeService::test_pop_frame(std::size_t session_index, proto::ProbeFrameHeader& header,
                                  std::vector<std::uint8_t>& payload) noexcept {
    Impl& impl = *impl_;
    if (session_index >= impl.sessions.size()) return false;
    auto& s = impl.sessions[session_index];
    std::size_t slot_size = 0;
    const std::uint8_t* slot = s.queue.peek_slot(slot_size);
    if (slot == nullptr) return false;
    const auto decoded = proto::decode_frame_header(std::span<const std::uint8_t>(slot, 32),
                                                    impl.config->ipc.max_payload_bytes);
    if (!decoded) return false;
    header = *decoded;
    payload.assign(slot + 32, slot + slot_size);
    s.queue.commit_pop(slot_size);
    return true;
}

} // namespace nexigen::tools::probe
