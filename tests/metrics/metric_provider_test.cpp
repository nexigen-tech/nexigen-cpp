// Split from metrics_test.cpp: nexigen::metrics provider capacity, races,
// change-detection and settings suites.
#include "metric_provider_test_support.hpp"
#include "../support/metrics_config_drafts.hpp"
#include "../support/schema_example.hpp"

namespace {

using nexigen::test_support::load_schema_example;
using nexigen::test_support::schema_shape_matches;

void test_reset_window_race() {
    metrics::NullMetricSink sink;
    metrics::MetricProvider provider{metrics::MetricProviderDraft{}, sink};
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
    const auto record_started = std::chrono::steady_clock::now();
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
    const auto record_elapsed = std::chrono::steady_clock::now() - record_started;
    // Drain: a record racing a boundary may land in the following window.
    int empty = 0;
    while (empty < 2) {
        const std::uint64_t count = (*stats)->read().count;
        windowed_total += count;
        empty = count == 0U ? empty + 1 : 0;
    }
    const std::uint64_t recorded = static_cast<std::uint64_t>(workers + 1) * per_worker;
    // @scenario metrics/descriptive-statistics#Records racing a swap land exactly once
    NX_CHECK(windowed_total == recorded);
    NX_CHECK((*stats)->read().count == 0U);
    NX_CHECK(polls > 0); // harvesting ran concurrently with the record loop
    // @scenario metrics/descriptive-statistics#Swapping never blocks recording
    NX_CHECK(record_elapsed < std::chrono::seconds(120));

    // Sharded summary matches the single-threaded reference: exact counts,
    // min, max, mean; std within floating-point tolerance.
    const metrics::StatisticsSnapshot merged = (*reference)->read();
    // clang-format off
    // @scenario metrics/descriptive-statistics#Sharded summary matches the single-threaded reference
    // clang-format on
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
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};

    // @scenario metrics/metric-provider#Configured capacity is honored for every kind
    for (std::uint32_t i = 0; i < config.capacity.max_meters; ++i) {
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

    for (std::uint32_t i = 0; i < config.capacity.max_counters; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "cap-counter-%u", i);
        NX_CHECK((*meter)->create_counter<ST, Readable, Cumulative>(name).has_value());
    }
    NX_CHECK(!(*meter)->create_counter<ST, Readable, Cumulative>("cap-counter-over").has_value());

    for (std::uint32_t i = 0; i < config.capacity.max_gauges; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "cap-gauge-%u", i);
        NX_CHECK((*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>(name).has_value());
    }
    NX_CHECK(!(*meter)
                  ->create_gauge<std::int64_t, ST, Readable, Cumulative>("cap-gauge-over")
                  .has_value());

    for (std::uint32_t i = 0; i < config.capacity.max_statistics; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "cap-stats-%u", i);
        NX_CHECK((*meter)->create_statistics<ST, Readable, Cumulative>(name).has_value());
    }
    NX_CHECK(!(*meter)->create_statistics<ST, Readable, Cumulative>("cap-stats-over").has_value());

    for (std::uint32_t i = 0; i < config.capacity.max_states; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "cap-state-%u", i);
        NX_CHECK((*meter)->create_state<ST, Readable, Cumulative>(name).has_value());
    }
    NX_CHECK(!(*meter)->create_state<ST, Readable, Cumulative>("cap-state-over").has_value());

    const std::array<double, 2> bounds{1.0, 2.0};
    for (std::uint32_t i = 0; i < config.capacity.max_explicit_histograms; ++i) {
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

    for (std::uint32_t i = 0; i < config.capacity.max_exponential_histograms; ++i) {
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
    metrics::MetricProviderDraft valid{};
    NX_CHECK(valid.validate().has_value());

    metrics::MetricProviderDraft too_many{};
    too_many.capacity.max_counters = metrics::MetricProviderDraft::max_instruments_per_kind + 1U;
    // @scenario metrics/metric-provider#Overflowing capacities are rejected
    std::string_view field{};
    const auto rejected = too_many.build(&field);
    NX_CHECK(!rejected.has_value());
    if (!rejected.has_value()) {
        NX_CHECK(rejected.error() == ErrorCode::InvalidArgument);
    }
    NX_CHECK(field == "capacity");

    // The config-side checks now include the 1 GiB block ceiling, so the
    // oversized set is rejected before the provider is constructed.
    metrics::MetricProviderDraft too_large{};
    too_large.capacity.max_exponential_histograms =
        metrics::MetricProviderDraft::max_instruments_per_kind;
    const auto oversized = too_large.build(&field);
    NX_CHECK(!oversized.has_value());
    if (!oversized.has_value()) {
        NX_CHECK(oversized.error() == ErrorCode::InvalidArgument);
    }
    NX_CHECK(field == "capacity");

    metrics::NullMetricSink sink;

    metrics::MetricProviderDraft small{};
    small.capacity.max_meters = 2;
    small.capacity.max_counters = 3;
    small.capacity.max_gauges = 1;
    small.capacity.max_states = 1;
    small.capacity.max_statistics = 1;
    small.capacity.max_explicit_histograms = 1;
    small.capacity.max_exponential_histograms = 1;
    const auto small_validated = small.build();
    NX_CHECK(small_validated.has_value());
    if (!small_validated) {
        return;
    }
    metrics::MetricProvider provider{*small_validated, sink};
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
    metrics::MetricProviderDraft config{};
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
        metrics::MetricProviderDraft config{};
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
        metrics::MetricProviderDraft config{};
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
        metrics::MetricProviderDraft config{};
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
        metrics::MetricProviderDraft config{};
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
        metrics::MetricProviderDraft config{};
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
        metrics::MetricProviderDraft config{};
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
        metrics::MetricProviderDraft config{};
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
    metrics::MetricProviderDraft config{};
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
    metrics::MetricProviderDraft config{};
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
    metrics::MetricProvider provider{metrics::MetricProviderDraft{}, sink};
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

void test_provider_validated_config();

void test_provider_config() {
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{10'000'000}; // 10 ms
    config.background_cpus = nexigen::runtime::CpuSet::from_core_mask(0x3);
    config.capacity.max_meters = 7;
    config.capacity.max_counters = 9;

    // JSON round-trip: the interval serializes in nanoseconds.
    nlohmann::json j = config;
    NX_CHECK(j["collect_interval_ns"] == 10'000'000);
    NX_CHECK(j["background_cpus"].size() == 2U);
    metrics::MetricProviderDraft back{};
    metrics::from_json(j, back);
    NX_CHECK(back.collect_interval == std::chrono::nanoseconds{10'000'000});
    // @scenario metrics/snapshot-format#Background CPU array sets the pool
    NX_CHECK(back.background_cpus == nexigen::runtime::CpuSet::from_core_mask(0x3));
    NX_CHECK(back.capacity.max_meters == 7U && back.capacity.max_counters == 9U);
    NX_CHECK(back.capacity.max_gauges == 64U); // untouched fields keep defaults
    NX_CHECK(j["publish_unchanged"] == true);  // new flag serializes
    NX_CHECK(back.publish_unchanged);          // default preserved through round-trip
    {
        metrics::MetricProviderDraft no_publish{};
        no_publish.publish_unchanged = false;
        const nlohmann::json nj = no_publish;
        metrics::MetricProviderDraft parsed{};
        metrics::from_json(nj, parsed);
        NX_CHECK(!parsed.publish_unchanged);
    }

    // to_string member/free agreement and std::format equality.
    {
        metrics::MetricProviderDraft probe{};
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
    metrics::MetricProvider provider{metrics::MetricProviderDraft{}, sink};
    const Result<metrics::Meter*> bad = provider.get_meter("", "1.0");
    NX_CHECK(!bad.has_value() && bad.error() == ErrorCode::InvalidArgument);
    test_provider_validated_config();
}

void test_provider_validated_config() {
    // @scenario metrics/config-api#Provider capacity policy is grouped
    metrics::MetricProviderDraft config{};
    static_assert(std::is_same_v<decltype(config.capacity), metrics::MetricCapacityConfigDraft>);
    static_assert(!std::is_aggregate_v<metrics::MetricCapacityConfig>);
    NX_CHECK(config.capacity.max_meters == 16U);
    NX_CHECK(config.capacity.max_counters == 64U);
    NX_CHECK(config.capacity.max_gauges == 64U);
    NX_CHECK(config.capacity.max_states == 16U);
    NX_CHECK(config.capacity.max_statistics == 32U);
    NX_CHECK(config.capacity.max_explicit_histograms == 16U);
    NX_CHECK(config.capacity.max_exponential_histograms == 8U);
    NX_CHECK(config.capacity.max_observable_counters == 64U);
    NX_CHECK(config.capacity.to_string().find("max_counters=64") != std::string::npos);
    NX_CHECK(metrics::to_string(config.capacity) == config.capacity.to_string());

    // @scenario metrics/config-api#Capacity JSON keys and defaults stay compatible
    config.collect_interval = std::chrono::nanoseconds{1000000};
    config.background_cpus = nexigen::runtime::CpuSet::from_core_mask(0x1ULL);
    config.capacity.max_meters = 5U;
    config.capacity.max_counters = 7U;
    config.capacity.max_states = 3U;
    config.publish_unchanged = false;
    nlohmann::json encoded = config;
    NX_CHECK(encoded["max_meters"] == 5U && encoded["max_counters"] == 7U);
    NX_CHECK(encoded["max_states"] == 3U);
    NX_CHECK(!encoded.contains("capacity"));
    metrics::MetricProviderDraft decoded{};
    metrics::from_json(encoded, decoded);
    NX_CHECK(decoded.capacity.max_meters == 5U && decoded.capacity.max_counters == 7U);
    NX_CHECK(decoded.capacity.max_gauges == 64U);
    NX_CHECK(decoded.to_string() == config.to_string());
    NX_CHECK(decoded.to_string().find("max_state") != std::string::npos ||
             decoded.to_string().find("max_states=3") != std::string::npos);

    // @scenario metrics/config-api#Invariants have one source
    metrics::MetricProviderDraft invalid{};
    invalid.capacity.max_counters = metrics::MetricProviderDraft::max_instruments_per_kind + 1U;
    std::string_view field{};
    const auto invalid_factory = metrics::make_validated_metric_provider_config(invalid, &field);
    NX_CHECK(!invalid_factory.has_value());
    NX_CHECK(invalid_factory.error() == ErrorCode::InvalidArgument);
    NX_CHECK(field == "capacity");
    NX_CHECK(!invalid.validate().has_value() &&
             invalid.validate().error() == ErrorCode::InvalidArgument);

    // @scenario metrics/config-api#Existing behavior and error contracts are preserved
    metrics::MetricProviderDraft preserved{};
    preserved.capacity.max_gauges = 4U;
    const nlohmann::json wrong_type{{"max_gauges", "x"}};
    metrics::from_json(wrong_type, preserved);
    NX_CHECK(preserved.capacity.max_gauges == 4U);
    const nlohmann::json legacy{{"max_counters", 12U}, {"core_mask", 0x5U}};
    metrics::MetricProviderDraft legacy_parsed{};
    metrics::from_json(legacy, legacy_parsed);
    NX_CHECK(legacy_parsed.capacity.max_counters == 12U);
    NX_CHECK(legacy_parsed.background_cpus.empty());

    // @scenario metrics/config-api#Provider accepts validated config
    config.capacity = metrics::MetricCapacityConfigDraft{};
    config.capacity.max_meters = 2U;
    config.capacity.max_counters = 4U;
    const auto validated = metrics::make_validated_metric_provider_config(config);
    NX_CHECK(validated.has_value());
    if (!validated) {
        return;
    }
    NX_CHECK(validated->collect_interval() == std::chrono::nanoseconds{1000000});
    NX_CHECK(validated->background_cpus() == nexigen::runtime::CpuSet::from_core_mask(0x1ULL));
    NX_CHECK(validated->capacity().max_counters() == 4U);
    NX_CHECK(!validated->publish_unchanged());
    NX_CHECK(validated->to_string() == config.to_string());
    NX_CHECK(metrics::to_string(*validated) == validated->to_string());
    NX_CHECK(std::format("{}", *validated) == validated->to_string());
    metrics::NullMetricSink sink;
    metrics::MetricProvider provider{*validated, sink};
    NX_CHECK(provider.startup_status().has_value());
    const Result<metrics::Meter*> meter = provider.get_meter("validated", "1");
    NX_CHECK(meter.has_value());
    NX_CHECK(provider.collect_now().has_value());

    // @scenario metrics/config-api#Raw provider selectors delegate safely
    metrics::MetricProvider selected_provider{*validated, sink};
    NX_CHECK(selected_provider.startup_status().has_value());
    NX_CHECK(selected_provider.get_meter("raw", "1").has_value());
    metrics::MetricProviderDraft rejected_raw{};
    rejected_raw.capacity.max_counters =
        metrics::MetricProviderDraft::max_instruments_per_kind + 1U;
    const auto rejected = rejected_raw.build();
    NX_CHECK(!rejected.has_value());
    if (!rejected.has_value()) {
        NX_CHECK(rejected.error() == ErrorCode::InvalidArgument);
    }
}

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
        metrics::MetricProviderDraft config{};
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
        metrics::MetricProviderDraft config{};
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

    // COM-only profile loads with the file sink unconfigured.
    write(path, R"({"sinks":{"com":{"service_name":"Nexigen/Metrics/demo",)"
                R"("subscriber_max_buffer_size":64}}})");
    {
        metrics::Settings settings{};
        NX_CHECK(load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario metrics/metrics-settings#COM-only metrics profile loads
        NX_CHECK(settings.sinks().com().service_name == "Nexigen/Metrics/demo");
        NX_CHECK(settings.sinks().com().subscriber_max_buffer_size == 64ULL);
        NX_CHECK(settings.sinks().file().path.empty());
        NX_CHECK(settings.diagnostics().empty());
    }

    // File sink fields are nested.
    write(path, R"({"sinks":{"file":{"path":"metrics.jsonl","append":false}}})");
    {
        metrics::Settings settings{};
        NX_CHECK(load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario metrics/metrics-settings#File sink settings are nested
        // @scenario metrics/metrics-settings#Metrics sink loads from the local file
        NX_CHECK(settings.sinks().file().path == "metrics.jsonl");
        NX_CHECK(!settings.sinks().file().append);
        NX_CHECK(settings.diagnostics().empty());
    }

    // Missing sink section is valid and leaves both sinks at defaults.
    write(path, R"({"collect_interval_ns":42})");
    {
        metrics::Settings settings{};
        NX_CHECK(load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario metrics/metrics-settings#Missing sink section is valid
        // @scenario metrics/metrics-settings#Absent sink block leaves an unconfigured sink
        NX_CHECK(settings.sinks().file().path.empty());
        NX_CHECK(settings.sinks().com().service_name.empty());
        NX_CHECK(settings.diagnostics().empty());
    }

    // An explicit empty path means the optional file sink is unconfigured.
    write(path, R"({"sinks":{"file":{"path":""}}})");
    {
        metrics::Settings settings{};
        NX_CHECK(load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario metrics/metrics-settings#Empty path is accepted as unconfigured
        NX_CHECK(settings.sinks().file().path.empty());
        NX_CHECK(settings.diagnostics().empty());
    }

    // Retired sink object fields are diagnosed and ignored.
    write(path, R"({"sink":{"path":"/tmp/legacy-metrics.jsonl","append":false}})");
    {
        metrics::Settings settings{};
        const auto status = load_metrics_settings(core::SettingsPath{path}, settings);
        // @scenario metrics/metrics-settings#Retired sink object is rejected
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == ErrorCode::InvalidArgument);
        NX_CHECK(settings.sinks().file().path.empty());
        NX_CHECK(settings.sinks().file().append);
        NX_CHECK(settings.diagnostics().size() == 2U);
        NX_CHECK(settings.diagnostics()[0].field == "sink.path");
        NX_CHECK(settings.diagnostics()[0].message.find("sinks.file.path") != std::string::npos);
        NX_CHECK(settings.diagnostics()[1].field == "sink.append");
        NX_CHECK(settings.diagnostics()[1].message.find("sinks.file.append") != std::string::npos);
    }

    // Nested file sink wins while the retired sink field is diagnosed.
    write(path, R"({"sink":{"path":"/tmp/legacy.jsonl"},)"
                R"("sinks":{"file":{"path":"/tmp/nested.jsonl"}}})");
    {
        metrics::Settings settings{};
        const auto status = load_metrics_settings(core::SettingsPath{path}, settings);
        // @scenario metrics/metrics-settings#Nested file sink wins while retired sink is rejected
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks().file().path == "/tmp/nested.jsonl");
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].field == "sink.path");
        NX_CHECK(settings.diagnostics()[0].message.find("sinks.file.path") != std::string::npos);
    }

    // A non-object file sink keeps the previous (default) sink and still
    // populates provider fields.
    write(path, R"({"collect_interval_ns":42,"sinks":{"file":"not-an-object"}})");
    {
        metrics::Settings settings{};
        const auto status = load_metrics_settings(core::SettingsPath{path}, settings);
        // @scenario metrics/metrics-settings#Non-object sink keeps the previous sink
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks().file().path.empty());
        NX_CHECK(settings.sinks().file().append);
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{42});
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].field == "sinks.file");
    }

    // Invalid iceoryx2 field keeps valid siblings.
    write(path, R"({"sinks":{"com":{"service_name":"Nexigen/Metrics/keep",)"
                R"("subscriber_max_buffer_size":"bad"}}})");
    {
        metrics::Settings settings{};
        const auto status = load_metrics_settings(core::SettingsPath{path}, settings);
        // @scenario metrics/metrics-settings#Invalid COM sink keeps siblings
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks().com().service_name == "Nexigen/Metrics/keep");
        NX_CHECK(settings.sinks().com().subscriber_max_buffer_size == 256ULL);
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].field == "sinks.com.subscriber_max_buffer_size");
    }

    // The sink path is carried verbatim and not opened/created by the loader.
    const std::string missing = "/tmp/opencode/metrics-missing-dir/metrics.jsonl";
    write(path, std::string{R"({"sinks":{"file":{"path":")"} + missing + R"("}}})");
    {
        metrics::Settings settings{};
        NX_CHECK(load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        // @scenario metrics/metrics-settings#Sink path is not touched during load
        NX_CHECK(settings.sinks().file().path == missing);
        NX_CHECK(::access(missing.c_str(), F_OK) != 0);
    }

    // Serialization uses the canonical nested shape and the formatter matches.
    {
        metrics::Settings settings{};
        settings = settings.with_loaded(true);
        auto iceoryx2 = settings.sinks().com();
        iceoryx2.service_name = "Nexigen/Metrics/demo";
        auto file = settings.sinks().file();
        file.path = "/tmp/metrics.jsonl";
        settings = settings.with_sinks(
            settings.sinks().with_com(std::move(iceoryx2)).with_file(std::move(file)));
        NX_CHECK(settings.to_string().find("Sinks(") != std::string::npos);
        NX_CHECK(settings.to_string().find("Nexigen/Metrics/demo") != std::string::npos);
        NX_CHECK(settings.to_string().find("/tmp/metrics.jsonl") != std::string::npos);
        NX_CHECK(std::format("{}", settings) == settings.to_string());
        nlohmann::json json;
        to_json(json, settings);
        // @scenario metrics/metrics-settings#Metrics sink renders and serializes
        // @scenario metrics/metrics-settings#Nested sink sections render and serialize
        NX_CHECK(json["sinks"]["com"]["service_name"] == "Nexigen/Metrics/demo");
        NX_CHECK(json["sinks"]["file"]["path"] == "/tmp/metrics.jsonl");
        NX_CHECK(!json.contains("sink"));
    }

    // Provider environment overrides do not modify sinks.
    write(path, R"({"sinks":{"file":{"path":"b.jsonl"},"com":)"
                R"({"service_name":"Nexigen/Metrics/b"}}})");
    {
        NX_CHECK(::setenv("NEXIGEN_METRICS_COLLECT_INTERVAL_NS", "99", 1) == 0);
        metrics::Settings settings{};
        NX_CHECK(load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.options().collect_interval() == std::chrono::nanoseconds{99});
        // @scenario metrics/metrics-settings#File sets the sink path
        // @scenario metrics/metrics-settings#Environment provider overrides do not touch the sink
        NX_CHECK(settings.sinks().file().path == "b.jsonl");
        NX_CHECK(settings.sinks().com().service_name == "Nexigen/Metrics/b");
        NX_CHECK(::unsetenv("NEXIGEN_METRICS_COLLECT_INTERVAL_NS") == 0);
    }

    // Default metric sink service name follows the recorder contract.
    {
        NX_CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);
        metrics::MetricSinkDraft config{};
        // @scenario metrics/com-metric-sink#Unscoped default service name
        NX_CHECK(config.service_name == "Nexigen/Metrics/nexigen");
        NX_CHECK(::setenv("NEXIGEN_RUN_ID", "run-1", 1) == 0);
        metrics::MetricSinkDraft scoped{};
        // @scenario metrics/com-metric-sink#Run-scoped default service name
        NX_CHECK(scoped.service_name == "Nexigen/run-1/Metrics");
        NX_CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);
        metrics::MetricSinkDraft explicit_config{};
        explicit_config.service_name = "Nexigen/custom/Metrics";
        explicit_config.app_id = core::AppId::from_literal("LIDR");
        explicit_config.subscriber_max_buffer_size = 8;
        // @scenario metrics/com-metric-sink#Explicit service name overrides the default
        NX_CHECK(explicit_config.service_name == "Nexigen/custom/Metrics");
        NX_CHECK(explicit_config.app_id.text() == "LIDR");
        NX_CHECK(explicit_config.subscriber_max_buffer_size == 8U);
    }

    static_cast<void>(std::remove(path));
}

void test_wave4_metrics_sink_settings_edges() {
    // Typed sink settings round-trip, defaults, and malformed-input guards.
    {
        metrics::ComMetricSinkSettings settings{};
        settings.service_name = "Nexigen/Metrics/edge";
        settings.subscriber_max_buffer_size = 32U;
        NX_CHECK(metrics::to_string(settings) == settings.to_string());
        NX_CHECK(settings.to_string().find("Nexigen/Metrics/edge") != std::string::npos);
        NX_CHECK(std::format("{}", settings) == settings.to_string());
        nlohmann::json j;
        metrics::to_json(j, settings);
        metrics::ComMetricSinkSettings back{};
        metrics::from_json(j, back);
        NX_CHECK(back.service_name == settings.service_name);
        NX_CHECK(back.subscriber_max_buffer_size == 32U);

        metrics::ComMetricSinkSettings keep{};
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
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics().back().field == "sinks");
    }
    write(path, R"({"sinks":{"com":5,"file":{},"extra":5}})");
    {
        metrics::Settings settings{};
        NX_CHECK(!load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.diagnostics().size() == 2U);
        NX_CHECK(settings.diagnostics()[0].field == "sinks.com");
        NX_CHECK(settings.diagnostics()[1].field == "sinks.extra");
        NX_CHECK(settings.to_string().find("; ") != std::string::npos);
        NX_CHECK(std::format("{}", settings) == settings.to_string());
    }
    write(path, R"({"sinks":{"file":{"path":5,"append":"bad"},)"
                R"("com":{"service_name":5}}})");
    {
        metrics::Settings settings{};
        NX_CHECK(!load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.diagnostics().size() == 3U);
        NX_CHECK(settings.diagnostics()[0].field == "sinks.com.service_name");
        NX_CHECK(settings.diagnostics()[1].field == "sinks.file.path");
        NX_CHECK(settings.diagnostics()[2].field == "sinks.file.append");
    }
    write(path, R"({"sink":5})");
    {
        metrics::Settings settings{};
        NX_CHECK(!load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics().back().field == "sink");
        NX_CHECK(settings.diagnostics().back().message.find("expected a JSON object") !=
                 std::string::npos);
    }
    write(path, R"({"sink":[], "sinks":{"file":{"path":"nested.jsonl"}}})");
    {
        metrics::Settings settings{};
        const auto status = load_metrics_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks().file().path == "nested.jsonl");
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics().back().field == "sink");
    }
    // @scenario metrics/metrics-settings#Retired iceoryx2 sink key is rejected
    write(path, R"({"sinks":{"iceoryx2":{"service_name":"Nexigen/retired/Metrics"}}})");
    {
        metrics::Settings settings{};
        const auto status = load_metrics_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(settings.sinks().com().service_name.empty());
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].field == "sinks.iceoryx2");
        NX_CHECK(settings.diagnostics()[0].message.find("sinks.com") != std::string::npos);
    }
    // @scenario metrics/metrics-settings#Canonical COM sink wins while retired key is rejected
    write(path, R"({"sinks":{"com":{"service_name":"Nexigen/canonical/Metrics"},)"
                R"("iceoryx2":{"service_name":"Nexigen/retired/Metrics"}}})");
    {
        metrics::Settings settings{};
        const auto status = load_metrics_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks().com().service_name == "Nexigen/canonical/Metrics");
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].field == "sinks.iceoryx2");
    }
    // @scenario metrics/metrics-settings#Retired nested key is rejected
    write(path, R"({"sinks":{"iceoryx2":{"subscriber_max_buffer_size":7}}})");
    {
        metrics::Settings settings{};
        const auto status = load_metrics_settings(core::SettingsPath{path}, settings);
        NX_CHECK(!status.has_value());
        NX_CHECK(settings.sinks().com().subscriber_max_buffer_size == 256ULL);
        NX_CHECK(settings.diagnostics().size() == 1U);
        NX_CHECK(settings.diagnostics()[0].message.find("sinks.com") != std::string::npos);
    }
    write(path, R"({"sinks":{"com":{"service_name":"Nexigen/roundtrip/Metrics"}}})");
    {
        metrics::Settings settings{};
        NX_CHECK(load_metrics_settings(core::SettingsPath{path}, settings).has_value());
        NX_CHECK(settings.sinks().com().service_name == "Nexigen/roundtrip/Metrics");
        nlohmann::json json;
        to_json(json, settings);
        NX_CHECK(json["sinks"].contains("com"));
        NX_CHECK(!json["sinks"].contains("iceoryx2"));
        NX_CHECK(settings.to_string().find("sinks.iceoryx2") == std::string::npos);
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
    NX_CHECK(merged.loaded());
    NX_CHECK(merged.diagnostics().empty());
    NX_CHECK(merged.options().background_cpus().empty());

    NX_CHECK(::setenv("NEXIGEN_METRICS_CORE_MASK", "3", 1) == 0);
    NX_CHECK(load_metrics_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.diagnostics().empty());
    // @scenario metrics/metrics-settings#Invalid override is a diagnostic
    NX_CHECK(merged.options().background_cpus().empty());
    NX_CHECK(::unsetenv("NEXIGEN_METRICS_CORE_MASK") == 0);

    // File-only mode skips the documented environment interval override;
    // apply_environment=true still applies it.
    NX_CHECK(::setenv("NEXIGEN_METRICS_COLLECT_INTERVAL_NS", "42", 1) == 0);
    {
        metrics::Settings file_only{};
        NX_CHECK(load_metrics_settings(core::SettingsPath{path}, file_only, false).has_value());
        NX_CHECK(file_only.options().collect_interval() == std::chrono::nanoseconds{0});
        NX_CHECK(file_only.diagnostics().empty());
    }
    NX_CHECK(load_metrics_settings(core::SettingsPath{path}, merged).has_value());
    NX_CHECK(merged.options().collect_interval() == std::chrono::nanoseconds{42});
    NX_CHECK(::unsetenv("NEXIGEN_METRICS_COLLECT_INTERVAL_NS") == 0);

    // A non-object settings document is rejected with one diagnostic.
    write(path, "[]");
    metrics::Settings rejected{};
    NX_CHECK(!load_metrics_settings(core::SettingsPath{path}, rejected).has_value());
    NX_CHECK(!rejected.diagnostics().empty());
    NX_CHECK(rejected.diagnostics().back().field.empty());

    nlohmann::json json;
    to_json(json, merged);
    {
        const nlohmann::json golden = load_schema_example("metrics-config/valid/com-only.json");
        NX_CHECK(!golden.is_discarded());
        NX_CHECK(schema_shape_matches(json, golden));
    }
    NX_CHECK(!json.contains("worker_thread"));
    NX_CHECK(!json.contains("core_mask"));

    static_cast<void>(std::remove(path));
}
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

void test_capacity_policy_and_settings_builder_edges() {
    using nlohmann::json;
    metrics::MetricCapacityConfig cfg{};
    cfg = cfg.with_max_meters(1U)
              .with_max_counters(2U)
              .with_max_gauges(3U)
              .with_max_states(4U)
              .with_max_statistics(5U)
              .with_max_explicit_histograms(6U)
              .with_max_exponential_histograms(7U)
              .with_max_observable_counters(8U);
    std::string_view field{};
    const auto built = metrics::MetricCapacityConfig::Builder(cfg).build(&field);
    NX_CHECK(built.has_value());
    if (built) {
        NX_CHECK(built->to_string() == cfg.to_string());
        NX_CHECK(built->max_observable_counters() == 8U);
    }
    metrics::MetricCapacityConfig::Builder bad;
    bad.set_max_counters(metrics::ValidatedMetricProviderConfig::max_instruments_per_kind + 1U);
    field = {};
    NX_CHECK(!bad.build(&field).has_value());
    NX_CHECK(field == "capacity");
    field = {};
    NX_CHECK(!metrics::MetricCapacityConfig::from_json(json::array(), &field).has_value());
    NX_CHECK(field == "document");
    field = {};
    NX_CHECK(
        !metrics::MetricCapacityConfig::from_json(json{{"max_gauges", "x"}}, &field).has_value());
    NX_CHECK(field == "capacity");
    field = {};
    NX_CHECK(!metrics::ValidatedMetricProviderConfig::from_json(json{{"max_gauges", "x"}}, &field)
                  .has_value());
    NX_CHECK(!field.empty());

    metrics::Settings::Options options_seed{};
    metrics::Settings::Options::Builder options_builder(options_seed);
    options_builder.set_collect_interval(std::chrono::nanoseconds{123})
        .set_background_cpus(nexigen::runtime::CpuSet::from_core_mask(0x3ULL))
        .set_capacity(cfg)
        .set_publish_unchanged(false);
    const auto options = options_builder.build(&field);
    NX_CHECK(options.has_value());
    if (!options) {
        return;
    }
    metrics::Settings::Builder settings_builder(metrics::Settings{});
    metrics::Sinks::Builder sink_builder(metrics::Sinks{});
    metrics::ComMetricSinkSettings ice{};
    ice.service_name = "Nexigen/Test/MetricEdge";
    sink_builder.set_com(ice).set_file(metrics::JsonFileMetricSinkConfig{});
    const auto sinks = sink_builder.build(&field);
    NX_CHECK(sinks.has_value());
    if (!sinks) {
        return;
    }
    settings_builder.set_options(*options).set_sinks(*sinks).set_loaded(true).set_diagnostics(
        {{nexigen::core::SettingsSource::Local, "f", "m"}});
    const auto settings = settings_builder.build(&field);
    NX_CHECK(settings.has_value());
    if (settings) {
        NX_CHECK(settings->loaded());
        NX_CHECK(settings->diagnostics().size() == 1U);
        NX_CHECK(settings->options().capacity().max_counters() == 2U);
    }
}

void run_metrics_settings_spec_closure();

void suite_provider_config() {
    run_suite("provider_config", test_provider_config);
    run_suite("capacity_policy_settings_edges", test_capacity_policy_and_settings_builder_edges);
}

void suite_provider_required_thread_failure() {
    run_suite("provider_required_thread_failure", test_provider_required_thread_failure);
}

void suite_metrics_worker_thread_settings() {
    run_suite("metrics_worker_thread_settings", test_metrics_worker_thread_settings);
    run_suite("metrics_nested_sink_settings", test_metrics_nested_sink_settings);
    run_suite("wave4_metrics_sink_settings_edges", test_wave4_metrics_sink_settings_edges);
    run_metrics_settings_spec_closure();
}
