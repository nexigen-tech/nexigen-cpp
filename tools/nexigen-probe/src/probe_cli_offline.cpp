// nexigen::tools::probe — nexigen-probe CLI.
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <pthread.h>
#include <string>
#include <time.h>
#include <unistd.h>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/tools/probe/probe_capabilities.hpp>
#include <nexigen/tools/probe/probe_client.hpp>
#include <nexigen/tools/probe/probe_config_parse.hpp>
#include <nexigen/tools/probe/probe_ebpf.hpp>
#include <nexigen/tools/probe/probe_gpu.hpp>
#include <nexigen/tools/probe/probe_health.hpp>
#include <nexigen/tools/probe/probe_identity.hpp>
#include <nexigen/tools/probe/probe_lifecycle.hpp>
#include <nexigen/tools/probe/probe_nvme.hpp>
#include <nexigen/tools/probe/probe_offline.hpp>
#include <nexigen/tools/probe/probe_placement.hpp>
#include <nexigen/tools/probe/probe_queue.hpp>
#include <nexigen/tools/probe/probe_platform.hpp>
#include <nexigen/tools/probe/probe_pmu.hpp>
#include <nexigen/tools/probe/probe_resctrl.hpp>
#include <nexigen/tools/probe/probe_resources.hpp>
#include <nexigen/tools/probe/probe_service.hpp>
#include <nexigen/tools/probe/protocol/probe_codec.hpp>

#include "probe_cli_offline.hpp"
#include "probe_cli_options.hpp"

namespace nexigen::tools::probe {

namespace {

namespace proto = protocol;

struct OfflineCollectors {
    ProbePmuCollector pmu{};
    ProbeResctrlCollector resctrl{};
    ProbeEbpfCollector ebpf{};
    ProbeNvmeCollector nvme{};
    ProbeGpuCollector gpu{};
};

struct OfflineRuntime;

struct OfflineSourceState {
    OfflineRuntime* runtime = nullptr;
    OfflineCollectors* collectors = nullptr;
    int index = 0;
};

nexigen::core::Status offline_source_tick(void* state, ProbePlatform& platform,
                                          std::int64_t t_mono_ns, std::uint64_t t_utc_ns,
                                          bool utc_valid, std::uint64_t& sequence,
                                          ProbeSampleEmitter emit, void* emit_context) noexcept {
    auto* source = static_cast<OfflineSourceState*>(state);
    auto& collectors = *source->collectors;
    switch (source->index) {
        case 0:
            return pmu_collector_sample(collectors.pmu, platform, t_mono_ns, t_utc_ns, utc_valid,
                                        sequence, emit, emit_context);
        case 1:
            return resctrl_collector_sample(collectors.resctrl, platform, t_mono_ns, t_utc_ns,
                                            utc_valid, sequence, emit, emit_context);
        case 2:
            return ebpf_collector_sample(collectors.ebpf, platform, t_mono_ns, t_utc_ns, utc_valid,
                                         sequence, emit, emit_context);
        case 3:
            return nvme_collector_sample(collectors.nvme, platform, t_mono_ns, t_utc_ns, utc_valid,
                                         sequence, emit, emit_context);
        case 4:
            return gpu_collector_sample(collectors.gpu, platform, t_mono_ns, t_utc_ns, utc_valid,
                                        sequence, emit, emit_context);
        default: return {};
    }
}

struct OfflineEmitter {
    ProbeClientQueue* queue = nullptr;
    std::uint8_t* batch_buffer = nullptr;
    bool failed = false;
    bool overflowed = false;
};

bool offline_queue_record(OfflineEmitter& emitter, std::uint16_t record_type, std::uint16_t flags,
                          std::span<const std::uint8_t> payload) noexcept {
    if (emitter.failed || emitter.queue == nullptr) return false;
    proto::ProbeFrameHeader header{};
    header.magic = proto::probe_frame_magic;
    header.kind = record_type;
    header.flags = flags;
    header.schema_version = proto::probe_schema_version;
    header.payload_size = static_cast<std::uint32_t>(payload.size());
    if (!emitter.queue->try_enqueue(header, payload)) {
        emitter.overflowed = true;
        return false;
    }
    return true;
}

void offline_emit(void* context, const ProbeSampleEvent& event) noexcept {
    auto* emitter = static_cast<OfflineEmitter*>(context);
    if (emitter == nullptr || emitter->failed || emitter->overflowed || emitter->queue == nullptr) {
        return;
    }
    if ((event.flags & probe_sample_flag_gap) != 0) {
        proto::ProbeGapMarker gap{};
        gap.start_mono_ns = event.t_mono_ns;
        gap.end_mono_ns = event.t_mono_ns;
        gap.lost_count = 1;
        gap.reason = (event.flags & probe_sample_flag_counter_reset) != 0
                         ? proto::ProbeGapReason::CounterReset
                         : proto::ProbeGapReason::SourceUnavailable;
        std::array<std::uint8_t, proto::probe_gap_marker_encoded_size> payload{};
        if (!proto::encode_probe_gap_marker(payload, gap)) {
            emitter->failed = true;
            return;
        }
        static_cast<void>(offline_queue_record(*emitter, probe_offline_record_gap, 0, payload));
        return;
    }
    proto::ProbeBatch batch{};
    batch.schema_version = 1;
    batch.series_count = 1;
    auto& envelope = batch.series[0];
    envelope.schema_version = 1;
    envelope.point_count = 1;
    envelope.labels = event.labels;
    envelope.t_mono_ns[0] = event.t_mono_ns;
    envelope.t_utc_ns[0] = event.t_utc_ns;
    envelope.values[0] = event.value;
    if ((event.flags & probe_sample_flag_utc_valid) != 0) envelope.utc_valid_bits = 1U;
    if (!proto::encode_probe_batch(
            std::span<std::uint8_t>(emitter->batch_buffer, proto::probe_batch_encoded_size),
            batch)) {
        emitter->failed = true;
        return;
    }
    static_cast<void>(offline_queue_record(
        *emitter, probe_offline_record_batch, 0,
        std::span<const std::uint8_t>(emitter->batch_buffer, proto::probe_batch_encoded_size)));
}

void merge_offline_placement(proto::ProbePlacementStatus& destination,
                             const proto::ProbePlacementStatus& source) noexcept {
    destination.applied_roles_mask |= source.applied_roles_mask;
    destination.failed_roles_mask |= source.failed_roles_mask;
}

struct OfflineRuntime {
    ProbeConfig config{};
    std::string target{};
    OfflineCollectors collectors{};
    proto::ProbePlacementStatus placement{};
    proto::ProbeResourceLimitsStatus resource_status{};
    ProbeOfflineWriter writer{};
    ProbeClientQueue queue{};
    std::uint16_t enabled_mask = 0;
    ProbePlatform* platform = nullptr;
    ProbeHealthRegistry* health = nullptr;
    std::atomic<bool> stop{false};
    std::atomic<bool> producer_done{false};
    std::atomic<bool> abort_requested{false};
    std::atomic<bool> writer_failed{false};
    std::atomic<int> writer_startup{0};
    proto::ProbePlacementStatus writer_placement{};
    std::string writer_error{};
    std::array<ProbeSampleRing, 5> rings{};
    std::array<ProbeSourceLoopContext, 5> source_loops{};
    std::array<OfflineSourceState, 5> source_states{};
    std::array<pthread_t, 5> source_threads{};
    std::array<bool, 5> source_started{};
    std::array<std::atomic<std::uint8_t>, 5> source_startup{};
    pthread_t writer_thread{};
    bool writer_started = false;
};

void* offline_source_thread_entry(void* arg) {
    auto* source = static_cast<OfflineSourceState*>(arg);
    auto& runtime = *source->runtime;
    auto& loop = runtime.source_loops[static_cast<std::size_t>(source->index)];
    const auto status = run_probe_source_loop(loop, source, &offline_source_tick);
    if (!status && loop.startup_result != nullptr) {
        loop.startup_result->store(2U, std::memory_order_release);
    }
    return nullptr;
}

void* offline_writer_thread_entry(void* arg) {
    auto& runtime = *static_cast<OfflineRuntime*>(arg);
    if (runtime.platform == nullptr || runtime.health == nullptr) {
        runtime.writer_startup.store(3, std::memory_order_release);
        runtime.writer_error = "offline writer: missing runtime";
        return nullptr;
    }
    const auto applied = apply_role_placement(*runtime.platform, runtime.config.placement,
                                              ProbeThreadRole::OfflineWriter, "probe-offline",
                                              runtime.writer_placement);
    const bool role_ok =
        applied.has_value() && (runtime.writer_placement.failed_roles_mask &
                                probe_role_bit(ProbeThreadRole::OfflineWriter)) == 0;
    runtime.health->mark_placement_role(probe_role_bit(ProbeThreadRole::OfflineWriter), role_ok);
    if (!applied) {
        runtime.writer_startup.store(2, std::memory_order_release);
        return nullptr;
    }
    const auto opened = runtime.writer.open(runtime.target, runtime.config.offline.max_bytes,
                                            runtime.config.offline.max_samples,
                                            runtime.config.ipc.max_payload_bytes);
    if (!opened) {
        runtime.writer_error = opened.error();
        runtime.writer_startup.store(3, std::memory_order_release);
        return nullptr;
    }
    runtime.writer_startup.store(1, std::memory_order_release);
    while (!runtime.abort_requested.load(std::memory_order_acquire) &&
           (!runtime.producer_done.load(std::memory_order_acquire) || runtime.queue.depth() > 0U)) {
        std::size_t slot_size = 0;
        const auto* slot = runtime.queue.peek_slot(slot_size);
        if (slot == nullptr) {
            ::usleep(100);
            continue;
        }
        const auto decoded_header = proto::decode_frame_header(
            std::span<const std::uint8_t>(slot, 32), runtime.config.ipc.max_payload_bytes);
        if (!decoded_header) {
            runtime.writer_failed.store(true, std::memory_order_release);
            break;
        }
        const auto header = *decoded_header;
        const auto payload = std::span<const std::uint8_t>(slot + 32, slot_size - 32U);
        const auto written = runtime.writer.write_record(header.kind, header.flags, payload);
        runtime.queue.commit_pop(slot_size);
        if (!written) {
            runtime.writer_failed.store(true, std::memory_order_release);
            break;
        }
    }
    return nullptr;
}

bool initialize_offline_rings(OfflineRuntime& runtime) {
    for (std::size_t i = 0; i < 5U; ++i) {
        if ((runtime.enabled_mask & (1U << i)) == 0U) continue;
        if (!runtime.rings[i].initialize(runtime.config.sources[i].ring_slots)) return false;
    }
    return true;
}

bool prepare_offline_capture(const CliOptions& options, ProbePlatform& platform,
                             ProbeHealthRegistry& health, OfflineRuntime& runtime,
                             std::string& error) {
    const auto loaded = load_config(options, true);
    if (!loaded) {
        error = loaded.error();
        return false;
    }
    runtime.config = *loaded;
    runtime.platform = &platform;
    runtime.health = &health;
    runtime.target =
        options.offline_path.empty() ? runtime.config.offline.capture_path : options.offline_path;
    if (runtime.target.empty()) {
        error = "missing path";
        return false;
    }
    if (const auto valid = validate_probe_config(runtime.config, false); !valid) {
        error = valid.error();
        return false;
    }
    proto::ProbePlacementStatus main_placement{};
    if (!apply_role_placement(platform, runtime.config.placement, ProbeThreadRole::Main,
                              "probe-main", main_placement)) {
        error = "placement.main: required placement failed";
        return false;
    }
    runtime.placement = main_placement;
    const ProbeResourcePlan plan = compute_probe_resource_plan(runtime.config);
    const auto resources =
        verify_and_apply_resource_limits(platform, runtime.config, plan, runtime.resource_status);
    if (!resources) {
        error = resources.error();
        return false;
    }
    health.set_resource_status(runtime.resource_status);
    runtime.enabled_mask = probe_enabled_source_mask(runtime.config);
    std::string unresolved;
    const auto selectors = resolve_probe_selectors(platform, runtime.config, unresolved);
    if (!selectors) {
        error = "selectors";
        return false;
    }
    auto& collectors = runtime.collectors;
    static_cast<void>(
        pmu_collector_initialize(collectors.pmu, platform, runtime.config, *selectors));
    static_cast<void>(resctrl_collector_initialize(collectors.resctrl, platform, runtime.config));
    static_cast<void>(
        ebpf_collector_initialize(collectors.ebpf, platform, runtime.config, *selectors));
    static_cast<void>(
        nvme_collector_initialize(collectors.nvme, platform, runtime.config, *selectors));
    static_cast<void>(
        gpu_collector_initialize(collectors.gpu, platform, runtime.config, *selectors));
    if (!initialize_offline_rings(runtime)) {
        error = "offline ring allocation failed";
        return false;
    }
    if (!runtime.queue.initialize(16U, runtime.config.ipc.max_payload_bytes)) {
        error = "offline queue allocation failed";
        return false;
    }
    const bool retain_admin = config_retains_capability_after_init(runtime.config);
    if (!drop_capabilities_after_init(platform, runtime.config, retain_admin)) {
        error = "capability_drop";
        return false;
    }
    health.set_privileges_dropped(true);
    health.set_placement_status(runtime.placement);
    return true;
}

bool start_offline_sources(OfflineRuntime& runtime, ProbePlatform& platform,
                           ProbeHealthRegistry& health) {
    for (std::size_t i = 0; i < 5U; ++i) {
        if ((runtime.enabled_mask & (1U << i)) == 0U) continue;
        auto& loop = runtime.source_loops[i];
        loop.platform = &platform;
        loop.placement = runtime.config.placement;
        loop.source_config = runtime.config.sources[i];
        loop.role = static_cast<ProbeThreadRole>(
            static_cast<std::uint8_t>(ProbeThreadRole::SourcePmu) + static_cast<std::uint8_t>(i));
        loop.source = static_cast<proto::ProbeSourceKind>(i);
        loop.thread_name = probe_role_name(loop.role);
        loop.sampling_interval_ms = runtime.config.sampling_interval_ms;
        loop.stop = &runtime.stop;
        loop.ring = &runtime.rings[i];
        loop.health = &health;
        loop.placement_status = {};
        loop.startup_result = &runtime.source_startup[i];
        runtime.source_startup[i].store(0U, std::memory_order_relaxed);
        runtime.source_states[i] =
            OfflineSourceState{&runtime, &runtime.collectors, static_cast<int>(i)};
        if (pthread_create(&runtime.source_threads[i], nullptr, &offline_source_thread_entry,
                           &runtime.source_states[i]) != 0) {
            return false;
        }
        runtime.source_started[i] = true;
    }
    return true;
}

void join_offline_sources(OfflineRuntime& runtime) noexcept {
    runtime.stop.store(true, std::memory_order_release);
    for (std::size_t i = 0; i < 5U; ++i) {
        if (!runtime.source_started[i]) continue;
        static_cast<void>(pthread_join(runtime.source_threads[i], nullptr));
        runtime.source_started[i] = false;
        merge_offline_placement(runtime.placement, runtime.source_loops[i].placement_status);
    }
}

void join_offline_writer(OfflineRuntime& runtime) noexcept {
    if (!runtime.writer_started) return;
    static_cast<void>(pthread_join(runtime.writer_thread, nullptr));
    runtime.writer_started = false;
    merge_offline_placement(runtime.placement, runtime.writer_placement);
}

bool any_offline_source_failed(const OfflineRuntime& runtime) noexcept {
    for (std::size_t i = 0; i < 5U; ++i) {
        if ((runtime.enabled_mask & (1U << i)) == 0U) continue;
        if (runtime.source_startup[i].load(std::memory_order_acquire) != 1U) return true;
    }
    return false;
}

void wait_offline_startup(const OfflineRuntime& runtime, const ProbeSignalGuard& signals) noexcept {
    for (std::size_t i = 0; i < 5U; ++i) {
        if ((runtime.enabled_mask & (1U << i)) == 0U) continue;
        while (runtime.source_startup[i].load(std::memory_order_acquire) == 0U &&
               !signals.stop_requested()) {
            ::usleep(1000);
        }
    }
}

void shutdown_offline_collectors(OfflineRuntime& runtime) noexcept {
    if (runtime.platform == nullptr) return;
    if (runtime.collectors.pmu.state != protocol::ProbeSourceState::Disabled) {
        pmu_collector_shutdown(runtime.collectors.pmu, *runtime.platform);
    }
    ebpf_collector_shutdown(runtime.collectors.ebpf, *runtime.platform);
    nvme_collector_shutdown(runtime.collectors.nvme, *runtime.platform);
}

void emit_offline_ring_drop_gap(OfflineRuntime& runtime, OfflineEmitter& emitter,
                                std::size_t source, std::uint64_t lost,
                                std::int64_t start_time) noexcept {
    const std::int64_t end = runtime.rings[source].last_drop_mono_ns();
    const std::int64_t start = (start_time > 0 && end >= start_time) ? start_time : end;
    proto::ProbeGapMarker gap{};
    gap.start_mono_ns = start;
    gap.end_mono_ns = end;
    gap.lost_count = lost;
    gap.reason = proto::ProbeGapReason::BufferOverflow;
    std::array<std::uint8_t, proto::probe_gap_marker_encoded_size> payload{};
    if (!proto::encode_probe_gap_marker(payload, gap)) {
        emitter.failed = true;
        return;
    }
    static_cast<void>(offline_queue_record(emitter, probe_offline_record_gap, 0, payload));
}

void drain_offline_rings(OfflineRuntime& runtime, OfflineEmitter& emitter,
                         std::array<std::uint64_t, 5>& last_dropped,
                         std::array<std::int64_t, 5>& last_time) noexcept {
    for (std::size_t source = 0; source < 5U; ++source) {
        if ((runtime.enabled_mask & (1U << source)) == 0U) continue;
        ProbeSampleEvent event{};
        while (!emitter.failed && !emitter.overflowed && runtime.rings[source].try_pop(event)) {
            last_time[source] = event.t_mono_ns;
            offline_emit(&emitter, event);
        }
        const std::uint64_t dropped = runtime.rings[source].dropped();
        if (dropped > last_dropped[source]) {
            const std::uint64_t lost = dropped - last_dropped[source];
            last_dropped[source] = dropped;
            emit_offline_ring_drop_gap(runtime, emitter, source, lost, last_time[source]);
        }
    }
}

bool enqueue_offline_health(OfflineRuntime& runtime, OfflineEmitter& emitter) {
    proto::ProbeHealthStatus snapshot{};
    if (runtime.health != nullptr) snapshot = runtime.health->snapshot();
    snapshot.lifecycle = proto::ProbeLifecycleState::Stopping;
    snapshot.placement = runtime.placement;
    snapshot.resources = runtime.resource_status;
    std::array<std::uint8_t, proto::probe_health_status_encoded_size> payload{};
    if (!proto::encode_probe_health_status(payload, snapshot)) return false;
    proto::ProbeFrameHeader header{};
    header.magic = proto::probe_frame_magic;
    header.kind = probe_offline_record_health;
    header.flags = 0;
    header.schema_version = proto::probe_schema_version;
    header.payload_size = static_cast<std::uint32_t>(payload.size());
    for (int attempt = 0; attempt < 10000; ++attempt) {
        if (runtime.queue.try_enqueue(header, payload)) return true;
        if (runtime.writer_failed.load(std::memory_order_acquire)) return false;
        ::usleep(100);
    }
    emitter.overflowed = true;
    return false;
}

bool offline_capture_should_continue(OfflineRuntime& runtime, OfflineEmitter& emitter,
                                     const ProbeSignalGuard& signals) {
    return !signals.stop_requested() && !runtime.writer_failed.load(std::memory_order_acquire) &&
           !runtime.writer.limit_reached() && !emitter.failed && !emitter.overflowed;
}

void capture_offline_loop(OfflineRuntime& runtime, ProbePlatform& platform,
                          const ProbeSignalGuard& signals, OfflineEmitter& emitter,
                          bool& limit_stop) {
    std::array<std::uint64_t, 5> last_dropped{};
    std::array<std::int64_t, 5> last_time{};
    if (runtime.enabled_mask == 0U) return;
    const std::int64_t interval_ns =
        static_cast<std::int64_t>(runtime.config.sampling_interval_ms) * 1000000LL;
    std::int64_t deadline = platform.monotonic_raw_ns() + interval_ns;
    std::uint32_t ticks = 0;
    while (offline_capture_should_continue(runtime, emitter, signals)) {
        const std::int64_t now = platform.monotonic_raw_ns();
        drain_offline_rings(runtime, emitter, last_dropped, last_time);
        if (runtime.writer.limit_reached() || emitter.overflowed || emitter.failed) {
            limit_stop = !emitter.failed;
            break;
        }
        if (now >= deadline) {
            ++ticks;
            deadline = now + interval_ns;
            if (runtime.config.offline.max_samples != 0U &&
                ticks >= runtime.config.offline.max_samples) {
                limit_stop = true;
                break;
            }
        }
        platform.sleep_until(now + 1000000LL, probe_signal_stop_flag());
    }
    if (runtime.writer.limit_reached() || emitter.overflowed) limit_stop = !emitter.failed;
}

int fail_offline_capture(OfflineRuntime& runtime, ProbeHealthRegistry& health, bool abort_writer,
                         const char* message) noexcept {
    if (abort_writer) runtime.abort_requested.store(true, std::memory_order_release);
    join_offline_sources(runtime);
    if (runtime.writer_started) join_offline_writer(runtime);
    if (abort_writer) runtime.writer.abort();
    shutdown_offline_collectors(runtime);
    health.set_lifecycle(proto::ProbeLifecycleState::Failed);
    std::fprintf(stderr, "event=offline_capture status=failed error=%s\n", message);
    return 1;
}

bool start_offline_pipeline(OfflineRuntime& runtime, ProbePlatform& platform,
                            ProbeHealthRegistry& health, const ProbeSignalGuard& signals,
                            std::string& error) {
    if (!start_offline_sources(runtime, platform, health)) {
        error = "source_thread_failed";
        return false;
    }
    wait_offline_startup(runtime, signals);
    if (any_offline_source_failed(runtime)) {
        error = "placement.source";
        return false;
    }
    if (pthread_create(&runtime.writer_thread, nullptr, &offline_writer_thread_entry, &runtime) !=
        0) {
        error = "writer_thread_failed";
        return false;
    }
    runtime.writer_started = true;
    while (runtime.writer_startup.load(std::memory_order_acquire) == 0 &&
           !signals.stop_requested()) {
        ::usleep(1000);
    }
    const int writer_startup = runtime.writer_startup.load(std::memory_order_acquire);
    if (writer_startup != 1) {
        error = writer_startup == 3 ? runtime.writer_error : "placement.offline_writer";
        return false;
    }
    merge_offline_placement(runtime.placement, runtime.writer_placement);
    health.set_placement_status(runtime.placement);
    return true;
}

} // namespace

int run_offline_capture(const CliOptions& options) {
    LinuxProbePlatform platform;
    ProbeHealthRegistry health;
    health.set_lifecycle(proto::ProbeLifecycleState::Starting);
    OfflineRuntime runtime{};
    ProbeSignalGuard signals;
    std::string error;
    if (!prepare_offline_capture(options, platform, health, runtime, error)) {
        health.set_lifecycle(proto::ProbeLifecycleState::Failed);
        std::fprintf(stderr, "event=offline_capture status=failed error=%s\n", error.c_str());
        return 1;
    }
    if (!start_offline_pipeline(runtime, platform, health, signals, error)) {
        return fail_offline_capture(runtime, health, true, error.c_str());
    }
    std::vector<std::uint8_t> batch_buffer(proto::probe_batch_encoded_size);
    OfflineEmitter emitter{&runtime.queue, batch_buffer.data(), false, false};
    bool limit_stop = false;
    capture_offline_loop(runtime, platform, signals, emitter, limit_stop);
    join_offline_sources(runtime);
    if (emitter.failed) {
        return fail_offline_capture(runtime, health, true, "offline_write_failed");
    }
    if (!enqueue_offline_health(runtime, emitter) && emitter.failed) {
        return fail_offline_capture(runtime, health, true, "offline_write_failed");
    }
    runtime.producer_done.store(true, std::memory_order_release);
    join_offline_writer(runtime);
    health.set_placement_status(runtime.placement);
    if (runtime.writer_failed.load(std::memory_order_acquire)) {
        return fail_offline_capture(runtime, health, true, "offline_write_failed");
    }
    shutdown_offline_collectors(runtime);
    const bool stopped_by_signal = signals.stop_requested();
    const bool truncated =
        (limit_stop || emitter.overflowed || runtime.queue.dropped() > 0U) && !stopped_by_signal;
    const auto finalized = runtime.writer.finalize(truncated);
    if (!finalized) {
        health.set_lifecycle(proto::ProbeLifecycleState::Failed);
        std::fprintf(stderr, "event=offline_capture status=failed error=%s\n",
                     finalized.error().c_str());
        return 1;
    }
    health.set_lifecycle(proto::ProbeLifecycleState::Stopped);
    const auto summary =
        inspect_probe_snapshot(runtime.target, runtime.config.ipc.max_payload_bytes);
    if (summary) print_json(nlohmann::json::parse(summary->to_string()));
    return 0;
}

} // namespace nexigen::tools::probe
