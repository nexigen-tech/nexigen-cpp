// Split from metrics_test.cpp: nexigen::metrics DescriptiveStatistics.

#include "metrics_test_support.hpp"
#include "../support/metrics_config_drafts.hpp"

namespace {

static void check_single_and_empty_statistics(metrics::Meter& meter) {
    // @scenario metrics/descriptive-statistics#Single sample has zero spread
    const auto single = meter.create_statistics<ST, Readable, Cumulative>("single_sample");
    NX_CHECK(single.has_value());
    if (single) {
        (*single)->record(7.5);
        const metrics::StatisticsSnapshot one = (*single)->read();
        NX_CHECK(one.count == 1U);
        NX_CHECK(one.min == 7.5 && one.max == 7.5 && one.mean == 7.5);
        NX_CHECK(one.stddev == 0.0);
    }

    // An empty instrument is well defined.
    const auto empty = meter.create_statistics<ST, Readable, Cumulative>("empty");
    NX_CHECK(empty.has_value());
    if (empty) {
        const metrics::StatisticsSnapshot blank = (*empty)->read();
        // @scenario metrics/descriptive-statistics#Empty statistics are well defined
        NX_CHECK(blank.count == 0U);
        NX_CHECK(blank.min == 0.0 && blank.max == 0.0 && blank.mean == 0.0 && blank.stddev == 0.0);
    }
}

static void check_windowed_and_json_statistics(metrics::Meter& meter) {
    // Reset-on-read windows report only the interval's samples.
    const auto windowed = meter.create_statistics<ST, Readable, ResetOnRead>("windowed");
    NX_CHECK(windowed.has_value());
    if (!windowed) {
        return;
    }
    (*windowed)->record(1.0);
    (*windowed)->record(3.0);
    NX_CHECK((*windowed)->read().count == 2U);
    NX_CHECK((*windowed)->read().count == 0U);
    (*windowed)->record(5.0);
    NX_CHECK((*windowed)->read().count == 1U);

    // Diagnostic JSON is non-consuming (spec metrics/descriptive-statistics
    // "Instrument JSON does not consume the window").
    const auto json_windowed = meter.create_statistics<ST, Readable, ResetOnRead>("json_windowed");
    NX_CHECK(json_windowed.has_value());
    if (json_windowed) {
        (*json_windowed)->record(2.0);
        (*json_windowed)->record(4.0);
        // @scenario metrics/descriptive-statistics#Instrument JSON does not consume the window
        const nlohmann::json encoded = **json_windowed;
        NX_CHECK(encoded["statistics"]["count"] == 2U);
        const metrics::StatisticsSnapshot after_json = (*json_windowed)->read();
        NX_CHECK(after_json.count == 2U);
        NX_CHECK((*json_windowed)->read().count == 0U);
    }
}

static void check_welford_merge(const double (&fixture)[8]) {
    // The Welford core (design D9): the merge matches the single pass.
    metrics::detail::WelfordState whole{};
    metrics::detail::WelfordState part_a{};
    metrics::detail::WelfordState part_b{};
    for (std::size_t i = 0; i < 8; ++i) {
        metrics::detail::welford_add(whole, fixture[i]);
        (i < 4 ? part_a : part_b) = (i < 4) ? part_a : part_b;
        if (i < 4) {
            metrics::detail::welford_add(part_a, fixture[i]);
        } else {
            metrics::detail::welford_add(part_b, fixture[i]);
        }
    }
    const metrics::detail::WelfordState combined = metrics::detail::welford_merge(part_a, part_b);
    NX_CHECK(combined.count == whole.count);
    NX_CHECK(std::abs(combined.mean - whole.mean) < 1e-12);
    NX_CHECK(std::abs(metrics::detail::population_std(combined) -
                      metrics::detail::population_std(whole)) < 1e-12);
}

void test_statistics() {
    metrics::NullMetricSink sink;
    metrics::MetricProvider provider{metrics::MetricProviderDraft{}, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("engine", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }

    // The spec fixture: 2,4,4,4,5,5,7,9 -> mean 5, population std 2.
    const auto stats = (*meter)->create_statistics<ST, Readable, Cumulative>("latency");
    NX_CHECK(stats.has_value());
    if (!stats) {
        return;
    }
    const double fixture[] = {2, 4, 4, 4, 5, 5, 7, 9};
    // @scenario metrics/descriptive-statistics#Known sequence produces exact summary
    for (const double value : fixture) {
        (*stats)->record(value);
    }
    // @scenario metrics/descriptive-statistics#Read returns the live summary
    const metrics::StatisticsSnapshot summary = (*stats)->read();
    NX_CHECK(summary.count == 8U);
    NX_CHECK(summary.min == 2.0);
    NX_CHECK(summary.max == 9.0);
    NX_CHECK(std::abs(summary.mean - 5.0) < 1e-12);
    NX_CHECK(std::abs(summary.stddev - 2.0) < 1e-12);

    // @scenario metrics/descriptive-statistics#Snapshot returns the full record
    const metrics::MetricRecord stats_record = (*stats)->snapshot();
    NX_CHECK(stats_record.kind == metrics::MetricKind::DescriptiveStatistics);
    NX_CHECK(metrics::detail::view_name(stats_record.identity.meter_name) == "engine");
    NX_CHECK(metrics::detail::view_name(stats_record.identity.metric_name) == "latency");
    NX_CHECK(stats_record.concurrency == ST);
    NX_CHECK(stats_record.access == Readable);
    NX_CHECK(stats_record.reset == Cumulative);
    NX_CHECK(stats_record.statistics.count == 8U);
    NX_CHECK(std::abs(stats_record.statistics.mean - 5.0) < 1e-12);
    NX_CHECK(std::abs(stats_record.statistics.stddev - 2.0) < 1e-12);

    check_single_and_empty_statistics(**meter);

    // Non-finite samples are ignored and counted.
    (*stats)->record(std::nan(""));
    (*stats)->record(std::numeric_limits<double>::infinity());
    const metrics::StatisticsSnapshot after = (*stats)->read();
    // @scenario metrics/descriptive-statistics#Non-finite samples are ignored visibly
    NX_CHECK(after.count == 8U);
    NX_CHECK(after.ignored_samples == 2U);
    NX_CHECK(after.min == 2.0 && after.max == 9.0);
    NX_CHECK(std::abs(after.mean - 5.0) < 1e-12);
    NX_CHECK(std::abs(after.stddev - 2.0) < 1e-12);

    check_windowed_and_json_statistics(**meter);
    check_welford_merge(fixture);

    // The serialization surface.
    const std::string text = (*stats)->to_string();
    // @scenario metrics/descriptive-statistics#Diagnostics render
    NX_CHECK(!text.empty());
    NX_CHECK(metrics::to_string(**stats) == text);
    NX_CHECK(std::format("{}", **stats) == text);
    NX_CHECK(text.find("DescriptiveStatistics(") != std::string::npos);
    NX_CHECK(text.find("count=8") != std::string::npos);
    NX_CHECK(text.find("mean=5") != std::string::npos);
    NX_CHECK(text.find("SingleThreaded") != std::string::npos);
    NX_CHECK(text.find("Readable") != std::string::npos);
    NX_CHECK(text.find("Cumulative") != std::string::npos);
    const std::string snapshot_text = summary.to_string();
    NX_CHECK(metrics::to_string(summary) == snapshot_text);
    NX_CHECK(std::format("{}", summary) == snapshot_text);
    NX_CHECK(snapshot_text.find("count=8") != std::string::npos);
    NX_CHECK(snapshot_text.find("mean=5") != std::string::npos);
    nlohmann::json j = **stats;
    // @scenario metrics/descriptive-statistics#Instrument JSON is write-only
    NX_CHECK(j.is_object());
    NX_CHECK(j["kind"] == "DescriptiveStatistics");
    NX_CHECK(j["statistics"]["count"] == 8U);
    static_assert(
        !JsonDeserializableForTest<metrics::DescriptiveStatistics<ST, Readable, Cumulative>>);
}

void test_statistics_phases_and_harvest() {
    RecordingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("phases", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto cumulative =
        (*meter)->create_statistics<ST, Readable, Cumulative>("cumulative_phases");
    NX_CHECK(cumulative.has_value());
    if (!cumulative) {
        return;
    }

    // @scenario metrics/descriptive-statistics#Moments accumulate across reads
    (*cumulative)->record(2.0);
    (*cumulative)->record(4.0);
    const metrics::StatisticsSnapshot first = (*cumulative)->read();
    NX_CHECK(first.count == 2U);
    NX_CHECK(std::abs(first.mean - 3.0) < 1e-12);
    const metrics::MetricRecord second = (*cumulative)->snapshot();
    NX_CHECK(second.statistics.count == 2U);
    NX_CHECK(std::abs(second.statistics.mean - 3.0) < 1e-12);
    (*cumulative)->record(6.0);
    const metrics::StatisticsSnapshot third = (*cumulative)->read();
    NX_CHECK(third.count == 3U);
    NX_CHECK(std::abs(third.mean - 4.0) < 1e-12);
    (*cumulative)->record(8.0);
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.have_first());
    NX_CHECK(sink.first().statistics.count == 4U);
    NX_CHECK(std::abs(sink.first().statistics.mean - 5.0) < 1e-12);

    // @scenario metrics/descriptive-statistics#Harvest does not reset cumulative moments
    const std::uint32_t batches_before = sink.batches();
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.batches() == batches_before + 1U);
    NX_CHECK(sink.first().statistics.count == 4U);
    NX_CHECK(std::abs(sink.first().statistics.mean - 5.0) < 1e-12);
    NX_CHECK(std::abs(sink.first().statistics.stddev - std::sqrt(5.0)) < 1e-12);

    const auto windowed = (*meter)->create_statistics<ST, Readable, ResetOnRead>("window_phases");
    NX_CHECK(windowed.has_value());
    if (!windowed) {
        return;
    }
    // @scenario metrics/descriptive-statistics#Window contains exactly the interval's samples
    (*windowed)->record(2.0);
    (*windowed)->record(4.0);
    (*windowed)->record(6.0);
    const metrics::StatisticsSnapshot first_window = (*windowed)->read();
    NX_CHECK(first_window.count == 3U);
    NX_CHECK(first_window.min == 2.0 && first_window.max == 6.0);
    NX_CHECK(std::abs(first_window.mean - 4.0) < 1e-12);
    (*windowed)->record(10.0);
    (*windowed)->record(20.0);
    const metrics::StatisticsSnapshot second_window = (*windowed)->read();
    NX_CHECK(second_window.count == 2U);
    NX_CHECK(second_window.min == 10.0 && second_window.max == 20.0);
    NX_CHECK(std::abs(second_window.mean - 15.0) < 1e-12);
    NX_CHECK((*windowed)->read().count == 0U);
}

void test_last_value_single_threaded() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("last", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }

    // @scenario metrics/descriptive-statistics#Single-threaded last value is exact
    const auto exact = (*meter)->create_statistics<ST, Readable, Cumulative>("exact");
    NX_CHECK(exact.has_value());
    if (!exact) {
        return;
    }
    (*exact)->record(2.0);
    (*exact)->record(4.0);
    (*exact)->record(9.0);
    const metrics::StatisticsSnapshot snapshot = (*exact)->read();
    NX_CHECK(snapshot.count == 3U);
    NX_CHECK(snapshot.min == 2.0 && snapshot.max == 9.0);
    NX_CHECK(snapshot.mean == 5.0);
    NX_CHECK(snapshot.last_value == 9.0);

    // @scenario metrics/descriptive-statistics#Cumulative keeps the latest observation
    const auto cumulative = (*meter)->create_statistics<ST, Readable, Cumulative>("cumulative");
    NX_CHECK(cumulative.has_value());
    if (cumulative) {
        (*cumulative)->record(2.0);
        (*cumulative)->record(4.0);
        const metrics::StatisticsSnapshot first = (*cumulative)->read();
        NX_CHECK(first.count == 2U && first.last_value == 4.0);
        (*cumulative)->record(9.0);
        const metrics::StatisticsSnapshot second = (*cumulative)->read();
        NX_CHECK(second.count == 3U && second.mean == 5.0);
        NX_CHECK(second.min == 2.0 && second.max == 9.0);
        NX_CHECK(second.last_value == 9.0);
    }

    // @scenario metrics/descriptive-statistics#Reset-on-read clears the window value
    const auto windowed = (*meter)->create_statistics<ST, Readable, ResetOnRead>("reset_last");
    NX_CHECK(windowed.has_value());
    if (windowed) {
        (*windowed)->record(3.0);
        (*windowed)->record(7.0);
        const metrics::StatisticsSnapshot first = (*windowed)->read();
        NX_CHECK(first.count == 2U && first.last_value == 7.0);
        const metrics::StatisticsSnapshot empty = (*windowed)->read();
        NX_CHECK(empty.count == 0U);
        NX_CHECK(empty.last_value == 0.0);
        (*windowed)->record(11.0);
        const metrics::StatisticsSnapshot next = (*windowed)->read();
        NX_CHECK(next.count == 1U && next.last_value == 11.0);
    }

    // @scenario metrics/descriptive-statistics#Ignored samples do not replace last value
    const auto ignored = (*meter)->create_statistics<ST, Readable, Cumulative>("ignored_last");
    NX_CHECK(ignored.has_value());
    if (ignored) {
        (*ignored)->record(5.0);
        (*ignored)->record(std::numeric_limits<double>::quiet_NaN());
        (*ignored)->record(std::numeric_limits<double>::infinity());
        const metrics::StatisticsSnapshot after_ignored = (*ignored)->read();
        NX_CHECK(after_ignored.count == 1U);
        NX_CHECK(after_ignored.last_value == 5.0);
        NX_CHECK(after_ignored.ignored_samples == 2U);
        NX_CHECK(after_ignored.mean == 5.0 && after_ignored.min == 5.0 && after_ignored.max == 5.0);
    }
}

void test_last_value_multi_threaded() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("last_mt", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    // Multi-threaded storage keeps the documented approximate slot-order value
    // (exact here because a single recording thread uses one slot).
    const auto mt = (*meter)->create_statistics<MT, Readable, Cumulative>("mt_last");
    NX_CHECK(mt.has_value());
    if (mt) {
        (*mt)->record(1.0);
        (*mt)->record(2.0);
        (*mt)->record(3.0);
        const metrics::StatisticsSnapshot mt_snapshot = (*mt)->read();
        NX_CHECK(mt_snapshot.count == 3U);
        NX_CHECK(mt_snapshot.last_value == 3.0);
        (*mt)->record(0.5);
        const metrics::StatisticsSnapshot mt_lower = (*mt)->read();
        NX_CHECK(mt_lower.min == 0.5 && mt_lower.last_value == 0.5);
    }

    // The Welford merge keeps the later slot's last value.
    metrics::detail::WelfordState left{};
    metrics::detail::WelfordState right{};
    metrics::detail::welford_add(left, 5.0);
    metrics::detail::welford_add(left, 1.0);
    metrics::detail::welford_add(right, 2.0);
    metrics::detail::welford_add(right, 9.0);
    NX_CHECK(metrics::detail::welford_merge(left, right).last_value == 9.0);
    NX_CHECK(metrics::detail::welford_merge(right, left).last_value == 1.0);
}

void test_last_value() {
    test_last_value_single_threaded();
    test_last_value_multi_threaded();
}

// --- explicit-bucket histogram (spec metrics/explicit-histogram).

} // namespace

void suite_statistics() {
    run_suite("statistics", test_statistics);
    run_suite("last_value", test_last_value);
    run_suite("statistics_phases_and_harvest", test_statistics_phases_and_harvest);
}
