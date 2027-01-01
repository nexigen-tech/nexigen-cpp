// Split from metrics_test.cpp: nexigen::metrics snapshot serialization.

#include "metrics_test_support.hpp"
#include "../support/metrics_config_drafts.hpp"

#include <nexigen/core/fixed_writer.hpp>

#include <cmath>
#include <concepts>
#include <csignal>
#include <sys/wait.h>

#include <nexigen/metrics/metric_daemon_config.hpp>
#include <nexigen/metrics/metric_frame.hpp>

namespace {

template <class T>
concept DeserializableFromJson =
    requires(const nlohmann::json& j, const T& value) { from_json(j, value); };

void test_serialization_format(const metrics::MetricIdentity& identity,
                               const metrics::ScalarValue& scalar,
                               const metrics::StatisticsSnapshot& statistics,
                               const metrics::HistogramSnapshot& histogram) {
    // Member/free agreement and std::format equality for every type.
    NX_CHECK(metrics::to_string(identity) == identity.to_string());
    NX_CHECK(metrics::to_string(scalar) == scalar.to_string());
    NX_CHECK(metrics::to_string(statistics) == statistics.to_string());
    NX_CHECK(metrics::to_string(histogram) == histogram.to_string());
    NX_CHECK(std::format("{}", identity) == identity.to_string());
    NX_CHECK(std::format("{}", scalar) == scalar.to_string());
    NX_CHECK(std::format("{}", statistics) == statistics.to_string());
    NX_CHECK(std::format("{}", histogram) == histogram.to_string());
    NX_CHECK(!identity.to_string().empty() && !scalar.to_string().empty());
}

void test_serialization_identity(const metrics::MetricIdentity& identity) {
    {
        nlohmann::json j = identity;
        metrics::MetricIdentity back{};
        metrics::from_json(j, back);
        NX_CHECK(metrics::detail::view_name(back.meter_name) == "engine");
        NX_CHECK(metrics::detail::view_name(back.meter_version) == "1.2.0");
        NX_CHECK(metrics::detail::view_name(back.metric_name) == "hits");
    }
    // Non-object documents leave every destination unchanged without throwing.
    {
        const nlohmann::json hostile = 7;
        metrics::MetricRecord record{};
        metrics::from_json(hostile, record);
        metrics::from_json_sink_record(hostile, record);
        metrics::JsonFileMetricSinkConfig sink_config{};
        metrics::from_json(hostile, sink_config);
        metrics::MetricFrame frame{};
        metrics::from_json(hostile, frame);
        metrics::MetricDaemonDraft daemon_config{};
        metrics::from_json(hostile, daemon_config);
        metrics::from_json(nlohmann::json::object(), daemon_config);
        NX_CHECK(sink_config.path.empty() && frame.pid == 0U &&
                 daemon_config.storage_directory == "/var/log/nexigen/metrics" &&
                 daemon_config.max_metrics == 256U);
    }
}

void test_serialization_scalar(const metrics::ScalarValue& scalar) {
    {
        nlohmann::json j = scalar;
        metrics::ScalarValue back{};
        metrics::from_json(j, back);
        NX_CHECK(back.counter == 7U && back.gauge_int == -3);
        NX_CHECK(back.gauge_double == 1.5 && back.is_double);
    }
}

void test_serialization_statistics(const metrics::StatisticsSnapshot& statistics) {
    {
        nlohmann::json j = statistics;
        metrics::StatisticsSnapshot back{};
        metrics::from_json(j, back);
        // @scenario metrics/descriptive-statistics#Summary serialization round-trips
        NX_CHECK(back.count == 8U && back.min == 2.0 && back.max == 9.0);
        NX_CHECK(back.mean == 5.0 && back.stddev == 2.0);
        NX_CHECK(back.ignored_samples == 1U && back.dropped_samples == 2U);
    }
}

void test_serialization_histogram(const metrics::HistogramSnapshot& histogram) {
    {
        nlohmann::json j = histogram;
        metrics::HistogramSnapshot back{};
        metrics::from_json(j, back);
        // @scenario metrics/explicit-histogram#Histogram snapshot serialization round-trips
        // @scenario metrics/exponential-histogram#Histogram snapshot serialization round-trips
        NX_CHECK(back.count == 3U && back.sum == 7.5 && back.min == 1.5 && back.max == 3.5);
        NX_CHECK(back.zero_count == 1U && back.effective_scale == 4);
        NX_CHECK(back.p50 == 2.0 && back.p90 == 3.0 && back.p99 == 3.5 && back.p999 == 3.5);
        NX_CHECK(back.bucket_count == 3U);
        NX_CHECK(back.buckets_lower[2] == 4.0 && back.buckets_count[2] == 1U);
    }
}

void test_serialization_record(const metrics::MetricRecord& record) {
    {
        nlohmann::json j = record;
        NX_CHECK(j.contains("histogram"));
        NX_CHECK(!j.contains("scalar")); // only the active union member
        metrics::MetricRecord back{};
        metrics::from_json(j, back);
        // @scenario metrics/metric-provider#Record JSON round-trip
        NX_CHECK(back.kind == metrics::MetricKind::ExplicitHistogram);
        NX_CHECK(back.concurrency == MT && back.reset == ResetOnRead);
        NX_CHECK(back.access == Readable);
        NX_CHECK(metrics::detail::view_name(back.identity.meter_name) == "engine");
        NX_CHECK(metrics::detail::view_name(back.identity.meter_version) == "1.2.0");
        NX_CHECK(metrics::detail::view_name(back.identity.metric_name) == "hits");
        NX_CHECK(back.histogram.count == 3U && back.histogram.sum == 7.5);
        NX_CHECK(back.histogram.min == 1.5 && back.histogram.max == 3.5);
        NX_CHECK(back.histogram.zero_count == 1U && back.histogram.effective_scale == 4);
        NX_CHECK(back.histogram.p50 == 2.0 && back.histogram.p90 == 3.0);
        NX_CHECK(back.histogram.p99 == 3.5 && back.histogram.p999 == 3.5);
        NX_CHECK(back.histogram.bucket_count == 3U);
        NX_CHECK(back.histogram.buckets_lower[0] == 1.0 && back.histogram.buckets_lower[1] == 2.0 &&
                 back.histogram.buckets_lower[2] == 4.0);
        NX_CHECK(back.histogram.buckets_count[0] == 1U && back.histogram.buckets_count[1] == 1U &&
                 back.histogram.buckets_count[2] == 1U);
    }
}

void test_serialization_event(const metrics::MetricRecord& record,
                              const metrics::MetricIdentity& identity) {
    // A multi-record MetricBatchSnapshot round-trips count, timestamp and
    // per-record contents.
    metrics::MetricRecord records[2]{};
    records[0] = record;
    records[1].identity = identity;
    records[1].kind = metrics::MetricKind::Counter;
    records[1].scalar.counter = 42;
    metrics::MetricBatchSnapshot batch{};
    batch.stamp = chrono::Timestamp{123456789ULL};
    batch.utc_ns = 1'700'000'000'123'456'789LL;
    batch.utc_resolved = true;
    batch.records = records;
    batch.record_count = 2;
    batch.record_capacity = 2;
    {
        nlohmann::json j = batch;
        metrics::MetricRecord buffer[2]{};
        metrics::MetricBatchSnapshot back{};
        back.records = buffer;
        back.record_capacity = 2;
        metrics::from_json(j, back);
        // @scenario metrics/metric-provider#Batch JSON round-trip
        NX_CHECK(back.record_count == 2U);
        NX_CHECK(back.stamp.nanoseconds() == 123456789ULL);
        NX_CHECK(back.utc_ns == 1'700'000'000'123'456'789LL);
        NX_CHECK(back.utc_resolved);
        NX_CHECK(buffer[0].kind == metrics::MetricKind::ExplicitHistogram);
        NX_CHECK(buffer[0].histogram.count == 3U);
        NX_CHECK(buffer[1].kind == metrics::MetricKind::Counter);
        NX_CHECK(buffer[1].scalar.counter == 42U);
    }
    // @scenario metrics/metric-provider#Snapshot diagnostics render
    NX_CHECK(metrics::to_string(batch) == batch.to_string());
    NX_CHECK(std::format("{}", batch) == batch.to_string());
    NX_CHECK(!batch.to_string().empty());
    NX_CHECK(!record.to_string().empty());
    NX_CHECK(metrics::to_string(record) == record.to_string());
    NX_CHECK(std::format("{}", record) == record.to_string());

    // An unresolved window carries the marker and omits UTC from JSON.
    metrics::MetricBatchSnapshot unresolved{};
    unresolved.stamp = chrono::Timestamp{123456789ULL};
    unresolved.records = records;
    unresolved.record_count = 1;
    unresolved.record_capacity = 2;
    const nlohmann::json unresolved_json = unresolved;
    NX_CHECK(unresolved_json.at("utc_resolved").get<bool>() == false);
    NX_CHECK(unresolved_json.find("utc_ns") == unresolved_json.end());
    metrics::MetricBatchSnapshot unresolved_back{};
    unresolved_back.records = records;
    unresolved_back.record_capacity = 2;
    metrics::from_json(unresolved_json, unresolved_back);
    NX_CHECK(!unresolved_back.utc_resolved);
    NX_CHECK(unresolved_back.utc_ns == 0);
}

// --- Snapshot/record/config serialization (spec metrics/policy-enums
// "Public type ..."; tasks 4.1/4.2/10.3).
void test_serialization() {
    metrics::MetricIdentity identity{};
    std::snprintf(identity.meter_name, sizeof(identity.meter_name), "engine");
    std::snprintf(identity.meter_version, sizeof(identity.meter_version), "1.2.0");
    std::snprintf(identity.metric_name, sizeof(identity.metric_name), "hits");

    metrics::ScalarValue scalar{};
    scalar.counter = 7;
    scalar.gauge_int = -3;
    scalar.gauge_double = 1.5;
    scalar.is_double = true;

    metrics::StatisticsSnapshot statistics{};
    statistics.count = 8;
    statistics.min = 2.0;
    statistics.max = 9.0;
    statistics.mean = 5.0;
    statistics.stddev = 2.0;
    statistics.ignored_samples = 1;
    statistics.dropped_samples = 2;

    metrics::HistogramSnapshot histogram{};
    histogram.count = 3;
    histogram.sum = 7.5;
    histogram.min = 1.5;
    histogram.max = 3.5;
    histogram.zero_count = 1;
    histogram.effective_scale = 4;
    histogram.p50 = 2.0;
    histogram.p90 = 3.0;
    histogram.p99 = 3.5;
    histogram.p999 = 3.5;
    histogram.bucket_count = 3;
    histogram.buckets_lower[0] = 1.0;
    histogram.buckets_lower[1] = 2.0;
    histogram.buckets_lower[2] = 4.0;
    histogram.buckets_count[0] = 1;
    histogram.buckets_count[1] = 1;
    histogram.buckets_count[2] = 1;

    test_serialization_format(identity, scalar, statistics, histogram);

    // JSON round-trips of populated snapshots under JSON_NOEXCEPTION=1.
    test_serialization_identity(identity);
    test_serialization_scalar(scalar);
    test_serialization_statistics(statistics);
    test_serialization_histogram(histogram);

    // A histogram MetricRecord round-trips every payload field.
    metrics::MetricRecord record{};
    record.identity = identity;
    record.kind = metrics::MetricKind::ExplicitHistogram;
    record.concurrency = MT;
    record.access = Readable;
    record.reset = ResetOnRead;
    record.histogram = histogram;
    test_serialization_record(record);

    test_serialization_event(record, identity);

    // Factory-only types are not deserializable (compile-time absence).
    static_assert(!DeserializableFromJson<metrics::Counter<ST, Readable, Cumulative>>);
    static_assert(!DeserializableFromJson<metrics::Gauge<std::int64_t, ST, Readable, Cumulative>>);
    static_assert(
        !DeserializableFromJson<metrics::DescriptiveStatistics<ST, Readable, Cumulative>>);
    static_assert(
        !DeserializableFromJson<metrics::ExplicitBucketHistogram<ST, Readable, Cumulative>>);
    static_assert(!DeserializableFromJson<metrics::ExponentialHistogram<ST, Readable, Cumulative>>);
    static_assert(!DeserializableFromJson<metrics::CompositeMetricSink<metrics::NullMetricSink>>);
    // @scenario metrics/metric-provider#Passkey tag carries the diagnostic contract
    static_assert(!DeserializableFromJson<metrics::MeterPasskey>);
    static_assert(std::is_invocable_r_v<std::string, decltype(&metrics::MeterPasskey::to_string),
                                        const metrics::MeterPasskey&>);
    static_assert(std::formattable<metrics::MeterPasskey, char>);
    static_assert(requires(const metrics::MeterPasskey& key) {
        { metrics::to_string(key) } -> std::same_as<std::string>;
    });
}

// --- Slot exhaustion is visible (spec metrics/descriptive-statistics
// "Multi-threaded statistics merging"; task 7.2).

void test_writer_bounds_full() {
    char small[3]{};
    core::FixedWriter writer{small, sizeof small};
    NX_CHECK(writer.append_char('a'));
    NX_CHECK(writer.append_sv("bc"));
    NX_CHECK(!writer.append_char('d')); // full
    NX_CHECK(!writer.ok());
    NX_CHECK(!writer.append_sv("x")); // already overflowed
    NX_CHECK(!writer.append_u64(1));
    NX_CHECK(!writer.append_i64(-1));
    NX_CHECK(!writer.append_double(1.0));
    NX_CHECK(!writer.append_escaped("x"));

    char buffer[128]{};
    core::FixedWriter all{buffer, sizeof buffer};
    NX_CHECK(all.append_u64(std::numeric_limits<std::uint64_t>::max()));
    NX_CHECK(all.append_i64(std::numeric_limits<std::int64_t>::min()));
    NX_CHECK(all.append_double(-0.0));
    NX_CHECK(all.append_escaped("q\"\\\b\f\n\r\t\x02 and UTF-8"));
    NX_CHECK(all.ok());

    char tiny[4]{};
    core::FixedWriter escaped{tiny, sizeof tiny};
    NX_CHECK(!escaped.append_escaped("\x01")); // escape expansion overflows
    NX_CHECK(!escaped.ok());

    // Shared writer contract: non-finite doubles serialize as JSON null, never
    // as the invalid nan/inf literals.
    char nonfinite[8]{};
    core::FixedWriter nan_writer{nonfinite, sizeof nonfinite};
    NX_CHECK(nan_writer.append_double(std::numeric_limits<double>::quiet_NaN()));
    NX_CHECK(std::string_view(nonfinite) == "null");
    char infinity[8]{};
    core::FixedWriter inf_writer{infinity, sizeof infinity};
    NX_CHECK(inf_writer.append_double(std::numeric_limits<double>::infinity()));
    NX_CHECK(std::string_view(infinity) == "null");
}

void test_sink_kind_matrix() {
    auto make_batch = [](metrics::MetricRecord* records, std::uint32_t count) {
        metrics::MetricBatchSnapshot batch{};
        batch.records = records;
        batch.record_count = count;
        batch.record_capacity = count;
        return batch;
    };

    metrics::MetricRecord records[7]{};
    for (auto& record : records) {
        std::snprintf(record.identity.meter_name, sizeof(record.identity.meter_name), "meter");
        std::snprintf(record.identity.meter_version, sizeof(record.identity.meter_version), "1.0");
        std::snprintf(record.identity.metric_name, sizeof(record.identity.metric_name), "metric");
    }
    records[0].kind = metrics::MetricKind::Counter;
    records[0].scalar.counter = std::numeric_limits<std::uint64_t>::max();
    std::snprintf(records[0].identity.unit, sizeof(records[0].identity.unit), "count");
    records[1].kind = metrics::MetricKind::Gauge;
    records[1].scalar.gauge_int = std::numeric_limits<std::int64_t>::min();
    records[1].scalar.is_double = false;
    records[2].kind = metrics::MetricKind::Gauge;
    records[2].scalar.gauge_double = 1.25;
    records[2].scalar.is_double = true;
    records[3].kind = metrics::MetricKind::DescriptiveStatistics;
    records[3].statistics = metrics::StatisticsSnapshot{5, -1.0, 2.0, 0.5, 1.5, 0, 0};
    records[4].kind = metrics::MetricKind::ExplicitHistogram;
    records[4].histogram.count = 4;
    records[4].histogram.sum = 10.0;
    records[4].histogram.min = 1.0;
    records[4].histogram.max = 4.0;
    records[4].histogram.p50 = 2.0;
    records[4].histogram.p90 = 3.0;
    records[4].histogram.p99 = 4.0;
    records[4].histogram.p999 = 4.0;
    records[5].kind = metrics::MetricKind::ExponentialHistogram;
    records[5].histogram = records[4].histogram;
    records[6].kind = metrics::MetricKind::State;
    std::snprintf(records[6].state.value, sizeof(records[6].state.value), "degraded");
    const metrics::MetricBatchSnapshot batch = make_batch(records, 7);

    char path[] = "/tmp/nexigen_metrics_kinds_XXXXXX";
    const int made = ::mkstemp(path);
    NX_CHECK(made >= 0);
    ::close(made);
    {
        metrics::JsonFileMetricSink sink{
            metrics::JsonFileMetricSinkConfig{std::string(path), "", false}};
        NX_CHECK(sink.is_open());
        NX_CHECK(sink.on_event(batch).has_value());
        NX_CHECK(sink.flush().has_value());
        std::ifstream input(path);
        std::string line;
        NX_CHECK(static_cast<bool>(std::getline(input, line)));
        const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
        // @scenario metrics/metric-sinks#Scalar and state records stay compatible
        NX_CHECK(!parsed.is_discarded());
        NX_CHECK(parsed["records"].size() == 7U);
        NX_CHECK(parsed["records"][0]["concurrency"] == "SingleThreaded");
        NX_CHECK(parsed["records"][1]["concurrency"] == "SingleThreaded");
        NX_CHECK(parsed["records"][6]["concurrency"] == "SingleThreaded");
        NX_CHECK(parsed["records"][0]["value"] == std::numeric_limits<std::uint64_t>::max());
        NX_CHECK(parsed["records"][0]["unit"] == "count");
        NX_CHECK(!parsed["records"][1].contains("unit"));
        NX_CHECK(parsed["records"][3].contains("std"));
        NX_CHECK(parsed["records"][4].contains("p999"));
        // @scenario metrics/metric-sinks#State records serialize their value
        NX_CHECK(parsed["records"][6]["kind"] == "State");
        NX_CHECK(parsed["records"][6]["value"] == "degraded");
        NX_CHECK(!parsed["records"][6].contains("count"));
    }

    // Escaping classes in every escaped field.
    metrics::MetricRecord escaped[1]{};
    std::snprintf(escaped[0].identity.meter_name, sizeof(escaped[0].identity.meter_name),
                  "m\"\\\b\f\n\r\t\x02\x1f");
    std::snprintf(escaped[0].identity.meter_version, sizeof(escaped[0].identity.meter_version),
                  "v-Cyr");
    std::snprintf(escaped[0].identity.metric_name, sizeof(escaped[0].identity.metric_name),
                  "Кириллица");
    escaped[0].kind = metrics::MetricKind::Counter;
    escaped[0].scalar.counter = 1;
    {
        metrics::JsonFileMetricSink sink{
            metrics::JsonFileMetricSinkConfig{std::string(path), "", false}};
        NX_CHECK(sink.on_event(make_batch(escaped, 1)).has_value());
        NX_CHECK(sink.flush().has_value());
        std::ifstream input(path);
        std::string line;
        NX_CHECK(static_cast<bool>(std::getline(input, line)));
        const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
        NX_CHECK(!parsed.is_discarded());
        NX_CHECK(parsed["records"][0]["metric"] == "Кириллица");
    }

    // Batch edge cases: null records, empty batch, overflow (BufferFull).
    {
        metrics::JsonFileMetricSink sink{
            metrics::JsonFileMetricSinkConfig{std::string(path), "", false}};
        metrics::MetricBatchSnapshot null_batch{};
        null_batch.records = nullptr;
        null_batch.record_count = 1;
        NX_CHECK(sink.on_event(null_batch).has_value());
        NX_CHECK(sink.on_event(make_batch(records, 0)).has_value());

        metrics::MetricRecord many[300]{};
        const auto fill_name = [](char (&field)[metrics::max_name_length + 1U]) {
            std::memset(field, 'a', sizeof(field) - 1U);
            field[sizeof(field) - 1U] = '\0';
        };
        for (auto& record : many) {
            record.kind = metrics::MetricKind::Counter;
            fill_name(record.identity.meter_name);
            fill_name(record.identity.meter_version);
            fill_name(record.identity.metric_name);
            fill_name(record.identity.unit);
            record.scalar.counter = 1;
        }
        const Status overflow = sink.on_event(make_batch(many, 300));
        NX_CHECK(!overflow.has_value());
        NX_CHECK(overflow.error() == ErrorCode::BufferFull);
    }

    // Console sink covers the statistics/histogram branches and errors.
    int fds[2]{-1, -1};
    NX_CHECK(::pipe(fds) == 0);
    {
        metrics::ConsoleMetricSink console{fds[1]};
        NX_CHECK(console.on_event(batch).has_value());
        metrics::ConsoleMetricSink broken{-1};
        NX_CHECK(!broken.on_event(batch).has_value());
        NX_CHECK(broken.flush().has_value()); // console flushes are no-ops
        ::close(fds[1]);
        char buffer[8192];
        const ssize_t bytes = ::read(fds[0], buffer, sizeof(buffer) - 1U);
        NX_CHECK(bytes > 0);
        if (bytes > 0) {
            buffer[bytes] = '\0';
            const std::string_view text(buffer, static_cast<std::size_t>(bytes));
            NX_CHECK(text.find("DescriptiveStatistics") != std::string_view::npos);
            NX_CHECK(text.find("ExplicitHistogram") != std::string_view::npos);
            NX_CHECK(text.find("p999") != std::string_view::npos);
        }
        ::close(fds[0]);
    }

    // Failed open: on_event and flush both report SystemError.
    {
        metrics::JsonFileMetricSink broken{
            metrics::JsonFileMetricSinkConfig{"/nonexistent-nexigen/x.jsonl", "", false}};
        NX_CHECK(!broken.is_open());
        NX_CHECK(!broken.on_event(batch).has_value());
        NX_CHECK(!broken.flush().has_value());
    }
    ::unlink(path);
}

/// @brief Run `call` in a child process and report whether it aborted.
///
/// The checked accessors abort on a mismatched kind, which cannot be caught
/// in-process; rejection is unconditional in every build. The child installs
/// a SIGABRT handler that exits with a sentinel status instead of letting the
/// kernel invoke the host's core-dump handler, keeping the check fast while
/// still proving that the accessor raised SIGABRT rather than returning.
int g_abort_sentinel = 42;

void abort_sentinel_handler(int) {
    ::_exit(g_abort_sentinel);
}

template <class Fn> bool accessor_aborts(Fn&& call) {
    const pid_t child = ::fork();
    if (child == 0) {
        struct sigaction action{};
        action.sa_handler = abort_sentinel_handler;
        ::sigemptyset(&action.sa_mask);
        ::sigaction(SIGABRT, &action, nullptr);
        call();
        ::_exit(0);
    }
    if (child < 0) {
        return false;
    }
    int status = 0;
    if (::waitpid(child, &status, 0) != child) {
        return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == g_abort_sentinel;
}

void test_typed_accessors() {
    metrics::MetricRecord record{};
    record.kind = metrics::MetricKind::Counter;
    record.scalar.counter = 11;
    NX_CHECK(record.scalar_value().counter == 11U);
    NX_CHECK(std::get<std::uint64_t>(record.value()) == 11U); // NX_ALLOW_VALUE

    record.kind = metrics::MetricKind::Gauge;
    record.scalar.gauge_int = -4;
    record.scalar.is_double = false;
    NX_CHECK(record.scalar_value().gauge_int == -4);
    NX_CHECK(std::get<std::int64_t>(record.value()) == -4); // NX_ALLOW_VALUE

    record.scalar.gauge_double = 2.5;
    record.scalar.is_double = true;
    NX_CHECK(record.scalar_value().gauge_double == 2.5);
    NX_CHECK(std::get<double>(record.value()) == 2.5); // NX_ALLOW_VALUE

    record.kind = metrics::MetricKind::DescriptiveStatistics;
    record.statistics.count = 3;
    record.statistics.mean = 1.5;
    NX_CHECK(record.statistics_value().count == 3U);
    NX_CHECK(std::get<metrics::StatisticsSnapshot>(record.value()).mean == 1.5); // NX_ALLOW_VALUE

    record.kind = metrics::MetricKind::ExplicitHistogram;
    record.histogram.count = 5;
    record.histogram.bucket_count = 1;
    record.histogram.buckets_lower[0] = 1.0;
    record.histogram.buckets_count[0] = 5;
    NX_CHECK(record.histogram_value().count == 5U);
    const auto histogram = std::get<metrics::HistogramSnapshot>(record.value()); // NX_ALLOW_VALUE
    NX_CHECK(histogram.bucket_count == 1U);

    record.kind = metrics::MetricKind::State;
    std::snprintf(record.state.value, sizeof(record.state.value), "running");
    NX_CHECK(metrics::detail::view_name(record.state_value().value) == "running");
    const auto state_value = std::get<metrics::StateValue>(record.value()); // NX_ALLOW_VALUE
    NX_CHECK(metrics::detail::view_name(state_value.value) == "running");
    const metrics::MetricRecord& const_record = record;
    NX_CHECK(metrics::detail::view_name(const_record.state_value().value) == "running");

    metrics::MetricRecord counter_record{};
    counter_record.kind = metrics::MetricKind::Counter;
    NX_CHECK(accessor_aborts(
        [&counter_record] { static_cast<void>(counter_record.statistics_value()); }));
    NX_CHECK(accessor_aborts(
        [&counter_record] { static_cast<void>(counter_record.histogram_value()); }));
    NX_CHECK(
        accessor_aborts([&counter_record] { static_cast<void>(counter_record.state_value()); }));

    metrics::MetricRecord statistics_record{};
    statistics_record.kind = metrics::MetricKind::DescriptiveStatistics;
    NX_CHECK(accessor_aborts(
        [&statistics_record] { static_cast<void>(statistics_record.scalar_value()); }));

    metrics::MetricRecord histogram_record{};
    histogram_record.kind = metrics::MetricKind::ExplicitHistogram;
    NX_CHECK(accessor_aborts(
        [&histogram_record] { static_cast<void>(histogram_record.scalar_value()); }));

    metrics::MetricRecord state_record{};
    state_record.kind = metrics::MetricKind::State;
    NX_CHECK(accessor_aborts([&state_record] { static_cast<void>(state_record.scalar_value()); }));

    // The const overloads reject the same mismatches.
    const metrics::MetricRecord const_counter = counter_record;
    NX_CHECK(
        accessor_aborts([&const_counter] { static_cast<void>(const_counter.statistics_value()); }));
    NX_CHECK(
        accessor_aborts([&const_counter] { static_cast<void>(const_counter.histogram_value()); }));
    NX_CHECK(accessor_aborts([&const_counter] { static_cast<void>(const_counter.state_value()); }));
    const metrics::MetricRecord const_statistics = statistics_record;
    NX_CHECK(accessor_aborts(
        [&const_statistics] { static_cast<void>(const_statistics.scalar_value()); }));
    NX_CHECK(accessor_aborts(
        [&const_statistics] { static_cast<void>(const_statistics.histogram_value()); }));
    NX_CHECK(accessor_aborts(
        [&const_statistics] { static_cast<void>(const_statistics.state_value()); }));
    const metrics::MetricRecord const_histogram = histogram_record;
    NX_CHECK(
        accessor_aborts([&const_histogram] { static_cast<void>(const_histogram.scalar_value()); }));
    NX_CHECK(accessor_aborts(
        [&const_histogram] { static_cast<void>(const_histogram.statistics_value()); }));
    NX_CHECK(
        accessor_aborts([&const_histogram] { static_cast<void>(const_histogram.state_value()); }));
    const metrics::MetricRecord const_state = state_record;
    NX_CHECK(accessor_aborts([&const_state] { static_cast<void>(const_state.scalar_value()); }));
    NX_CHECK(
        accessor_aborts([&const_state] { static_cast<void>(const_state.statistics_value()); }));
    NX_CHECK(accessor_aborts([&const_state] { static_cast<void>(const_state.histogram_value()); }));

    // value() selects the active arm for every kind, including both gauge
    // representations and both histogram kinds.
    metrics::MetricRecord uniform{};
    uniform.kind = metrics::MetricKind::Counter;
    uniform.scalar.counter = 3;
    NX_CHECK(std::holds_alternative<std::uint64_t>(uniform.value())); // NX_ALLOW_VALUE
    uniform.kind = metrics::MetricKind::Gauge;
    uniform.scalar.is_double = false;
    uniform.scalar.gauge_int = -3;
    NX_CHECK(std::holds_alternative<std::int64_t>(uniform.value())); // NX_ALLOW_VALUE
    uniform.scalar.is_double = true;
    uniform.scalar.gauge_double = 2.5;
    NX_CHECK(std::holds_alternative<double>(uniform.value())); // NX_ALLOW_VALUE
    uniform.kind = metrics::MetricKind::DescriptiveStatistics;
    NX_CHECK(
        std::holds_alternative<metrics::StatisticsSnapshot>(uniform.value())); // NX_ALLOW_VALUE
    uniform.kind = metrics::MetricKind::State;
    NX_CHECK(std::holds_alternative<metrics::StateValue>(uniform.value())); // NX_ALLOW_VALUE
    uniform.kind = metrics::MetricKind::ExplicitHistogram;
    NX_CHECK(std::holds_alternative<metrics::HistogramSnapshot>(uniform.value())); // NX_ALLOW_VALUE
    uniform.kind = metrics::MetricKind::ExponentialHistogram;
    NX_CHECK(std::holds_alternative<metrics::HistogramSnapshot>(uniform.value())); // NX_ALLOW_VALUE
}

void test_metric_value() {
    auto round_trip = [](const metrics::MetricValue& value) {
        const nlohmann::json before = value;
        metrics::MetricValue after{};
        metrics::from_json(before, after);
        NX_CHECK(before == nlohmann::json(after));
        NX_CHECK(!value.to_string().empty());
        NX_CHECK(metrics::to_string(value) == value.to_string());
        NX_CHECK(std::format("{}", value) == value.to_string());
    };

    const metrics::MetricValue counter{std::uint64_t{9}};
    NX_CHECK(std::holds_alternative<std::uint64_t>(counter));
    NX_CHECK(std::get<std::uint64_t>(counter) == 9U);
    NX_CHECK(counter.to_string().find("counter=9") != std::string::npos);
    round_trip(counter);

    const metrics::MetricValue gauge_int{std::int64_t{-3}};
    NX_CHECK(std::get<std::int64_t>(gauge_int) == -3);
    NX_CHECK(gauge_int.to_string().find("gauge_int=-3") != std::string::npos);
    round_trip(gauge_int);

    const metrics::MetricValue gauge_double{2.5};
    NX_CHECK(std::get<double>(gauge_double) == 2.5);
    NX_CHECK(gauge_double.to_string().find("gauge_double=") != std::string::npos);
    round_trip(gauge_double);

    metrics::StatisticsSnapshot statistics{};
    statistics.count = 4;
    statistics.mean = 1.5;
    const metrics::MetricValue statistics_value{statistics};
    NX_CHECK(std::get<metrics::StatisticsSnapshot>(statistics_value).count == 4U);
    NX_CHECK(statistics_value.to_string().find("statistics=") != std::string::npos);
    round_trip(statistics_value);

    metrics::HistogramSnapshot histogram{};
    histogram.count = 6;
    histogram.bucket_count = 1;
    histogram.buckets_lower[0] = 1.0;
    histogram.buckets_count[0] = 6;
    const metrics::MetricValue histogram_value{histogram};
    NX_CHECK(std::get<metrics::HistogramSnapshot>(histogram_value).count == 6U);
    NX_CHECK(histogram_value.to_string().find("histogram=") != std::string::npos);
    round_trip(histogram_value);

    metrics::StateValue state{};
    std::snprintf(state.value, sizeof(state.value), "idle");
    const metrics::MetricValue state_value{state};
    NX_CHECK(metrics::detail::view_name(std::get<metrics::StateValue>(state_value).value) ==
             "idle");
    NX_CHECK(state_value.to_string().find("state=") != std::string::npos);
    round_trip(state_value);
}

// --- snapshot serialization matrix (change improve-test-coverage):
// every value type round-trips through to_json/from_json and to_string.
void test_snapshot_serialization_full() {
    metrics::MetricIdentity identity{};
    std::snprintf(identity.meter_name, sizeof(identity.meter_name), "meter");
    std::snprintf(identity.meter_version, sizeof(identity.meter_version), "1.0");
    std::snprintf(identity.metric_name, sizeof(identity.metric_name), "metric");
    std::snprintf(identity.unit, sizeof(identity.unit), "ns");
    {
        nlohmann::json json;
        metrics::to_json(json, identity);
        metrics::MetricIdentity back{};
        metrics::from_json(json, back);
        NX_CHECK(std::string_view(back.meter_name) == "meter");
        NX_CHECK(std::string_view(back.unit) == "ns");
        NX_CHECK(identity.to_string().find("meter") != std::string::npos);
        NX_CHECK(metrics::to_string(identity) == identity.to_string());
    }
    {
        metrics::ScalarValue value{};
        value.counter = 7;
        value.gauge_int = -3;
        value.gauge_double = 1.5;
        value.is_double = true;
        nlohmann::json json;
        metrics::to_json(json, value);
        metrics::ScalarValue back{};
        metrics::from_json(json, back);
        NX_CHECK(back.is_double == true);
        NX_CHECK(back.gauge_double == 1.5);
        NX_CHECK(value.to_string().find("double=") != std::string::npos);
        value.is_double = false;
        NX_CHECK(value.to_string().find("int64=") != std::string::npos);
    }
    {
        metrics::StatisticsSnapshot stats{5, -1.0, 2.0, 0.5, 1.5, 2, 3};
        nlohmann::json json;
        metrics::to_json(json, stats);
        metrics::StatisticsSnapshot back{};
        metrics::from_json(json, back);
        NX_CHECK(back.count == 5U && back.ignored_samples == 2U);
        NX_CHECK(stats.to_string().find("ignored=2") != std::string::npos);
    }
    {
        metrics::HistogramSnapshot histogram{};
        histogram.count = 4;
        histogram.sum = 10.0;
        histogram.min = 1.0;
        histogram.max = 4.0;
        histogram.zero_count = 1;
        histogram.effective_scale = 2;
        histogram.p50 = 2.0;
        histogram.p90 = 3.0;
        histogram.p99 = 4.0;
        histogram.p999 = 4.0;
        histogram.bucket_count = 2;
        histogram.buckets_lower[0] = 0.0;
        histogram.buckets_lower[1] = 2.0;
        histogram.buckets_count[0] = 2;
        histogram.buckets_count[1] = 2;
        nlohmann::json json;
        metrics::to_json(json, histogram);
        metrics::HistogramSnapshot back{};
        metrics::from_json(json, back);
        NX_CHECK(back.bucket_count == 2U);
        NX_CHECK(histogram.to_string().find("p999=4") != std::string::npos);
    }
    {
        metrics::MetricRecord record{};
        record.identity = identity;
        record.kind = metrics::MetricKind::Counter;
        record.scalar.counter = 9;
        nlohmann::json json;
        metrics::to_json(json, record);
        metrics::MetricRecord back{};
        metrics::from_json(json, back);
        NX_CHECK(back.kind == metrics::MetricKind::Counter);
        NX_CHECK(record.to_string().find("Counter") != std::string::npos);
        record.kind = metrics::MetricKind::DescriptiveStatistics;
        record.statistics.count = 1;
        NX_CHECK(record.to_string().find("StatisticsSnapshot") != std::string::npos);
        record.kind = metrics::MetricKind::ExplicitHistogram;
        NX_CHECK(record.to_string().find("HistogramSnapshot") != std::string::npos);
    }
    {
        metrics::MetricRecord stats_record{};
        stats_record.identity = identity;
        stats_record.kind = metrics::MetricKind::DescriptiveStatistics;
        stats_record.statistics.count = 1;
        stats_record.statistics.mean = 2.0;
        nlohmann::json json;
        metrics::to_json(json, stats_record);
        metrics::MetricRecord back{};
        metrics::from_json(json, back);
        NX_CHECK(back.kind == metrics::MetricKind::DescriptiveStatistics);
        NX_CHECK(back.statistics.count == 1U);
        NX_CHECK(back.statistics.mean == 2.0);

        metrics::MetricRecord state_record{};
        state_record.identity = identity;
        state_record.kind = metrics::MetricKind::State;
        std::snprintf(state_record.state.value, sizeof(state_record.state.value), "up");
        metrics::to_json(json, state_record);
        metrics::from_json(json, back);
        NX_CHECK(back.kind == metrics::MetricKind::State);
        NX_CHECK(std::string_view(back.state.value) == "up");
    }
    {
        metrics::MetricRecord records[1]{};
        records[0].identity = identity;
        metrics::MetricBatchSnapshot batch{};
        batch.records = records;
        batch.record_count = 1;
        batch.record_capacity = 1;
        batch.utc_ns = 42;
        nlohmann::json json;
        metrics::to_json(json, batch);
        metrics::MetricBatchSnapshot back{};
        back.records = records;
        back.record_capacity = 1;
        metrics::from_json(json, back);
        NX_CHECK(back.record_count == 1U);
        NX_CHECK(batch.to_string().find("record_count") == std::string::npos);
        NX_CHECK(batch.to_string().find("records=1") != std::string::npos);
    }
    {
        metrics::MetricProviderDraft config{};
        config.capacity.max_counters = 12;
        nlohmann::json json;
        metrics::to_json(json, config);
        metrics::MetricProviderDraft back{};
        metrics::from_json(json, back);
        NX_CHECK(back.capacity.max_counters == 12U);
        NX_CHECK(config.to_string().find("max_counters=12") != std::string::npos);

        nlohmann::json legacy = {{"max_counters", 12U}, {"core_mask", 0x5U}};
        metrics::MetricProviderDraft legacy_back{};
        metrics::from_json(legacy, legacy_back);
        NX_CHECK(legacy_back.capacity.max_counters == 12U);
        NX_CHECK(legacy_back.background_cpus.empty()); // legacy placement ignored
    }
    // Hostile shapes leave targets untouched.
    {
        metrics::MetricIdentity keep{};
        std::snprintf(keep.meter_name, sizeof(keep.meter_name), "keep");
        metrics::from_json(nlohmann::json(42), keep);
        NX_CHECK(std::string_view(keep.meter_name) == "keep");
        metrics::MetricProviderDraft config_keep{};
        config_keep.capacity.max_counters = 1;
        metrics::from_json(nlohmann::json::array(), config_keep);
        NX_CHECK(config_keep.capacity.max_counters == 1U);
    }
    // Wrong-typed fields on every value type (readers are non-throwing).
    {
        metrics::MetricIdentity identity_keep{};
        std::snprintf(identity_keep.meter_name, sizeof(identity_keep.meter_name), "keep");
        metrics::from_json(
            nlohmann::json{{"meter_name", 1}, {"meter_version", "v"}, {"metric_name", "m"}},
            identity_keep);
        NX_CHECK(std::string_view(identity_keep.meter_name) == "keep");
        metrics::ScalarValue scalar_keep{};
        scalar_keep.counter = 3;
        metrics::from_json(nlohmann::json{{"counter", "x"}, {"gauge_int", "x"}}, scalar_keep);
        NX_CHECK(scalar_keep.counter == 3U);
        metrics::StatisticsSnapshot stats_keep{};
        stats_keep.count = 2;
        metrics::from_json(nlohmann::json{{"count", "x"}, {"min", "x"}}, stats_keep);
        NX_CHECK(stats_keep.count == 2U);
        metrics::HistogramSnapshot hist_keep{};
        hist_keep.count = 2;
        metrics::from_json(nlohmann::json{{"count", "x"}, {"buckets", "x"}}, hist_keep);
        NX_CHECK(hist_keep.count == 2U);
        metrics::MetricRecord record_keep{};
        record_keep.kind = metrics::MetricKind::Counter;
        metrics::from_json(nlohmann::json{{"kind", "Counter"}, {"scalar", "x"}}, record_keep);
        NX_CHECK(record_keep.kind == metrics::MetricKind::Counter);
        metrics::MetricBatchSnapshot batch_keep{};
        batch_keep.record_count = 1;
        metrics::from_json(nlohmann::json{{"record_count", "x"}}, batch_keep);
        NX_CHECK(batch_keep.record_count == 1U);
        metrics::MetricProviderDraft config_keep2{};
        config_keep2.capacity.max_gauges = 4;
        metrics::from_json(nlohmann::json{{"max_gauges", "x"}}, config_keep2);
        NX_CHECK(config_keep2.capacity.max_gauges == 4U);
    }
    // to_json for the remaining record kinds and free to_string helpers.
    {
        metrics::MetricRecord record{};
        record.identity = identity;
        record.kind = metrics::MetricKind::Gauge;
        record.scalar.is_double = true;
        record.scalar.gauge_double = 2.0;
        nlohmann::json json;
        metrics::to_json(json, record);
        NX_CHECK(json["kind"] == "Gauge");
        record.kind = metrics::MetricKind::DescriptiveStatistics;
        record.statistics.count = 1;
        metrics::to_json(json, record);
        NX_CHECK(json["kind"] == "DescriptiveStatistics");
        record.kind = metrics::MetricKind::ExponentialHistogram;
        metrics::to_json(json, record);
        NX_CHECK(json["kind"] == "ExponentialHistogram");
        metrics::MetricBatchSnapshot batch{};
        NX_CHECK(!metrics::to_string(batch).empty());
        NX_CHECK(metrics::to_string(record) == record.to_string());
        NX_CHECK(metrics::to_string(identity) == identity.to_string());
    }

    // Reader guards: non-object roots, malformed bucket arrays and clamped
    // capacities leave the target's scalars untouched.
    {
        metrics::StatisticsSnapshot stats{};
        stats.count = 9;
        metrics::from_json(nlohmann::json(3), stats);
        NX_CHECK(stats.count == 9U);

        metrics::HistogramSnapshot hist{};
        hist.count = 9;
        hist.bucket_count = 2;
        metrics::from_json(nlohmann::json(3), hist);
        NX_CHECK(hist.count == 9U);
        metrics::from_json(nlohmann::json{{"bucket_count", 2U},
                                          {"buckets_lower", {1.0, "x", 2.0}},
                                          {"buckets_count", {1U, "x"}}},
                           hist);
        NX_CHECK(hist.bucket_count == 2U);
        metrics::from_json(nlohmann::json{{"bucket_count", 1'000'000U},
                                          {"buckets_lower", nlohmann::json::array()},
                                          {"buckets_count", nlohmann::json::array()}},
                           hist);
        NX_CHECK(hist.bucket_count <= 4096U);

        metrics::StateValue state{};
        metrics::from_json(nlohmann::json(3), state);
        metrics::from_json(nlohmann::json{{"value", 5}}, state);
        metrics::ScalarValue scalar{};
        metrics::from_json(nlohmann::json(3), scalar);

        metrics::MetricValue value{std::uint64_t{1}};
        metrics::from_json(nlohmann::json(3), value);
        NX_CHECK(std::holds_alternative<std::uint64_t>(value));

        metrics::MetricBatchSnapshot null_batch{};
        metrics::from_json(nlohmann::json{{"records", nlohmann::json::array()}}, null_batch);
        metrics::MetricRecord one[1]{};
        metrics::MetricBatchSnapshot batch{};
        batch.records = one;
        batch.record_capacity = 1;
        batch.record_count = 2;
        metrics::from_json(nlohmann::json{{"records", nlohmann::json::array(
                                                          {nlohmann::json{{"kind", "Counter"}},
                                                           nlohmann::json{{"kind", "Counter"}}})}},
                           batch);
        NX_CHECK(batch.record_count <= 1U);
        metrics::from_json(nlohmann::json(3), batch);
    }

    // MetricValue parse guards: a missing value or a non-object payload leaves
    // the variant untouched.
    {
        metrics::MetricValue keep{std::uint64_t{1}};
        metrics::from_json(nlohmann::json{{"type", "counter"}}, keep);
        NX_CHECK(std::holds_alternative<std::uint64_t>(keep));
        for (const char* tag : {"statistics", "histogram", "state"}) {
            metrics::from_json(nlohmann::json{{"type", tag}, {"value", 5}}, keep);
            NX_CHECK(std::holds_alternative<std::uint64_t>(keep));
        }
        metrics::from_json(nlohmann::json{{"type", "gauge_double"}, {"value", 2.5}}, keep);
        NX_CHECK(std::holds_alternative<double>(keep));
    }

    // Record payload guards: non-object sub-documents are ignored.
    {
        metrics::MetricRecord payload{};
        payload.kind = metrics::MetricKind::DescriptiveStatistics;
        metrics::from_json(nlohmann::json{{"kind", "DescriptiveStatistics"}, {"statistics", 5}},
                           payload);
        payload.kind = metrics::MetricKind::State;
        metrics::from_json(nlohmann::json{{"kind", "State"}, {"state", 5}}, payload);
        payload.kind = metrics::MetricKind::ExplicitHistogram;
        metrics::from_json(nlohmann::json{{"kind", "ExplicitHistogram"}, {"histogram", 5}},
                           payload);
    }

    // A null record buffer serializes as an empty records array, and the free
    // StateValue to_string mirrors the member.
    {
        metrics::MetricBatchSnapshot null_batch{};
        null_batch.record_count = 1;
        nlohmann::json batch_json;
        metrics::to_json(batch_json, null_batch);
        NX_CHECK(batch_json["records"].empty());
        metrics::StateValue state_value{};
        NX_CHECK(!metrics::to_string(state_value).empty());
    }

    test_typed_accessors();
    test_metric_value();
}

void test_labelled_gap_and_last_value_serialization() {
    using nexigen::contracts::MetricLabels;
    const std::array<MetricLabels::Entry, 2> entries{{
        {"zone", "b"},
        {"cpu", "0"},
    }};
    MetricLabels labels{};
    NX_CHECK(MetricLabels::build(entries, labels).has_value());

    // @scenario metrics/snapshot-format#Record JSON carries labels and gap metadata
    metrics::MetricRecord record{};
    std::snprintf(record.identity.meter_name, sizeof(record.identity.meter_name), "engine");
    std::snprintf(record.identity.meter_version, sizeof(record.identity.meter_version), "1.0");
    std::snprintf(record.identity.metric_name, sizeof(record.identity.metric_name), "probe");
    record.identity.labels = labels;
    record.kind = metrics::MetricKind::Counter;
    record.scalar.counter = 13U;
    record.validity = metrics::MetricValidity::Gap;
    record.gap_reason = metrics::MetricGapReason::SourceUnavailable;
    record.gap_start_ns = 1000U;
    record.gap_end_ns = 2000U;
    record.lost_count = 5U;
    const nlohmann::json encoded = record;
    NX_CHECK(encoded["identity"]["labels"].size() == 2U);
    NX_CHECK(encoded["validity"] == "Gap");
    NX_CHECK(encoded["gap_reason"] == "SourceUnavailable");
    NX_CHECK(encoded["gap_start_ns"] == 1000U);
    NX_CHECK(encoded["gap_end_ns"] == 2000U);
    NX_CHECK(encoded["lost_count"] == 5U);
    metrics::MetricRecord decoded{};
    metrics::from_json(encoded, decoded);
    NX_CHECK(decoded.identity.labels == labels);
    NX_CHECK(decoded.validity == metrics::MetricValidity::Gap);
    NX_CHECK(decoded.gap_reason == metrics::MetricGapReason::SourceUnavailable);
    NX_CHECK(decoded.gap_start_ns == 1000U);
    NX_CHECK(decoded.gap_end_ns == 2000U);
    NX_CHECK(decoded.lost_count == 5U);
    NX_CHECK(decoded.scalar.counter == 13U);
    NX_CHECK(decoded.to_string().find("gap_reason=SourceUnavailable") != std::string::npos);
    NX_CHECK(metrics::to_string(decoded) == decoded.to_string());
    NX_CHECK(std::format("{}", decoded) == decoded.to_string());

    // Hostile gap fields leave the destination values unchanged.
    metrics::MetricRecord hostile = decoded;
    metrics::from_json(nlohmann::json{{"validity", 5},
                                      {"gap_reason", false},
                                      {"gap_start_ns", "x"},
                                      {"gap_end_ns", -1},
                                      {"lost_count", 1.5}},
                       hostile);
    NX_CHECK(hostile.validity == decoded.validity);
    NX_CHECK(hostile.gap_reason == decoded.gap_reason);
    NX_CHECK(hostile.gap_start_ns == decoded.gap_start_ns);
    NX_CHECK(hostile.gap_end_ns == decoded.gap_end_ns);
    NX_CHECK(hostile.lost_count == decoded.lost_count);

    // @scenario metrics/snapshot-format#ObservableCounter record parses its scalar
    const nlohmann::json observable_uint{
        {"kind", "ObservableCounter"},
        {"concurrency", "SingleThreaded"},
        {"access", "Readable"},
        {"reset", "Cumulative"},
        {"scalar", {{"counter", 77U}, {"is_double", false}}},
    };
    metrics::MetricRecord parsed_uint{};
    metrics::from_json(observable_uint, parsed_uint);
    NX_CHECK(parsed_uint.kind == metrics::MetricKind::ObservableCounter);
    NX_CHECK(!parsed_uint.scalar.is_double);
    NX_CHECK(parsed_uint.scalar.counter == 77U);
    NX_CHECK(std::get<std::uint64_t>(parsed_uint.value()) == 77U); // NX_ALLOW_VALUE
    const nlohmann::json observable_double{
        {"kind", "ObservableCounter"},
        {"concurrency", "MultiThreaded"},
        {"access", "Readable"},
        {"reset", "Cumulative"},
        {"scalar", {{"gauge_double", 2.5}, {"is_double", true}}},
    };
    metrics::MetricRecord parsed_double{};
    metrics::from_json(observable_double, parsed_double);
    NX_CHECK(parsed_double.kind == metrics::MetricKind::ObservableCounter);
    NX_CHECK(parsed_double.scalar.is_double);
    NX_CHECK(parsed_double.scalar.gauge_double == 2.5);
    NX_CHECK(std::get<double>(parsed_double.value()) == 2.5); // NX_ALLOW_VALUE
    NX_CHECK(parsed_double.scalar_value().gauge_double == 2.5);

    // @scenario metrics/descriptive-statistics#Last value serializes and formats
    // @scenario metrics/snapshot-format#Statistics last value and hostile input stay safe
    metrics::StatisticsSnapshot statistics{};
    statistics.count = 3U;
    statistics.min = 1.0;
    statistics.max = 9.0;
    statistics.mean = 5.0;
    statistics.stddev = 2.0;
    statistics.last_value = 4.5;
    NX_CHECK(statistics.to_string().find("last=") != std::string::npos);
    NX_CHECK(metrics::to_string(statistics) == statistics.to_string());
    NX_CHECK(std::format("{}", statistics) == statistics.to_string());
    const nlohmann::json statistics_json = statistics;
    NX_CHECK(statistics_json["last_value"] == 4.5);
    metrics::StatisticsSnapshot statistics_back{};
    metrics::from_json(statistics_json, statistics_back);
    NX_CHECK(statistics_back.last_value == 4.5);
    NX_CHECK(statistics_back.count == 3U);
    metrics::StatisticsSnapshot hostile_statistics = statistics;
    metrics::from_json(nlohmann::json{{"last_value", "bad"}, {"count", "bad"}}, hostile_statistics);
    NX_CHECK(hostile_statistics.last_value == statistics.last_value);
    NX_CHECK(hostile_statistics.count == statistics.count);
}

void test_unit_roundtrip_contract() {
    metrics::MetricIdentity with_unit{};
    std::snprintf(with_unit.meter_name, sizeof(with_unit.meter_name), "engine");
    std::snprintf(with_unit.meter_version, sizeof(with_unit.meter_version), "1.0");
    std::snprintf(with_unit.metric_name, sizeof(with_unit.metric_name), "duration");
    std::snprintf(with_unit.unit, sizeof(with_unit.unit), "ms");
    metrics::MetricRecord record{};
    record.identity = with_unit;
    record.kind = metrics::MetricKind::Counter;
    record.scalar.counter = 5;
    nlohmann::json json = record;
    metrics::MetricRecord back{};
    metrics::from_json(json, back);
    // @scenario metrics/metric-provider#Unit round-trips
    NX_CHECK(metrics::detail::view_name(back.identity.unit) == "ms");

    metrics::MetricRecord empty{};
    empty.identity = with_unit;
    empty.identity.unit[0] = '\0';
    empty.kind = metrics::MetricKind::Counter;
    nlohmann::json empty_json = empty;
    metrics::MetricRecord empty_back{};
    metrics::from_json(empty_json, empty_back);
    NX_CHECK(metrics::detail::view_name(empty_back.identity.unit).empty());
}

} // namespace

void suite_serialization() {
    run_suite("serialization", test_serialization);
    run_suite("labelled_gap_serialization", test_labelled_gap_and_last_value_serialization);
}

void suite_serialization_wave3_contract() {
    run_suite("serialization_wave3_contract", test_unit_roundtrip_contract);
}

void suite_writer_bounds_full() {
    run_suite("writer_bounds_full", test_writer_bounds_full);
}

void suite_sink_kind_matrix() {
    run_suite("sink_kind_matrix", test_sink_kind_matrix);
}

void suite_snapshot_serialization_full() {
    run_suite("snapshot_serialization_full", test_snapshot_serialization_full);
}
