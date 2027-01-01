// nexigen::tools::probe — private ProbeService::Impl state and declarations.
#pragma once

#include "nexigen/tools/probe/probe_service.hpp"

#include <algorithm>
#include <array>
#include <atomic>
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

    bool flush_pending_gap(std::size_t session_index, const ProbeSampleEvent& event) noexcept {
        auto& p = producer[session_index];
        if (!p.has_gap) return true;
        if (!enqueue_gap(session_index, p.gap_start, p.gap_end, p.gap_lost)) {
            ++p.gap_lost;
            if (event.t_mono_ns > p.gap_end) p.gap_end = event.t_mono_ns;
            return false;
        }
        p.has_gap = false;
        p.gap_start = 0;
        p.gap_end = 0;
        p.gap_lost = 0;
        return true;
    }

    void build_batch_for_event(const ProbeSampleEvent& event, std::uint64_t batch_seq) noexcept {
        batch_model = proto::ProbeBatch{};
        batch_model.schema_version = 1;
        batch_model.series_count = 1;
        batch_model.flags = 0;
        batch_model.batch_seq = batch_seq;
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
    }

    void record_batch_gap(std::size_t session_index, const ProbeSampleEvent& event) noexcept {
        auto& p = producer[session_index];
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

    void enqueue_batch_to_session(std::size_t session_index,
                                  const ProbeSampleEvent& event) noexcept {
        auto& s = sessions[session_index];
        if (!s.active.load(std::memory_order_acquire) || !s.ready.load(std::memory_order_acquire)) {
            return;
        }
        reset_producer_if_needed(session_index);
        if (!flush_pending_gap(session_index, event)) return;
        build_batch_for_event(event, producer[session_index].batch_seq++);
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
            record_batch_gap(session_index, event);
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

} // namespace nexigen::tools::probe
