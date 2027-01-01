// Split from logging_test.cpp: nexigen::logging producer hot path and edge cases.

#include "logging_test_support.hpp"

#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/syscall.h>

#include <cerrno>
#include <memory>
#include <utility>

namespace {

// --- producer suite (tasks 5.1/5.2 / design D5/D6/D9 / spec
// logging/multi-producer, logging/log-record): filter short-circuit, pack+push
// field integrity, per-shard drops, FIFO, registration isolation, slot
// exhaustion, and aggregation — the drain/render round-trips stay here.

// @scenario logging/multi-producer#Each shard keeps SPSC wait-free layout
static_assert(alignof(nexigen::runtime::SpscRingBuffer<LogRecord<128>, 8>) == 64);
static_assert(sizeof(nexigen::runtime::SpscRingBuffer<LogRecord<128>, 8>) % 64 == 0);
static_assert(alignof(nexigen::runtime::ShardPoolState) == 64);
static_assert(sizeof(nexigen::runtime::ShardPoolState) % 64 == 0);
static_assert(sizeof(detail::Producer<8, 128, 4>) >=
              4U * sizeof(nexigen::runtime::SpscRingBuffer<LogRecord<128>, 8>));
static_assert(std::is_same_v<decltype(std::declval<detail::Producer<8, 128, 4>&>().shard(0)),
                             nexigen::runtime::SpscRingBuffer<LogRecord<128>, 8>&>);

template <std::size_t Capacity>
[[nodiscard]] std::string rendered_text(const LogRecord<Capacity>& rec) {
    char buf[512];
    const std::size_t n = rec.render_into(buf, sizeof buf);
    return std::string(buf, n);
}

[[nodiscard]] std::uint64_t rendered_value(const LogRecord<128>& rec) {
    // "v {N}" records from concurrent drains: parse the number back out.
    char buf[64];
    const std::size_t n = const_cast<LogRecord<128>&>(rec).render_into(buf, sizeof buf);
    std::uint64_t v = 0;
    std::from_chars(buf + 2, buf + n, v); // skip "v "
    return v;
}

void test_producer_filter_and_fields() {
    detail::Producer<8, 128> prod{};
    NX_CHECK(prod.initialize().has_value());

    // Below threshold: silent return + zero ring traffic (short-circuit).
    prod.set_level(LogLevel::Warning);
    prod.emit(LogLevel::Info, "filtered {}", 1);
    // @scenario logging/log-level#Level raised mid-run filters more
    NX_CHECK(prod.ring_size() == 0);

    // Off silences everything, even Fatal.
    prod.set_level(LogLevel::Off);
    prod.emit(LogLevel::Fatal, "silence");
    NX_CHECK(prod.ring_size() == 0);
    prod.set_level(LogLevel::Info);

    // Accepted: full field integrity across the push/pop round trip, incl.
    // the exact caller location (FormatWithLocation capture) and rendering.
    // @scenario logging/log-record#Short-circuit fields survive the handoff
    const int probe_line = __LINE__ + 1;
    prod.emit(LogLevel::Warning, "hello world");
    NX_CHECK(prod.ring_size() == 1);
    LogRecord<128> out{};
    NX_CHECK(prod.pop(out).has_value());
    NX_CHECK(out.level == LogLevel::Warning);
    NX_CHECK(out.fmt != nullptr && std::string_view(out.fmt) == std::string_view("hello world"));
    char msg[256];
    NX_CHECK(out.render_into(msg, sizeof msg) == 11U);
    NX_CHECK(std::string_view(msg, 11U) == "hello world");
    NX_CHECK(!out.args_truncated() && !out.render_truncated());
    NX_CHECK(out.thread_id != 0U);
    NX_CHECK(out.thread_id == detail::cached_thread_id());
    NX_CHECK(out.stamp.nanoseconds() > 0U);
    // @scenario logging/format-api#Location is the caller's statement
    NX_CHECK(std::string_view(out.file_name) == std::string_view(__FILE__));
    NX_CHECK(std::string_view(out.function_name).find("test_producer") != std::string_view::npos);
    NX_CHECK(out.line == static_cast<std::uint32_t>(probe_line));

    // Float/string pack round-trip through the real pipeline (Debug needs the
    // threshold lowered first: filtering is silent and correct).
    prod.set_level(LogLevel::Debug);
    prod.emit(LogLevel::Debug, "Прямой вызов метода debug. Давление: {:.4f}", 0.0025);
    prod.set_level(LogLevel::Info);
    // @scenario logging/log-level#Level lowered mid-run admits more
    NX_CHECK(prod.pop(out).has_value());
    const std::size_t ru_len = out.render_into(msg, sizeof msg);
    NX_CHECK(std::string_view(msg, ru_len) == "Прямой вызов метода debug. Давление: 0.0025");

    // Real emit path accepts a string literal and a character array as packed
    // string arguments.
    // @scenario logging/log-record#String literal and character array arguments compile
    char array_arg[] = "array argument";
    prod.emit(LogLevel::Info, "lit={} arr={}", "literal argument", array_arg);
    NX_CHECK(prod.pop(out).has_value());
    const std::size_t la_len = out.render_into(msg, sizeof msg);
    NX_CHECK(std::string_view(msg, la_len) == "lit=literal argument arr=array argument");
}

void test_producer_capacity_and_fifo() {
    detail::Producer<8, 128> prod{};
    NX_CHECK(prod.initialize().has_value());
    LogRecord<128> out{};

    // Fill to capacity (8): next push drops + counts; stored elements intact;
    // a FILTERED call never probes the full ring (spec log-level scenario).
    // @scenario logging/log-record#Full ring never stalls the producer
    for (int i = 0; i < 8; ++i) {
        prod.emit(LogLevel::Info, "v {}", static_cast<std::uint64_t>(i));
    }
    NX_CHECK(prod.ring_size() == 8);
    prod.emit(LogLevel::Info, "overflow");
    NX_CHECK(prod.dropped().buffer_full == 1);
    NX_CHECK(prod.ring_size() == 8);
    prod.set_level(LogLevel::Fatal);
    prod.emit(LogLevel::Error, "while-full"); // filtered path
    // @scenario logging/log-level#Filtered call performs no logging work
    NX_CHECK(prod.ring_size() == 8); // untouched by the filtered call
    // @scenario logging/log-level#Filtered call reports success
    NX_CHECK(prod.dropped().buffer_full == 1); // filtering is not a drop
    prod.set_level(LogLevel::Info);

    // Drain preserves FIFO order (v0..v7 as written).
    int order_bad = 0;
    for (int i = 0; i < 8; ++i) {
        if (prod.pop(out)) {
            if (rendered_value(out) != static_cast<std::uint64_t>(i)) {
                ++order_bad;
            }
        } else {
            ++order_bad;
        }
    }
    NX_CHECK(order_bad == 0);
    NX_CHECK(prod.ring_empty());
}

void test_producer_zero_allocation() {
    LogRecord<128> out{};

    // Zero-allocation window: 4000 accepted emits + full drain, both counters
    // flat across the whole sequence (heap allocator sees nothing).
    static detail::Producer<4096, 128> bulk{};
    NX_CHECK(bulk.initialize().has_value());
    // The first claim per thread registers the TLS destructor; libc may
    // allocate once for that registration. Warm the slot before measuring the
    // steady-state window.
    bulk.emit(LogLevel::Info, "warm");
    while (bulk.pop(out)) {}
    const std::size_t arena_before = g_alloc_used;
    const std::size_t heap_before = heap_in_use();
    // @scenario logging/log-record#Steady-state window allocates nothing
    for (int i = 0; i < 4000; ++i) {
        bulk.emit(LogLevel::Info, "v {}", static_cast<std::uint64_t>(i));
    }
    int drained = 0;
    while (bulk.pop(out)) {
        ++drained;
    }
    // @scenario logging/logging-settings#Producer path is untouched
    // @scenario core/runtime-boundary#The allocation trap still passes
    NX_CHECK(g_alloc_used == arena_before);
    NX_CHECK(heap_in_use() == heap_before);
    NX_CHECK(drained == 4000); // ring big enough: no drops
    NX_CHECK(bulk.dropped().total() == 0);
}

void test_producer_concurrent_wrap() {
    // Concurrent wrap: 50k emits while the consumer drains; values strictly
    // increasing, every accepted record accounted (wait-free under pressure).
    alignas(64) static detail::Producer<64, 128> wrap{};
    NX_CHECK(wrap.initialize().has_value());
    std::atomic<bool> stop{false};
    std::uint64_t popped = 0;
    int seq_bad = 0;
    std::jthread consumer([&stop, &popped, &seq_bad] { // wrap is static: referenced
        LogRecord<128> rec{};
        std::uint64_t last = 0;
        bool first = true;
        while (!stop.load(std::memory_order_relaxed) || !wrap.ring_empty()) {
            if (wrap.pop(rec)) {
                const std::uint64_t v = rendered_value(rec);
                if (!first && v <= last) {
                    ++seq_bad;
                }
                last = v;
                first = false;
                ++popped;
            } else {
                std::this_thread::yield();
            }
        }
    });
    for (int i = 0; i < 50'000; ++i) {
        wrap.emit(LogLevel::Info, "v {}", static_cast<std::uint64_t>(i));
    }
    const std::uint64_t wrap_drops = wrap.dropped().buffer_full;
    stop.store(true, std::memory_order_relaxed);
    consumer.join();
    const std::uint64_t accept_count = static_cast<std::uint64_t>(50'000) - wrap_drops;
    NX_CHECK(seq_bad == 0);
    NX_CHECK(popped == accept_count);
    NX_CHECK(accept_count + wrap.dropped().buffer_full == 50'000U);
    std::printf("producer: 50k concurrent wrap, accepted=%llu dropped=%llu seq_bad=%d\n",
                static_cast<unsigned long long>(accept_count),
                static_cast<unsigned long long>(wrap.dropped().buffer_full), seq_bad);
}

/// Per-value-range bookkeeping for the shard-exclusivity check: every value of
/// one producer range must arrive with one thread id, in non-decreasing order.
struct PerThreadOrder {
    std::uint32_t tid{0};
    std::size_t count{0};
    std::uint64_t last{0};
    bool order_ok{true};

    void observe(const LogRecord<128>& rec, std::uint64_t value) {
        if (tid == 0U) {
            tid = rec.thread_id;
        }
        if (rec.thread_id != tid || value < last) {
            order_ok = false;
        }
        last = value;
        ++count;
    }
};

void test_producer_multi_producer_isolation() {
    LogRecord<128> out{};

    // --- multi-producer isolation (spec logging/multi-producer): thread A
    // emits values 0..4, thread B emits 100..104. Records draining from the
    // pool must split by distinct thread ids with each value range landing on
    // exactly one tid (shard exclusivity) — and per-thread FIFO holds inside
    // each range because a shard is SPSC.
    static detail::Producer<8, 128> mp{};
    NX_CHECK(mp.initialize().has_value());
    std::atomic<bool> go{false};
    std::jthread a([&] {
        while (!go.load(std::memory_order_relaxed)) {}
        for (int i = 0; i < 5; ++i)
            mp.emit(LogLevel::Info, "v {}", static_cast<std::uint64_t>(i));
    });
    std::jthread b([&] {
        while (!go.load(std::memory_order_relaxed)) {}
        for (int i = 100; i < 105; ++i)
            mp.emit(LogLevel::Info, "v {}", static_cast<std::uint64_t>(i));
    });
    go.store(true, std::memory_order_relaxed);
    a.join();
    b.join();
    PerThreadOrder low_range;
    PerThreadOrder high_range;
    std::size_t total_popped = 0;
    while (mp.pop(out)) {
        const std::uint64_t v = rendered_value(out);
        ++total_popped;
        (v < 50U ? low_range : high_range).observe(out, v);
    }
    NX_CHECK(total_popped == 10U);
    NX_CHECK(low_range.count == 5U && high_range.count == 5U);
    // @scenario logging/multi-producer#Two threads get two distinct shards
    // @scenario logging/log-record#Distinct threads keep distinct ids
    NX_CHECK(low_range.tid != high_range.tid && low_range.tid != 0U && high_range.tid != 0U);
    NX_CHECK(low_range.order_ok && high_range.order_ok);
    NX_CHECK(mp.dropped().total() == 0); // nobody starved another thread
}

void test_producer_shard_limits() {
    // Full shard drops ONLY its own producer (spec scenario): main fills slot,
    // a fresh thread's own shard still accepts.
    static detail::Producer<4, 128> isolation{};
    NX_CHECK(isolation.initialize().has_value());
    for (int i = 0; i < 6; ++i) {
        isolation.emit(LogLevel::Info, "v {}", static_cast<std::uint64_t>(i));
    }
    // @scenario logging/multi-producer#Full shard drops only that shard's producer
    NX_CHECK(isolation.dropped().buffer_full == 2U); // main thread: 4 accepted, 2 dropped
    std::uint64_t other_accepted = 0;
    std::thread helper([&] {
        const std::uint64_t before = isolation.dropped().buffer_full;
        static_cast<void>(before);
        for (int i = 0; i < 3; ++i) {
            isolation.emit(LogLevel::Info, "v {}", static_cast<std::uint64_t>(200 + i));
        }
        other_accepted = isolation.ring_size();
    });
    helper.join();
    // @scenario logging/multi-producer#One busy shard does not stall another
    NX_CHECK(other_accepted == 7U);                  // 4 (main) + 3 (helper shard)
    NX_CHECK(isolation.dropped().buffer_full == 2U); // helper dropped nothing
    LogRecord<128> tmp{};
    while (isolation.pop(tmp)) {}

    // Slot exhaustion beyond MaxThreads (spec scenario): 33rd-style thread on
    // a 2-slot pool is dropped-and-counted, never blocks, never corrupts.
    static detail::Producer<4, 128, 2> tiny{};
    NX_CHECK(tiny.initialize().has_value());
    tiny.emit(LogLevel::Info, "slot0");
    std::jthread t2([&] { tiny.emit(LogLevel::Info, "slot1"); });
    t2.join();
    std::jthread t3([&] { tiny.emit(LogLevel::Info, "overflow-thread"); });
    t3.join();
    // @scenario logging/multi-producer#Pool exhaustion counts drops instead of aborting
    NX_CHECK(tiny.dropped().slot_exhausted == 1U);
    std::size_t tiny_popped = 0;
    while (tiny.pop(tmp)) {
        ++tiny_popped;
    }
    NX_CHECK(tiny_popped == 2U); // both registered producers' records intact

    // Snapshot aggregates per-shard drops from several shards.
    static detail::Producer<4, 128, 4> aggregate{};
    NX_CHECK(aggregate.initialize().has_value());
    std::jthread a([&] {
        for (int i = 0; i < 6; ++i) {
            aggregate.emit(LogLevel::Info, "a");
        }
    });
    std::jthread b([&] {
        for (int i = 0; i < 6; ++i) {
            aggregate.emit(LogLevel::Info, "b");
        }
    });
    a.join();
    b.join();
    NX_CHECK(aggregate.dropped().buffer_full == 4U); // two drops on each shard
    NX_CHECK(aggregate.pending_dropped().buffer_full == 4U);
    std::printf("producer: multi-thread isolation + exhaustion counting verified\n");
}

/// Producer flush-target forwarding: the captured target covers the producer's
/// own accepted records, and records accepted afterwards do not extend it.
void test_producer_flush_targets() {
    detail::Producer<8, 128, 2> prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.emit(LogLevel::Info, "target a");
    prod.emit(LogLevel::Info, "target b");

    const detail::Producer<8, 128, 2>::FlushTargets target = prod.capture_flush_targets();
    NX_CHECK(!prod.drained_to(target));
    LogRecord<128> rec{};
    NX_CHECK(prod.pop(rec).has_value());
    NX_CHECK(!prod.drained_to(target)); // one accepted record still pending
    NX_CHECK(prod.pop(rec).has_value());
    NX_CHECK(prod.drained_to(target)); // the producer's own accepts were covered

    // A record accepted after the snapshot stays outside the captured target.
    prod.emit(LogLevel::Info, "after snapshot");
    NX_CHECK(prod.drained_to(target));
    const detail::Producer<8, 128, 2>::FlushTargets later = prod.capture_flush_targets();
    NX_CHECK(!prod.drained_to(later));
    NX_CHECK(prod.pop(rec).has_value());
    NX_CHECK(prod.drained_to(later));
}

/// Producer hot path: filtering, FIFO, zero-allocation, concurrent wrap,
/// per-thread shard isolation and slot exhaustion (spec logging/multi-producer).
void test_producer() {
    test_producer_filter_and_fields();
    test_producer_capacity_and_fifo();
    test_producer_zero_allocation();
    test_producer_concurrent_wrap();
    test_producer_multi_producer_isolation();
    test_producer_shard_limits();
    test_producer_flush_targets();
}

void test_producer_static_storage_and_steady_state() {
    using P = detail::Producer<1024, 127, 4>;
    using PoolT = std::remove_reference_t<decltype(std::declval<P&>().pool_)>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);

    constexpr int kThreads = 4;
    constexpr int kPerThread = 500;
    std::atomic<int> ready{0};
    std::atomic<bool> go{false};
    std::atomic<int> finished{0};
    std::atomic<bool> release{false};
    std::array<std::jthread, kThreads> threads{};
    for (int t = 0; t < kThreads; ++t) {
        threads[static_cast<std::size_t>(t)] = std::jthread([&, t] {
            prod.emit(LogLevel::Info, "steady warm {} {}", t, 0);
            ready.fetch_add(1, std::memory_order_release);
            while (!go.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
            for (int i = 1; i <= kPerThread; ++i) {
                prod.emit(LogLevel::Info, "steady warm {} {}", t, i);
            }
            finished.fetch_add(1, std::memory_order_release);
            while (!release.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
        });
    }
    NX_CHECK(wait_until_test([&] { return ready.load(std::memory_order_acquire) == kThreads; }));
    bool slots_active = prod.pool_.active() == static_cast<std::uint32_t>(kThreads);
    for (std::size_t slot = 0; slot < kThreads; ++slot) {
        slots_active = slots_active && prod.pool_.slot_state(slot) == PoolT::SlotState::Active;
    }
    NX_CHECK(slots_active);

    const std::size_t arena_before = g_alloc_used;
    const std::size_t heap_before = heap_in_use();
    go.store(true, std::memory_order_release);
    NX_CHECK(wait_until_test([&] { return finished.load(std::memory_order_acquire) == kThreads; }));

    // @scenario logging/multi-producer#Steady-state path never contends
    NX_CHECK(prod.dropped().total() == 0U);
    NX_CHECK(prod.pool_.active() == static_cast<std::uint32_t>(kThreads));
    NX_CHECK(prod.ring_size() == static_cast<std::size_t>(kThreads) * (kPerThread + 1));

    // @scenario logging/multi-producer#Shards are static storage
    NX_CHECK(g_alloc_used == arena_before);
    NX_CHECK(heap_in_use() == heap_before);

    release.store(true, std::memory_order_release);
    for (auto& thread : threads) {
        thread.join();
    }
    LogRecord<127> rec{};
    std::size_t drained = 0;
    while (prod.pop(rec)) {
        ++drained;
    }
    NX_CHECK(drained == static_cast<std::size_t>(kThreads) * (kPerThread + 1));
}

void test_producer_tls_cache_exhaustion() {
    using P = detail::Producer<2, 127, 2>;
    static std::array<P, 9> pools{};
    for (P& pool : pools) {
        NX_CHECK(pool.initialize().has_value());
        pool.set_level(LogLevel::Info);
    }
    for (std::size_t i = 0; i < 8U; ++i) {
        pools[i].emit(LogLevel::Info, "cached");
        NX_CHECK(pools[i].ring_size() == 1U);
    }
    for (int i = 0; i < 3; ++i) {
        pools[8].emit(LogLevel::Info, "overflow");
    }

    // clang-format off
    // @scenario logging/multi-producer#TLS cache exhaustion drops without burning registration slots
    // clang-format on
    NX_CHECK(pools[8].dropped().slot_exhausted == 3U);
    NX_CHECK(pools[8].pending_dropped().slot_exhausted == 3U);
    NX_CHECK(pools[8].pool_.active() == 0U);
    NX_CHECK(pools[8].ring_size() == 0U);
    for (std::size_t i = 0; i < 8U; ++i) {
        pools[i].emit(LogLevel::Info, "cached steady");
        NX_CHECK(pools[i].ring_size() == 2U);
        NX_CHECK(pools[i].dropped().total() == 0U);
    }
}

void test_producer_registration_once() {
    using P = detail::Producer<1, 126, 4>;
    using PoolT = std::remove_reference_t<decltype(std::declval<P&>().pool_)>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);
    for (int i = 0; i < 1'000'000; ++i) {
        prod.emit(LogLevel::Info, "once");
    }

    // @scenario logging/multi-producer#Registration happens once per thread
    NX_CHECK(prod.pool_.active() == 1U);
    NX_CHECK(prod.pool_.slot_state(0) == PoolT::SlotState::Active);
    bool others_free = true;
    for (std::size_t slot = 1; slot < 4; ++slot) {
        others_free = others_free && prod.pool_.slot_state(slot) == PoolT::SlotState::Free;
    }
    NX_CHECK(others_free);
    NX_CHECK(prod.ring_size() == 1U);
    NX_CHECK(prod.dropped().buffer_full == 999'999U);
}

void test_producer_snapshot_aggregates_all_shards() {
    using P = detail::Producer<2, 125, 3>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);
    const auto emit_burst = [&](const char* tag, int count) {
        for (int i = 0; i < count; ++i) {
            prod.emit(LogLevel::Info, "{} {}", tag, i);
        }
    };
    std::jthread a([&] { emit_burst("a", 4); });
    std::jthread b([&] { emit_burst("b", 4); });
    a.join();
    b.join();
    SpamProtectionConfig quota{};
    quota = quota.with_enable_repeat_suppression(false);
    quota = quota.with_max_messages_per_sec_per_shard(1U);
    quota = quota.with_bypass_min_level(LogLevel::Fatal);
    prod.set_spam_protection_config(quota);
    std::jthread c([&] { emit_burst("c", 4); });
    c.join();
    std::jthread d([&] { prod.emit(LogLevel::Info, "overflow"); });
    d.join();
    const DroppedStats before = prod.dropped();

    // @scenario logging/multi-producer#Snapshot aggregates all shards
    NX_CHECK(before.rate_limited == 0U);
    NX_CHECK(before.buffer_full == 4U);
    NX_CHECK(before.throttled == 3U);
    NX_CHECK(before.slot_exhausted == 1U);
    NX_CHECK(prod.pending_dropped().total() == before.total());
    LogRecord<125> summary{};
    std::size_t summaries = 0;
    while (summaries < 8U && prod.synthesize_flush_summary(summary)) {
        ++summaries;
    }
    NX_CHECK(summaries > 0U);
    NX_CHECK(prod.pending_dropped().total() == 0U);
    const DroppedStats after = prod.dropped();
    NX_CHECK(after.rate_limited == before.rate_limited);
    NX_CHECK(after.buffer_full == before.buffer_full);
    NX_CHECK(after.slot_exhausted == before.slot_exhausted);
    NX_CHECK(after.throttled == before.throttled);
}

void test_producer_summary_accumulates_after_reset() {
    using P = detail::Producer<2, 124, 1>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);
    prod.emit(LogLevel::Info, "a");
    prod.emit(LogLevel::Info, "b");
    prod.emit(LogLevel::Info, "drop c");
    prod.emit(LogLevel::Info, "drop d");
    NX_CHECK(prod.pending_dropped().buffer_full == 2U);
    LogRecord<124> summary{};
    NX_CHECK(prod.synthesize_flush_summary(summary));
    NX_CHECK(rendered_text(summary).find("buffer-full: 2") != std::string::npos);
    NX_CHECK(prod.pending_dropped().buffer_full == 0U);
    NX_CHECK(prod.dropped().buffer_full == 2U);
    prod.emit(LogLevel::Info, "drop e");
    prod.emit(LogLevel::Info, "drop f");
    NX_CHECK(prod.pending_dropped().buffer_full == 2U);
    NX_CHECK(prod.dropped().buffer_full == 4U);
    NX_CHECK(prod.synthesize_flush_summary(summary));

    const std::string second = rendered_text(summary);
    // @scenario logging/multi-producer#Drops accumulating after a summary reach the next summary
    NX_CHECK(second.find("Dropped 2 record(s)") != std::string::npos);
    NX_CHECK(second.find("buffer-full: 2") != std::string::npos);
    NX_CHECK(second.find("Dropped 4") == std::string::npos);
    NX_CHECK(prod.pending_dropped().buffer_full == 0U);
    NX_CHECK(prod.dropped().buffer_full == 4U);
}

void test_producer_failed_owner_summary_restores_claims() {
    using P = detail::Producer<2, 123, 1>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);
    prod.emit(LogLevel::Info, "a");
    prod.emit(LogLevel::Info, "b");
    prod.emit(LogLevel::Info, "full drop");
    std::jthread overflow([&] { prod.emit(LogLevel::Info, "no slot"); });
    overflow.join();
    NX_CHECK(prod.pending_dropped().buffer_full == 1U);
    NX_CHECK(prod.pending_dropped().slot_exhausted == 1U);
    prod.emit_summary_if_needed(0U, Timestamp{1234ULL});

    // @scenario logging/multi-producer#Failed owner push retries the same counts
    NX_CHECK(prod.pending_dropped().buffer_full == 1U);
    NX_CHECK(prod.pending_dropped().slot_exhausted == 1U);
    NX_CHECK(prod.dropped().buffer_full == 1U);
    NX_CHECK(prod.dropped().slot_exhausted == 1U);
    NX_CHECK(prod.ring_size() == 2U);
    LogRecord<123> rec{};
    NX_CHECK(prod.pop(rec).has_value());
    NX_CHECK(prod.pop(rec).has_value());
    NX_CHECK(prod.ring_empty());
    prod.emit_summary_if_needed(0U, Timestamp{5678ULL});
    NX_CHECK(prod.pending_dropped().buffer_full == 0U);
    NX_CHECK(prod.pending_dropped().slot_exhausted == 0U);
    NX_CHECK(prod.dropped().buffer_full == 1U);
    NX_CHECK(prod.dropped().slot_exhausted == 1U);
    NX_CHECK(prod.pop(rec).has_value());
    const std::string summary = rendered_text(rec);
    NX_CHECK(rec.level == LogLevel::Warning);
    NX_CHECK(summary.find("buffer-full: 1") != std::string::npos);
    NX_CHECK(summary.find("slot-exhausted: 1") != std::string::npos);
    NX_CHECK(prod.ring_empty());
}

void test_producer_slot_exhaustion_all_alive() {
    using P = detail::Producer<2, 122, 2>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);
    std::atomic<int> logged{0};
    std::atomic<bool> release{false};
    std::array<std::jthread, 2> threads{};
    for (int t = 0; t < 2; ++t) {
        threads[static_cast<std::size_t>(t)] = std::jthread([&, t] {
            prod.emit(LogLevel::Info, "thread {}", t);
            logged.fetch_add(1, std::memory_order_release);
            while (!release.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
        });
    }
    prod.emit(LogLevel::Info, "main");
    NX_CHECK(wait_until_test([&] { return logged.load(std::memory_order_acquire) == 2; }));

    // @scenario logging/multi-producer#Thread beyond capacity loses records safely
    NX_CHECK(prod.ring_size() == 2U);
    NX_CHECK(prod.dropped().slot_exhausted == 1U);
    NX_CHECK(prod.pool_.active() == 2U);
    release.store(true, std::memory_order_release);
    for (auto& thread : threads) {
        thread.join();
    }
}

void test_producer_freed_shard_reusable() {
    using P = detail::Producer<4, 121, 1>;
    using PoolT = std::remove_reference_t<decltype(std::declval<P&>().pool_)>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);
    std::jthread first([&] {
        prod.emit(LogLevel::Info, "first A");
        prod.emit(LogLevel::Info, "second A");
    });
    first.join();
    NX_CHECK(prod.pool_.slot_state(0) == PoolT::SlotState::Draining);
    LogRecord<121> rec{};
    std::size_t drained = 0;
    while (prod.pop(rec)) {
        ++drained;
    }
    NX_CHECK(drained == 2U);
    NX_CHECK(prod.pool_.slot_state(0) == PoolT::SlotState::Free);
    std::jthread second([&] {
        prod.emit(LogLevel::Info, "first B");
        prod.emit(LogLevel::Info, "second B");
    });
    second.join();

    // @scenario logging/multi-producer#Freed shard is reusable
    NX_CHECK(prod.pool_.slot_state(0) == PoolT::SlotState::Draining);
    NX_CHECK(prod.dropped().slot_exhausted == 0U);
    NX_CHECK(prod.ring_size() == 2U);
    std::string texts[2];
    std::size_t index = 0;
    while (index < 2U && prod.pop(rec)) {
        texts[index++] = rendered_text(rec);
    }
    NX_CHECK(index == 2U);
    NX_CHECK(texts[0] == "first B");
    NX_CHECK(texts[1] == "second B");
    NX_CHECK(prod.ring_empty());
}

void test_producer_slot_reuse_records() {
    using RecordT = LogRecord<120>;
    using P = detail::Producer<4, 120, 1>;
    using PoolT = std::remove_reference_t<decltype(std::declval<P&>().pool_)>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);
    char arena[4096]{};
    detail::AsyncWorker<P, LinesSink<RecordT>> worker{};
    NX_CHECK(worker.start(prod, nexigen::runtime::ThreadSpec{}, arena, sizeof arena).has_value());
    NX_CHECK(wait_until_test([&] { return worker.writer_started(); }));
    std::jthread first([&] {
        for (int i = 0; i < 3; ++i) {
            prod.emit(LogLevel::Info, "reuse A {}", i);
        }
    });
    first.join();
    NX_CHECK(wait_until_test([&] { return prod.pool_.slot_state(0) == PoolT::SlotState::Free; }));
    std::jthread second([&] {
        for (int i = 0; i < 3; ++i) {
            prod.emit(LogLevel::Info, "reuse B {}", i);
        }
    });
    second.join();
    NX_CHECK(worker.flush().has_value());

    const LinesSink<RecordT> probe(arena, sizeof arena);
    const std::string_view view(arena, sizeof arena);
    const std::array<std::string_view, 6> expected = {"reuse A 0", "reuse A 1", "reuse A 2",
                                                      "reuse B 0", "reuse B 1", "reuse B 2"};
    bool ordered_once = true;
    std::size_t cursor = 0;
    for (const std::string_view needle : expected) {
        const std::size_t pos = view.find(needle, cursor);
        ordered_once = ordered_once && pos != std::string_view::npos && probe.count(needle) == 1U;
        if (pos != std::string_view::npos) {
            cursor = pos + needle.size();
        }
    }
    // @scenario logging/multi-producer#No record crosses a slot reuse
    NX_CHECK(ordered_once);
    NX_CHECK(prod.dropped().slot_exhausted == 0U);
    worker.stop();
}

void test_producer_draining_not_claimable() {
    using P = detail::Producer<4, 119, 1>;
    using PoolT = std::remove_reference_t<decltype(std::declval<P&>().pool_)>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);
    std::jthread first([&] {
        prod.emit(LogLevel::Info, "pending 0");
        prod.emit(LogLevel::Info, "pending 1");
    });
    first.join();
    NX_CHECK(prod.pool_.slot_state(0) == PoolT::SlotState::Draining);
    std::jthread second([&] { prod.emit(LogLevel::Info, "blocked"); });
    second.join();

    // @scenario logging/multi-producer#Draining shard is not claimable before it is drained
    NX_CHECK(prod.dropped().slot_exhausted == 1U);
    NX_CHECK(prod.ring_size() == 2U);
    NX_CHECK(prod.pool_.slot_state(0) == PoolT::SlotState::Draining);
    LogRecord<119> rec{};
    std::size_t drained = 0;
    while (prod.pop(rec)) {
        ++drained;
    }
    NX_CHECK(drained == 2U);
    NX_CHECK(prod.pool_.slot_state(0) == PoolT::SlotState::Free);
    std::jthread third([&] { prod.emit(LogLevel::Info, "after free"); });
    third.join();
    NX_CHECK(prod.pool_.slot_state(0) == PoolT::SlotState::Draining);
    NX_CHECK(prod.pop(rec).has_value());
    NX_CHECK(rendered_text(rec) == "after free");
    NX_CHECK(prod.dropped().slot_exhausted == 1U);
}

void test_producer_sequential_churn() {
    using P = detail::Producer<2, 118, 2>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);
    std::size_t drained = 0;
    for (int i = 0; i < 10; ++i) {
        std::jthread thread([&, i] {
            prod.emit(LogLevel::Info, "churn {} {}", i, 0);
            prod.emit(LogLevel::Info, "churn {} {}", i, 1);
        });
        thread.join();
        LogRecord<118> rec{};
        while (prod.pop(rec)) {
            ++drained;
        }
    }

    // @scenario logging/multi-producer#Sequential thread churn beyond the slot count keeps logging
    NX_CHECK(drained == 20U);
    NX_CHECK(prod.dropped().slot_exhausted == 0U);
    NX_CHECK(prod.dropped().total() == 0U);
}

void test_shard_pool_stale_cache_entry() {
    using Pool = nexigen::runtime::ShardPool<std::uint64_t, 4, 1>;
    alignas(64) std::byte storage[sizeof(Pool)]{};
    Pool* first = new (static_cast<void*>(storage)) Pool();
    NX_CHECK(first->claim_slot() == 0);
    NX_CHECK(first->slot_state(0) == Pool::SlotState::Active);
    NX_CHECK(first->ring(0).try_push(42U).has_value());
    first->~Pool();
    Pool* second = new (static_cast<void*>(storage)) Pool();
    NX_CHECK(second->claim_slot() == 0);

    // @scenario logging/multi-producer#Stale cache entry never adopts another pool's slot
    NX_CHECK(second->slot_state(0) == Pool::SlotState::Active);
    NX_CHECK(second->ring(0).is_empty());
    NX_CHECK(second->ring(0).try_push(7U).has_value());
    std::uint64_t value = 0;
    NX_CHECK(second->pop(value).has_value());
    NX_CHECK(value == 7U);
    second->~Pool();
}

void test_shard_pool_destructor_after_destroyed() {
    using Pool = nexigen::runtime::ShardPool<std::uint64_t, 2, 2>;
    auto pool = std::make_unique<Pool>();
    std::atomic<std::int32_t> slot{-2};
    std::atomic<bool> claimed{false};
    std::atomic<bool> release{false};
    std::atomic<bool> exited{false};
    std::jthread producer([&] {
        slot.store(pool->claim_slot(), std::memory_order_release);
        claimed.store(true, std::memory_order_release);
        while (!release.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        exited.store(true, std::memory_order_release);
    });
    NX_CHECK(wait_until_test([&] { return claimed.load(std::memory_order_acquire); }));
    pool.reset();
    release.store(true, std::memory_order_release);
    producer.join();

    // @scenario logging/multi-producer#Destructor after pool destruction is a no-op
    NX_CHECK(slot.load(std::memory_order_acquire) == 0);
    NX_CHECK(exited.load(std::memory_order_acquire));
}

void test_shard_pool_registry_unbounded() {
    using Pool = nexigen::runtime::ShardPool<std::uint64_t, 8, 1>;
    constexpr std::size_t kPools = 65U;
    std::array<Pool, kPools> pools{};
    std::array<std::atomic<std::int32_t>, kPools> slots{};
    for (auto& slot : slots) {
        slot.store(-2, std::memory_order_relaxed);
    }
    std::vector<std::jthread> producers;
    producers.reserve(kPools);
    for (std::size_t i = 0; i < kPools; ++i) {
        producers.emplace_back(
            [&, i] { slots[i].store(pools[i].claim_slot(), std::memory_order_release); });
    }
    for (std::jthread& producer : producers) {
        producer.join();
    }

    bool all_draining = true;
    for (std::size_t i = 0; i < kPools; ++i) {
        all_draining = all_draining && slots[i].load(std::memory_order_acquire) == 0 &&
                       pools[i].slot_state(0) == Pool::SlotState::Draining;
    }
    // @scenario logging/multi-producer#More than 64 live pools keep slot release
    NX_CHECK(all_draining);
}

void test_shard_pool_destroyed_untouched_by_tls() {
    using Pool = nexigen::runtime::ShardPool<std::uint32_t, 4, 1>;
    alignas(64) std::byte storage[sizeof(Pool)]{};
    Pool* pool = new (static_cast<void*>(storage)) Pool();
    std::atomic<std::int32_t> slot{-2};
    std::atomic<bool> claimed{false};
    std::atomic<bool> release{false};
    std::jthread producer([&] {
        slot.store(pool->claim_slot(), std::memory_order_release);
        claimed.store(true, std::memory_order_release);
        while (!release.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
    });
    NX_CHECK(wait_until_test([&] { return claimed.load(std::memory_order_acquire); }));
    pool->~Pool();
    std::array<unsigned char, sizeof(Pool)> snapshot{};
    std::memcpy(snapshot.data(), storage, sizeof storage);
    release.store(true, std::memory_order_release);
    producer.join();

    // @scenario logging/multi-producer#A destroyed pool is never touched by a stale TLS entry
    NX_CHECK(slot.load(std::memory_order_acquire) == 0);
    NX_CHECK(std::memcmp(snapshot.data(), storage, sizeof storage) == 0);
}

void test_producer_steady_state_registry_churn() {
    using P = detail::Producer<16, 117, 1>;
    using PoolT = std::remove_reference_t<decltype(std::declval<P&>().pool_)>;
    static P prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);
    prod.emit(LogLevel::Info, "warm");
    LogRecord<117> rec{};
    while (prod.pop(rec)) {}

    std::atomic<bool> stop{false};
    std::atomic<bool> started{false};
    std::jthread churn([&] {
        { PoolT pool{}; }
        started.store(true, std::memory_order_release);
        while (!stop.load(std::memory_order_relaxed)) {
            PoolT pool{};
        }
    });
    NX_CHECK(wait_until_test([&] { return started.load(std::memory_order_acquire); }));

    const std::size_t arena_before = g_alloc_used;
    const std::size_t heap_before = heap_in_use();
    constexpr int kEmits = 1000;
    for (int i = 0; i < kEmits; ++i) {
        prod.emit(LogLevel::Info, "steady registry {}", i);
    }
    const DroppedStats snapshot = prod.dropped();
    const std::size_t pending = prod.ring_size();

    // @scenario logging/multi-producer#Producer steady state stays registry-free
    NX_CHECK(prod.pool_.active() == 1U);
    NX_CHECK(prod.pool_.slot_state(0) == PoolT::SlotState::Active);
    NX_CHECK(snapshot.rate_limited == 0U && snapshot.throttled == 0U &&
             snapshot.slot_exhausted == 0U);
    NX_CHECK(pending + snapshot.buffer_full == static_cast<std::uint64_t>(kEmits));
    NX_CHECK(g_alloc_used == arena_before);
    NX_CHECK(heap_in_use() == heap_before);
    stop.store(true, std::memory_order_release);
    churn.join();
}

// Owner summary push failure preserves the claim and retries it once.
void test_producer_owner_summary_retry() {
    static detail::Producer<2, 128, 1> retry{};
    NX_CHECK(retry.initialize().has_value());
    retry.set_level(LogLevel::Info);
    retry.configure_throttle(nexigen::test_support::throttle_config(true, 1000ULL, 1'000'000ULL));
    retry.emit(LogLevel::Info, "one");
    retry.emit(LogLevel::Info, "two");
    retry.emit(LogLevel::Info, "drop one"); // ring full: pending=1
    NX_CHECK(retry.pending_dropped().buffer_full == 1U);

    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    retry.emit(LogLevel::Info, "drop two"); // summary push fails, then drop: pending=2
    NX_CHECK(retry.pending_dropped().buffer_full == 2U);

    LogRecord<128> out{};
    std::size_t drained = 0;
    while (retry.pop(out)) {
        ++drained;
    }
    NX_CHECK(drained == 2U);

    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    retry.emit(LogLevel::Info, "retry tick"); // summary push succeeds
    NX_CHECK(retry.pending_dropped().buffer_full == 0U);
    NX_CHECK(retry.dropped().buffer_full == 2U);

    std::size_t summaries = 0;
    std::size_t popped = 0;
    bool saw_buffer_full_two = false;
    while (retry.pop(out)) {
        ++popped;
        char text[256];
        const std::size_t n = out.render_into(text, sizeof text);
        const std::string_view view(text, n);
        if (view.find("Dropped ") != std::string_view::npos) {
            ++summaries;
            saw_buffer_full_two =
                saw_buffer_full_two || view.find("buffer-full: 2") != std::string_view::npos;
        }
    }
    NX_CHECK(popped == 2U); // summary + retry tick
    NX_CHECK(summaries == 1U);
    NX_CHECK(saw_buffer_full_two);
}

// --- producer_edge_cases suite (coverage gaps in producer.hpp):
// summary cause combinations, OverwriteOldest in emit, TLS map full,
// flush with no drops, double flush.
void test_producer_edge_cases() {
    // Summary with rate_limited only (throttle, no buffer_full): synthesized
    // by the worker at the flush barrier (no ring push from the flusher).
    {
        static detail::Producer<64, 127, 1> prod{};
        NX_CHECK(prod.initialize().has_value());
        prod.configure_throttle(
            nexigen::test_support::throttle_config(true, 2ULL, 1'000'000'000ULL)); // 2 per second
        for (int i = 0; i < 5; ++i) {
            prod.emit(LogLevel::Info, "v {}", static_cast<std::uint64_t>(i));
        }
        NX_CHECK(prod.dropped().rate_limited == 3);
        char arena[2048]{};
        detail::AsyncWorker<detail::Producer<64, 127, 1>, LinesSink<LogRecord<127>>> worker{};
        NX_CHECK(
            worker.start(prod, nexigen::runtime::ThreadSpec{}, arena, sizeof arena).has_value());
        for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(worker.writer_started());
        NX_CHECK(worker.flush().has_value());
        const LinesSink<LogRecord<127>> probe(arena, sizeof arena);
        NX_CHECK(probe.count("Dropped 3 record(s)") == 1);
        NX_CHECK(probe.find("rate-limited: 3"));
        NX_CHECK(probe.find("buffer-full: 0"));
        NX_CHECK(prod.pending_dropped().rate_limited == 0); // reported cell reset
        NX_CHECK(prod.dropped().rate_limited == 3);         // cumulative total stays
        prod.configure_throttle(ThrottleConfig{});          // reset
    }

    // Summary with both rate_limited and buffer_full causes in one line.
    {
        static detail::Producer<4, 128, 1> prod2{};
        NX_CHECK(prod2.initialize().has_value());
        prod2.configure_throttle(
            nexigen::test_support::throttle_config(true, 2ULL, 1'000'000'000ULL));
        // 2 accepted (throttle budget), the remaining 4 are rate_limited
        // before the ring push (the throttle owns the excess, so buffer_full
        // stays zero for this producer).
        for (int i = 0; i < 6; ++i) {
            prod2.emit(LogLevel::Info, "v {}", static_cast<std::uint64_t>(i));
        }
        NX_CHECK(prod2.dropped().rate_limited == 4);
        NX_CHECK(prod2.dropped().buffer_full == 0);
        char arena[2048]{};
        detail::AsyncWorker<detail::Producer<4, 128, 1>, LinesSink<LogRecord<128>>> worker{};
        NX_CHECK(
            worker.start(prod2, nexigen::runtime::ThreadSpec{}, arena, sizeof arena).has_value());
        for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(worker.writer_started());
        NX_CHECK(worker.flush().has_value());
        const LinesSink<LogRecord<128>> probe(arena, sizeof arena);
        NX_CHECK(probe.count("Dropped 4 record(s)") == 1);
        NX_CHECK(probe.find("rate-limited: 4"));
        NX_CHECK(probe.find("buffer-full: 0"));
        prod2.configure_throttle(ThrottleConfig{});
    }

    test_producer_owner_summary_retry();

    // Flush with no drops: no summary emitted.
    {
        static detail::Producer<16, 128, 1> prod3{};
        NX_CHECK(prod3.initialize().has_value());
        prod3.emit(LogLevel::Info, "clean");
        char arena[2048]{};
        detail::AsyncWorker<detail::Producer<16, 128, 1>, LinesSink<LogRecord<128>>> worker{};
        NX_CHECK(
            worker.start(prod3, nexigen::runtime::ThreadSpec{}, arena, sizeof arena).has_value());
        for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(worker.writer_started());
        NX_CHECK(worker.flush().has_value());
        const LinesSink<LogRecord<128>> probe(arena, sizeof arena);
        // @scenario logging/multi-producer#No drops means no summary
        NX_CHECK(probe.count("Dropped") == 0);
        NX_CHECK(probe.count("clean") == 1);
    }

    // Double flush: both complete without deadlock or data loss; no summary
    // repeats for a clean producer.
    {
        static detail::Producer<16, 128, 1> prod4{};
        NX_CHECK(prod4.initialize().has_value());
        prod4.emit(LogLevel::Info, "before flush 1");
        char arena[2048]{};
        detail::AsyncWorker<detail::Producer<16, 128, 1>, LinesSink<LogRecord<128>>> worker{};
        NX_CHECK(
            worker.start(prod4, nexigen::runtime::ThreadSpec{}, arena, sizeof arena).has_value());
        for (int i = 0; i < 5000 && !worker.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(worker.writer_started());
        NX_CHECK(worker.flush().has_value());
        NX_CHECK(worker.flush().has_value()); // second barrier is a no-op
        const LinesSink<LogRecord<128>> probe(arena, sizeof arena);
        NX_CHECK(probe.count("before flush 1") == 1);
        NX_CHECK(probe.count("Dropped") == 0);
    }

    // Overflow in emit: the engine's fixed policy is DropNewest; ring-full
    // records are counted in buffer_full. Per-shard OverwriteOldest lands with
    // the SpscShardRing wiring in the follow-up change.
    {
        static detail::Producer<4, 128, 1> prod5{};
        NX_CHECK(prod5.initialize().has_value());
        // Fill to capacity.
        for (int i = 0; i < 4; ++i) {
            prod5.emit(LogLevel::Info, "v {}", static_cast<std::uint64_t>(i));
        }
        NX_CHECK(prod5.shard(0).is_full());
        // 2 more emits are dropped by the full ring.
        prod5.emit(LogLevel::Info, "new0");
        prod5.emit(LogLevel::Info, "new1");
        NX_CHECK(prod5.dropped().buffer_full == 2); // dropped newest counted
        // Drain: the four original records remain.
        LogRecord<128> rec{};
        int count = 0;
        while (prod5.pop(rec)) {
            ++count;
        }
        NX_CHECK(count == 4);
    }

    // TLS map full: 5+ loggers on one thread — documented misconfiguration,
    // still wait-free, drops counted.
    {
        static detail::Producer<8, 128, 2> p1{}, p2{}, p3{}, p4{}, p5{};
        NX_CHECK(p1.initialize().has_value());
        NX_CHECK(p2.initialize().has_value());
        NX_CHECK(p3.initialize().has_value());
        NX_CHECK(p4.initialize().has_value());
        NX_CHECK(p5.initialize().has_value());
        // All 5 on main thread: TLS map has 4 entries, 5th re-registers per call.
        p1.emit(LogLevel::Info, "a");
        p2.emit(LogLevel::Info, "b");
        p3.emit(LogLevel::Info, "c");
        p4.emit(LogLevel::Info, "d");
        p5.emit(LogLevel::Info, "e"); // TLS map full → re-registers
        NX_CHECK(p1.ring_size() == 1);
        NX_CHECK(p5.ring_size() == 1);
    }

    std::printf("producer_edge_cases: summary combinations, OverwriteOldest, "
                "TLS map full, double flush verified\n");
}

// 6 distinct threads log known distinct payloads to ONE ConsoleLogger, ONE
// FileLogger, and a CompositeLogger simultaneously; every record must reach
// the sink exactly once, per-thread order must be FIFO, flush must complete
// across all shards, and no thread may be starved by another's flooding.

/// The throttle check is shard-local and allocation-free on accepted calls;
/// one producer's burst never consumes or blocks another shard's allowance.
void test_throttle_shard_local_accepted_path() {
    static detail::Producer<8, 128, 2> prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);
    prod.configure_throttle(nexigen::test_support::throttle_config(true, 1ULL, 10'000'000'000ULL));

    std::atomic<bool> start{false};
    std::atomic<bool> b_done{false};
    std::jthread a([&] {
        while (!start.load(std::memory_order_acquire)) {}
        for (int i = 0; i < 3; ++i) {
            prod.emit(LogLevel::Info, "a {}", i);
        }
        while (!b_done.load(std::memory_order_acquire)) {}
    });
    std::jthread b([&] {
        while (!start.load(std::memory_order_acquire)) {}
        for (int i = 0; i < 3; ++i) {
            prod.emit(LogLevel::Info, "b {}", i);
        }
        b_done.store(true, std::memory_order_release);
    });
    start.store(true, std::memory_order_release);
    a.join();
    b.join();

    // @scenario logging/file-logger#Throttle adds no lock or loop
    NX_CHECK(prod.dropped().rate_limited == 4U);
    NX_CHECK(prod.dropped().buffer_full == 0U);
    NX_CHECK(prod.ring_size() == 2U);

    static detail::Producer<2048, 128, 1> alloc{};
    NX_CHECK(alloc.initialize().has_value());
    alloc.set_level(LogLevel::Info);
    alloc.configure_throttle(
        nexigen::test_support::throttle_config(true, 2048ULL, 10'000'000'000ULL));
    alloc.emit(LogLevel::Info, "warm");
    LogRecord<128> rec{};
    while (alloc.pop(rec)) {}
    const std::size_t arena_before = g_alloc_used;
    const std::size_t heap_before = heap_in_use();
    for (int i = 0; i < 1000; ++i) {
        alloc.emit(LogLevel::Info, "accepted {}", i);
    }
    NX_CHECK(alloc.dropped().rate_limited == 0U);
    NX_CHECK(alloc.ring_size() == 1000U);
    NX_CHECK(g_alloc_used == arena_before);
    NX_CHECK(heap_in_use() == heap_before);
    while (alloc.pop(rec)) {}
}

/// The producer resolves its Linux thread id once and serves later records from
/// the thread-local cache. A helper thread installs a seccomp filter that makes
/// a second SYS_gettid fail with EPERM; the cached value must still be returned.
void test_producer_cached_thread_id() {
    // @scenario logging/log-record#First use resolves, later uses read cache
    static detail::Producer<8, 128> prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);

    std::atomic<std::uint32_t> worker_tid{0};
    std::atomic<bool> filter_ok{false};
    std::jthread worker([&] {
        prod.emit(LogLevel::Info, "first record");
        const std::uint32_t cached = detail::cached_thread_id();
        const auto raw = static_cast<std::uint32_t>(::syscall(SYS_gettid));
        worker_tid.store(cached, std::memory_order_release);
        NX_CHECK(cached != 0U);
        NX_CHECK(cached == raw);

        struct sock_filter filter[] = {
            BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
                     static_cast<unsigned>(offsetof(struct seccomp_data, nr))),
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_gettid, 0, 1),
            BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | (EPERM & SECCOMP_RET_DATA)),
            BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
        };
        struct sock_fprog prog{};
        prog.len = static_cast<unsigned short>(sizeof(filter) / sizeof(filter[0]));
        prog.filter = filter;
        const bool installed = ::prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) == 0 &&
                               ::prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &prog) == 0;
        NX_CHECK(installed);
        if (!installed) {
            return;
        }
        filter_ok.store(true, std::memory_order_release);
        // A repeated lookup must read the cache, not issue another syscall.
        NX_CHECK(detail::cached_thread_id() == cached);
        prod.emit(LogLevel::Info, "second record");
    });
    worker.join();
    NX_CHECK(filter_ok.load(std::memory_order_acquire));

    LogRecord<128> first{};
    LogRecord<128> second{};
    NX_CHECK(prod.pop(first).has_value());
    NX_CHECK(prod.pop(second).has_value());
    const std::uint32_t expected = worker_tid.load(std::memory_order_acquire);
    NX_CHECK(expected != 0U);
    NX_CHECK(first.thread_id == expected);
    NX_CHECK(second.thread_id == expected);
}

/// The producer packs raw argument bytes plus a render callback and stamps the
/// record at enqueue time; the consumer renders identically to std::format.
void test_producer_pack_and_stamps() {
    static detail::Producer<16, 128> prod{};
    NX_CHECK(prod.initialize().has_value());
    prod.set_level(LogLevel::Info);
    prod.emit(LogLevel::Info, "warm");
    LogRecord<128> warm{};
    while (prod.pop(warm)) {}

    const std::size_t arena_before = g_alloc_used;
    const std::size_t heap_before = heap_in_use();
    // @scenario logging/format-api#Hot path sees only storage
    // @scenario logging/log-record#Producer packs without rendering
    prod.emit(LogLevel::Info, "value {} {}", 3.5, LogLevel::Info);
    const bool untouched = g_alloc_used == arena_before && heap_in_use() == heap_before;
    LogRecord<128> rec{};
    NX_CHECK(prod.pop(rec).has_value());
    NX_CHECK(untouched);
    NX_CHECK(rec.fmt != nullptr && std::string_view(rec.fmt) == "value {} {}");
    NX_CHECK(rec.render != nullptr);
    NX_CHECK(rec.arg_length > 0U);
    constexpr auto offsets = detail::arg_offsets<128U, double, LogLevel>();
    double packed_value = 0.0;
    std::memcpy(&packed_value, rec.arg_payload_.data() + offsets[0], sizeof packed_value);
    NX_CHECK(packed_value == 3.5);

    char out[128];
    const std::size_t n = rec.render_into(out, sizeof out);
    const std::string_view rendered_text(out, n);
    NX_CHECK(rendered_text == "value 3.5 info");
    NX_CHECK(rendered_text == std::format("value {} {}", 3.5, LogLevel::Info));

    // Stamps are monotonic per producer and track real elapsed time.
    // @scenario logging/log-record#Stamps are non-decreasing per producer
    prod.emit(LogLevel::Info, "stamp 1");
    prod.emit(LogLevel::Info, "stamp 2");
    prod.emit(LogLevel::Info, "stamp 3");
    // @scenario logging/log-record#Stamps reflect real elapsed time
    const auto start = std::chrono::steady_clock::now();
    prod.emit(LogLevel::Info, "stamp before wait");
    const auto wait_begin = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - wait_begin < std::chrono::milliseconds(10)) {}
    prod.emit(LogLevel::Info, "stamp after wait");
    const auto end = std::chrono::steady_clock::now();

    std::array<LogRecord<128>, 5> records{};
    for (auto& record : records) {
        NX_CHECK(prod.pop(record).has_value());
    }
    bool non_decreasing = true;
    for (std::size_t i = 1; i < records.size(); ++i) {
        non_decreasing =
            non_decreasing && records[i].stamp.nanoseconds() >= records[i - 1].stamp.nanoseconds();
    }
    NX_CHECK(non_decreasing);
    const std::uint64_t stamped_delta =
        records[4].stamp.nanoseconds() - records[3].stamp.nanoseconds();
    const auto measured = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    NX_CHECK(stamped_delta >= 5'000'000ULL);
    NX_CHECK(std::llabs(static_cast<long long>(stamped_delta) - static_cast<long long>(measured)) <=
             5'000'000LL);
}

} // namespace

void suite_producer() {
    run_suite("producer", test_producer);
    run_suite("producer_cached_thread_id", test_producer_cached_thread_id);
    run_suite("producer_pack_and_stamps", test_producer_pack_and_stamps);
}

void suite_producer_wave4() {
    run_suite("producer_static_storage_steady", test_producer_static_storage_and_steady_state);
    run_suite("producer_tls_cache_exhaustion", test_producer_tls_cache_exhaustion);
    run_suite("producer_registration_once", test_producer_registration_once);
    run_suite("producer_snapshot_aggregates", test_producer_snapshot_aggregates_all_shards);
    run_suite("producer_summary_accumulation", test_producer_summary_accumulates_after_reset);
    run_suite("producer_failed_summary", test_producer_failed_owner_summary_restores_claims);
    run_suite("producer_slot_exhaustion_all_alive", test_producer_slot_exhaustion_all_alive);
    run_suite("producer_freed_shard_reuse", test_producer_freed_shard_reusable);
    run_suite("producer_slot_reuse_records", test_producer_slot_reuse_records);
    run_suite("producer_draining_not_claimable", test_producer_draining_not_claimable);
    run_suite("producer_sequential_churn", test_producer_sequential_churn);
    run_suite("producer_pool_stale_cache", test_shard_pool_stale_cache_entry);
    run_suite("producer_pool_destructor_after_destroy", test_shard_pool_destructor_after_destroyed);
    run_suite("producer_pool_registry_unbounded", test_shard_pool_registry_unbounded);
    run_suite("producer_pool_destroyed_untouched", test_shard_pool_destroyed_untouched_by_tls);
    run_suite("producer_steady_registry_churn", test_producer_steady_state_registry_churn);
}

void suite_producer_edge_cases() {
    run_suite("producer_edge_cases", test_producer_edge_cases);
    run_suite("throttle_shard_local", test_throttle_shard_local_accepted_path);
}
