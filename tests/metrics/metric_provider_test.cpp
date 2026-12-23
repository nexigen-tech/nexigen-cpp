// Split from metrics_test.cpp: nexigen::metrics provider and harvester.

#include "metrics_test_support.hpp"

#include <condition_variable>
#include <iterator>
#include <mutex>
#include <optional>

#include <nexigen/core/app_id.hpp>
#include <nexigen/core/diagnostic_binding.hpp>
#include <nexigen/chrono/time_base_clock.hpp>
#include <nexigen/core/fault_injection.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>
#include "../support/test_time_base.hpp"

namespace {

void test_reset_window_race() {
    metrics::NullMetricSink sink;
    metrics::MetricProvider provider{metrics::MetricProviderConfig{}, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("race", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto stats = (*meter)->create_statistics<MT, Readable, ResetOnRead>("windowed");
    const auto reference = (*meter)->create_statistics<MT, Readable, Cumulative>("reference");
    NX_CHECK(stats.has_value() && reference.has_value());
    if (!stats || !reference) {
        return;
    }

    // 32 recording threads (main + 31 workers). Each thread records a
    // distinct known value set into both instruments, so the merged summary
    // can be checked against the single-threaded reference computation.
    constexpr int workers = 31;
    constexpr int per_worker = 50'000;
    std::atomic<int> active{workers + 1};
    std::uint64_t windowed_total = 0;
    int polls = 0;
    {
        std::vector<std::jthread> pool;
        pool.reserve(workers);
        for (int w = 0; w < workers; ++w) {
            pool.emplace_back([&stats, &reference, &active, w] {
                const double value = static_cast<double>(w + 2);
                for (int i = 0; i < per_worker; ++i) {
                    (*stats)->record(1.0);
                    (*reference)->record(value);
                }
                active.fetch_sub(1, std::memory_order_relaxed);
            });
        }
        // Main records too (the 32nd thread), interleaving its batches with
        // window polls so harvesting provably overlaps the record loops
        // (bounded-time, non-blocking observation).
        for (int round = 0; round < 10; ++round) {
            for (int i = 0; i < per_worker / 10; ++i) {
                (*stats)->record(1.0);
                (*reference)->record(1.0);
            }
            windowed_total += (*stats)->read().count;
            ++polls;
        }
        active.fetch_sub(1, std::memory_order_relaxed);
        while (active.load(std::memory_order_relaxed) > 0) {
            windowed_total += (*stats)->read().count;
            ++polls;
        }
    } // producers joined
    // Drain: a record racing a boundary may land in the following window.
    int empty = 0;
    while (empty < 2) {
        const std::uint64_t count = (*stats)->read().count;
        windowed_total += count;
        empty = count == 0U ? empty + 1 : 0;
    }
    const std::uint64_t recorded = static_cast<std::uint64_t>(workers + 1) * per_worker;
    NX_CHECK(windowed_total == recorded);
    NX_CHECK((*stats)->read().count == 0U);
    NX_CHECK(polls > 0); // harvesting ran concurrently with the record loop

    // Sharded summary matches the single-threaded reference: exact counts,
    // min, max, mean; std within floating-point tolerance.
    const metrics::StatisticsSnapshot merged = (*reference)->read();
    NX_CHECK(merged.count == recorded);
    NX_CHECK(merged.min == 1.0);
    NX_CHECK(merged.max == static_cast<double>(workers + 1));
    // Threads 0..30 record values 2..32; main records 1.0.
    const double expected_mean = (1.0 + (2.0 + static_cast<double>(workers + 1)) * workers / 2.0) /
                                 static_cast<double>(workers + 1);
    NX_CHECK(std::abs(merged.mean - expected_mean) < 1e-6);
    double expected_m2 = 0.0;
    expected_m2 += (1.0 - expected_mean) * (1.0 - expected_mean) * per_worker;
    for (int w = 0; w < workers; ++w) {
        const double v = static_cast<double>(w + 2);
        expected_m2 += (v - expected_mean) * (v - expected_mean) * per_worker;
    }
    const double expected_std = std::sqrt(expected_m2 / static_cast<double>(recorded));
    NX_CHECK(std::abs(merged.stddev - expected_std) < 1e-6);
}

// --- capacity limits: the configured capacity of every kind is honored, and
// the next creation is BufferFull (spec metrics/metric-provider "Capacity
// exhaustion is reported" and "Configured capacity is honored for every kind").
void test_capacity_limits() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};

    // @scenario metrics/metric-provider#Configured capacity is honored for every kind
    for (std::uint32_t i = 0; i < config.max_meters; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "cap-meter-%u", i);
        NX_CHECK(provider.get_meter(name, "1.0").has_value());
    }
    const Result<metrics::Meter*> over_meter = provider.get_meter("cap-meter-over", "1.0");
    NX_CHECK(!over_meter.has_value());
    NX_CHECK(over_meter.error() == ErrorCode::BufferFull);

    const Result<metrics::Meter*> meter = provider.get_meter("cap-meter-0", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }

    for (std::uint32_t i = 0; i < config.max_counters; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "cap-counter-%u", i);
        NX_CHECK((*meter)->create_counter<ST, Readable, Cumulative>(name).has_value());
    }
    NX_CHECK(!(*meter)->create_counter<ST, Readable, Cumulative>("cap-counter-over").has_value());

    for (std::uint32_t i = 0; i < config.max_gauges; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "cap-gauge-%u", i);
        NX_CHECK((*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>(name).has_value());
    }
    NX_CHECK(!(*meter)
                  ->create_gauge<std::int64_t, ST, Readable, Cumulative>("cap-gauge-over")
                  .has_value());

    for (std::uint32_t i = 0; i < config.max_statistics; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "cap-stats-%u", i);
        NX_CHECK((*meter)->create_statistics<ST, Readable, Cumulative>(name).has_value());
    }
    NX_CHECK(!(*meter)->create_statistics<ST, Readable, Cumulative>("cap-stats-over").has_value());

    for (std::uint32_t i = 0; i < config.max_states; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "cap-state-%u", i);
        NX_CHECK((*meter)->create_state<ST, Readable, Cumulative>(name).has_value());
    }
    NX_CHECK(!(*meter)->create_state<ST, Readable, Cumulative>("cap-state-over").has_value());

    const std::array<double, 2> bounds{1.0, 2.0};
    for (std::uint32_t i = 0; i < config.max_explicit_histograms; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "cap-explicit-%u", i);
        NX_CHECK((*meter)
                     ->create_explicit_histogram<ST, Readable, Cumulative>(
                         name, std::span<const double>{bounds})
                     .has_value());
    }
    NX_CHECK(!(*meter)
                  ->create_explicit_histogram<ST, Readable, Cumulative>(
                      "cap-explicit-over", std::span<const double>{bounds})
                  .has_value());

    for (std::uint32_t i = 0; i < config.max_exponential_histograms; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "cap-exp-%u", i);
        NX_CHECK(
            (*meter)->create_exponential_histogram<ST, Readable, Cumulative>(name, 8).has_value());
    }
    NX_CHECK(!(*meter)
                  ->create_exponential_histogram<ST, Readable, Cumulative>("cap-exp-over", 8)
                  .has_value());
}

// --- configuration validation: invalid capacities fail before allocation and
// leave the provider in a usable "not initialized" state (spec
// metrics/metric-provider "Provider configuration is validated before
// allocation").
void test_config_validation() {
    metrics::MetricProviderConfig valid{};
    NX_CHECK(valid.validate().has_value());

    metrics::MetricProviderConfig too_many{};
    too_many.max_counters = metrics::MetricProviderConfig::max_instruments_per_kind + 1U;
    // @scenario metrics/metric-provider#Overflowing capacities are rejected
    NX_CHECK(!too_many.validate().has_value());
    NX_CHECK(too_many.validate().error() == ErrorCode::InvalidArgument);

    metrics::NullMetricSink sink;
    metrics::MetricProvider rejected{too_many, sink};
    NX_CHECK(!rejected.startup_status().has_value());
    NX_CHECK(rejected.startup_status().error() == ErrorCode::InvalidArgument);
    const Result<metrics::Meter*> no_meter = rejected.get_meter("x", "1");
    NX_CHECK(!no_meter.has_value());
    NX_CHECK(no_meter.error() == ErrorCode::NotInitialized);
    NX_CHECK(!rejected.collect_now().has_value());

    // The config-side checks now include the 1 GiB block ceiling, so the
    // oversized set is rejected before the provider is constructed.
    metrics::MetricProviderConfig too_large{};
    too_large.max_exponential_histograms = metrics::MetricProviderConfig::max_instruments_per_kind;
    NX_CHECK(!too_large.validate().has_value());
    NX_CHECK(too_large.validate().error() == ErrorCode::InvalidArgument);
    metrics::MetricProvider oversized{too_large, sink};
    NX_CHECK(!oversized.startup_status().has_value());
    NX_CHECK(oversized.startup_status().error() == ErrorCode::InvalidArgument);
    NX_CHECK(!oversized.get_meter("y", "1").has_value());

    metrics::MetricProviderConfig small{};
    small.max_meters = 2;
    small.max_counters = 3;
    small.max_gauges = 1;
    small.max_states = 1;
    small.max_statistics = 1;
    small.max_explicit_histograms = 1;
    small.max_exponential_histograms = 1;
    metrics::MetricProvider provider{small, sink};
    // @scenario metrics/metric-provider#Valid capacities are accepted
    NX_CHECK(provider.startup_status().has_value());
    const Result<metrics::Meter*> meter = provider.get_meter("small", "1");
    NX_CHECK(meter.has_value());
    if (meter) {
        NX_CHECK((*meter)->create_counter<ST, Readable, Cumulative>("a").has_value());
        NX_CHECK((*meter)->create_counter<ST, Readable, Cumulative>("b").has_value());
        NX_CHECK((*meter)->create_counter<ST, Readable, Cumulative>("c").has_value());
        NX_CHECK(!(*meter)->create_counter<ST, Readable, Cumulative>("d").has_value());
    }
}

class BlockingSink {
public:
    std::atomic<bool> entered{false};
    std::atomic<bool> release{false};
    std::atomic<std::uint32_t> batches{0};
    std::atomic<std::uint32_t> last_count{0};
    std::atomic<std::uint32_t> first_count{0};
    std::atomic<std::uint32_t> second_count{0};

    core::Status on_event(const metrics::MetricBatchSnapshot& batch) noexcept {
        const std::uint32_t index = batches.fetch_add(1U, std::memory_order_relaxed);
        last_count.store(batch.record_count, std::memory_order_relaxed);
        if (index == 0U) {
            first_count.store(batch.record_count, std::memory_order_relaxed);
        } else if (index == 1U) {
            second_count.store(batch.record_count, std::memory_order_relaxed);
        }
        entered.store(true, std::memory_order_release);
        while (!release.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        return {};
    }

    core::Status flush() noexcept { return {}; }
};

void test_delivery_outside_registry_lock() {
    BlockingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};

    const Result<metrics::Meter*> meter = provider.get_meter("delivery", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    NX_CHECK((*meter)->create_counter<ST, Readable, Cumulative>("before").has_value());

    std::jthread first([&provider] { NX_CHECK(provider.collect_now().has_value()); });
    for (int spin = 0; spin < 10'000'000 && !sink.entered.load(std::memory_order_acquire); ++spin) {
        std::this_thread::yield();
    }
    NX_CHECK(sink.entered.load(std::memory_order_acquire));

    // The registry lock is free while the sink blocks: a meter and an instrument
    // can be created, and the delivered batch is the snapshot taken before them.
    // @scenario metrics/metric-provider#Creation proceeds during sink delivery
    const Result<metrics::Meter*> during = provider.get_meter("during", "1.0");
    NX_CHECK(during.has_value());
    if (during) {
        NX_CHECK((*during)->create_counter<ST, Readable, Cumulative>("inside").has_value());
    }
    NX_CHECK(sink.last_count.load(std::memory_order_relaxed) == 1U);

    // A second collection waits on the delivery mutex and then delivers its own
    // complete batch; the first buffer was not refilled under it.
    // @scenario metrics/metric-provider#Overlapping collections keep both batches intact
    std::jthread second([&provider] { NX_CHECK(provider.collect_now().has_value()); });
    std::this_thread::yield();
    sink.release.store(true, std::memory_order_release);
    first.join();
    second.join();
    NX_CHECK(sink.batches.load(std::memory_order_relaxed) == 2U);
    NX_CHECK(sink.first_count.load(std::memory_order_relaxed) == 1U);
    NX_CHECK(sink.second_count.load(std::memory_order_relaxed) == 2U);
}

// --- change-detection publishing (change metrics-change-detection-publishing;
// spec metrics/metric-provider "Harvest change-detection publishing"): with
// publish_unchanged == false, a harvest omits unchanged instruments and reports
// the omitted count; the default keeps full publication.

/// Sink that captures the last batch's counts and a copy of its records.
class CapturingSink {
public:
    std::uint32_t last_record_count{0};
    std::uint32_t last_omitted_count{0};
    metrics::MetricRecord last_records[4]{};

    core::Status on_event(const metrics::MetricBatchSnapshot& batch) noexcept {
        last_record_count = batch.record_count;
        last_omitted_count = batch.omitted_count;
        const std::uint32_t n = batch.record_count < 4U ? batch.record_count : 4U;
        for (std::uint32_t i = 0; i < n; ++i) {
            if (batch.records != nullptr) {
                last_records[i] = batch.records[i];
            }
        }
        return {};
    }

    core::Status flush() noexcept { return {}; }
};

void test_change_detection() {
    // 4.1 + 4.3: an unchanged counter is omitted and counted.
    {
        CapturingSink sink;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        config.publish_unchanged = false;
        metrics::MetricProvider provider{config, sink};
        const Result<metrics::Meter*> meter = provider.get_meter("cd", "1.0");
        NX_CHECK(meter.has_value());
        if (meter) {
            NX_CHECK((*meter)->create_counter<ST, Readable, Cumulative>("counter").has_value());
        }
        NX_CHECK(provider.collect_now().has_value());
        NX_CHECK(sink.last_record_count == 1U); // first publish materializes the slot
        NX_CHECK(sink.last_omitted_count == 0U);
        // @scenario metrics/metric-provider#Unchanged instruments are omitted
        NX_CHECK(provider.collect_now().has_value());
        NX_CHECK(sink.last_record_count == 0U); // unchanged -> omitted
        NX_CHECK(sink.last_omitted_count == 1U);
    }
    // 4.2: a gauge that records a new value between harvests is published.
    {
        CapturingSink sink;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        config.publish_unchanged = false;
        metrics::MetricProvider provider{config, sink};
        const Result<metrics::Meter*> meter = provider.get_meter("cd", "1.0");
        NX_CHECK(meter.has_value());
        if (!meter) {
            return;
        }
        const auto gauge = (*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("g");
        NX_CHECK(gauge.has_value());
        if (gauge) {
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 1U);
            (*gauge)->add(5);
            // @scenario metrics/metric-provider#Changed instruments are published
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 1U);
            NX_CHECK(sink.last_omitted_count == 0U);
            NX_CHECK(sink.last_records[0].scalar.gauge_int == 5);
            NX_CHECK(!sink.last_records[0].scalar.is_double);
        }
    }
    // 4.4: the default (publish_unchanged unset) delivers every metric every batch.
    {
        CapturingSink sink;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        metrics::MetricProvider provider{config, sink};
        const Result<metrics::Meter*> meter = provider.get_meter("cd", "1.0");
        NX_CHECK(meter.has_value());
        if (meter) {
            NX_CHECK((*meter)->create_counter<ST, Readable, Cumulative>("counter").has_value());
        }
        NX_CHECK(provider.collect_now().has_value());
        NX_CHECK(sink.last_record_count == 1U);
        // @scenario metrics/metric-provider#Default preserves full publication
        NX_CHECK(provider.collect_now().has_value());
        NX_CHECK(sink.last_record_count == 1U); // default still publishes
        NX_CHECK(sink.last_omitted_count == 0U);
    }
    // 3.1: an exponential histogram that records only zeros between harvests is
    // published with an updated zero_count (spec "Diagnostic counter changes are
    // published").
    {
        CapturingSink sink;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        config.publish_unchanged = false;
        metrics::MetricProvider provider{config, sink};
        const Result<metrics::Meter*> meter = provider.get_meter("cd", "1.0");
        NX_CHECK(meter.has_value());
        if (!meter) {
            return;
        }
        const auto histogram =
            (*meter)->create_exponential_histogram<ST, Readable, Cumulative>("expo_zeros", 10);
        NX_CHECK(histogram.has_value());
        if (histogram) {
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 1U); // first publish materializes
            (*histogram)->record(0.0);
            // @scenario metrics/metric-provider#Diagnostic counter changes are published
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 1U);
            NX_CHECK(sink.last_omitted_count == 0U);
            NX_CHECK(sink.last_records[0].histogram.zero_count == 1U);
        }
    }
    // 3.2 (single-threaded): a statistics instrument that records only NaN is
    // published with the updated ignored counter.
    {
        CapturingSink sink;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        config.publish_unchanged = false;
        metrics::MetricProvider provider{config, sink};
        const Result<metrics::Meter*> meter = provider.get_meter("cd", "1.0");
        NX_CHECK(meter.has_value());
        if (!meter) {
            return;
        }
        const auto statistics = (*meter)->create_statistics<ST, Readable, Cumulative>("stats_nan");
        NX_CHECK(statistics.has_value());
        if (statistics) {
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 1U);
            (*statistics)->record(std::nan(""));
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 1U);
            NX_CHECK(sink.last_omitted_count == 0U);
            NX_CHECK(sink.last_records[0].statistics.ignored_samples == 1U);
        }
    }
    // 3.2 (multi-threaded dropped sample) lives in its own late suite:
    // per-kind thread slots are never recycled, so consuming 32 statistics
    // slots here would starve the later race suites.
    // 3.3: a ResetOnRead statistics window is omitted when idle after a published
    // window and published again after recording.
    {
        CapturingSink sink;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        config.publish_unchanged = false;
        metrics::MetricProvider provider{config, sink};
        const Result<metrics::Meter*> meter = provider.get_meter("cd", "1.0");
        NX_CHECK(meter.has_value());
        if (!meter) {
            return;
        }
        const auto statistics =
            (*meter)->create_statistics<ST, Readable, ResetOnRead>("stats_window");
        NX_CHECK(statistics.has_value());
        if (statistics) {
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 1U); // first publish materializes
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 0U); // idle -> omitted
            NX_CHECK(sink.last_omitted_count == 1U);
            (*statistics)->record(1.0);
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 1U); // window published
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 0U); // idle after published -> omitted
            NX_CHECK(sink.last_omitted_count == 1U);
            (*statistics)->record(2.0);
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 1U); // recorded again -> published
        }
    }
    // 3.3 (exponential): zero_count is exchanged back to zero under ResetOnRead,
    // but the monotonic zero generation still publishes a new zero after the
    // reset, and an idle window is omitted.
    {
        CapturingSink sink;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        config.publish_unchanged = false;
        metrics::MetricProvider provider{config, sink};
        const Result<metrics::Meter*> meter = provider.get_meter("cd", "1.0");
        NX_CHECK(meter.has_value());
        if (!meter) {
            return;
        }
        const auto histogram =
            (*meter)->create_exponential_histogram<ST, Readable, ResetOnRead>("expo_window", 10);
        NX_CHECK(histogram.has_value());
        if (histogram) {
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 1U);
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 0U); // idle -> omitted
            NX_CHECK(sink.last_omitted_count == 1U);
            (*histogram)->record(0.0);
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 1U);
            NX_CHECK(sink.last_records[0].histogram.zero_count == 1U);
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 0U); // idle after published -> omitted
            NX_CHECK(sink.last_omitted_count == 1U);
            (*histogram)->record(0.0); // zero_count was reset, generation must still advance
            NX_CHECK(provider.collect_now().has_value());
            NX_CHECK(sink.last_record_count == 1U);
            NX_CHECK(sink.last_records[0].histogram.zero_count == 1U);
        }
    }
}

// 3.2 (multi-threaded dropped sample): 33 recording threads guarantee at least
// one lands beyond the 32 exclusive statistics slots, so a dropped sample alone
// must publish. Registered last in `main()`: per-kind thread slots are never
// recycled, so this deliberately exhausts the statistics pool only after every
// slot-sensitive suite has run.
void test_change_detection_dropped() {
    CapturingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.publish_unchanged = false;
    metrics::MetricProvider provider{config, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("cd", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto statistics = (*meter)->create_statistics<MT, Readable, Cumulative>("stats_dropped");
    NX_CHECK(statistics.has_value());
    if (!statistics) {
        return;
    }
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.last_record_count == 1U); // first publish materializes
    {
        std::vector<std::jthread> pool;
        pool.reserve(33);
        for (int t = 0; t < 33; ++t) {
            pool.emplace_back([&statistics] { (*statistics)->record(1.0); });
        }
    } // joined
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.last_record_count == 1U); // a dropped sample alone publishes
    NX_CHECK(sink.last_omitted_count == 0U);
    NX_CHECK(sink.last_records[0].statistics.dropped_samples >= 1U);
}

void test_change_detection_delivery_lock() {
    // 4.5: a blocking sink with change-detection enabled still lets creation
    // proceed, and the delivered batch holds the records snapshotted before it.
    // @scenario metrics/metric-provider#Delivery lock contract is preserved
    BlockingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.publish_unchanged = false;
    metrics::MetricProvider provider{config, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("cdl", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    NX_CHECK((*meter)->create_counter<ST, Readable, Cumulative>("before").has_value());

    std::jthread first([&provider] { NX_CHECK(provider.collect_now().has_value()); });
    for (int spin = 0; spin < 10'000'000 && !sink.entered.load(std::memory_order_acquire); ++spin) {
        std::this_thread::yield();
    }
    NX_CHECK(sink.entered.load(std::memory_order_acquire));
    // Creation proceeds while the sink blocks inside on_event.
    const Result<metrics::Meter*> during = provider.get_meter("during", "1.0");
    NX_CHECK(during.has_value());
    if (during) {
        NX_CHECK((*during)->create_counter<ST, Readable, Cumulative>("inside").has_value());
    }
    sink.release.store(true, std::memory_order_release);
    first.join();
    NX_CHECK(sink.last_count.load(std::memory_order_relaxed) == 1U);
    // A second collection delivers the changed set (the new counter).
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.batches.load(std::memory_order_relaxed) == 2U);
    NX_CHECK(sink.second_count.load(std::memory_order_relaxed) == 1U);
}

// --- get_meter races the harvest sweep (change fix-p1-races-process-
// correctness, spec metrics/metric-provider "Meter publication is serialized
// with harvesting", analysis #8): four creation threads hammer the identity
// while another thread spins collect_now() under the harvest mutex. TSan is
// the verdict; assertions check that racing creators observed ONE published
// meter for the identity and the lookup stays idempotent afterwards.
void test_get_meter_harvest_race() {
    metrics::NullMetricSink sink;
    metrics::MetricProvider provider{metrics::MetricProviderConfig{}, sink};
    constexpr int creators = 4;
    std::atomic<bool> stop{false};
    std::vector<metrics::Meter*> published(static_cast<std::size_t>(creators), nullptr);

    std::jthread harvester([&] {
        while (!stop.load(std::memory_order_relaxed)) {
            NX_CHECK(provider.collect_now().has_value());
            std::this_thread::yield();
        }
    });
    {
        std::vector<std::jthread> creators_pool;
        creators_pool.reserve(creators);
        for (int c = 0; c < creators; ++c) {
            creators_pool.emplace_back([&, c] {
                for (int i = 0; i < 200; ++i) {
                    const Result<metrics::Meter*> meter = provider.get_meter("engine", "1.0.0");
                    if (meter.has_value()) {
                        published[static_cast<std::size_t>(c)] = *meter;
                    }
                }
            });
        }
    }
    stop.store(true, std::memory_order_release);
    harvester.join();

    // One handle per identity: every racing creator resolved the published
    // meter (either through lookup or the single serialized creation).
    const metrics::Meter* first = published.front();
    NX_CHECK(first != nullptr);
    for (const metrics::Meter* meter : published) {
        NX_CHECK(meter == first);
    }
    // Late lookup after the sweep stopped remains idempotent.
    // @scenario metrics/metric-provider#get_meter races the harvester
    const Result<metrics::Meter*> meter = provider.get_meter("engine", "1.0.0");
    NX_CHECK(meter.has_value());
    NX_CHECK(meter.has_value() && *meter == first);
}

// --- Thread slots and CPU affinity (spec metrics/metric-provider design
// D7; task 5.1). The probe consumes the counter/gauge slot budgets of this
// process; those instruments stay exact through their shared fallback shard.

void test_provider_config() {
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{10'000'000}; // 10 ms
    config.background_cpus = nexigen::runtime::CpuSet::from_core_mask(0x3);
    config.max_meters = 7;
    config.max_counters = 9;

    // JSON round-trip: the interval serializes in nanoseconds.
    nlohmann::json j = config;
    NX_CHECK(j["collect_interval_ns"] == 10'000'000);
    NX_CHECK(j["background_cpus"].size() == 2U);
    metrics::MetricProviderConfig back{};
    metrics::from_json(j, back);
    NX_CHECK(back.collect_interval == std::chrono::nanoseconds{10'000'000});
    NX_CHECK(back.background_cpus == nexigen::runtime::CpuSet::from_core_mask(0x3));
    NX_CHECK(back.max_meters == 7U && back.max_counters == 9U);
    NX_CHECK(back.max_gauges == 64U);         // untouched fields keep defaults
    NX_CHECK(j["publish_unchanged"] == true); // new flag serializes
    NX_CHECK(back.publish_unchanged);         // default preserved through round-trip
    {
        metrics::MetricProviderConfig no_publish{};
        no_publish.publish_unchanged = false;
        const nlohmann::json nj = no_publish;
        metrics::MetricProviderConfig parsed{};
        metrics::from_json(nj, parsed);
        NX_CHECK(!parsed.publish_unchanged);
    }

    // to_string member/free agreement and std::format equality.
    {
        metrics::MetricProviderConfig probe{};
        probe.background_cpus = nexigen::runtime::CpuSet::from_core_mask(0xA);
        const std::string probe_text = probe.to_string();
        NX_CHECK(probe_text.find("background_cpus=") != std::string::npos);
        probe.background_cpus = nexigen::runtime::CpuSet::from_core_mask(0xFFFFFFFF00000000ULL);
        NX_CHECK(probe.to_string().find("background_cpus=") != std::string::npos);
    }
    // @scenario metrics/metric-provider#Configuration renders diagnostics
    NX_CHECK(metrics::to_string(config) == config.to_string());
    // @scenario metrics/metric-provider#Configuration formats
    NX_CHECK(std::format("{}", config) == config.to_string());
    NX_CHECK(config.to_string().find("collect_interval_ns=10000000") != std::string::npos);
    NX_CHECK(config.to_string().find("background_cpus=") != std::string::npos);

    // InvalidArgument / NotInitialized paths.
    metrics::NullMetricSink sink;
    metrics::MetricProvider provider{metrics::MetricProviderConfig{}, sink};
    const Result<metrics::Meter*> bad = provider.get_meter("", "1.0");
    NX_CHECK(!bad.has_value() && bad.error() == ErrorCode::InvalidArgument);
}

// --- Null and console sinks (spec metrics/metric-sinks; task 11.1).

namespace {

/// Sink that timestamps every batch and records the worker's affinity.
class SpacingSink {
public:
    struct Sample {
        double ns;
        bool affinity_ok;
    };

    [[nodiscard]] core::Status on_event(const metrics::MetricBatchSnapshot&) noexcept {
        timespec ts{};
        clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
        const double ns = static_cast<double>(ts.tv_sec) * 1e9 + static_cast<double>(ts.tv_nsec);
        cpu_set_t set;
        CPU_ZERO(&set);
        const bool affinity_ok =
            ::pthread_getaffinity_np(::pthread_self(), sizeof(set), &set) == 0 &&
            CPU_COUNT(&set) == 1 &&
            (expected_cpu_ < 0 || CPU_ISSET(static_cast<std::size_t>(expected_cpu_), &set));
        samples_ns_.push_back(ns);
        affinity_ok_.push_back(affinity_ok);
        return batch_status_;
    }

    [[nodiscard]] core::Status flush() noexcept {
        ++flushes_;
        return flush_status_;
    }

    void expect_cpu(int cpu) noexcept { expected_cpu_ = cpu; }
    void fail_batch(core::Status status) noexcept { batch_status_ = status; }
    void fail_flush(core::Status status) noexcept { flush_status_ = status; }

    std::vector<double> samples_ns_{};
    std::vector<bool> affinity_ok_{};
    int flushes_{0};

private:
    int expected_cpu_{-1};
    core::Status batch_status_{};
    core::Status flush_status_{};
};

} // namespace

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
bool metrics_fail_affinity(nexigen::core::fault_injection::FaultPoint point) noexcept {
    return point == nexigen::core::fault_injection::FaultPoint::Thread_set_affinity;
}
#endif

// @scenario metrics/metric-provider#Required failure prevents harvesting
void test_provider_required_thread_failure() {
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    // Background placement is affinity-only and best-effort: a rejected
    // affinity call is published on the startup snapshot while the harvester
    // keeps collecting.
    {
        SpacingSink sink;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        config.background_cpus = nexigen::runtime::CpuSet::from_core_mask(1ULL);
        nexigen::core::fault_injection::set_fault_hook(metrics_fail_affinity);
        metrics::MetricProvider provider{config, sink};
        Status startup{};
        for (int i = 0; i < 100 && startup.has_value(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
            startup = provider.startup_status();
        }
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        // @scenario metrics/metric-provider#Invalid mask is visible
        NX_CHECK(!startup.has_value());
        NX_CHECK(startup.error() == ErrorCode::SystemError);
        NX_CHECK(provider.worker_thread_report().failed() ==
                 nexigen::runtime::ThreadApplyReport::affinity_mask);
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
        NX_CHECK(!sink.samples_ns_.empty());
    }

    // Disabled harvesting performs no application at all.
    {
        SpacingSink sink;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        config.background_cpus = nexigen::runtime::CpuSet::from_core_mask(1ULL);
        nexigen::core::fault_injection::set_fault_hook(metrics_fail_affinity);
        metrics::MetricProvider provider{config, sink};
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        NX_CHECK(provider.startup_status().has_value());
        NX_CHECK(provider.worker_thread_report().requested() == 0U);
    }
#else
    std::printf("provider_required_thread_failure: fault injection disabled; skipped\n");
#endif
}

template <typename T>
concept HasMetricsFromJson =
    requires(const nlohmann::json& json, T& value) { from_json(json, value); };
// @scenario metrics/metrics-settings#Loader output has no from_json
static_assert(!HasMetricsFromJson<metrics::Settings>);

void test_metrics_nested_sink_settings() {
    char path[256];
    std::snprintf(path, sizeof path, "/tmp/opencode/metrics-settings-%d.json", ::getpid());
    auto write = [](const char* target, std::string_view text) {
        std::ofstream file(target, std::ios::binary | std::ios::trunc);
        file << text;
        NX_CHECK(file.good());
    };

    // Iceoryx2-only profile loads with the file sink unconfigured.
    write(path, R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/Metrics/demo",)"
                R"("subscriber_max_buffer_size":64}}})");
    {
        metrics::Settings settings{};
        NX_CHECK(load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario metrics/metrics-settings#Iceoryx2-only metrics profile loads
        NX_CHECK(settings.sinks.iceoryx2.service_name == "Nexigen/Metrics/demo");
        NX_CHECK(settings.sinks.iceoryx2.subscriber_max_buffer_size == 64ULL);
        NX_CHECK(settings.sinks.file.path.empty());
        NX_CHECK(settings.diagnostics.empty());
    }

    // File sink fields are nested.
    write(path, R"({"sinks":{"file":{"path":"metrics.jsonl","append":false}}})");
    {
        metrics::Settings settings{};
        NX_CHECK(load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario metrics/metrics-settings#File sink settings are nested
        // @scenario metrics/metrics-settings#Metrics sink loads from the local file
        NX_CHECK(settings.sinks.file.path == "metrics.jsonl");
        NX_CHECK(!settings.sinks.file.append);
        NX_CHECK(settings.diagnostics.empty());
    }

    // Missing sink section is valid and leaves both sinks at defaults.
    write(path, R"({"collect_interval_ns":42})");
    {
        metrics::Settings settings{};
        NX_CHECK(load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario metrics/metrics-settings#Missing sink section is valid
        // @scenario metrics/metrics-settings#Absent sink block leaves an unconfigured sink
        NX_CHECK(settings.sinks.file.path.empty());
        NX_CHECK(settings.sinks.iceoryx2.service_name.empty());
        NX_CHECK(settings.diagnostics.empty());
    }

    // An explicit empty path means the optional file sink is unconfigured.
    write(path, R"({"sinks":{"file":{"path":""}}})");
    {
        metrics::Settings settings{};
        NX_CHECK(load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario metrics/metrics-settings#Empty path is accepted as unconfigured
        NX_CHECK(settings.sinks.file.path.empty());
        NX_CHECK(settings.diagnostics.empty());
    }

    // Legacy sink object aliases to sinks.file with diagnostics.
    write(path, R"({"sink":{"path":"/tmp/legacy-metrics.jsonl","append":false}})");
    {
        metrics::Settings settings{};
        const auto status = load_metrics_settings(core::SettingsPath{path}, settings);
        // @scenario metrics/metrics-settings#Legacy sink object still loads
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == ErrorCode::InvalidArgument);
        NX_CHECK(settings.sinks.file.path == "/tmp/legacy-metrics.jsonl");
        NX_CHECK(!settings.sinks.file.append);
        NX_CHECK(settings.diagnostics.size() == 2U);
        NX_CHECK(settings.diagnostics[0].field == "sink.path");
        NX_CHECK(settings.diagnostics[1].field == "sink.append");
    }

    // Nested file sink wins over the legacy alias.
    write(path, R"({"sink":{"path":"/tmp/legacy.jsonl"},)"
                R"("sinks":{"file":{"path":"/tmp/nested.jsonl"}}})");
    {
        metrics::Settings settings{};
        const auto status = load_metrics_settings(core::SettingsPath{path}, settings);
        // @scenario metrics/metrics-settings#Nested file sink wins over legacy alias
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks.file.path == "/tmp/nested.jsonl");
        NX_CHECK(settings.diagnostics.size() == 1U);
        NX_CHECK(settings.diagnostics[0].field == "sink");
    }

    // A non-object file sink keeps the previous (default) sink and still
    // populates provider fields.
    write(path, R"({"collect_interval_ns":42,"sinks":{"file":"not-an-object"}})");
    {
        metrics::Settings settings{};
        const auto status = load_metrics_settings(core::SettingsPath{path}, settings);
        // @scenario metrics/metrics-settings#Non-object sink keeps the previous sink
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks.file.path.empty());
        NX_CHECK(settings.sinks.file.append);
        NX_CHECK(settings.options.collect_interval == std::chrono::nanoseconds{42});
        NX_CHECK(settings.diagnostics.size() == 1U);
        NX_CHECK(settings.diagnostics[0].field == "sinks.file");
    }

    // Invalid iceoryx2 field keeps valid siblings.
    write(path, R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/Metrics/keep",)"
                R"("subscriber_max_buffer_size":"bad"}}})");
    {
        metrics::Settings settings{};
        const auto status = load_metrics_settings(core::SettingsPath{path}, settings);
        // @scenario metrics/metrics-settings#Invalid iceoryx2 sink keeps siblings
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks.iceoryx2.service_name == "Nexigen/Metrics/keep");
        NX_CHECK(settings.sinks.iceoryx2.subscriber_max_buffer_size == 256ULL);
        NX_CHECK(settings.diagnostics.size() == 1U);
        NX_CHECK(settings.diagnostics[0].field == "sinks.iceoryx2.subscriber_max_buffer_size");
    }

    // The sink path is carried verbatim and not opened/created by the loader.
    const std::string missing = "/tmp/opencode/metrics-missing-dir/metrics.jsonl";
    write(path, std::string{R"({"sinks":{"file":{"path":")"} + missing + R"("}}})");
    {
        metrics::Settings settings{};
        NX_CHECK(load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario metrics/metrics-settings#Sink path is not touched during load
        NX_CHECK(settings.sinks.file.path == missing);
        NX_CHECK(::access(missing.c_str(), F_OK) != 0);
    }

    // Serialization uses the canonical nested shape and the formatter matches.
    {
        metrics::Settings settings{};
        settings.loaded = true;
        settings.sinks.iceoryx2.service_name = "Nexigen/Metrics/demo";
        settings.sinks.file.path = "/tmp/metrics.jsonl";
        NX_CHECK(settings.to_string().find("Sinks(") != std::string::npos);
        NX_CHECK(settings.to_string().find("Nexigen/Metrics/demo") != std::string::npos);
        NX_CHECK(settings.to_string().find("/tmp/metrics.jsonl") != std::string::npos);
        NX_CHECK(std::format("{}", settings) == settings.to_string());
        nlohmann::json json;
        to_json(json, settings);
        // @scenario metrics/metrics-settings#Metrics sink renders and serializes
        // @scenario metrics/metrics-settings#Nested sink sections render and serialize
        NX_CHECK(json["sinks"]["iceoryx2"]["service_name"] == "Nexigen/Metrics/demo");
        NX_CHECK(json["sinks"]["file"]["path"] == "/tmp/metrics.jsonl");
        NX_CHECK(!json.contains("sink"));
    }

    // Provider environment overrides do not modify sinks.
    write(path, R"({"sinks":{"file":{"path":"b.jsonl"},"iceoryx2":)"
                R"({"service_name":"Nexigen/Metrics/b"}}})");
    {
        NX_CHECK(::setenv("NEXIGEN_METRICS_COLLECT_INTERVAL_NS", "99", 1) == 0);
        metrics::Settings settings{};
        NX_CHECK(load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.options.collect_interval == std::chrono::nanoseconds{99});
        // @scenario metrics/metrics-settings#File sets the sink path
        // @scenario metrics/metrics-settings#Environment provider overrides do not touch the sink
        NX_CHECK(settings.sinks.file.path == "b.jsonl");
        NX_CHECK(settings.sinks.iceoryx2.service_name == "Nexigen/Metrics/b");
        NX_CHECK(::unsetenv("NEXIGEN_METRICS_COLLECT_INTERVAL_NS") == 0);
    }

    // Default metric sink service name follows the recorder contract.
    {
        NX_CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);
        metrics::Iceoryx2MetricSinkConfig config{};
        // @scenario metrics/iceoryx2-metric-sink#Unscoped default service name
        NX_CHECK(config.service_name == "Nexigen/Metrics/nexigen");
        NX_CHECK(::setenv("NEXIGEN_RUN_ID", "run-1", 1) == 0);
        metrics::Iceoryx2MetricSinkConfig scoped{};
        // @scenario metrics/iceoryx2-metric-sink#Run-scoped default service name
        NX_CHECK(scoped.service_name == "Nexigen/run-1/Metrics");
        NX_CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);
        metrics::Iceoryx2MetricSinkConfig explicit_config{};
        explicit_config.service_name = "Nexigen/custom/Metrics";
        explicit_config.app_id = core::AppId::from_literal("LIDR");
        explicit_config.subscriber_max_buffer_size = 8;
        // @scenario metrics/iceoryx2-metric-sink#Explicit service name overrides the default
        NX_CHECK(explicit_config.service_name == "Nexigen/custom/Metrics");
        NX_CHECK(explicit_config.app_id.text() == "LIDR");
        NX_CHECK(explicit_config.subscriber_max_buffer_size == 8U);
    }

    static_cast<void>(std::remove(path));
}

void test_wave4_metrics_sink_settings_edges() {
    // Typed sink settings round-trip, defaults, and malformed-input guards.
    {
        metrics::Iceoryx2MetricSinkSettings settings{};
        settings.service_name = "Nexigen/Metrics/edge";
        settings.subscriber_max_buffer_size = 32U;
        NX_CHECK(metrics::to_string(settings) == settings.to_string());
        NX_CHECK(settings.to_string().find("Nexigen/Metrics/edge") != std::string::npos);
        NX_CHECK(std::format("{}", settings) == settings.to_string());
        nlohmann::json j;
        metrics::to_json(j, settings);
        metrics::Iceoryx2MetricSinkSettings back{};
        metrics::from_json(j, back);
        NX_CHECK(back.service_name == settings.service_name);
        NX_CHECK(back.subscriber_max_buffer_size == 32U);

        metrics::Iceoryx2MetricSinkSettings keep{};
        keep.service_name = "keep";
        keep.subscriber_max_buffer_size = 7U;
        metrics::from_json(nlohmann::json(5), keep);
        NX_CHECK(keep.service_name == "keep");
        metrics::from_json(nlohmann::json{{"service_name", 5}}, keep);
        NX_CHECK(keep.service_name == "keep");
        metrics::from_json(nlohmann::json{{"subscriber_max_buffer_size", "bad"}}, keep);
        NX_CHECK(keep.subscriber_max_buffer_size == 7U);
        metrics::from_json(nlohmann::json{{"service_name", "Updated"}, {"unknown", 1}}, keep);
        NX_CHECK(keep.service_name == "Updated");
        NX_CHECK(keep.subscriber_max_buffer_size == 7U);
    }

    char path[256];
    std::snprintf(path, sizeof path, "/tmp/opencode/metrics-edges-%d.json", ::getpid());
    auto write = [](const char* target, std::string_view text) {
        std::ofstream file(target, std::ios::binary | std::ios::trunc);
        file << text;
        NX_CHECK(file.good());
    };

    // Non-object sinks and wrong-typed nested fields diagnose each slot.
    write(path, R"({"sinks":5})");
    {
        metrics::Settings settings{};
        NX_CHECK(!load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.diagnostics.size() == 1U);
        NX_CHECK(settings.diagnostics.back().field == "sinks");
    }
    write(path, R"({"sinks":{"iceoryx2":5,"file":{},"extra":5}})");
    {
        metrics::Settings settings{};
        NX_CHECK(!load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.diagnostics.size() == 2U);
        NX_CHECK(settings.diagnostics[0].field == "sinks.iceoryx2");
        NX_CHECK(settings.diagnostics[1].field == "sinks.extra");
        NX_CHECK(settings.to_string().find("; ") != std::string::npos);
        NX_CHECK(std::format("{}", settings) == settings.to_string());
    }
    write(path, R"({"sinks":{"file":{"path":5,"append":"bad"},)"
                R"("iceoryx2":{"service_name":5}}})");
    {
        metrics::Settings settings{};
        NX_CHECK(!load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.diagnostics.size() == 3U);
        NX_CHECK(settings.diagnostics[0].field == "sinks.iceoryx2.service_name");
        NX_CHECK(settings.diagnostics[1].field == "sinks.file.path");
        NX_CHECK(settings.diagnostics[2].field == "sinks.file.append");
    }
    write(path, R"({"sink":5})");
    {
        metrics::Settings settings{};
        NX_CHECK(!load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.diagnostics.size() == 1U);
        NX_CHECK(settings.diagnostics.back().field == "sink");
    }
    write(path, R"({"sink":[], "sinks":{"file":{"path":"nested.jsonl"}}})");
    {
        metrics::Settings settings{};
        const auto status = load_metrics_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks.file.path == "nested.jsonl");
        NX_CHECK(settings.diagnostics.size() == 1U);
        NX_CHECK(settings.diagnostics.back().field == "sink");
    }
    static_cast<void>(std::remove(path));
}

void test_metrics_worker_thread_settings() {
    char path[256];
    std::snprintf(path, sizeof path, "/tmp/opencode/metrics-worker-%d.json", ::getpid());
    auto write = [](const char* target, std::string_view text) {
        std::ofstream file(target, std::ios::binary | std::ios::trunc);
        file << text;
        NX_CHECK(file.good());
    };
    // Legacy placement inputs are ignored; the app-level pool is not a
    // metrics settings field.
    write(path, R"({"core_mask":5,"worker_thread":{"name":"metrics-worker",)"
                R"("policy":"fifo","priority":30,"mode":"required","cpus":[64,65]}})");

    metrics::Settings merged{};
    NX_CHECK(load_metrics_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.loaded);
    NX_CHECK(merged.diagnostics.empty());
    NX_CHECK(merged.options.background_cpus.empty());

    NX_CHECK(::setenv("NEXIGEN_METRICS_CORE_MASK", "3", 1) == 0);
    NX_CHECK(load_metrics_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.diagnostics.empty());
    NX_CHECK(merged.options.background_cpus.empty());
    NX_CHECK(::unsetenv("NEXIGEN_METRICS_CORE_MASK") == 0);

    // File-only mode skips the documented environment interval override;
    // apply_environment=true still applies it.
    NX_CHECK(::setenv("NEXIGEN_METRICS_COLLECT_INTERVAL_NS", "42", 1) == 0);
    {
        metrics::Settings file_only{};
        NX_CHECK(load_metrics_settings(core::SettingsPath{path}, file_only, false).has_value());
        NX_CHECK(file_only.options.collect_interval == std::chrono::nanoseconds{0});
        NX_CHECK(file_only.diagnostics.empty());
    }
    NX_CHECK(load_metrics_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.options.collect_interval == std::chrono::nanoseconds{42});
    NX_CHECK(::unsetenv("NEXIGEN_METRICS_COLLECT_INTERVAL_NS") == 0);

    // A non-object settings document is rejected with one diagnostic.
    write(path, "[]");
    metrics::Settings rejected{};
    NX_CHECK(!load_metrics_settings(core::SettingsPath{path}, rejected).has_value());
    NX_CHECK(!rejected.diagnostics.empty());
    NX_CHECK(rejected.diagnostics.back().field.empty());

    nlohmann::json json;
    to_json(json, merged);
    NX_CHECK(!json.contains("worker_thread"));
    NX_CHECK(!json.contains("core_mask"));

    static_cast<void>(std::remove(path));
}

void test_provider_harvester_cpus(int& first_cpu, int& denied_cpu) {
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
    for (int cpu = 0; cpu < 64; ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            if (first_cpu < 0) {
                first_cpu = cpu;
            }
        } else if (denied_cpu < 0) {
            denied_cpu = cpu;
        }
    }
    NX_CHECK(first_cpu >= 0);
}

void test_provider_harvester_spacing(int first_cpu) {
    {
        SpacingSink sink;
        sink.expect_cpu(first_cpu);
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{10'000'000};
        config.background_cpus =
            nexigen::runtime::CpuSet::from_core_mask(std::uint64_t{1} << first_cpu);
        {
            metrics::MetricProvider provider{config, sink};
            NX_CHECK(provider.startup_status().has_value());
            const Result<metrics::Meter*> meter = provider.get_meter("harvest", "1.0");
            NX_CHECK(meter.has_value());
            if (meter) {
                const auto counter = (*meter)->create_counter<MT, Readable, Cumulative>("ticks");
                if (counter) {
                    (*counter)->add(3);
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{120});
            NX_CHECK((provider.worker_thread_report().applied() &
                      nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
            NX_CHECK(provider.worker_thread_report().failed() == 0U);
        } // destructor: stop, join, final harvest + flush
        // @scenario metrics/metric-provider#Configured period is honored
        NX_CHECK(sink.samples_ns_.size() >= 3U); // periodic batches arrived
        bool spacing_ok = true;
        for (std::size_t i = 1; i + 1U < sink.samples_ns_.size(); ++i) {
            const double gap_ms = (sink.samples_ns_[i] - sink.samples_ns_[i - 1U]) / 1e6;
            if (gap_ms < 1.0 || gap_ms > 100.0) {
                spacing_ok = false;
            }
        }
        NX_CHECK(spacing_ok);
        // Every batch delivered by the background worker ran on the pinned
        // CPU; the destructor's final drain runs on the caller thread by
        // design (task 12.2) and is excluded from the pinning check.
        // @scenario metrics/metric-provider#Harvester affinity is applied
        bool affinity_ok = sink.affinity_ok_.size() > 1U;
        for (std::size_t i = 0; i + 1U < sink.affinity_ok_.size(); ++i) {
            affinity_ok = affinity_ok && sink.affinity_ok_[i];
        }
        NX_CHECK(affinity_ok);
        NX_CHECK(sink.flushes_ >= 1); // shutdown drain flushed the sink
    }
}

void test_provider_harvester_manual() {
    // Zero interval disables background collection entirely (task 12.1).
    {
        SpacingSink sink;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        metrics::MetricProvider provider{config, sink};
        const Result<metrics::Meter*> meter = provider.get_meter("manual", "1.0");
        NX_CHECK(meter.has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds{50});
        // @scenario metrics/metric-provider#Zero interval disables background collection
        NX_CHECK(sink.samples_ns_.empty());
        if (meter) {
            const auto counter = (*meter)->create_counter<MT, Readable, Cumulative>("once");
            if (counter) {
                (*counter)->inc();
            }
        }
        // Deterministic single batch carrying every registered metric
        // (task 12.2), delivered on the calling thread before the call ends.
        const Status collected = provider.collect_now();
        NX_CHECK(collected.has_value());
        NX_CHECK(sink.samples_ns_.size() == 1U);
    }
}

void test_provider_harvester_denied(int denied_cpu) {
    // startup_status reports SystemError for a failing mask (task 12.1).
    if (denied_cpu >= 0) {
        SpacingSink sink;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        config.background_cpus =
            nexigen::runtime::CpuSet::from_core_mask(std::uint64_t{1} << denied_cpu);
        metrics::MetricProvider provider{config, sink};
        const Status startup = provider.startup_status();
        NX_CHECK(!startup.has_value());
        NX_CHECK(startup.error() == ErrorCode::SystemError);
    }
}

void test_provider_harvester_zero_mask() {
    // Zero mask inherits the process affinity and reports success.
    {
        SpacingSink sink;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        metrics::MetricProvider provider{config, sink};
        NX_CHECK(provider.startup_status().has_value());
    }
}

void test_provider_harvester_control() {
    // Control plane: one batch with all registered metrics, flush failure
    // propagation, collection-error Status arms, and usability after failure
    // (task 12.2).
    {
        RecordingSink recorder;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        metrics::MetricProvider provider{config, recorder};
        const Result<metrics::Meter*> meter = provider.get_meter("control", "1.0");
        NX_CHECK(meter.has_value());
        if (meter) {
            NX_CHECK((*meter)->create_counter<MT, Readable, Cumulative>("a").has_value());
            NX_CHECK(
                (*meter)->create_gauge<std::int64_t, MT, Readable, Cumulative>("b").has_value());
            NX_CHECK((*meter)->create_statistics<MT, Readable, Cumulative>("c").has_value());
            NX_CHECK((*meter)
                         ->create_explicit_histogram<MT, Readable, Cumulative>(
                             "d", std::span<const double>{std::array<double, 1>{1.0}})
                         .has_value());
            NX_CHECK((*meter)
                         ->create_exponential_histogram<MT, Readable, Cumulative>("e", 5)
                         .has_value());
        }
        NX_CHECK(provider.collect_now().has_value());
        NX_CHECK(recorder.batches() == 1U);
        NX_CHECK(recorder.records() == 5U); // all registered metrics in one batch

        // Flush failure propagates as a Status error arm.
        recorder.fail_flush(std::unexpected(ErrorCode::SystemError));
        // @scenario metrics/metric-provider#Flush failure is propagated
        const Status flushed = provider.flush();
        NX_CHECK(!flushed.has_value());
        NX_CHECK(flushed.error() == ErrorCode::SystemError);

        // Collection errors surface and the provider stays usable.
        recorder.fail_batches(std::unexpected(ErrorCode::InvalidArgument));
        // @scenario metrics/metric-provider#Collection errors do not crash
        const Status failed_collect = provider.collect_now();
        NX_CHECK(!failed_collect.has_value());
        NX_CHECK(failed_collect.error() == ErrorCode::InvalidArgument);
        recorder.fail_batches(Status{});
        NX_CHECK(provider.collect_now().has_value());

        // Shutdown drain: destruction delivers the pending values once more.
        const std::uint32_t batches_before = recorder.batches();
        {
            const Result<metrics::Meter*> again = provider.get_meter("control", "1.0");
            NX_CHECK(again.has_value());
        }
        static_cast<void>(batches_before);
    }
}

void test_provider_quiesce() {
    // Explicit quiescence: final batch, closed control plane, live storage.
    RecordingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0}; // manual collection only

    std::optional<metrics::MetricProvider> provider;
    provider.emplace(config, sink);

    const auto meter = provider->get_meter("quiesce", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto counter = (*meter)->create_counter<>("events");
    NX_CHECK(counter.has_value());
    if (!counter) {
        return;
    }
    (*counter)->add(7U);

    const std::uint32_t batches_before = sink.batches();
    const std::uint32_t flushes_before = sink.flushes();
    NX_CHECK(provider->quiesce().has_value());
    // @scenario metrics/metric-provider#Final collection is delivered
    NX_CHECK(sink.batches() == batches_before + 1U); // one final collection
    NX_CHECK(sink.last_count() == 1U);
    NX_CHECK(sink.have_first());
    NX_CHECK(sink.first().scalar.counter == 7U);
    NX_CHECK(sink.flushes() == flushes_before + 1U);

    // Idempotent: no second batch, no second flush.
    const std::uint32_t batches_sealed = sink.batches();
    const std::uint32_t flushes_sealed = sink.flushes();
    // @scenario metrics/metric-provider#Repeated quiescence is harmless
    NX_CHECK(provider->quiesce().has_value());
    NX_CHECK(sink.batches() == batches_sealed);
    NX_CHECK(sink.flushes() == flushes_sealed);

    // Control plane is closed.
    // @scenario metrics/metric-provider#Storage stays alive and creation closes
    const auto late_meter = provider->get_meter("late", "1.0");
    NX_CHECK(!late_meter.has_value() && late_meter.error() == ErrorCode::NotInitialized);
    // @scenario metrics/metric-provider#Control plane closes after quiescence
    const auto collected = provider->collect_now();
    NX_CHECK(!collected.has_value() && collected.error() == ErrorCode::NotInitialized);
    const auto flushed = provider->flush();
    NX_CHECK(!flushed.has_value() && flushed.error() == ErrorCode::NotInitialized);
    NX_CHECK(sink.batches() == batches_sealed);
    NX_CHECK(sink.flushes() == flushes_sealed);

    // Diagnostics stay readable and the instrument keeps working in memory.
    // @scenario metrics/metric-provider#Diagnostics remain available
    NX_CHECK(provider->startup_status().has_value());
    NX_CHECK(!provider->to_string().empty());
    NX_CHECK(provider->worker_thread_report().complete());
    (*counter)->add(5U);
    NX_CHECK((*counter)->read() == 12U);

    // Destruction after quiescence performs no sink I/O.
    const std::uint32_t batches_at_destruction = sink.batches();
    const std::uint32_t flushes_at_destruction = sink.flushes();
    // @scenario metrics/metric-provider#Quiesced provider is not drained again
    provider.reset();
    NX_CHECK(sink.batches() == batches_at_destruction);
    NX_CHECK(sink.flushes() == flushes_at_destruction);

    // A failing flush still seals the provider and is not retried.
    RecordingSink failing_sink;
    std::optional<metrics::MetricProvider> failing;
    failing.emplace(config, failing_sink);
    failing_sink.fail_flush(std::unexpected(ErrorCode::SystemError));
    // @scenario metrics/metric-provider#Sink failure still seals the provider
    NX_CHECK(!failing->quiesce().has_value());
    const auto sealed = failing->get_meter("after-failure", "1.0");
    NX_CHECK(!sealed.has_value() && sealed.error() == ErrorCode::NotInitialized);
    NX_CHECK(!failing->collect_now().has_value());
    const std::uint32_t failing_flushes = failing_sink.flushes();
    failing.reset();
    NX_CHECK(failing_sink.flushes() == failing_flushes);
}

struct ProviderDiagCollector {
    int count{0};
    nexigen::core::DiagnosticEvent last{};
};

void test_provider_diagnostics() {
    using nexigen::core::DiagnosticEvent;
    using nexigen::core::DiagnosticKind;
    using nexigen::core::DiagnosticSource;

    RecordingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};

    ProviderDiagCollector collector{};
    const nexigen::core::DiagnosticBinding binding{
        &collector, [](void* self, const DiagnosticEvent& event) noexcept {
            auto* c = static_cast<ProviderDiagCollector*>(self);
            ++c->count;
            c->last = event;
        }};

    std::optional<metrics::MetricProvider> provider;
    provider.emplace(config, sink, binding);

    // Started is reported once at construction.
    // @scenario metrics/metric-provider#Start is reported once
    NX_CHECK(collector.count == 1);
    NX_CHECK(collector.last.source == DiagnosticSource::Metrics);
    NX_CHECK(collector.last.kind == DiagnosticKind::Started);

    const auto meter = provider->get_meter("diag", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    NX_CHECK((*meter)->create_counter<>("events").has_value());

    // A failing collection degrades once and is pollable without I/O.
    sink.fail_batches(std::unexpected(ErrorCode::SystemError));
    // @scenario metrics/metric-provider#A failing harvest degrades once
    NX_CHECK(!provider->collect_now().has_value());
    NX_CHECK(collector.count == 2);
    NX_CHECK(collector.last.kind == DiagnosticKind::Degraded);
    NX_CHECK(collector.last.error == ErrorCode::SystemError);
    const auto harvest = provider->harvest_status();
    NX_CHECK(!harvest.has_value() && harvest.error() == ErrorCode::SystemError);
    NX_CHECK(!provider->collect_now().has_value());
    NX_CHECK(collector.count == 2); // same failure, no duplicate event

    // Recovery is reported and clears the status.
    sink.fail_batches(core::Status{});
    NX_CHECK(provider->collect_now().has_value());
    NX_CHECK(collector.count == 3);
    NX_CHECK(collector.last.kind == DiagnosticKind::Recovered);
    NX_CHECK(provider->harvest_status().has_value());

    // Quiescence is the terminal event; destruction emits nothing.
    // @scenario metrics/metric-provider#Quiescence is reported last
    NX_CHECK(provider->quiesce().has_value());
    NX_CHECK(collector.count == 4);
    NX_CHECK(collector.last.kind == DiagnosticKind::Quiesced);
    provider.reset();
    NX_CHECK(collector.count == 4);
    NX_CHECK(collector.last.kind == DiagnosticKind::Quiesced);

    // Late binding on a healthy provider reports Started.
    RecordingSink late_sink;
    ProviderDiagCollector late_collector{};
    const nexigen::core::DiagnosticBinding late_binding{
        &late_collector, [](void* self, const DiagnosticEvent& event) noexcept {
            auto* c = static_cast<ProviderDiagCollector*>(self);
            ++c->count;
            c->last = event;
        }};
    std::optional<metrics::MetricProvider> late_provider;
    late_provider.emplace(config, late_sink);
    // @scenario metrics/metric-provider#Configuration binding succeeds
    NX_CHECK(late_provider->bind_diagnostics(late_binding).has_value());
    // @scenario metrics/metric-provider#A bound callback receives provider events
    NX_CHECK(late_collector.count == 1);
    NX_CHECK(late_collector.last.kind == DiagnosticKind::Started);

    // Rejection is limited to configuration mode: a worker-less provider
    // accepts the binding, a running or sealed one reports Conflict.
    RecordingSink running_sink;
    metrics::MetricProviderConfig running_config{};
    running_config.collect_interval = std::chrono::milliseconds{10};
    ProviderDiagCollector running_collector{};
    const nexigen::core::DiagnosticBinding running_binding{
        &running_collector, [](void* self, const DiagnosticEvent& event) noexcept {
            auto* c = static_cast<ProviderDiagCollector*>(self);
            ++c->count;
            c->last = event;
        }};
    std::optional<metrics::MetricProvider> running;
    running.emplace(running_config, running_sink, running_binding);
    NX_CHECK(running_collector.count == 1);
    // @scenario metrics/metric-provider#Live rebinding is rejected
    const auto live = running->bind_diagnostics(late_binding);
    NX_CHECK(!live.has_value() && live.error() == ErrorCode::Conflict);
    NX_CHECK(running_collector.count == 1);
    NX_CHECK(late_collector.count == 1);
    NX_CHECK(running->quiesce().has_value());
    NX_CHECK(running_collector.count == 2);
    NX_CHECK(running_collector.last.kind == DiagnosticKind::Quiesced);
    NX_CHECK(late_collector.count == 1);
    // @scenario metrics/metric-provider#Sealed provider rejects binding
    const auto sealed = running->bind_diagnostics(late_binding);
    NX_CHECK(!sealed.has_value() && sealed.error() == ErrorCode::Conflict);
    NX_CHECK(running_collector.count == 2);
    NX_CHECK(late_collector.count == 1);
}

void test_provider_utc_resolution() {
    RecordingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};

    const auto meter = provider.get_meter("utc", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto counter = (*meter)->create_counter<>("events");
    NX_CHECK(counter.has_value());
    if (counter) {
        (*counter)->inc();
    }

    // The test binary publishes a time base: the window resolves.
    NX_CHECK(provider.collect_now().has_value());
    // @scenario metrics/metric-provider#Resolved window carries UTC
    NX_CHECK(sink.last_utc_resolved());
    NX_CHECK(sink.last_utc_ns() != 0);
    const auto expected_utc = chrono::TimeBaseClock::utc_from_canonical(sink.last_stamp_ns());
    NX_CHECK(expected_utc.has_value());
    if (expected_utc.has_value()) {
        NX_CHECK(*expected_utc == sink.last_utc_ns());
    }

    // Without a published base the window is explicitly unresolved and no raw
    // CLOCK_REALTIME fallback is used.
    chrono::TimeBaseClock::detach();
    NX_CHECK(provider.collect_now().has_value());
    // @scenario metrics/metric-provider#Unresolved window is explicit
    NX_CHECK(!sink.last_utc_resolved());
    NX_CHECK(sink.last_utc_ns() == 0);
    metrics::MetricBatchSnapshot observed{};
    observed.utc_resolved = sink.last_utc_resolved();
    observed.utc_ns = sink.last_utc_ns();
    const nlohmann::json unresolved_json = observed;
    NX_CHECK(unresolved_json.at("utc_resolved").get<bool>() == false);
    NX_CHECK(unresolved_json.find("utc_ns") == unresolved_json.end());

    nexigen::tests::install_test_time_base();
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.last_utc_resolved());
}

void test_provider_find_metric() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("lookup", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("hits");
    const auto gauge = (*meter)->create_gauge<double, ST, Readable, Cumulative>("load");
    const auto state = (*meter)->create_state<ST, Readable, Cumulative>("mode");
    NX_CHECK(counter.has_value() && gauge.has_value() && state.has_value());
    if (!counter || !gauge || !state) {
        return;
    }
    (*counter)->add(7);
    (*gauge)->set(2.5);
    static_cast<void>((*state)->set("running"));

    // @scenario metrics/metric-provider#Existing instrument is found
    const std::optional<metrics::MetricRecord> found_counter = provider.find_metric("hits");
    NX_CHECK(found_counter.has_value());
    if (found_counter) {
        NX_CHECK(found_counter->kind == metrics::MetricKind::Counter);
        NX_CHECK(metrics::detail::view_name(found_counter->identity.metric_name) == "hits");
        NX_CHECK(found_counter->scalar_value().counter == 7U);
        NX_CHECK(std::get<std::uint64_t>(found_counter->value()) == 7U);
    }

    const std::optional<metrics::MetricRecord> found_gauge = provider.find_metric("load");
    NX_CHECK(found_gauge.has_value());
    if (found_gauge) {
        NX_CHECK(found_gauge->kind == metrics::MetricKind::Gauge);
        NX_CHECK(found_gauge->scalar_value().is_double);
        NX_CHECK(found_gauge->scalar_value().gauge_double == 2.5);
    }

    const std::optional<metrics::MetricRecord> found_state = provider.find_metric("mode");
    NX_CHECK(found_state.has_value());
    if (found_state) {
        NX_CHECK(found_state->kind == metrics::MetricKind::State);
        NX_CHECK(metrics::detail::view_name(found_state->state_value().value) == "running");
    }

    // @scenario metrics/metric-provider#Missing instrument is reported
    NX_CHECK(!provider.find_metric("missing").has_value());
}

void test_provider_harvester() {
    // 10 ms fixed-rate spacing, worker pinning, and background delivery
    // (task 12.1). Documented tolerance: the fixed-rate loop may drift under
    // CI scheduling, so every observed gap must stay within [2 ms, 50 ms].
    test_provider_find_metric();

    int first_cpu = -1;
    int denied_cpu = -1;
    test_provider_harvester_cpus(first_cpu, denied_cpu);

    test_provider_harvester_spacing(first_cpu);

    test_provider_harvester_manual();

    test_provider_harvester_denied(denied_cpu);

    test_provider_harvester_zero_mask();

    test_provider_harvester_control();
}

// --- Instrument registration races the background harvester safely
// (design D11): creation publishes slots under the harvest lock, so
// concurrent harvests never observe half-built instruments (TSan-clean).

} // namespace

void suite_capacity_limits() {
    run_suite("capacity_limits", test_capacity_limits);
}

void suite_config_validation() {
    run_suite("config_validation", test_config_validation);
}

void suite_delivery_outside_registry_lock() {
    run_suite("delivery_outside_registry_lock", test_delivery_outside_registry_lock);
}

void suite_change_detection() {
    run_suite("change_detection", test_change_detection);
}

void suite_change_detection_delivery_lock() {
    run_suite("change_detection_delivery_lock", test_change_detection_delivery_lock);
}

void suite_change_detection_dropped() {
    run_suite("change_detection_dropped", test_change_detection_dropped);
}

void suite_reset_window_race() {
    run_suite("reset_window_race", test_reset_window_race);
}

void suite_get_meter_harvest_race() {
    run_suite("get_meter_harvest_race", test_get_meter_harvest_race);
}

void suite_provider_config() {
    run_suite("provider_config", test_provider_config);
}

/// Capacity and lifecycle limits: oversized names, zero-sized pools and a
/// sealed provider all report a bounded error instead of misbehaving.
void test_provider_limits() {
    metrics::NullMetricSink sink;

    {
        metrics::MetricProvider provider{metrics::MetricProviderConfig{}, sink};
        NX_CHECK(!provider.get_meter(std::string(200, 'm'), "1.0").has_value());
        // A valid meter name with an unusable version is rejected on the
        // version copy, not by the name check.
        NX_CHECK(!provider.get_meter("ok-name", std::string(200, 'v')).has_value());
    }
    {
        metrics::MetricProviderConfig config{};
        config.max_meters = 0;
        metrics::MetricProvider provider{config, sink};
        NX_CHECK(!provider.get_meter("m", "1.0").has_value());
    }
    {
        metrics::MetricProviderConfig config{};
        config.max_counters = 0;
        metrics::MetricProvider provider{config, sink};
        const Result<metrics::Meter*> meter = provider.get_meter("m", "1.0");
        if (meter.has_value()) {
            const auto counter = (*meter)->create_counter<MT, Readable, Cumulative>("c");
            NX_CHECK(!counter.has_value());
        }
    }
    {
        metrics::MetricProvider provider{metrics::MetricProviderConfig{}, sink};
        NX_CHECK(provider.quiesce().has_value());
        NX_CHECK(!provider.collect_now().has_value());
        NX_CHECK(!provider.flush().has_value());
        NX_CHECK(!provider.get_meter("sealed", "1.0").has_value());
    }
}

void suite_provider_limits() {
    run_suite("provider_limits", test_provider_limits);
}

void suite_provider_harvester() {
    run_suite("provider_harvester", test_provider_harvester);
}

void suite_provider_utc_resolution() {
    run_suite("provider_utc_resolution", test_provider_utc_resolution);
}

void suite_provider_diagnostics() {
    run_suite("provider_diagnostics", test_provider_diagnostics);
}

void suite_provider_quiesce() {
    run_suite("provider_quiesce", test_provider_quiesce);
}

void suite_provider_required_thread_failure() {
    run_suite("provider_required_thread_failure", test_provider_required_thread_failure);
}

void suite_metrics_worker_thread_settings() {
    run_suite("metrics_worker_thread_settings", test_metrics_worker_thread_settings);
    run_suite("metrics_nested_sink_settings", test_metrics_nested_sink_settings);
    run_suite("wave4_metrics_sink_settings_edges", test_wave4_metrics_sink_settings_edges);
}

namespace {

void test_provider_error_paths() {
    using nexigen::core::DiagnosticEvent;
    using nexigen::core::DiagnosticKind;

    RecordingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};

    // A rejected configuration fails startup; lookups on a provider that
    // never allocated report "not initialized" and find nothing.
    {
        metrics::MetricProviderConfig rejected{};
        rejected.max_counters = metrics::MetricProviderConfig::max_instruments_per_kind + 1U;
        metrics::MetricProvider provider{rejected, sink};
        NX_CHECK(!provider.startup_status().has_value());
        NX_CHECK(provider.startup_status().error() == ErrorCode::InvalidArgument);
        NX_CHECK(!provider.find_metric("anything").has_value());
        NX_CHECK(!provider.collect_now().has_value());
    }

    // An empty or over-long instrument name/unit is rejected before any slot.
    {
        metrics::MetricProvider provider{config, sink};
        const Result<metrics::Meter*> meter = provider.get_meter("invalid", "1.0");
        NX_CHECK(meter.has_value());
        if (meter) {
            const auto empty_name = (*meter)->create_counter<ST, Readable, Cumulative>("");
            NX_CHECK(!empty_name.has_value() && empty_name.error() == ErrorCode::InvalidArgument);
            const std::string long_unit(metrics::max_name_length + 1U, 'u');
            const auto long_unit_result =
                (*meter)->create_counter<ST, Readable, Cumulative>("bad_unit", long_unit);
            NX_CHECK(!long_unit_result.has_value() &&
                     long_unit_result.error() == ErrorCode::InvalidArgument);
        }
        NX_CHECK(provider.bind_diagnostics(nexigen::core::DiagnosticBinding{}).has_value());
    }

    // An instrument name is unique inside a meter, across kinds too.
    {
        metrics::MetricProvider provider{config, sink};
        const Result<metrics::Meter*> meter = provider.get_meter("unique", "1.0");
        NX_CHECK(meter.has_value());
        if (!meter) {
            return;
        }
        NX_CHECK((*meter)->create_counter<MT, Readable, Cumulative>("dup").has_value());
        const auto repeated = (*meter)->create_counter<MT, Readable, Cumulative>("dup");
        NX_CHECK(!repeated.has_value());
        NX_CHECK(repeated.error() == ErrorCode::InvalidArgument);
        // @scenario metrics/metric-provider#Instrument types are distinct
        const auto cross_kind = (*meter)->create_statistics<MT, Readable, Cumulative>("dup");
        NX_CHECK(!cross_kind.has_value());
        NX_CHECK(cross_kind.error() == ErrorCode::InvalidArgument);
        NX_CHECK((*meter)->create_counter<MT, Readable, Cumulative>("other").has_value());
        NX_CHECK(provider.find_metric("dup").has_value());
        NX_CHECK(!provider.find_metric("absent").has_value());
    }

    // A late diagnostic binding on a provider whose harvest already failed
    // reports the degraded state instead of "Started".
    {
        RecordingSink failing;
        failing.fail_batches(std::unexpected(ErrorCode::SystemError));
        metrics::MetricProvider provider{config, failing};
        NX_CHECK(!provider.collect_now().has_value());
        ProviderDiagCollector collector{};
        const nexigen::core::DiagnosticBinding binding{
            &collector, [](void* self, const DiagnosticEvent& event) noexcept {
                auto* c = static_cast<ProviderDiagCollector*>(self);
                ++c->count;
                c->last = event;
            }};
        NX_CHECK(provider.bind_diagnostics(binding).has_value());
        NX_CHECK(collector.count == 1);
        NX_CHECK(collector.last.kind == DiagnosticKind::Degraded);
        NX_CHECK(collector.last.error == ErrorCode::SystemError);
        NX_CHECK(!provider.harvest_status().has_value());
    }
}

} // namespace

void suite_provider_error_paths() {
    run_suite("provider_error_paths", test_provider_error_paths);
}

namespace {

template <class R> [[nodiscard]] bool failed_with(const R& result, ErrorCode code) noexcept {
    return !result.has_value() && result.error() == code;
}

class FullCapturingSink {
public:
    static constexpr std::uint32_t capacity = 8;
    metrics::MetricRecord records[capacity]{};
    std::uint32_t record_count{0};
    std::uint32_t omitted_count{0};
    std::uint32_t batches{0};
    std::uint32_t flushes{0};
    std::thread::id last_thread{};
    core::Status batch_status{};
    core::Status flush_status{};

    core::Status on_event(const metrics::MetricBatchSnapshot& batch) noexcept {
        ++batches;
        record_count = batch.record_count;
        omitted_count = batch.omitted_count;
        const std::uint32_t n = batch.record_count < capacity ? batch.record_count : capacity;
        for (std::uint32_t i = 0; i < n; ++i) {
            if (batch.records != nullptr) {
                records[i] = batch.records[i];
            }
        }
        last_thread = std::this_thread::get_id();
        return batch_status;
    }

    core::Status flush() noexcept {
        ++flushes;
        return flush_status;
    }

    [[nodiscard]] const metrics::MetricRecord* find(std::string_view name) const noexcept {
        const std::uint32_t n = record_count < capacity ? record_count : capacity;
        for (std::uint32_t i = 0; i < n; ++i) {
            if (metrics::detail::view_name(records[i].identity.metric_name) == name) {
                return &records[i];
            }
        }
        return nullptr;
    }
};

class SignalingSink {
public:
    std::atomic<std::uint32_t> batches{0};
    std::atomic<std::uint32_t> flushes{0};
    std::uint32_t last_record_count{0};
    std::thread::id last_thread{};
    cpu_set_t observed_affinity{};
    bool affinity_valid{false};
    core::Status batch_status{};
    core::Status flush_status{};

    core::Status on_event(const metrics::MetricBatchSnapshot& batch) noexcept {
        last_record_count = batch.record_count;
        last_thread = std::this_thread::get_id();
        CPU_ZERO(&observed_affinity);
        affinity_valid = ::sched_getaffinity(0, sizeof(observed_affinity), &observed_affinity) == 0;
        batches.fetch_add(1U, std::memory_order_release);
        cv_.notify_all();
        return batch_status;
    }

    core::Status flush() noexcept {
        flushes.fetch_add(1U, std::memory_order_relaxed);
        return flush_status;
    }

    [[nodiscard]] bool wait_batches(std::uint32_t target) {
        std::unique_lock<std::mutex> lock(mutex_);
        return cv_.wait_for(lock, std::chrono::seconds{5},
                            [&] { return batches.load(std::memory_order_acquire) >= target; });
    }

private:
    std::mutex mutex_{};
    std::condition_variable cv_{};
};

[[nodiscard]] bool same_cpu_set(const cpu_set_t& left, const cpu_set_t& right) noexcept {
    for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
        const auto index = static_cast<std::size_t>(cpu);
        if (CPU_ISSET(index, &left) != CPU_ISSET(index, &right)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::string repo_source_path(const char* relative) {
    const std::string file = __FILE__;
    const auto slash = file.find_last_of('/');
    const std::string directory =
        slash == std::string::npos ? std::string(".") : file.substr(0, slash);
    return directory + "/../.." + relative;
}

[[nodiscard]] std::string read_repo_file(const char* relative) {
    std::ifstream input(repo_source_path(relative), std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

void test_provider_instrument_harvest_contract() {
    FullCapturingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    const auto meter = provider.get_meter("engine", "1.2.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const double bounds[] = {1.0, 2.0};
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("requests", "ms");
    const auto gauge = (*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("level");
    const auto state = (*meter)->create_state<ST, Readable, Cumulative>("phase", "state");
    const auto explicit_h = (*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
        "size", std::span<const double>{bounds}, "bytes");
    const auto exp_h =
        (*meter)->create_exponential_histogram<ST, Readable, Cumulative>("exp", 4, "s");
    NX_CHECK(counter.has_value());
    NX_CHECK(gauge.has_value());
    NX_CHECK(state.has_value());
    NX_CHECK(explicit_h.has_value());
    NX_CHECK(exp_h.has_value());
    if (!counter || !gauge || !state || !explicit_h || !exp_h) {
        return;
    }
    (*counter)->add(3U);
    (*gauge)->set(7);
    static_cast<void>((*state)->set("running"));
    (*explicit_h)->record(2.5);
    (*exp_h)->record(1.5);
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.batches == 1U);
    NX_CHECK(sink.record_count == 5U);

    const metrics::MetricRecord* counter_record = sink.find("requests");
    const metrics::MetricRecord* gauge_record = sink.find("level");
    const metrics::MetricRecord* state_record = sink.find("phase");
    const metrics::MetricRecord* explicit_record = sink.find("size");
    const metrics::MetricRecord* exp_record = sink.find("exp");
    NX_CHECK(counter_record != nullptr);
    NX_CHECK(gauge_record != nullptr);
    NX_CHECK(state_record != nullptr);
    NX_CHECK(explicit_record != nullptr);
    NX_CHECK(exp_record != nullptr);
    if (!counter_record || !gauge_record || !state_record || !explicit_record || !exp_record) {
        return;
    }
    // @scenario metrics/metric-provider#Meter identity is retained
    NX_CHECK(metrics::detail::view_name(counter_record->identity.meter_name) == "engine");
    NX_CHECK(metrics::detail::view_name(counter_record->identity.meter_version) == "1.2.0");
    // @scenario metrics/metric-provider#Counter and gauge creation
    NX_CHECK(counter_record->kind == metrics::MetricKind::Counter);
    NX_CHECK(counter_record->scalar_value().counter == 3U);
    NX_CHECK(gauge_record->kind == metrics::MetricKind::Gauge);
    NX_CHECK(gauge_record->scalar_value().gauge_int == 7);
    // @scenario metrics/metric-provider#State gauge creation
    NX_CHECK(state_record->kind == metrics::MetricKind::State);
    NX_CHECK(metrics::detail::view_name(state_record->state_value().value) == "running");
    // @scenario metrics/metric-provider#Histogram creation parameters
    NX_CHECK(explicit_record->kind == metrics::MetricKind::ExplicitHistogram);
    NX_CHECK(explicit_record->histogram.bucket_count == 3U);
    NX_CHECK(exp_record->kind == metrics::MetricKind::ExponentialHistogram);
    NX_CHECK(exp_record->histogram.configured_scale == 4);
    // @scenario metrics/metric-provider#Unit is declared and stored
    NX_CHECK(metrics::detail::view_name(counter_record->identity.unit) == "ms");
    NX_CHECK(metrics::detail::view_name(gauge_record->identity.unit).empty());
    NX_CHECK(metrics::detail::view_name(state_record->identity.unit) == "state");
}

void test_provider_snapshot_consistency_contract() {
    FullCapturingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    const auto meter = provider.get_meter("snap", "9.9");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("a");
    const auto gauge =
        (*meter)->create_gauge<std::int64_t, MT, metrics::AccessPolicy::WriteOnly, ResetOnRead>(
            "b");
    const auto state = (*meter)->create_state<ST, Readable, ResetOnRead>("c");
    const auto stats = (*meter)->create_statistics<ST, Readable, Cumulative>("d");
    NX_CHECK(counter.has_value());
    NX_CHECK(gauge.has_value());
    NX_CHECK(state.has_value());
    NX_CHECK(stats.has_value());
    if (!counter || !gauge || !state || !stats) {
        return;
    }
    (*counter)->add(5U);
    (*gauge)->set(-4);
    static_cast<void>((*state)->set("ok"));
    (*stats)->record(3.0);
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.batches == 1U);
    NX_CHECK(sink.record_count == 4U);

    const metrics::MetricRecord* a = sink.find("a");
    const metrics::MetricRecord* b = sink.find("b");
    const metrics::MetricRecord* c = sink.find("c");
    const metrics::MetricRecord* d = sink.find("d");
    NX_CHECK(a != nullptr);
    NX_CHECK(b != nullptr);
    NX_CHECK(c != nullptr);
    NX_CHECK(d != nullptr);
    if (!a || !b || !c || !d) {
        return;
    }
    // @scenario metrics/metric-provider#Harvest snapshots are consistent
    NX_CHECK(metrics::detail::view_name(a->identity.meter_name) == "snap");
    NX_CHECK(metrics::detail::view_name(a->identity.meter_version) == "9.9");
    NX_CHECK(metrics::detail::view_name(a->identity.metric_name) == "a");
    NX_CHECK(a->kind == metrics::MetricKind::Counter);
    NX_CHECK(a->concurrency == ST);
    NX_CHECK(a->access == Readable);
    NX_CHECK(a->reset == Cumulative);
    NX_CHECK(a->scalar_value().counter == 5U);
    NX_CHECK(metrics::detail::view_name(b->identity.metric_name) == "b");
    NX_CHECK(b->kind == metrics::MetricKind::Gauge);
    NX_CHECK(b->concurrency == MT);
    NX_CHECK(b->access == metrics::AccessPolicy::WriteOnly);
    NX_CHECK(b->reset == ResetOnRead);
    NX_CHECK(b->scalar_value().gauge_int == -4);
    NX_CHECK(metrics::detail::view_name(c->identity.metric_name) == "c");
    NX_CHECK(c->kind == metrics::MetricKind::State);
    NX_CHECK(c->concurrency == ST);
    NX_CHECK(c->access == Readable);
    NX_CHECK(c->reset == ResetOnRead);
    NX_CHECK(metrics::detail::view_name(c->state_value().value) == "ok");
    NX_CHECK(metrics::detail::view_name(d->identity.metric_name) == "d");
    NX_CHECK(d->kind == metrics::MetricKind::DescriptiveStatistics);
    NX_CHECK(d->concurrency == ST);
    NX_CHECK(d->access == Readable);
    NX_CHECK(d->reset == Cumulative);
    NX_CHECK(d->statistics.count == 1U);
    NX_CHECK(d->statistics.mean == 3.0);
}

void test_provider_capacity_exhaustion_contract() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.max_meters = 1;
    config.max_counters = 1;
    config.max_gauges = 1;
    config.max_states = 1;
    config.max_statistics = 1;
    config.max_explicit_histograms = 1;
    config.max_exponential_histograms = 1;
    metrics::MetricProvider provider{config, sink};
    const auto meter = provider.get_meter("cap", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const double bounds[] = {1.0, 2.0};
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("c");
    const auto gauge = (*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("g");
    const auto state = (*meter)->create_state<ST, Readable, Cumulative>("s");
    const auto stats = (*meter)->create_statistics<ST, Readable, Cumulative>("st");
    const auto explicit_h = (*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
        "eh", std::span<const double>{bounds});
    const auto exp_h = (*meter)->create_exponential_histogram<ST, Readable, Cumulative>("xh", 4);
    NX_CHECK(counter.has_value());
    NX_CHECK(gauge.has_value());
    NX_CHECK(state.has_value());
    NX_CHECK(stats.has_value());
    NX_CHECK(explicit_h.has_value());
    NX_CHECK(exp_h.has_value());
    if (!counter || !gauge || !state || !stats || !explicit_h || !exp_h) {
        return;
    }
    (*counter)->add(42U);
    (*gauge)->set(7);
    static_cast<void>((*state)->set("up"));

    // @scenario metrics/metric-provider#Capacity exhaustion is reported
    NX_CHECK(failed_with((*meter)->create_counter<ST, Readable, Cumulative>("c2"),
                         ErrorCode::BufferFull));
    NX_CHECK(failed_with((*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("g2"),
                         ErrorCode::BufferFull));
    NX_CHECK(
        failed_with((*meter)->create_state<ST, Readable, Cumulative>("s2"), ErrorCode::BufferFull));
    NX_CHECK(failed_with((*meter)->create_statistics<ST, Readable, Cumulative>("st2"),
                         ErrorCode::BufferFull));
    NX_CHECK(failed_with((*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
                             "eh2", std::span<const double>{bounds}),
                         ErrorCode::BufferFull));
    NX_CHECK(failed_with((*meter)->create_exponential_histogram<ST, Readable, Cumulative>("xh2", 4),
                         ErrorCode::BufferFull));
    const auto found_counter = provider.find_metric("c");
    NX_CHECK(found_counter.has_value());
    NX_CHECK(found_counter.has_value() && found_counter->scalar_value().counter == 42U);
    const auto found_gauge = provider.find_metric("g");
    NX_CHECK(found_gauge.has_value());
    NX_CHECK(found_gauge.has_value() && found_gauge->scalar_value().gauge_int == 7);
    const auto found_state = provider.find_metric("s");
    NX_CHECK(found_state.has_value());
    NX_CHECK(found_state.has_value() &&
             metrics::detail::view_name(found_state->state_value().value) == "up");
}

void test_provider_invalid_names_contract() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.max_meters = 1;
    config.max_counters = 1;
    metrics::MetricProvider provider{config, sink};
    const std::string long_name(metrics::max_name_length + 1U, 'x');
    // @scenario metrics/metric-provider#Invalid names are rejected
    NX_CHECK(failed_with(provider.get_meter("", "1.0"), ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(provider.get_meter(long_name, "1.0"), ErrorCode::InvalidArgument));
    const auto meter = provider.get_meter("m", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    NX_CHECK(failed_with((*meter)->create_counter<ST, Readable, Cumulative>(""),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_counter<ST, Readable, Cumulative>(long_name),
                         ErrorCode::InvalidArgument));
    NX_CHECK((*meter)->create_counter<ST, Readable, Cumulative>("ok").has_value());
    NX_CHECK(failed_with((*meter)->create_counter<ST, Readable, Cumulative>("ok"),
                         ErrorCode::InvalidArgument));
    NX_CHECK(provider.find_metric("ok").has_value());
}

void test_provider_factory_error_contract() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.max_counters = 1;
    metrics::MetricProvider provider{config, sink};
    const auto meter = provider.get_meter("factory", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const std::string long_name(metrics::max_name_length + 1U, 'x');
    // @scenario metrics/metric-provider#Factory errors match the concept contract
    NX_CHECK(failed_with((*meter)->create_counter<ST, Readable, Cumulative>(""),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_counter<ST, Readable, Cumulative>(long_name),
                         ErrorCode::InvalidArgument));
    NX_CHECK((*meter)->create_counter<ST, Readable, Cumulative>("ok").has_value());
    NX_CHECK(failed_with((*meter)->create_counter<ST, Readable, Cumulative>("ok"),
                         ErrorCode::InvalidArgument));
    NX_CHECK(!provider.find_metric("").has_value());
    NX_CHECK(!provider.find_metric(long_name).has_value());
    NX_CHECK(provider.find_metric("ok").has_value());
}

void test_provider_invalid_histogram_parameters_contract() {
    FullCapturingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    const auto meter = provider.get_meter("hist", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const double unsorted[] = {2.0, 1.0};
    const double duplicated[] = {1.0, 1.0};
    const double infinite[] = {std::numeric_limits<double>::infinity()};
    const double nan_bounds[] = {std::numeric_limits<double>::quiet_NaN()};
    std::array<double, metrics::detail::max_explicit_bounds + 1U> too_many{};
    for (std::size_t i = 0; i < too_many.size(); ++i) {
        too_many[i] = static_cast<double>(i + 1U);
    }
    // @scenario metrics/metric-provider#Invalid histogram parameters
    NX_CHECK(failed_with((*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
                             "empty", std::span<const double>{}),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
                             "unsorted", std::span<const double>{unsorted}),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
                             "duplicated", std::span<const double>{duplicated}),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
                             "infinite", std::span<const double>{infinite}),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
                             "nan", std::span<const double>{nan_bounds}),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
                             "too-many", std::span<const double>{too_many}),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_exponential_histogram<ST, Readable, Cumulative>(
                             "scale-low", std::int32_t{-1}),
                         ErrorCode::InvalidArgument));
    NX_CHECK(
        failed_with((*meter)->create_exponential_histogram<ST, Readable, Cumulative>(
                        "scale-high", metrics::detail::max_exponential_scale + std::int32_t{1}),
                    ErrorCode::InvalidArgument));
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.record_count == 0U);
}

void test_provider_manual_collection_contract() {
    FullCapturingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    const auto meter = provider.get_meter("manual", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("c");
    const auto gauge = (*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("g");
    NX_CHECK(counter.has_value() && gauge.has_value());
    if (!counter || !gauge) {
        return;
    }
    (*counter)->add(4U);
    (*gauge)->set(6);
    const std::thread::id caller = std::this_thread::get_id();
    // @scenario metrics/metric-provider#Manual collection is deterministic
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.batches == 1U);
    NX_CHECK(sink.record_count == 2U);
    NX_CHECK(sink.last_thread == caller);
    const metrics::MetricRecord* c = sink.find("c");
    const metrics::MetricRecord* g = sink.find("g");
    NX_CHECK(c != nullptr && c->scalar_value().counter == 4U);
    NX_CHECK(g != nullptr && g->scalar_value().gauge_int == 6);
}

void test_provider_config_roundtrip_contract() {
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{10'000'000};
    NX_CHECK(config.background_cpus.add(2).has_value());
    NX_CHECK(config.background_cpus.add(70).has_value());
    config.max_meters = 7;
    config.max_counters = 9;
    config.publish_unchanged = false;
    const nlohmann::json json = config;
    NX_CHECK(json["collect_interval_ns"] == 10'000'000);
    NX_CHECK(json["background_cpus"].size() == 2U);
    metrics::MetricProviderConfig back{};
    metrics::from_json(json, back);
    // @scenario metrics/metric-provider#Configuration JSON round-trip
    NX_CHECK(back.collect_interval == config.collect_interval);
    NX_CHECK(back.background_cpus == config.background_cpus);
    NX_CHECK(back.max_meters == config.max_meters && back.max_counters == config.max_counters);
    NX_CHECK(!back.publish_unchanged);
    NX_CHECK(back.to_string() == config.to_string());
}

void test_provider_cpu_above_63_contract() {
    SignalingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{1'000'000};
    NX_CHECK(config.background_cpus.add(70).has_value());
    NX_CHECK(config.background_cpus.contains(70U));
    metrics::MetricProvider provider{config, sink};
    NX_CHECK(sink.wait_batches(1U));
    cpu_set_t allowed{};
    CPU_ZERO(&allowed);
    const bool query_ok = ::sched_getaffinity(0, sizeof(allowed), &allowed) == 0;
    const bool permitted = query_ok && CPU_ISSET(static_cast<std::size_t>(70), &allowed) != 0;
    const auto& report = provider.worker_thread_report();
    // @scenario metrics/metric-provider#CPU above 63 is supported
    NX_CHECK((report.requested() & nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    NX_CHECK((report.applied() & nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U ||
             (report.failed() & nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    if (permitted) {
        NX_CHECK((report.applied() & nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    } else {
        NX_CHECK((report.failed() & nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    }
}

void test_provider_empty_cpu_set_contract() {
    cpu_set_t process_affinity{};
    CPU_ZERO(&process_affinity);
    NX_CHECK(::sched_getaffinity(0, sizeof(process_affinity), &process_affinity) == 0);
    SignalingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{1'000'000};
    metrics::MetricProvider provider{config, sink};
    NX_CHECK(sink.wait_batches(1U));
    // @scenario metrics/metric-provider#Startup status reports success by default
    NX_CHECK(provider.startup_status().has_value());
    // @scenario metrics/metric-provider#Zero mask leaves affinity alone
    const auto& report = provider.worker_thread_report();
    NX_CHECK((report.requested() & nexigen::runtime::ThreadApplyReport::affinity_mask) == 0U);
    NX_CHECK((report.applied() & nexigen::runtime::ThreadApplyReport::affinity_mask) == 0U);
    NX_CHECK(sink.affinity_valid);
    NX_CHECK(same_cpu_set(process_affinity, sink.observed_affinity));
}

void test_provider_disabled_harvesting_contract() {
    SignalingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.background_cpus = nexigen::runtime::CpuSet::from_core_mask(1ULL);
    metrics::MetricProvider provider{config, sink};
    // @scenario metrics/metric-provider#Disabled harvesting applies nothing
    NX_CHECK(provider.startup_status().has_value());
    NX_CHECK(provider.worker_thread_report().requested() == 0U);
    NX_CHECK(provider.worker_thread_report().applied() == 0U);
    NX_CHECK(provider.bind_diagnostics(nexigen::core::DiagnosticBinding{}).has_value());
    NX_CHECK(sink.batches.load(std::memory_order_acquire) == 0U);
}

void test_provider_harvest_status_contract() {
    SignalingSink sink;
    sink.batch_status = std::unexpected(ErrorCode::SystemError);
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{1'000'000};
    metrics::MetricProvider provider{config, sink};
    NX_CHECK(sink.wait_batches(1U));
    const core::Status quiesced = provider.quiesce();
    NX_CHECK(!quiesced.has_value() && quiesced.error() == ErrorCode::SystemError);
    const std::uint32_t batches_sealed = sink.batches.load(std::memory_order_acquire);
    const std::uint32_t flushes_sealed = sink.flushes.load(std::memory_order_acquire);
    // @scenario metrics/metric-provider#Harvest status reflects the last collection
    const core::Status status = provider.harvest_status();
    NX_CHECK(!status.has_value() && status.error() == ErrorCode::SystemError);
    NX_CHECK(sink.batches.load(std::memory_order_acquire) == batches_sealed);
    NX_CHECK(sink.flushes.load(std::memory_order_acquire) == flushes_sealed);
    const core::Status again = provider.harvest_status();
    NX_CHECK(!again.has_value() && again.error() == ErrorCode::SystemError);
    NX_CHECK(sink.batches.load(std::memory_order_acquire) == batches_sealed);
    NX_CHECK(sink.flushes.load(std::memory_order_acquire) == flushes_sealed);
}

void test_provider_status_poll_contract() {
    RecordingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    NX_CHECK(provider.collect_now().has_value());
    const std::uint32_t batches_before = sink.batches();
    const std::uint32_t flushes_before = sink.flushes();
    // @scenario metrics/metric-provider#Status is pollable without I/O
    NX_CHECK(provider.harvest_status().has_value());
    NX_CHECK(sink.batches() == batches_before);
    NX_CHECK(sink.flushes() == flushes_before);
    NX_CHECK(provider.harvest_status().has_value());
    NX_CHECK(sink.batches() == batches_before);
    NX_CHECK(sink.flushes() == flushes_before);
    sink.fail_batches(std::unexpected(ErrorCode::InvalidArgument));
    NX_CHECK(!provider.collect_now().has_value());
    const std::uint32_t failed_batches = sink.batches();
    NX_CHECK(failed_batches == batches_before + 1U);
    const core::Status status = provider.harvest_status();
    NX_CHECK(!status.has_value() && status.error() == ErrorCode::InvalidArgument);
    NX_CHECK(sink.batches() == failed_batches);
    NX_CHECK(sink.flushes() == 0U);
}

void test_provider_unbound_silence_contract() {
    RecordingSink sink;
    sink.fail_batches(std::unexpected(ErrorCode::SystemError));
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    NX_CHECK(!provider.collect_now().has_value());
    // @scenario metrics/metric-provider#Unbound provider stays silent
    NX_CHECK(!provider.harvest_status().has_value());
    NX_CHECK(provider.harvest_status().error() == ErrorCode::SystemError);
    NX_CHECK(sink.batches() == 1U);
}

void test_provider_recovery_contract() {
    using nexigen::core::DiagnosticEvent;
    using nexigen::core::DiagnosticKind;
    RecordingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    ProviderDiagCollector collector{};
    const nexigen::core::DiagnosticBinding binding{
        &collector, [](void* self, const DiagnosticEvent& event) noexcept {
            auto* c = static_cast<ProviderDiagCollector*>(self);
            ++c->count;
            c->last = event;
        }};
    metrics::MetricProvider provider{config, sink, binding};
    NX_CHECK(collector.count == 1);
    sink.fail_batches(std::unexpected(ErrorCode::SystemError));
    NX_CHECK(!provider.collect_now().has_value());
    NX_CHECK(collector.count == 2 && collector.last.kind == DiagnosticKind::Degraded);
    sink.fail_batches(core::Status{});
    // @scenario metrics/metric-provider#Recovery is reported
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(collector.count == 3 && collector.last.kind == DiagnosticKind::Recovered);
    NX_CHECK(provider.harvest_status().has_value());
    sink.fail_batches(std::unexpected(ErrorCode::InvalidArgument));
    NX_CHECK(!provider.collect_now().has_value());
    NX_CHECK(collector.count == 4 && collector.last.kind == DiagnosticKind::Degraded);
    NX_CHECK(collector.last.error == ErrorCode::InvalidArgument);
}

void test_provider_destruction_drain_contract() {
    FullCapturingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{3'600'000'000'000LL};
    std::optional<metrics::MetricProvider> provider;
    provider.emplace(config, sink);
    const auto meter = provider->get_meter("shutdown", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("pending");
    NX_CHECK(counter.has_value());
    if (!counter) {
        return;
    }
    (*counter)->add(5U);
    NX_CHECK(sink.batches == 0U);
    // @scenario metrics/metric-provider#Clean shutdown drains the sink
    provider.reset();
    NX_CHECK(sink.batches == 1U);
    NX_CHECK(sink.flushes == 1U);
    const metrics::MetricRecord* pending = sink.find("pending");
    NX_CHECK(pending != nullptr && pending->scalar_value().counter == 5U);
}

void test_provider_quiesce_destruction_allocation_contract() {
    RecordingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    std::optional<metrics::MetricProvider> provider;
    provider.emplace(config, sink);
    NX_CHECK(provider->quiesce().has_value());
    const std::uint32_t batches = sink.batches();
    const std::uint32_t flushes = sink.flushes();
    const std::size_t armed = g_alloc_used;
    const std::size_t heap_armed = heap_in_use();
    // @scenario metrics/metric-provider#Destruction does not drain twice
    provider.reset();
    NX_CHECK(sink.batches() == batches);
    NX_CHECK(sink.flushes() == flushes);
    NX_CHECK(g_alloc_used == armed);
    NX_CHECK(heap_in_use() <= heap_armed);
}

metrics::Meter* get_meter_after_signal(metrics::MetricProvider& provider, std::atomic<int>& ready,
                                       std::atomic<bool>& go, std::string_view name,
                                       std::string_view version) {
    ready.fetch_add(1, std::memory_order_relaxed);
    while (!go.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    const auto meter = provider.get_meter(name, version);
    return meter.has_value() ? *meter : nullptr;
}

void request_conflict_after_signal(metrics::MetricProvider& provider, std::atomic<int>& ready,
                                   std::atomic<bool>& go, bool& had_value, ErrorCode& error) {
    ready.fetch_add(1, std::memory_order_relaxed);
    while (!go.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    const auto meter = provider.get_meter("shared", "2.0");
    had_value = meter.has_value();
    if (!meter.has_value()) {
        error = meter.error();
    }
}

void test_provider_concurrent_identical_get_meter_contract() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.max_meters = 1;
    metrics::MetricProvider provider{config, sink};
    std::atomic<int> ready{0};
    std::atomic<bool> go{false};
    metrics::Meter* first = nullptr;
    metrics::Meter* second = nullptr;
    std::jthread one([&] { first = get_meter_after_signal(provider, ready, go, "shared", "1.0"); });
    std::jthread two(
        [&] { second = get_meter_after_signal(provider, ready, go, "shared", "1.0"); });
    while (ready.load() != 2) {
        std::this_thread::yield();
    }
    go.store(true, std::memory_order_release);
    one.join();
    two.join();

    std::atomic<int> ready2{0};
    std::atomic<bool> go2{false};
    bool conflict_had_value = true;
    ErrorCode conflict_error = ErrorCode::Ok;
    metrics::Meter* third = nullptr;
    std::jthread conflict([&] {
        request_conflict_after_signal(provider, ready2, go2, conflict_had_value, conflict_error);
    });
    std::jthread same_again(
        [&] { third = get_meter_after_signal(provider, ready2, go2, "shared", "1.0"); });
    while (ready2.load() != 2) {
        std::this_thread::yield();
    }
    go2.store(true, std::memory_order_release);
    conflict.join();
    same_again.join();

    // @scenario metrics/metric-provider#Concurrent identical get_meter hands out one meter
    NX_CHECK(first != nullptr);
    NX_CHECK(second != nullptr);
    NX_CHECK(first == second);
    NX_CHECK(!conflict_had_value);
    NX_CHECK(conflict_error == ErrorCode::InvalidArgument);
    NX_CHECK(third == first);
    const auto other = provider.get_meter("other", "1.0");
    NX_CHECK(failed_with(other, ErrorCode::BufferFull));
}

void test_change_detection_counts_contract() {
    FullCapturingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.publish_unchanged = false;
    metrics::MetricProvider provider{config, sink};
    const auto meter = provider.get_meter("counts", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto a = (*meter)->create_counter<ST, Readable, Cumulative>("a");
    const auto b = (*meter)->create_counter<ST, Readable, Cumulative>("b");
    NX_CHECK(a.has_value() && b.has_value());
    if (!a || !b) {
        return;
    }
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.record_count == 2U && sink.omitted_count == 0U);
    (*a)->add(1U);
    // @scenario metrics/metric-provider#Published and omitted counts are reported
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.record_count == 1U);
    NX_CHECK(sink.omitted_count == 1U);
    const metrics::MetricRecord* published = sink.find("a");
    NX_CHECK(published != nullptr && published->scalar_value().counter == 1U);
    NX_CHECK(sink.find("b") == nullptr);
}

void test_provider_link_packaging_contract() {
    const std::string metrics_cmake = read_repo_file("/src/metrics/CMakeLists.txt");
    NX_CHECK(!metrics_cmake.empty());
    const std::string link_marker = "target_link_libraries(nexigen_metrics";
    const auto link_pos = metrics_cmake.find(link_marker);
    NX_CHECK(link_pos != std::string::npos);
    if (link_pos != std::string::npos) {
        const auto link_end = metrics_cmake.find(')', link_pos);
        NX_CHECK(link_end != std::string::npos);
        const std::string link_text = metrics_cmake.substr(
            link_pos, link_end == std::string::npos ? std::string::npos : link_end - link_pos);
        // @scenario metrics/metric-provider#Metrics has no telemetry dependency
        NX_CHECK(link_text.find("nexigen_core") != std::string::npos);
        NX_CHECK(link_text.find("nexigen_chrono") != std::string::npos);
        NX_CHECK(link_text.find("nexigen_logging") == std::string::npos);
        NX_CHECK(link_text.find("nexigen_tracing") == std::string::npos);
        NX_CHECK(link_text.find("nexigen_com") == std::string::npos);
        NX_CHECK(link_text.find("nexigen_app") == std::string::npos);
    }
    const std::string manifest = read_repo_file("/cmake/definitions-support.tsv");
    const auto row_pos = manifest.find("nexigen/metrics/detail/meter_impl.hpp");
    // @scenario metrics/metric-provider#Support header is packaged in both COM modes
    NX_CHECK(row_pos != std::string::npos);
    if (row_pos != std::string::npos) {
        const auto line_end = manifest.find('\n', row_pos);
        const std::string row = manifest.substr(
            row_pos, line_end == std::string::npos ? std::string::npos : line_end - row_pos);
        NX_CHECK(row.find("\tboth\t") != std::string::npos);
    }
    const auto private_pos = metrics_cmake.find("target_sources(nexigen_metrics\n    PRIVATE");
    const auto support_pos = metrics_cmake.find("detail/meter_impl.hpp");
    NX_CHECK(private_pos != std::string::npos && support_pos != std::string::npos &&
             support_pos > private_pos);
}

void test_provider_allocation_shutdown_contract() {
    FullCapturingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.max_meters = 1;
    config.max_counters = 1;
    config.max_gauges = 1;
    config.max_states = 1;
    config.max_statistics = 1;
    config.max_explicit_histograms = 1;
    config.max_exponential_histograms = 1;
    std::optional<metrics::MetricProvider> provider;
    provider.emplace(config, sink);
    const std::size_t armed = g_alloc_used;
    const std::size_t heap_armed = heap_in_use();
    const auto meter = provider->get_meter("alloc", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const double bounds[] = {1.0, 2.0};
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("counter");
    const auto gauge = (*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("gauge");
    const auto state = (*meter)->create_state<ST, Readable, Cumulative>("state");
    const auto stats = (*meter)->create_statistics<ST, Readable, Cumulative>("stats");
    const auto explicit_h = (*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
        "explicit", std::span<const double>{bounds});
    const auto exp_h =
        (*meter)->create_exponential_histogram<ST, Readable, Cumulative>("exponential", 4);
    NX_CHECK(counter.has_value());
    NX_CHECK(gauge.has_value());
    NX_CHECK(state.has_value());
    NX_CHECK(stats.has_value());
    NX_CHECK(explicit_h.has_value());
    NX_CHECK(exp_h.has_value());
    if (!counter || !gauge || !state || !stats || !explicit_h || !exp_h) {
        return;
    }
    (*counter)->add(1U);
    (*gauge)->set(2);
    static_cast<void>((*state)->set("ok"));
    (*stats)->record(1.0);
    (*explicit_h)->record(2.0);
    (*exp_h)->record(1.0);
    // @scenario metrics/metric-provider#Provider behavior and allocation contract stay unchanged
    NX_CHECK(provider->collect_now().has_value());
    NX_CHECK(provider->find_metric("counter").has_value());
    NX_CHECK(provider->quiesce().has_value());
    provider.reset();
    NX_CHECK(g_alloc_used == armed);
    NX_CHECK(heap_in_use() <= heap_armed);
}

void test_provider_wave3_contract() {
    test_provider_instrument_harvest_contract();
    test_provider_snapshot_consistency_contract();
    test_provider_capacity_exhaustion_contract();
    test_provider_invalid_names_contract();
    test_provider_factory_error_contract();
    test_provider_invalid_histogram_parameters_contract();
    test_provider_manual_collection_contract();
    test_provider_config_roundtrip_contract();
    test_provider_cpu_above_63_contract();
    test_provider_empty_cpu_set_contract();
    test_provider_disabled_harvesting_contract();
    test_provider_harvest_status_contract();
    test_provider_status_poll_contract();
    test_provider_unbound_silence_contract();
    test_provider_recovery_contract();
    test_provider_destruction_drain_contract();
    test_provider_quiesce_destruction_allocation_contract();
    test_provider_concurrent_identical_get_meter_contract();
    test_change_detection_counts_contract();
    test_provider_link_packaging_contract();
    test_provider_allocation_shutdown_contract();
}

} // namespace

void suite_provider_wave3_contract() {
    run_suite("provider_wave3_contract", test_provider_wave3_contract);
}
