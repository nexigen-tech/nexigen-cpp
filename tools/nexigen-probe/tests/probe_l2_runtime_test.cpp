// L2 runtime tests: sampling loop, register layout, ring bounds, allocation/latency.
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <thread>
#include <vector>

#include "probe_test_support.hpp"
#include "nexigen/tools/probe/probe_l2_source.hpp"
#include "nexigen/tools/probe/probe_latest_values.hpp"
#include "nexigen/tools/probe/probe_placement.hpp"
#include "nexigen/tools/probe/probe_pmu.hpp"
#include "nexigen/tools/probe/probe_sample_ring.hpp"
#include "nexigen/tools/probe/probe_queue.hpp"

namespace probe_test {
extern std::atomic<bool> g_alloc_trap;
extern std::atomic<int> g_alloc_count;
namespace {

namespace probe = nexigen::tools::probe;
namespace proto = nexigen::tools::probe::protocol;
namespace runtime = nexigen::runtime;

bool pinned_push(probe::ProbeSampleRing& ring, const probe::ProbeSampleEvent& event) noexcept {
    return ring.try_push(event);
}

struct FixedEmitter {
    probe::ProbeSampleEvent events[128]{};
    std::size_t count = 0;
};

void fixed_emit(void* context, const probe::ProbeSampleEvent& event) noexcept {
    auto* emitter = static_cast<FixedEmitter*>(context);
    if (emitter->count < 128U) emitter->events[emitter->count++] = event;
}

struct LoopTickState {
    FakeProbePlatform* platform = nullptr;
    std::atomic<bool>* stop = nullptr;
    FixedEmitter* emitter = nullptr;
    std::size_t applied_at_first_tick = 0;
    int ticks = 0;
    int stop_after = 1;
    proto::ProbeSeriesLabels labels{};
    bool utc_dropped = false;
};

nexigen::core::Status loop_tick(void* state, probe::ProbePlatform& platform, std::int64_t t_mono_ns,
                                std::uint64_t t_utc_ns, bool utc_valid, std::uint64_t& sequence,
                                probe::ProbeSampleEmitter emit, void* emit_context) noexcept {
    auto* tick = static_cast<LoopTickState*>(state);
    if (tick->ticks == 0) {
        tick->applied_at_first_tick = tick->platform->applied_specs.size();
    }
    if (!utc_valid) tick->utc_dropped = true;
    probe::ProbeSampleEvent event = probe::probe_make_sample(
        tick->labels, t_mono_ns, t_utc_ns, utc_valid, static_cast<double>(tick->ticks), 0, 0);
    event.sequence = sequence++;
    emit(emit_context, event);
    (void)emit_context;
    ++tick->ticks;
    if (tick->ticks >= tick->stop_after) tick->stop->store(true, std::memory_order_release);
    (void)platform;
    return {};
}

void test_layout_and_ring() {
    static_assert(sizeof(probe::ProbeSampleEvent) == 384);
    static_assert(offsetof(probe::ProbeSampleEvent, labels) == 32);
    static_assert(offsetof(probe::ProbeSampleEvent, flags) == 360);
    static_assert(sizeof(probe::ProbeRingSlot) == 384);
    static_assert(alignof(probe::ProbeRingSlot) == 64);
    static_assert(sizeof(probe::SampleRingControl) == 256);
    static_assert(alignof(probe::SampleRingControl) == 64);
    static_assert(sizeof(probe::ProbeQueueControl) == 256);

    // @scenario observe/probe-l2#Full buffers drop with explicit gaps
    probe::ProbeSampleRing ring;
    NX_CHECK(ring.initialize(2));
    probe::ProbeHealthRegistry health;
    probe::ProbeRingEmitterContext ctx{&ring, &health, proto::ProbeSourceKind::Pmu};
    probe::ProbeSampleEvent event{};
    event.labels.source = proto::ProbeSourceKind::Pmu;
    event.sequence = 1;
    probe::probe_emit_to_ring(&ctx, event);
    event.sequence = 2;
    probe::probe_emit_to_ring(&ctx, event);
    event.sequence = 3;
    probe::probe_emit_to_ring(&ctx, event);
    NX_CHECK(ring.depth() == 2U);
    NX_CHECK(ring.dropped() == 1U);
    const auto health_snapshot = health.snapshot();
    NX_CHECK(health_snapshot.sources[0].drops_total == 1U);
    NX_CHECK(health_snapshot.sources[0].gaps_total == 1U);
    probe::ProbeSampleEvent out{};
    NX_CHECK(ring.try_pop(out));
    NX_CHECK(out.sequence == 1U);
    NX_CHECK(ring.try_pop(out));
    NX_CHECK(out.sequence == 2U);
    NX_CHECK(!ring.try_pop(out));
    NX_CHECK(!probe::ProbeSampleRing{}.initialize(0));

    // @scenario observe/probe-l2#Bounded memory and non-blocking full buffers
    probe::ProbeSampleRing bounded;
    NX_CHECK(bounded.initialize(64));
    for (int i = 0; i < 1000; ++i) {
        probe::ProbeSampleEvent e = event;
        e.sequence = static_cast<std::uint64_t>(i);
        const bool pushed = bounded.try_push(e);
        if (pushed && (i % 2 == 0)) {
            probe::ProbeSampleEvent popped{};
            NX_CHECK(bounded.try_pop(popped));
        }
    }
    NX_CHECK(bounded.depth() <= 64U);
    NX_CHECK(bounded.dropped() > 0U);
    NX_CHECK(bounded.produced() + bounded.dropped() == 1000U);
    NX_CHECK(bounded.capacity() == 64U);
}

void test_sampling_loop() {
    // @scenario observe/probe-l2#Default sampling cadence and labels
    FakeProbePlatform platform;
    std::atomic<bool> stop{false};
    FixedEmitter emitter;
    probe::ProbeSampleRing ring;
    NX_CHECK(ring.initialize(8));
    probe::ProbeHealthRegistry health;
    LoopTickState tick{};
    tick.platform = &platform;
    tick.stop = &stop;
    tick.emitter = &emitter;
    tick.stop_after = 2;
    tick.labels.source = proto::ProbeSourceKind::Pmu;
    probe::probe_set_label(tick.labels.entity, "cpu=0");
    probe::probe_set_label(tick.labels.metric, "pmu.cycles");
    probe::probe_set_label(tick.labels.unit, "count");
    runtime::CpuSet cpus{};
    NX_CHECK(cpus.add(3).has_value());
    probe::ProbeSourceLoopContext ctx{};
    ctx.platform = &platform;
    ctx.placement.default_placement.cpus = cpus;
    ctx.role = probe::ProbeThreadRole::SourcePmu;
    ctx.source = proto::ProbeSourceKind::Pmu;
    ctx.thread_name = "probe-pmu";
    ctx.sampling_interval_ms = 1000;
    ctx.stop = &stop;
    ctx.ring = &ring;
    ctx.health = &health;
    std::uint64_t sequence = 1;
    (void)sequence;
    const auto status = probe::run_probe_source_loop(ctx, &tick, &loop_tick);
    NX_CHECK(status.has_value());
    probe::ProbeSampleEvent ring_event{};
    while (ring.try_pop(ring_event)) {
        if (emitter.count < 128U) emitter.events[emitter.count++] = ring_event;
    }
    NX_CHECK(tick.ticks == 2);
    NX_CHECK(tick.applied_at_first_tick == 1U);
    NX_CHECK(platform.applied_specs.size() == 1U);
    if (!platform.applied_specs.empty()) {
        NX_CHECK(platform.applied_specs[0].name() == "probe-pmu");
        NX_CHECK(platform.applied_specs[0].cpus() == cpus);
        NX_CHECK(platform.applied_specs[0].policy() == runtime::SchedulingPolicy::Other);
        NX_CHECK(platform.applied_specs[0].priority() == 0);
    }
    NX_CHECK(emitter.count == 2U);
    if (emitter.count == 2U) {
        NX_CHECK(emitter.events[0].labels.source == proto::ProbeSourceKind::Pmu);
        NX_CHECK(std::string(emitter.events[0].labels.metric) == "pmu.cycles");
        NX_CHECK(std::string(emitter.events[0].labels.unit) == "count");
        NX_CHECK(emitter.events[1].t_mono_ns - emitter.events[0].t_mono_ns >= 1000000000LL);
        NX_CHECK((emitter.events[0].flags & probe::probe_sample_flag_utc_valid) != 0);
    }
    NX_CHECK(health.snapshot().sources[0].samples_total == 2U);
    NX_CHECK((health.snapshot().placement.applied_roles_mask &
              probe::probe_role_bit(probe::ProbeThreadRole::SourcePmu)) != 0U);

    // @scenario observe/probe-l2#Missing UTC never fabricates wall time
    FakeProbePlatform no_utc_platform;
    no_utc_platform.utc_ok = false;
    std::atomic<bool> stop2{false};
    FixedEmitter emitter2;
    LoopTickState tick2{};
    tick2.platform = &no_utc_platform;
    tick2.stop = &stop2;
    tick2.emitter = &emitter2;
    tick2.stop_after = 1;
    tick2.labels = tick.labels;
    probe::ProbeSourceLoopContext ctx2{};
    ctx2.platform = &no_utc_platform;
    ctx2.role = probe::ProbeThreadRole::SourcePmu;
    ctx2.source = proto::ProbeSourceKind::Pmu;
    ctx2.thread_name = "probe-pmu";
    ctx2.sampling_interval_ms = 1000;
    ctx2.stop = &stop2;
    ctx2.ring = &ring;
    ctx2.health = &health;
    NX_CHECK(probe::run_probe_source_loop(ctx2, &tick2, &loop_tick).has_value());
    while (ring.try_pop(ring_event)) {
        if (emitter2.count < 128U) emitter2.events[emitter2.count++] = ring_event;
    }
    NX_CHECK(tick2.utc_dropped);
    NX_CHECK(emitter2.count == 1U);
    if (emitter2.count == 1U) {
        NX_CHECK((emitter2.events[0].flags & probe::probe_sample_flag_utc_valid) == 0);
        NX_CHECK(emitter2.events[0].t_utc_ns == 0U);
        NX_CHECK(emitter2.events[0].t_mono_ns > 0);
    }

    // @scenario observe/probe-l2#Configured placement keeps probe off RT cores
    probe::ProbePlacementConfig placement{};
    runtime::CpuSet non_rt{};
    NX_CHECK(non_rt.add(4).has_value());
    NX_CHECK(non_rt.add(5).has_value());
    placement.default_placement.cpus = non_rt;
    placement.sources.pmu.cpus = non_rt;
    placement.dispatcher.cpus = non_rt;
    placement.endpoint.cpus = non_rt;
    FakeProbePlatform placement_platform;
    proto::ProbePlacementStatus placement_status{};
    NX_CHECK(probe::apply_role_placement(placement_platform, placement,
                                         probe::ProbeThreadRole::SourcePmu, "pmu", placement_status)
                 .has_value());
    NX_CHECK(probe::apply_role_placement(placement_platform, placement,
                                         probe::ProbeThreadRole::Dispatcher, "disp",
                                         placement_status)
                 .has_value());
    NX_CHECK(probe::apply_role_placement(placement_platform, placement,
                                         probe::ProbeThreadRole::Endpoint, "ep", placement_status)
                 .has_value());
    for (const auto& spec : placement_platform.applied_specs) {
        NX_CHECK(spec.cpus() == non_rt);
        NX_CHECK(spec.policy() == runtime::SchedulingPolicy::Other);
        NX_CHECK(spec.priority() == 0);
        NX_CHECK(!spec.cpus().contains(0));
    }
    NX_CHECK((placement_status.applied_roles_mask & 0x16U) == 0x16U);
}

probe::ProbePmuCollector make_pmu_collector(FakeProbePlatform& platform,
                                            std::size_t scopes_expected) {
    platform.add_file("/sys/devices/system/cpu/online", "0\n");
    probe::ProbeConfig config{};
    config.sources[0].enabled = true;
    probe::ProbeResolvedSelectors selectors{};
    platform.perf_opens.clear();
    probe::ProbePmuCollector collector{};
    NX_CHECK(probe::pmu_collector_initialize(collector, platform, config, selectors).has_value());
    NX_CHECK(collector.scope_count == scopes_expected);
    std::vector<std::uint64_t> values(8, 100);
    for (const auto& call : platform.perf_opens) {
        (void)call;
    }
    // Leader fds are allocated sequentially; assign reads to leader fds.
    for (const auto& call : platform.perf_opens) {
        if (call.group_fd == -1 && call.fd >= 0) {
            platform.fd_reads[call.fd].push_back(make_perf_group_read(values, 1000, 500));
        }
    }
    return collector;
}

void test_allocation_and_latency() {
    FakeProbePlatform platform;
    probe::ProbePmuCollector collector = make_pmu_collector(platform, 1);
    FixedEmitter emitter;
    std::uint64_t sequence = 1;
    probe::ProbeSampleRing ring;
    NX_CHECK(ring.initialize(128));
    probe::ProbeLatestValues latest;
    NX_CHECK(latest.initialize(64));

    // @scenario observe/probe-l2#Allocation trap on steady-state collection path
    g_alloc_trap.store(true, std::memory_order_seq_cst);
    g_alloc_count.store(0, std::memory_order_seq_cst);
    const auto tick_status = probe::pmu_collector_sample(collector, platform, 1000, 2000, true,
                                                         sequence, &fixed_emit, &emitter);
    bool pushed = true;
    for (std::size_t i = 0; i < emitter.count; ++i) {
        pushed = pinned_push(ring, emitter.events[i]) && pushed;
        latest.update_sample(emitter.events[i]);
    }
    std::uint64_t previous = 0;
    bool has_previous = false;
    std::uint64_t delta = 0;
    NX_CHECK(probe::probe_update_counter(previous, has_previous, 10, delta) ==
             probe::ProbeCounterDeltaKind::First);
    NX_CHECK(probe::probe_update_counter(previous, has_previous, 15, delta) ==
             probe::ProbeCounterDeltaKind::Value);
    NX_CHECK(delta == 5U);
    NX_CHECK(probe::probe_update_counter(previous, has_previous, 3, delta) ==
             probe::ProbeCounterDeltaKind::Reset);
    NX_CHECK(delta == 3U);
    g_alloc_trap.store(false, std::memory_order_seq_cst);
    const int allocations = g_alloc_count.load(std::memory_order_seq_cst);
    std::fprintf(stderr, "allocation trap recorded %d allocation(s) in %zu event(s)\n", allocations,
                 emitter.count);
    NX_CHECK(tick_status.has_value());
    NX_CHECK(pushed);
    NX_CHECK(emitter.count == 8U);
    NX_CHECK(allocations == 0);
    NX_CHECK(latest.entry_count() == 8U);

    // @scenario observe/probe-l2#Tick budget and sanitizer-safe concurrency
    constexpr int iterations = 2000;
    std::vector<long long> latencies;
    latencies.reserve(static_cast<std::size_t>(iterations));
    probe::ProbeSampleEvent event{};
    event.labels.source = proto::ProbeSourceKind::Pmu;
    probe::ProbeSampleRing latency_ring;
    NX_CHECK(latency_ring.initialize(1024));
    for (int i = 0; i < iterations; ++i) {
        event.sequence = static_cast<std::uint64_t>(i);
        const auto start = std::chrono::steady_clock::now();
        const bool ok = latency_ring.try_push(event);
        const auto end = std::chrono::steady_clock::now();
        const long long ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
        latencies.push_back(ns);
        NX_CHECK(ok);
        probe::ProbeSampleEvent popped{};
        NX_CHECK(latency_ring.try_pop(popped));
    }
    std::sort(latencies.begin(), latencies.end());
    const long long p99 = latencies[(latencies.size() * 99U) / 100U];
#ifdef NEXIGEN_PROBE_LATENCY_GATE
    NX_CHECK(p99 <= 1000);
#elif defined(NDEBUG)
    NX_CHECK(p99 <= 1000000);
#else
    NX_CHECK(p99 <= 50000);
#endif
    // Sanitizer-safe SPSC: a producer and consumer thread pass events without races.
    probe::ProbeSampleRing concurrent;
    NX_CHECK(concurrent.initialize(64));
    std::atomic<bool> producer_done{false};
    std::atomic<int> received{0};
    std::thread producer([&] {
        for (std::uint64_t i = 0; i < 500; ++i) {
            probe::ProbeSampleEvent e{};
            e.sequence = i;
            while (!concurrent.try_push(e)) {
                probe::ProbeSampleEvent drop{};
                (void)concurrent.try_pop(drop);
            }
        }
        producer_done.store(true, std::memory_order_release);
    });
    std::thread consumer([&] {
        while (!producer_done.load(std::memory_order_acquire) || concurrent.depth() > 0U) {
            probe::ProbeSampleEvent e{};
            if (concurrent.try_pop(e)) ++received;
        }
    });
    producer.join();
    while (concurrent.depth() > 0U) {
        probe::ProbeSampleEvent e{};
        if (concurrent.try_pop(e)) ++received;
    }
    consumer.join();
    NX_CHECK(received.load() > 0);
}

} // namespace

void run_l2_runtime_tests() {
    test_layout_and_ring();
    test_sampling_loop();
    test_allocation_and_latency();
}

} // namespace probe_test
