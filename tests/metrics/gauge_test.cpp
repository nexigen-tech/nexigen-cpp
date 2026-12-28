// Split from metrics_test.cpp: nexigen::metrics Gauge.

#include "metrics_test_support.hpp"
#include "../support/metrics_config_drafts.hpp"

namespace {

void test_gauge() {
    metrics::NullMetricSink sink;
    metrics::MetricProvider provider{metrics::MetricProviderDraft{}, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("engine", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }

    // Single-threaded int64 and double gauges.
    const auto int_gauge = (*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("level");
    NX_CHECK(int_gauge.has_value());
    if (!int_gauge) {
        return;
    }
    // @scenario metrics/counter-gauge#Single-threaded gauge operations are exact
    (*int_gauge)->set(10);
    (*int_gauge)->add(5);
    (*int_gauge)->sub(3);
    NX_CHECK((*int_gauge)->read() == 12);
    // @scenario metrics/counter-gauge#Cumulative gauge retains its value
    NX_CHECK((*int_gauge)->read() == 12);
    NX_CHECK((*int_gauge)->snapshot().scalar.gauge_int == 12);

    const auto double_gauge = (*meter)->create_gauge<double, ST, Readable, Cumulative>("ratio");
    NX_CHECK(double_gauge.has_value());
    if (!double_gauge) {
        return;
    }
    (*double_gauge)->set(1.5);
    (*double_gauge)->add(0.25);
    (*double_gauge)->sub(0.75);
    NX_CHECK((*double_gauge)->read() == 1.0);

    // set() moves the aggregate to the target value.
    const auto sharded = (*meter)->create_gauge<std::int64_t, MT, Readable, Cumulative>("sharded");
    NX_CHECK(sharded.has_value());
    if (!sharded) {
        return;
    }
    // @scenario metrics/counter-gauge#Set establishes the observed aggregate
    (*sharded)->set(42);
    NX_CHECK((*sharded)->read() == 42);

    // Concurrent adds stay exact (32-thread additive exactness).
    // @scenario metrics/counter-gauge#Multi-threaded gauge changes are exact
    std::vector<std::jthread> workers;
    workers.reserve(32);
    for (int t = 0; t < 32; ++t) {
        workers.emplace_back([&sharded] {
            for (int i = 0; i < 100'000; ++i) {
                (*sharded)->add(1);
            }
        });
    }
    for (auto& worker : workers) {
        worker.join();
    }
    NX_CHECK((*sharded)->read() == 42 + 3'200'000);

    // set() under racing adds (analysis #19 rework): the reassigned target
    // lands exactly for every set that completes after adds stop, and a
    // settled final set is exact — the former observe+add delta produced
    // stale-scaled targets under this race (TSan verdict in 8.3).
    {
        std::atomic<bool> stop{false};
        std::vector<std::jthread> racers;
        racers.reserve(4);
        (*sharded)->set(1000);
        for (int t = 0; t < 4; ++t) {
            racers.emplace_back([&] {
                while (!stop.load(std::memory_order_relaxed)) {
                    (*sharded)->add(1);
                }
            });
        }
        for (int i = 0; i < 2'000; ++i) {
            (*sharded)->set(static_cast<std::int64_t>(1'000'000 + i));
        }
        stop.store(true, std::memory_order_release);
        auto joins = std::move(racers);
        for (auto& racer : joins) {
            racer.join();
        }
        // The final set lands exactly (no adds racing it anymore).
        (*sharded)->set(777);
        NX_CHECK((*sharded)->read() == 777);
    }

    // Reset-on-read reports the window activity.
    const auto windowed =
        (*meter)->create_gauge<std::int64_t, ST, Readable, ResetOnRead>("windowed");
    NX_CHECK(windowed.has_value());
    if (!windowed) {
        return;
    }
    // @scenario metrics/counter-gauge#Reset-on-read gauge reports window activity
    (*windowed)->add(5);
    NX_CHECK((*windowed)->read() == 5);
    (*windowed)->add(3);
    NX_CHECK((*windowed)->read() == 3);

    // Full-range add/sub semantics: two's-complement wrap, no signed overflow.
    (*int_gauge)->set(std::numeric_limits<std::int64_t>::max());
    (*int_gauge)->add(1);
    // @scenario metrics/counter-gauge#Addition is defined at the upper range edge
    NX_CHECK((*int_gauge)->read() == std::numeric_limits<std::int64_t>::min());
    (*int_gauge)->set(0);
    (*int_gauge)->sub(std::numeric_limits<std::int64_t>::min());
    // @scenario metrics/counter-gauge#Subtraction is defined at the lower range edge
    NX_CHECK((*int_gauge)->read() == std::numeric_limits<std::int64_t>::min());

    (*sharded)->set(std::numeric_limits<std::int64_t>::max());
    (*sharded)->add(1);
    NX_CHECK((*sharded)->read() == std::numeric_limits<std::int64_t>::min());
    (*sharded)->set(0);
    (*sharded)->sub(std::numeric_limits<std::int64_t>::min());
    NX_CHECK((*sharded)->read() == std::numeric_limits<std::int64_t>::min());

    // The serialization surface.
    // @scenario metrics/counter-gauge#Gauge diagnostics render
    const std::string text = (*int_gauge)->to_string();
    NX_CHECK(!text.empty());
    NX_CHECK(metrics::to_string(**int_gauge) == text);
    NX_CHECK(std::format("{}", **int_gauge) == text);
    NX_CHECK(text.find("Gauge(") != std::string::npos);
    NX_CHECK(text.find("value=") != std::string::npos);
    NX_CHECK(text.find("value_type=int64") != std::string::npos);
    NX_CHECK(text.find("SingleThreaded") != std::string::npos);
    NX_CHECK(text.find("Readable") != std::string::npos);
    NX_CHECK(text.find("Cumulative") != std::string::npos);
    nlohmann::json j = **int_gauge;
    // @scenario metrics/counter-gauge#Gauge JSON is write-only
    NX_CHECK(j.is_object());
    NX_CHECK(j["kind"] == "Gauge");
    NX_CHECK(j["value"].get<std::int64_t>() == (*int_gauge)->read());
    const std::string double_text = (*double_gauge)->to_string();
    NX_CHECK(double_text.find("value_type=double") != std::string::npos);
    NX_CHECK(metrics::to_string(**double_gauge) == double_text);
    NX_CHECK(std::format("{}", **double_gauge) == double_text);
    nlohmann::json double_json = **double_gauge;
    NX_CHECK(double_json.is_object());
    NX_CHECK(double_json["kind"] == "Gauge");
    NX_CHECK(double_json["value"].get<double>() == 1.0);
    static_assert(!JsonDeserializableForTest<metrics::Gauge<double, ST, Readable, Cumulative>>);

    // The double instantiation succeeds across the same single-threaded ops.
    (*double_gauge)->set(10.0);
    (*double_gauge)->add(5.0);
    (*double_gauge)->sub(3.0);
    NX_CHECK((*double_gauge)->read() == 12.0);
}

void test_gauge_window_race() {
    metrics::NullMetricSink sink;
    metrics::MetricProvider provider{metrics::MetricProviderDraft{}, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("gauge_race", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto windowed =
        (*meter)->create_gauge<std::int64_t, MT, Readable, ResetOnRead>("windowed_race");
    NX_CHECK(windowed.has_value());
    if (!windowed) {
        return;
    }
    constexpr int kThreads = 8;
    constexpr int kPerThread = 20'000;
    std::atomic<int> active{kThreads};
    std::int64_t windowed_total = 0;
    {
        std::vector<std::jthread> recorders;
        recorders.reserve(kThreads);
        for (int t = 0; t < kThreads; ++t) {
            recorders.emplace_back([&] {
                for (int i = 0; i < kPerThread; ++i) {
                    (*windowed)->add(1);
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
        const std::int64_t delta = (*windowed)->read();
        windowed_total += delta;
        empty_reads = delta == 0 ? empty_reads + 1 : 0;
    }
    // @scenario metrics/counter-gauge#Concurrent window records land once
    NX_CHECK(windowed_total == static_cast<std::int64_t>(kThreads * kPerThread));
}

// --- state gauge (spec metrics/state-gauge; change add-state-gauge-metric).

} // namespace

void suite_gauge() {
    run_suite("gauge", test_gauge);
    run_suite("gauge_window_race", test_gauge_window_race);
}
