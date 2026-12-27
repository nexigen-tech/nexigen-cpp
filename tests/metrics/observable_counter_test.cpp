// Split from metrics_test.cpp: ObservableCounter, absolute observations and
// observable capacity (spec metrics/observable-counter).
#include "metrics_test_support.hpp"
#include "../support/metrics_config_drafts.hpp"

#include <array>
#include <string>

#include <nexigen/metrics/observable_counter.hpp>

namespace {

using nexigen::contracts::MetricLabels;

template <class T>
concept DeserializableFromJson =
    requires(const nlohmann::json& j, T& value) { from_json(j, value); };

MetricLabels observable_labels() {
    const std::array<MetricLabels::Entry, 1> entries{{{"cpu", "0"}}};
    MetricLabels labels{};
    const Status built = MetricLabels::build(entries, labels);
    NX_CHECK(built.has_value());
    return labels;
}

void test_observable_counter_absolute() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.capacity.max_observable_counters = 8;
    metrics::MetricProvider provider{config, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("probe", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }

    // @scenario metrics/observable-counter#Absolute observations update the current value
    const auto integer_counter = (*meter)->create_observable_counter<std::uint64_t>("abs", "count");
    NX_CHECK(integer_counter.has_value());
    if (!integer_counter) {
        return;
    }
    NX_CHECK(metrics::ObservableCounter<std::uint64_t>::kind ==
             metrics::MetricKind::ObservableCounter);
    NX_CHECK(metrics::ObservableCounter<std::uint64_t>::reset == metrics::ResetPolicy::Cumulative);
    const std::uint64_t gen0 = (*integer_counter)->generation();
    (*integer_counter)->observe(10U);
    (*integer_counter)->observe(25U);
    NX_CHECK((*integer_counter)->read() == 25U);
    NX_CHECK((*integer_counter)->generation() > gen0);
    const metrics::MetricRecord integer_record = (*integer_counter)->snapshot();
    NX_CHECK(integer_record.kind == metrics::MetricKind::ObservableCounter);
    NX_CHECK(integer_record.reset == metrics::ResetPolicy::Cumulative);
    NX_CHECK(integer_record.scalar.counter == 25U);
    NX_CHECK(!integer_record.scalar.is_double);
    NX_CHECK(integer_record.scalar_value().counter == 25U);
    NX_CHECK(std::get<std::uint64_t>(integer_record.value()) == 25U); // NX_ALLOW_VALUE

    const auto double_counter = (*meter)->create_observable_counter<double>("ratio", "1");
    NX_CHECK(double_counter.has_value());
    if (!double_counter) {
        return;
    }
    (*double_counter)->observe(1.5);
    (*double_counter)->observe(3.25);
    NX_CHECK((*double_counter)->read() == 3.25);
    const metrics::MetricRecord double_record = (*double_counter)->snapshot();
    NX_CHECK(double_record.kind == metrics::MetricKind::ObservableCounter);
    NX_CHECK(double_record.scalar.is_double);
    NX_CHECK(double_record.scalar.gauge_double == 3.25);
    NX_CHECK(std::get<double>(double_record.value()) == 3.25); // NX_ALLOW_VALUE

    // The single-threaded observe path is allocation-free.
    const std::size_t armed = g_alloc_used;
    for (std::uint64_t i = 0U; i < 1000U; ++i) {
        (*integer_counter)->observe(i);
    }
    NX_CHECK(g_alloc_used == armed);
    NX_CHECK((*integer_counter)->read() == 999U);

    // Multi-threaded policy compiles and reports the latest absolute value.
    NX_CHECK(metrics::detail::slot_kind_index(metrics::MetricKind::ObservableCounter) == 5U);
    const auto mt_counter =
        (*meter)->create_observable_counter<double, MT, Readable>("latency", "s");
    NX_CHECK(mt_counter.has_value());
    if (mt_counter) {
        const std::uint64_t mt_gen0 = (*mt_counter)->generation();
        (*mt_counter)->observe(4.5);
        NX_CHECK((*mt_counter)->generation() > mt_gen0);
        NX_CHECK((*mt_counter)->read() == 4.5);
        (*mt_counter)->observe(1.25);
        NX_CHECK((*mt_counter)->read() == 1.25);
        const metrics::MetricRecord mt_record = (*mt_counter)->snapshot();
        NX_CHECK(mt_record.kind == metrics::MetricKind::ObservableCounter);
        NX_CHECK(mt_record.concurrency == MT);
        NX_CHECK(mt_record.scalar.gauge_double == 1.25);
    }
    // Meter diagnostics cover the cold-path identity renderer.
    NX_CHECK((*meter)->to_string().find("name=probe") != std::string::npos);
    NX_CHECK(metrics::to_string(**meter) == (*meter)->to_string());
    NX_CHECK(std::format("{}", **meter) == (*meter)->to_string());
}

void test_observable_counter_factory_and_capacity() {
    // @scenario metrics/observable-counter#Factory-only creation and capacity
    static_assert(!std::is_constructible_v<metrics::ObservableCounter<std::uint64_t>,
                                           metrics::MeterPasskey&>);
    static_assert(
        !std::is_constructible_v<metrics::ObservableCounter<double>, metrics::MeterPasskey&>);

    metrics::NullMetricSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.capacity.max_observable_counters = 1;
    metrics::MetricProvider provider{config, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("cap", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto first = (*meter)->create_observable_counter<std::uint64_t>("first");
    NX_CHECK(first.has_value());
    if (!first) {
        return;
    }
    const std::uint64_t gen_before = (*first)->generation();
    const auto second = (*meter)->create_observable_counter<std::uint64_t>("second");
    NX_CHECK(!second.has_value());
    NX_CHECK(second.error() == ErrorCode::BufferFull);
    NX_CHECK((*first)->generation() == gen_before);
    (*first)->observe(7U);
    NX_CHECK((*first)->read() == 7U);
}

void test_observable_counter_duplicate_labels() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.capacity.max_observable_counters = 4;
    metrics::MetricProvider provider{config, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("dup", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const MetricLabels labels = observable_labels();
    // @scenario metrics/observable-counter#Duplicate identity respects labels
    const auto first = (*meter)->create_observable_counter<std::uint64_t>("abs", "count", labels);
    NX_CHECK(first.has_value());
    const auto duplicate =
        (*meter)->create_observable_counter<std::uint64_t>("abs", "count", labels);
    NX_CHECK(!duplicate.has_value());
    NX_CHECK(duplicate.error() == ErrorCode::InvalidArgument);
    const std::array<MetricLabels::Entry, 1> other_entries{{{"cpu", "1"}}};
    MetricLabels other_labels{};
    NX_CHECK(MetricLabels::build(other_entries, other_labels).has_value());
    const auto different =
        (*meter)->create_observable_counter<std::uint64_t>("abs", "count", other_labels);
    NX_CHECK(different.has_value());
    if (first && different) {
        NX_CHECK((*first)->snapshot().identity.labels == labels);
        NX_CHECK((*different)->snapshot().identity.labels == other_labels);
    }
}

void test_observable_counter_harvest_and_serialization() {
    RecordingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.capacity.max_observable_counters = 4;
    metrics::MetricProvider provider{config, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("harvest", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const MetricLabels labels = observable_labels();
    const auto counter = (*meter)->create_observable_counter<std::uint64_t>("abs", "count", labels);
    NX_CHECK(counter.has_value());
    if (!counter) {
        return;
    }
    (*counter)->observe(10U);
    (*counter)->observe(25U);
    // @scenario metrics/observable-counter#Zero interval harvesting is deterministic
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.batches() == 1U);
    NX_CHECK(sink.have_first());
    const metrics::MetricRecord harvested = sink.first();
    NX_CHECK(harvested.kind == metrics::MetricKind::ObservableCounter);
    NX_CHECK(harvested.identity.labels == labels);
    NX_CHECK(harvested.scalar.counter == 25U);
    NX_CHECK(!harvested.scalar.is_double);

    // @scenario metrics/observable-counter#Diagnostics and JSON render consistently
    const auto double_counter = (*meter)->create_observable_counter<double>("ratio", "1");
    NX_CHECK(double_counter.has_value());
    if (double_counter) {
        (*double_counter)->observe(2.5);
        const std::string uint_text = (*counter)->to_string();
        NX_CHECK(!uint_text.empty());
        NX_CHECK(metrics::to_string(**counter) == uint_text);
        NX_CHECK(std::format("{}", **counter) == uint_text);
        const std::string double_text = (*double_counter)->to_string();
        NX_CHECK(metrics::to_string(**double_counter) == double_text);
        NX_CHECK(std::format("{}", **double_counter) == double_text);
        const nlohmann::json uint_json = **counter;
        NX_CHECK(uint_json["kind"] == "ObservableCounter");
        NX_CHECK(uint_json["reset"] == "Cumulative");
        NX_CHECK(uint_json["value"] == 25U);
        const nlohmann::json double_json = **double_counter;
        NX_CHECK(double_json["kind"] == "ObservableCounter");
        NX_CHECK(double_json["value"] == 2.5);
    }

    // @scenario metrics/observable-counter#Record JSON round-trips
    metrics::MetricRecord record = harvested;
    record.validity = metrics::MetricValidity::Gap;
    record.gap_reason = metrics::MetricGapReason::CounterReset;
    const nlohmann::json encoded = record;
    metrics::MetricRecord decoded{};
    metrics::from_json(encoded, decoded);
    NX_CHECK(decoded.kind == metrics::MetricKind::ObservableCounter);
    NX_CHECK(decoded.reset == metrics::ResetPolicy::Cumulative);
    NX_CHECK(decoded.identity.labels == labels);
    NX_CHECK(decoded.scalar.counter == 25U);
    NX_CHECK(!decoded.scalar.is_double);
    NX_CHECK(decoded.validity == metrics::MetricValidity::Gap);
    NX_CHECK(decoded.gap_reason == metrics::MetricGapReason::CounterReset);

    // Write-only instrument: there is no from_json overload.
    static_assert(!DeserializableFromJson<metrics::ObservableCounter<std::uint64_t>>);
}

void test_observable_counter_change_detection() {
    RecordingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.publish_unchanged = false;
    config.capacity.max_observable_counters = 4;
    metrics::MetricProvider provider{config, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("changes", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto counter = (*meter)->create_observable_counter<std::uint64_t>("abs", "count");
    NX_CHECK(counter.has_value());
    if (!counter) {
        return;
    }
    (*counter)->observe(3U);
    NX_CHECK(provider.collect_now().has_value());
    const std::uint32_t first_records = sink.records();
    NX_CHECK(first_records == 1U);
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.records() == first_records);
    (*counter)->observe(9U);
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.records() > first_records);
    NX_CHECK(sink.first().scalar.counter == 9U);
}

void test_observable_counter_config_roundtrip() {
    // @scenario metrics/metric-provider#ObservableCounter capacity round-trips
    metrics::MetricProviderDraft config{};
    config.capacity.max_observable_counters = 17U;
    NX_CHECK(config.validate().has_value());
    const nlohmann::json json = config;
    NX_CHECK(json["max_observable_counters"] == 17U);
    metrics::MetricProviderDraft back{};
    metrics::from_json(json, back);
    NX_CHECK(back.capacity.max_observable_counters == 17U);
    NX_CHECK(back.to_string() == config.to_string());
    NX_CHECK(config.to_string().find("max_observable_counters=17") != std::string::npos);
    NX_CHECK(std::format("{}", config) == config.to_string());
    metrics::MetricProviderDraft overflowing{};
    overflowing.capacity.max_observable_counters =
        metrics::MetricProviderDraft::max_instruments_per_kind + 1U;
    NX_CHECK(!overflowing.validate().has_value());
    NX_CHECK(overflowing.validate().error() == ErrorCode::InvalidArgument);
}

void test_observable_counter() {
    test_observable_counter_absolute();
    test_observable_counter_factory_and_capacity();
    test_observable_counter_duplicate_labels();
    test_observable_counter_harvest_and_serialization();
    test_observable_counter_config_roundtrip();
    test_observable_counter_change_detection();
}

} // namespace

void suite_observable_counter() {
    run_suite("observable_counter", test_observable_counter);
}
