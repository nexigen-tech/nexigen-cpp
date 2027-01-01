// Split from metrics_test.cpp: nexigen::metrics Counter.

#include "metrics_test_support.hpp"
#include "../support/metrics_config_drafts.hpp"

namespace {

void test_counter() {
    metrics::NullMetricSink sink;
    metrics::MetricProvider provider{metrics::MetricProviderDraft{}, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("engine", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }

    // Single-threaded accumulation.
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("hits");
    NX_CHECK(counter.has_value());
    if (!counter) {
        return;
    }
    // @scenario metrics/counter-gauge#Single-threaded increments accumulate exactly
    (*counter)->inc();
    (*counter)->inc();
    (*counter)->add(7);
    // @scenario metrics/counter-gauge#Readable counter read and snapshot
    // @scenario metrics/metric-concepts#Readable read is accepted
    NX_CHECK((*counter)->read() == 9U);
    // Cumulative totals persist across reads.
    // @scenario metrics/counter-gauge#Cumulative totals persist
    NX_CHECK((*counter)->read() == 9U);

    // The snapshot carries the identity, the kind and the value.
    const metrics::MetricRecord record = (*counter)->snapshot();
    NX_CHECK(record.kind == metrics::MetricKind::Counter);
    NX_CHECK(record.scalar.counter == 9U);
    NX_CHECK(metrics::detail::view_name(record.identity.metric_name) == "hits");
    NX_CHECK(metrics::detail::view_name(record.identity.meter_name) == "engine");
    NX_CHECK(record.concurrency == ST);
    NX_CHECK(record.reset == Cumulative);

    // Reset-on-read reports window deltas.
    const auto windowed = (*meter)->create_counter<ST, Readable, ResetOnRead>("windowed");
    NX_CHECK(windowed.has_value());
    if (!windowed) {
        return;
    }
    // @scenario metrics/counter-gauge#Reset-on-read reports window deltas
    (*windowed)->add(5);
    NX_CHECK((*windowed)->read() == 5U);
    NX_CHECK((*windowed)->read() == 0U);
    (*windowed)->add(3);
    NX_CHECK((*windowed)->read() == 3U);

    // Multi-threaded: 32 threads x 1M increments are exact.
    const auto sharded = (*meter)->create_counter<MT, Readable, Cumulative>("sharded");
    NX_CHECK(sharded.has_value());
    if (!sharded) {
        return;
    }
    // @scenario metrics/counter-gauge#Concurrent increments are exact
    std::vector<std::jthread> workers;
    workers.reserve(32);
    for (int t = 0; t < 32; ++t) {
        workers.emplace_back([&sharded] {
            for (int i = 0; i < 1'000'000; ++i) {
                (*sharded)->inc();
            }
        });
    }
    for (auto& worker : workers) {
        worker.join();
    }
    NX_CHECK((*sharded)->read() == 32'000'000U);

    // Beyond the 32-slot pool the totals stay exact (shared fallback shard).
    const auto overflow = (*meter)->create_counter<MT, Readable, Cumulative>("overflow");
    NX_CHECK(overflow.has_value());
    if (!overflow) {
        return;
    }
    // @scenario metrics/counter-gauge#Threads beyond the shard pool stay exact
    std::vector<std::jthread> many;
    many.reserve(40);
    for (int t = 0; t < 40; ++t) {
        many.emplace_back([&overflow] {
            for (int i = 0; i < 10'000; ++i) {
                (*overflow)->inc();
            }
        });
    }
    for (auto& worker : many) {
        worker.join();
    }
    NX_CHECK((*overflow)->read() == 400'000U);

    // Recording allocates nothing.
    const std::size_t arena_before = g_alloc_used;
    const std::size_t heap_before = heap_in_use();
    for (int i = 0; i < 10'000; ++i) {
        (*counter)->inc();
    }
    NX_CHECK(g_alloc_used == arena_before);
    NX_CHECK(heap_in_use() == heap_before);

    // The serialization surface (mandate 9/10/11).
    const std::string text = (*counter)->to_string();
    // @scenario metrics/counter-gauge#Counter diagnostics render
    NX_CHECK(!text.empty());
    NX_CHECK(metrics::to_string(**counter) == text);
    NX_CHECK(std::format("{}", **counter) == text);
    NX_CHECK(text.find("Counter(") != std::string::npos);
    NX_CHECK(text.find("value=" + std::to_string((*counter)->read())) != std::string::npos);
    NX_CHECK(text.find("SingleThreaded") != std::string::npos);
    NX_CHECK(text.find("Readable") != std::string::npos);
    NX_CHECK(text.find("Cumulative") != std::string::npos);
    nlohmann::json j = **counter;
    // @scenario metrics/counter-gauge#Counter JSON is write-only
    NX_CHECK(j.is_object());
    NX_CHECK(j["kind"] == "Counter");
    NX_CHECK(j.contains("value"));
    NX_CHECK(j["value"].get<std::uint64_t>() == (*counter)->read());
    static_assert(!JsonDeserializableForTest<metrics::Counter<ST, Readable, Cumulative>>);
}

void test_counter_progress_and_reset_race() {
    metrics::NullMetricSink sink;
    metrics::MetricProvider provider{metrics::MetricProviderDraft{}, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("race", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto peer_counter = (*meter)->create_counter<MT, Readable, Cumulative>("peer_progress");
    NX_CHECK(peer_counter.has_value());
    if (!peer_counter) {
        return;
    }
    std::atomic<bool> peer_ready{false};
    std::atomic<bool> release_peer{false};
    std::jthread peer([&] {
        (*peer_counter)->inc();
        peer_ready.store(true, std::memory_order_release);
        while (!release_peer.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
    });
    for (int i = 0; i < 10'000 && !peer_ready.load(std::memory_order_acquire); ++i) {
        std::this_thread::yield();
    }
    NX_CHECK(peer_ready.load(std::memory_order_acquire));
    const auto started = std::chrono::steady_clock::now();
    for (int i = 0; i < 100'000; ++i) {
        (*peer_counter)->inc();
    }
    const auto elapsed = std::chrono::steady_clock::now() - started;
    // @scenario metrics/counter-gauge#Recording never blocks on other threads
    NX_CHECK(elapsed < std::chrono::seconds(2));
    NX_CHECK((*peer_counter)->read() == 100'001U);
    release_peer.store(true, std::memory_order_release);
    peer.join();

    const auto windowed = (*meter)->create_counter<MT, Readable, ResetOnRead>("reset_race");
    NX_CHECK(windowed.has_value());
    if (!windowed) {
        return;
    }
    constexpr int kThreads = 8;
    constexpr int kPerThread = 20'000;
    std::atomic<int> active{kThreads};
    std::uint64_t windowed_total = 0;
    {
        std::vector<std::jthread> recorders;
        recorders.reserve(kThreads);
        for (int t = 0; t < kThreads; ++t) {
            recorders.emplace_back([&] {
                for (int i = 0; i < kPerThread; ++i) {
                    (*windowed)->inc();
                }
                active.fetch_sub(1, std::memory_order_relaxed);
            });
        }
        while (active.load(std::memory_order_relaxed) > 0) {
            windowed_total += (*windowed)->read();
        }
    }
    int empty_reads = 0;
    while (empty_reads < 2) {
        const std::uint64_t count = (*windowed)->read();
        windowed_total += count;
        empty_reads = count == 0U ? empty_reads + 1 : 0;
    }
    // @scenario metrics/counter-gauge#Records racing a reset land once
    NX_CHECK(windowed_total == static_cast<std::uint64_t>(kThreads * kPerThread));
}

// --- gauges (spec metrics/counter-gauge).

} // namespace

void suite_counter() {
    run_suite("counter", test_counter);
    run_suite("counter_progress_and_reset_race", test_counter_progress_and_reset_race);
}
