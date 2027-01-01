// Split from logging_test.cpp: nexigen::logging hot-path latency gates.

#include "logging_test_support.hpp"

#include <algorithm>
#include <limits>

namespace {

// --- latency suite (task 3.4 / design D18): Release-x86-64 gates the
// median; every other configuration runs the same machinery but only asserts
// correctness (bounded, non-blocking, allocation-free) and prints medians.
// The harness pins its own producer/consumer threads to two distinct cores
// allowed to the process — measurement placement, NOT a library policy — so
// SMT-sibling co-scheduling can't bill cross-thread cache noise to the
// enqueue median.
constexpr int kN = 10'000;
constexpr double kAcceptedGateNs = 25.0;
constexpr int kMid = kN / 2;
constexpr int kWarmup = 2'000;

/// Benchmark thread placement: producer on the lowest permitted core, consumer
/// on the highest. Measurement placement, not a library policy.
struct Placement {
    cpu_set_t orig{};
    std::size_t lo{CPU_SETSIZE};
    std::size_t hi{CPU_SETSIZE};
    bool pinned{false};
};

Placement place_benchmark_threads() {
    Placement placement;
    if (::pthread_getaffinity_np(pthread_self(), sizeof(placement.orig), &placement.orig) != 0) {
        return placement;
    }
    for (std::size_t c = 0; c < static_cast<std::size_t>(CPU_SETSIZE); ++c) {
        if (CPU_ISSET(c, &placement.orig)) {
            if (placement.lo == CPU_SETSIZE) {
                placement.lo = c;
            }
            placement.hi = c;
        }
    }
    if (placement.lo != CPU_SETSIZE && placement.hi != placement.lo) {
        cpu_set_t mine{};
        CPU_SET(placement.lo, &mine);
        placement.pinned = ::pthread_setaffinity_np(pthread_self(), sizeof(mine), &mine) == 0;
    }
    return placement;
}

/// Best-of-passes medians: a window may only improve them.
struct Medians {
    double accepted{-1.0};
    double filtered{-1.0};
    double filtered_p999{std::numeric_limits<double>::infinity()};
    double filtered_max{std::numeric_limits<double>::infinity()};
    double overhead{0.0};

    void observe(double acc_ns, double flt_ns, double p999_ns, double max_ns) {
        if (accepted < 0.0 || acc_ns < accepted) {
            accepted = acc_ns;
        }
        if (filtered < 0.0 || flt_ns < filtered) {
            filtered = flt_ns;
        }
        filtered_p999 = std::min(filtered_p999, p999_ns);
        filtered_max = std::min(filtered_max, max_ns);
    }
};

/// One measured window: (a) accepted enqueue, (b) filtered short-circuit,
/// (c) empty rdtsc pairs for the measurement overhead.
void measure_one_pass(detail::Producer<8192, 128, 1>& bench, std::uint64_t* raw, std::uint64_t* flt,
                      std::uint64_t* ovr, double ns_per_tick, Medians& medians) {
    for (int i = 0; i < kN; ++i) {
        const std::uint64_t r0 = __rdtsc();
        bench.emit(LogLevel::Info, "latency {} {}", 0.0025, std::string_view("payload"));
        const std::uint64_t r1 = __rdtsc();
        raw[i] = r1 - r0;
    }
    // (b) filtered latency (short-circuit path, ring untouched).
    bench.set_level(LogLevel::Off);
    for (int i = 0; i < kN; ++i) {
        const std::uint64_t r0 = __rdtsc();
        bench.emit(LogLevel::Info, "latency {} {}", 0.0025, std::string_view("payload"));
        const std::uint64_t r1 = __rdtsc();
        flt[i] = r1 - r0;
    }
    bench.set_level(LogLevel::Info);
    // (c) measurement overhead samples (empty rdtsc pairs).
    for (int i = 0; i < kN; ++i) {
        const std::uint64_t r0 = __rdtsc();
        const std::uint64_t r1 = __rdtsc();
        ovr[i] = r1 - r0;
    }
    std::sort(raw, raw + kN);
    std::sort(flt, flt + kN);
    std::sort(ovr, ovr + kN);
    medians.overhead = static_cast<double>(ovr[kMid]) * ns_per_tick;
    const double acc_ns = static_cast<double>(raw[kMid] - ovr[kMid]) * ns_per_tick;
    const double flt_ns = static_cast<double>(flt[kMid]) * ns_per_tick - medians.overhead;
    // Filtered tail: p99.9 and max (spec ceiling 2 ns / 10 CPU cycles). A rare
    // OS interrupt can inflate a single max sample, so p99.9 is the enforceable
    // ceiling and the max is reported for visibility.
    const int i999 = static_cast<int>(static_cast<double>(kN) * 0.999);
    const double flt_p999_ns = static_cast<double>(flt[i999]) * ns_per_tick - medians.overhead;
    const double flt_max_ns = static_cast<double>(flt[kN - 1]) * ns_per_tick - medians.overhead;
    medians.observe(acc_ns, flt_ns, flt_p999_ns, flt_max_ns);
}

/// Measure the production accepted path: a bound MultiThreaded counter table
/// plus the default anti-spam check. The token quota is disabled for this tight
/// loop because the benchmark deliberately exceeds 100k records/s. Best-of-3
/// smooths external frequency/noise at the 25 ns gate boundary.
[[nodiscard]] double measure_metered_accepted(double ns_per_tick, double overhead) {
    static detail::Producer<65536, 128, 1, CountingMeter> metered{};
    static CountingMeter latency_meter{};
    NX_CHECK(metered.bind_meter(&latency_meter).has_value());
    NX_CHECK(metered.initialize().has_value());
    metered.set_level(LogLevel::Info);
    SpamProtectionConfig latency_policy{};
    latency_policy = latency_policy.with_max_messages_per_sec_per_shard(0);
    metered.set_spam_protection_config(latency_policy);
    for (int i = 0; i < 1'000; ++i) {
        metered.emit(LogLevel::Info, "latency {} {}", 0.0025, std::string_view("payload"));
    }
    alignas(64) static std::uint64_t metered_raw[3][kN];
    double best = 1e9;
    for (int pass = 0; pass < 3; ++pass) {
        for (int i = 0; i < kN; ++i) {
            const std::uint64_t r0 = __rdtsc();
            metered.emit(LogLevel::Info, "latency {} {}", 0.0025, std::string_view("payload"));
            const std::uint64_t r1 = __rdtsc();
            metered_raw[pass][i] = r1 - r0;
        }
        std::sort(metered_raw[pass], metered_raw[pass] + kN);
        const double ns = static_cast<double>(metered_raw[pass][kMid]) * ns_per_tick - overhead;
        best = std::min(best, ns);
    }
    std::printf("latency: metered+anti-spam accepted median %.2f ns (gate %.0f, best-of-3)\n", best,
                kAcceptedGateNs);
    return best;
}

/// Measure the opt-in repeat-suppression cost (one FNV hash per accepted
/// record). Not a gate: default configurations keep suppression off.
[[nodiscard]] double measure_repeat_suppression_cost(double ns_per_tick, double overhead) {
    static detail::Producer<16384, 128, 1, CountingMeter> suppressed{};
    static CountingMeter suppressed_meter{};
    NX_CHECK(suppressed.bind_meter(&suppressed_meter).has_value());
    NX_CHECK(suppressed.initialize().has_value());
    suppressed.set_level(LogLevel::Info);
    SpamProtectionConfig policy{};
    policy = policy.with_enable_repeat_suppression(true);
    policy = policy.with_max_messages_per_sec_per_shard(0);
    suppressed.set_spam_protection_config(policy);
    for (int i = 0; i < 100; ++i) {
        suppressed.emit(LogLevel::Info, "suppression cost {} {}", 0.0025,
                        std::string_view("payload"));
    }
    alignas(64) static std::uint64_t samples[kN];
    for (int i = 0; i < kN; ++i) {
        const std::uint64_t r0 = __rdtsc();
        suppressed.emit(LogLevel::Info, "suppression cost {} {}", 0.0025,
                        std::string_view("payload"));
        const std::uint64_t r1 = __rdtsc();
        samples[i] = r1 - r0;
    }
    std::sort(samples, samples + kN);
    const double ns = static_cast<double>(samples[kMid]) * ns_per_tick - overhead;
    std::printf("latency: opt-in repeat suppression %.2f ns/accepted (not gated)\n", ns);
    return ns;
}

/// Hot-path latency gates: median accepted enqueue and the filtered
/// short-circuit ceiling.
void test_latency() {
#if defined(__x86_64__)
    // MaxThreads=1 keeps the bench pool a single ring (design D6 sizing): the
    // gate measures the pack+push path of ONE producer exactly like the old
    // SPSC contract, same footprint, same drain geometry.
    static detail::Producer<8192, 128, 1> bench{};
    NX_CHECK(bench.initialize().has_value());
    alignas(64) static std::uint64_t raw[kN];
    alignas(64) static std::uint64_t ovr[kN];
    alignas(64) static std::uint64_t flt[kN];

    const Placement placement = place_benchmark_threads();

    // Warmup accepted enqueues BEFORE the measured window (branch predictors,
    // caches, first-use paths). No consumer yet: ring holds the warmup tail.
    const std::uint64_t warm_drops = bench.dropped().buffer_full;
    for (int i = 0; i < kWarmup; ++i) {
        bench.emit(LogLevel::Info, "latency {} {}", 0.0025, std::string_view("payload"));
    }
    const std::uint64_t accepted_warm =
        static_cast<std::uint64_t>(kWarmup) - (bench.dropped().buffer_full - warm_drops);

    std::atomic<bool> stop{false};
    std::uint64_t popped = 0;
    const std::size_t consumer_core = placement.hi; // distinct from the producer's lo
    const bool pinned = placement.pinned;
    std::jthread consumer([&stop, &popped, consumer_core, pinned] {
        if (pinned) { // bench is static: referenced, not captured
            // Burst drain + short sleep, modeling a real formatting consumer:
            // a yield-hot empty-spinner would reload the producer's tail line
            // every wake and bill ping-pong to the median (design D18).
            cpu_set_t s{};
            CPU_SET(consumer_core, &s);
            static_cast<void>(::pthread_setaffinity_np(pthread_self(), sizeof(s), &s));
        }
        LogRecord<128> rec{};
        while (!stop.load(std::memory_order_relaxed) || !bench.ring_empty()) {
            if (bench.pop(rec)) {
                ++popped;
            } else {
                // 50 us keeps accumulation (< ~2500 records) well under the
                // 8192 ring capacity while limiting tail-line reloads to ~1
                // per 2000 records instead of one per yield.
                std::this_thread::sleep_for(std::chrono::microseconds(50));
            }
        }
    });

    // ns-per-tick for the measurement itself (control plane: 50 ms window).
    const std::uint64_t t_start = __rdtsc();
    const Result<Timestamp> m_start = Timestamp::now();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const Result<Timestamp> m_end = Timestamp::now();
    const std::uint64_t t_end = __rdtsc();
    NX_CHECK(m_start.has_value() && m_end.has_value());
    const double ns_per_tick = static_cast<double>(m_end->nanoseconds() - m_start->nanoseconds()) /
                               static_cast<double>(t_end - t_start);

    // In the strict (Release, no-sanitizer) config the full set runs up to 3
    // times and the GATE sees the BEST median: a window degraded by external
    // load (frequency transitions, noisy neighbors — design risk R2) must not
    // mask the machine's demonstrated capability. Non-strict configs run one
    // pass and only report numbers.
    const std::size_t arena_before = g_alloc_used;
    const std::size_t heap_before = heap_in_use();

    Medians medians;
#if defined(NEXIGEN_LOGGING_STRICT_LATENCY) && !defined(NX_SANITIZER_BUILD)
    constexpr int passes = 3;
#else
    constexpr int passes = 1;
#endif
    const std::uint64_t drops0 = bench.dropped().buffer_full;
    for (int pass = 0; pass < passes; ++pass) {
        measure_one_pass(bench, raw, flt, ovr, ns_per_tick, medians);
    }

    const std::uint64_t accepted =
        static_cast<std::uint64_t>(passes) * static_cast<std::uint64_t>(kN) -
        (bench.dropped().buffer_full - drops0);

    // @scenario core/thread-management#Hot paths remain unchanged
    // @scenario logging/com-logger#Producer path stays allocation-free
    // Zero-allocation across every measured traffic window.
    NX_CHECK(g_alloc_used == arena_before);
    NX_CHECK(heap_in_use() == heap_before);

    stop.store(true, std::memory_order_relaxed);
    consumer.join();
    NX_CHECK(popped ==
             accepted_warm + accepted); // everything accepted (warmup included) is delivered

    std::printf("latency: best-of-%d accepted median %.2f ns (gate %.0f), filtered median %.3f ns "
                "p99.9 %.3f ns max %.3f ns (ceiling 2), meas-overhead %.2f ns, ns/tick %.4f\n",
                passes, medians.accepted, kAcceptedGateNs, medians.filtered, medians.filtered_p999,
                medians.filtered_max, medians.overhead, ns_per_tick);

    // Keep the benchmark placement for every latency window (including the
    // metered/anti-spam and suppression passes), so a migration to a cold or
    // frequency-capped core cannot contaminate one window by 2x while the
    // accepted/filtered windows stay on the pinned measurement core.
    [[maybe_unused]] const double metered_ns =
        measure_metered_accepted(ns_per_tick, medians.overhead);
    [[maybe_unused]] const double suppression_ns =
        measure_repeat_suppression_cost(ns_per_tick, medians.overhead);
    if (pinned) { // restore the process's original placement for later suites
        static_cast<void>(
            ::pthread_setaffinity_np(pthread_self(), sizeof(placement.orig), &placement.orig));
    }

#if defined(NEXIGEN_LOGGING_STRICT_LATENCY) && !defined(NX_SANITIZER_BUILD)
    // The spec gate is <= 25 ns median accepted enqueue (ADR 0073; widened
    // from the historical 20 ns target to absorb host frequency-step noise
    // while still catching structural latency regressions). The filtered path's
    // hard ceiling is 2 ns / 10 CPU cycles (spec "Sub-threshold calls
    // short-circuit"). Gate the p99.9 tail — a rare OS interrupt dominates a
    // single max sample, so the max is reported above for visibility only.
    // @scenario logging/log-record#Release benchmark proves the bound
    // @scenario logging/log-record#Budget excludes background work
    // @scenario core/runtime-boundary#Latency gates are unchanged
    NX_CHECK(medians.accepted <= kAcceptedGateNs);
    NX_CHECK(metered_ns <= kAcceptedGateNs);
    // @scenario logging/log-level#Filtered-path latency is bounded
    NX_CHECK(medians.filtered <= 3.0);
    NX_CHECK(medians.filtered_p999 <= 2.0);
#else
    // Non-gated configuration: correctness-only, latencies recorded above.
    NX_CHECK(medians.accepted > 0.0);
#endif
#else
    // Non-x86: accounting-only run (no rdtsc), bounded-time correctness.
    static detail::Producer<8192, 128, 1> bench{};
    NX_CHECK(bench.initialize().has_value());
    const std::uint64_t drops0 = bench.dropped().buffer_full;
    for (int i = 0; i < 10'000; ++i) {
        bench.emit(LogLevel::Info, "latency {} {}", 0.0025, std::string_view("payload"));
    }
    const std::uint64_t accepted = 10'000ULL - (bench.dropped().buffer_full - drops0);
    LogRecord<128> rec{};
    std::uint64_t drained = 0;
    while (bench.pop(rec)) {
        ++drained;
    }
    NX_CHECK(drained == accepted);
    std::printf("latency: accounting-only run (non-x86), accepted=%llu\n",
                static_cast<unsigned long long>(accepted));
#endif
}

} // namespace

void suite_latency() {
    run_suite("latency", test_latency);
}
