// Split from metrics_test.cpp: nexigen::metrics sinks.

#include "metrics_test_support.hpp"

#include <nexigen/contracts/metric_labels.hpp>
#include "../support/test_time_base.hpp"

namespace {

void test_sinks_null_console() {
    // Null sink: a true no-op under an armed arena.
    {
        metrics::NullMetricSink null_sink;
        metrics::MetricRecord record{};
        record.scalar.counter = 1;
        metrics::MetricRecord records[1]{record};
        metrics::MetricBatchSnapshot batch{};
        batch.records = records;
        batch.record_count = 1;
        batch.record_capacity = 1;
        const std::size_t armed = g_alloc_used;
        const Status delivered = null_sink.on_event(batch);
        const Status flushed = null_sink.flush();
        NX_CHECK(delivered.has_value() && flushed.has_value());
        NX_CHECK(g_alloc_used == armed);
        NX_CHECK(metrics::to_string(null_sink) == null_sink.to_string());
        nlohmann::json j = null_sink;
        NX_CHECK(j.is_object());
        metrics::NullMetricSink parsed{};
        metrics::from_json(j, parsed);
    }

    // Console sink: a pipe fixture renders metric names and values.
    int fds[2]{-1, -1};
    NX_CHECK(::pipe(fds) == 0);
    {
        metrics::MetricRecord records[2]{};
        std::snprintf(records[0].identity.metric_name, sizeof(records[0].identity.metric_name),
                      "pipe_metric");
        records[0].kind = metrics::MetricKind::Counter;
        records[0].scalar.counter = 7;
        std::snprintf(records[1].identity.metric_name, sizeof(records[1].identity.metric_name),
                      "second_metric");
        records[1].kind = metrics::MetricKind::Gauge;
        records[1].scalar.gauge_int = -11;
        records[1].scalar.is_double = false;
        metrics::MetricBatchSnapshot batch{};
        batch.records = records;
        batch.record_count = 2;
        batch.record_capacity = 2;

        metrics::ConsoleMetricSink console{fds[1]};
        NX_CHECK(console.on_event(batch).has_value());
        NX_CHECK(console.flush().has_value());
        ::close(fds[1]);
        char buffer[4096];
        const ssize_t bytes = ::read(fds[0], buffer, sizeof(buffer) - 1U);
        NX_CHECK(bytes > 0);
        if (bytes > 0) {
            buffer[bytes] = '\0';
            const std::string_view text(buffer, static_cast<std::size_t>(bytes));
            NX_CHECK(text.find("pipe_metric") != std::string_view::npos);
            NX_CHECK(text.find("second_metric") != std::string_view::npos);
            NX_CHECK(text.find("7") != std::string_view::npos);
        }
        ::close(fds[0]);

        // Closed descriptor: SystemError, no abort.
        metrics::ConsoleMetricSink broken{-1};
        const Status failed = broken.on_event(batch);
        NX_CHECK(!failed.has_value());
        NX_CHECK(failed.error() == ErrorCode::SystemError);

        // Diagnostics / JSON contract (the fd round-trips).
        NX_CHECK(metrics::to_string(console) == console.to_string());
        NX_CHECK(std::format("{}", console) == console.to_string());
        NX_CHECK(console.to_string().find("fd=") != std::string::npos);
        nlohmann::json j = console;
        metrics::ConsoleMetricSink restored{99};
        metrics::from_json(j, restored);
        NX_CHECK(restored.to_string() == console.to_string()); // fd round-trips
    }
}

void test_sinks_json_tempfile(char* path) {
    const int made = ::mkstemp(path);
    NX_CHECK(made >= 0);
    ::close(made);
}

void test_sinks_json_opened(metrics::JsonFileMetricSink& sink) {
    {
        // Kept in its own scope so the assertion text is byte-identical.
        NX_CHECK(sink.is_open());
    }
}

void test_sinks_json_timestamp(const nlohmann::json& parsed);
void test_sinks_json_records(const nlohmann::json& parsed);

void test_sinks_json_write(const char* path, metrics::JsonFileMetricSink& sink,
                           const metrics::MetricBatchSnapshot& batch, const auto& read_lines) {
    {
        NX_CHECK(sink.on_event(batch).has_value());
        NX_CHECK(sink.on_event(batch).has_value());
        NX_CHECK(sink.flush().has_value());

        const std::vector<std::string> lines = read_lines(path);
        NX_CHECK(lines.size() == 2U); // one parseable JSON object per batch
        for (const std::string& line : lines) {
            const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
            NX_CHECK(!parsed.is_discarded() && parsed.is_object());
            if (parsed.is_object()) {
                test_sinks_json_timestamp(parsed);
                test_sinks_json_records(parsed);
            }
        }
    }
}

void test_sinks_json_timestamp(const nlohmann::json& parsed) {
    {
        {
            {
                const auto stamp_it = parsed.find("timestamp");
                NX_CHECK(stamp_it != parsed.end() && stamp_it->is_string());
                if (stamp_it != parsed.end() && stamp_it->is_string()) {
                    const std::string stamp = stamp_it->get<std::string>();
                    NX_CHECK(stamp.size() == 30U); // YYYY-MM-DDTHH:MM:SS.nnnnnnnnnZ
                    NX_CHECK(stamp[10] == 'T' && stamp[19] == '.' && stamp[29] == 'Z');
                }
                // The batch carries the canonical instant and the boot token.
                const auto mono_it = parsed.find("mono_ns");
                NX_CHECK(mono_it != parsed.end() && mono_it->is_number_unsigned());
                const auto boot_it = parsed.find("boot");
                NX_CHECK(boot_it != parsed.end() && boot_it->is_string());
                if (boot_it != parsed.end() && boot_it->is_string()) {
                    NX_CHECK(boot_it->get<std::string>().size() == 16U);
                }
            }
        }
    }
}

void test_sinks_json_records(const nlohmann::json& parsed) {
    {
        {
            {
                const auto records_it = parsed.find("records");
                NX_CHECK(records_it != parsed.end() && records_it->is_array());
                if (records_it != parsed.end() && records_it->is_array() && !records_it->empty()) {
                    const auto meter_it = (*records_it)[0].find("meter");
                    NX_CHECK(meter_it != (*records_it)[0].end() && meter_it->is_string());
                    if (meter_it != (*records_it)[0].end() && meter_it->is_string()) {
                        // Escaped strings round-trip.
                        NX_CHECK(meter_it->get<std::string>() == "quote\"slash\\ctrl\x01");
                    }
                }
            }
        }
    }
}

void test_sinks_json_append(const char* path, const metrics::MetricBatchSnapshot& batch,
                            const auto& read_lines) {
    {
        // Append ordering: a second sink appends one more line.
        metrics::JsonFileMetricSinkConfig appended{std::string(path), "", true};
        metrics::JsonFileMetricSink append_sink{appended};
        NX_CHECK(append_sink.on_event(batch).has_value());
        NX_CHECK(append_sink.flush().has_value());
        NX_CHECK(read_lines(path).size() == 3U);
    }
}

void test_sinks_json_diagnostics(metrics::JsonFileMetricSink& sink,
                                 const metrics::JsonFileMetricSinkConfig& config) {
    {
        // Diagnostics + config trio; the sink itself is not deserializable.
        NX_CHECK(metrics::to_string(sink) == sink.to_string());
        nlohmann::json sink_json = sink;
        NX_CHECK(sink_json.is_object());
        nlohmann::json config_json = config;
        metrics::JsonFileMetricSinkConfig config_back{};
        metrics::from_json(config_json, config_back);
        NX_CHECK(config_back.path == config.path && config_back.append == config.append);
        NX_CHECK(metrics::to_string(config) == config.to_string());
        NX_CHECK(std::format("{}", config) == config.to_string());
    }
}

void test_sinks_json_open_failure() {
    // Open failure surfaces through Status without emitting invalid JSON.
    {
        metrics::JsonFileMetricSinkConfig broken_config{"/nonexistent-nexigen-dir/telemetry.jsonl",
                                                        "", false};
        metrics::JsonFileMetricSink broken{broken_config};
        NX_CHECK(!broken.is_open());
        metrics::MetricBatchSnapshot empty{};
        const Status failed = broken.on_event(empty);
        NX_CHECK(!failed.has_value());
        NX_CHECK(failed.error() == ErrorCode::SystemError);
    }
}

void test_sinks_json_composite() {
    // Composite diagnostics surface (task 11.3).
    {
        metrics::CompositeMetricSink<metrics::NullMetricSink, metrics::ConsoleMetricSink> composite{
            metrics::NullMetricSink{}, metrics::ConsoleMetricSink{-1}};
        NX_CHECK(composite.to_string().find("members=2") != std::string::npos);
        NX_CHECK(metrics::to_string(composite) == composite.to_string());
        NX_CHECK(std::format("{}", composite) == composite.to_string());
        nlohmann::json j = composite;
        NX_CHECK(j["members"] == 2U);
    }
}

void test_sinks_json_file(const char* path) {
    auto read_lines = [](const char* file) {
        std::vector<std::string> lines;
        std::ifstream input(file);
        std::string line;
        while (std::getline(input, line)) {
            if (!line.empty()) {
                lines.push_back(line);
            }
        }
        return lines;
    };

    {
        metrics::JsonFileMetricSinkConfig config{std::string(path), "", false};
        metrics::JsonFileMetricSink sink{config};
        test_sinks_json_opened(sink);
        metrics::MetricRecord records[1]{};
        std::snprintf(records[0].identity.meter_name, sizeof(records[0].identity.meter_name),
                      "quote\"slash\\ctrl\x01");
        records[0].kind = metrics::MetricKind::Counter;
        records[0].scalar.counter = 5;
        metrics::MetricBatchSnapshot batch{};
        const auto stamp = chrono::Timestamp::now();
        batch.stamp = stamp ? *stamp : chrono::Timestamp{};
        batch.records = records;
        batch.record_count = 1;
        batch.record_capacity = 1;
        test_sinks_json_write(path, sink, batch, read_lines);
        test_sinks_json_append(path, batch, read_lines);
        test_sinks_json_diagnostics(sink, config);
    }
}

// --- JSON-lines file sink (spec metrics/metric-sinks; task 11.2) plus the
// composite diagnostics surface (task 11.3).
void check_sinks_json_full_schema_record(const nlohmann::json& record) {
    NX_CHECK(record.contains("concurrency"));
    NX_CHECK(record.contains("meter"));
    NX_CHECK(record.contains("version"));
    NX_CHECK(record.contains("kind"));
    NX_CHECK(record.contains("access"));
    NX_CHECK(record.contains("reset"));
    if (record["kind"] == "Counter") {
        NX_CHECK(record["value"] == 7U);
    } else if (record["kind"] == "Gauge") {
        NX_CHECK(record["value"] == -11);
    } else if (record["kind"] == "DescriptiveStatistics") {
        NX_CHECK(record["count"] == 3U);
        NX_CHECK(record["min"].get<double>() == 1.0);
        NX_CHECK(record["max"].get<double>() == 5.0);
        NX_CHECK(record["mean"].get<double>() == 3.0);
        NX_CHECK(record["std"].get<double>() == 1.5);
        NX_CHECK(record["ignored_samples"] == 2U);
        NX_CHECK(record["dropped_samples"] == 1U);
        NX_CHECK(record["last_value"].get<double>() == 4.0);
    } else if (record["kind"] == "ExplicitHistogram") {
        NX_CHECK(record["count"] == 9U);
        NX_CHECK(record["sum"].get<double>() == 42.5);
        NX_CHECK(record["min"].get<double>() == 1.0);
        NX_CHECK(record["max"].get<double>() == 9.0);
        NX_CHECK(record["p50"].get<double>() == 3.0);
        NX_CHECK(record["p90"].get<double>() == 5.0);
        NX_CHECK(record["p99"].get<double>() == 7.0);
        NX_CHECK(record["p999"].get<double>() == 8.0);
        NX_CHECK(record["configured_scale"] == 10);
        NX_CHECK(record["effective_scale"] == 7);
        NX_CHECK(record["ignored_samples"] == 3U);
        NX_CHECK(record["zero_count"] == 1U);
        NX_CHECK(record["bucket_count"] == 2U);
        NX_CHECK(record["buckets_lower"].size() == 2U);
        NX_CHECK(record["buckets_count"].size() == 2U);
        NX_CHECK(record["buckets_count"][0] == 4U);
        NX_CHECK(record["buckets_count"][1] == 5U);
    } else if (record["kind"] == "ExponentialHistogram") {
        NX_CHECK(record["count"] == 6U);
        NX_CHECK(record["sum"].get<double>() == 21.0);
        NX_CHECK(record["configured_scale"] == 10);
        NX_CHECK(record["effective_scale"] == 7);
        NX_CHECK(record["zero_count"] == 0U);
        NX_CHECK(record["ignored_samples"] == 0U);
        NX_CHECK(record["bucket_count"] == 2U);
        NX_CHECK(record["buckets_lower"].size() == 2U);
        NX_CHECK(record["buckets_count"].size() == 2U);
        NX_CHECK(record["buckets_count"][0] == 2U);
        NX_CHECK(record["buckets_count"][1] == 4U);
    } else if (record["kind"] == "ObservableCounter") {
        NX_CHECK(record.contains("labels"));
        NX_CHECK(record.contains("is_double"));
        NX_CHECK(record.contains("validity"));
        NX_CHECK(record.contains("gap_reason"));
        NX_CHECK(record.contains("gap_start_ns"));
        NX_CHECK(record.contains("gap_end_ns"));
        NX_CHECK(record.contains("lost_count"));
        if (record["metric"] == "observable_uint") {
            NX_CHECK(record["value"] == 77U);
            NX_CHECK(record["is_double"] == false);
            NX_CHECK(record["labels"].size() == 2U);
            NX_CHECK(record["labels"][0]["key"] == "cpu");
            NX_CHECK(record["labels"][1]["key"] == "zone");
            NX_CHECK(record["validity"] == "Gap");
            NX_CHECK(record["gap_reason"] == "Resync");
            NX_CHECK(record["gap_start_ns"] == 100U);
            NX_CHECK(record["gap_end_ns"] == 200U);
            NX_CHECK(record["lost_count"] == 3U);
        } else {
            NX_CHECK(record["value"].get<double>() == 2.5);
            NX_CHECK(record["is_double"] == true);
        }
    } else if (record["kind"] == "State") {
        NX_CHECK(record["value"] == "running");
    }
}

void check_sinks_json_full_schema(const char* path) {
    std::ifstream input(path);
    NX_CHECK(input.is_open());
    std::string line;
    NX_CHECK(static_cast<bool>(std::getline(input, line)));
    const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
    NX_CHECK(!parsed.is_discarded() && parsed.is_object());
    if (parsed.is_object()) {
        const auto records_it = parsed.find("records");
        NX_CHECK(records_it != parsed.end() && records_it->is_array());
        if (records_it != parsed.end() && records_it->is_array()) {
            NX_CHECK(records_it->size() == 8U);
            for (const auto& record : *records_it) {
                check_sinks_json_full_schema_record(record);
            }
        }
    }
    ::unlink(path);
}

void test_sinks_json_full_schema() {
    // Every record kind carries the complete payload (spec metrics/metric-sinks
    // "JSON-file records carry the complete metric payload").
    char path[] = "/tmp/nexigen_metrics_sink_full_XXXXXX";
    const int made = ::mkstemp(path);
    NX_CHECK(made >= 0);
    ::close(made);

    {
        metrics::JsonFileMetricSinkConfig config{std::string(path), "", false};
        metrics::JsonFileMetricSink sink{config};
        metrics::MetricRecord records[8]{};
        const std::array<nexigen::contracts::MetricLabels::Entry, 2> label_entries{{
            {"zone", "b"},
            {"cpu", "0"},
        }};
        NX_CHECK(nexigen::contracts::MetricLabels::build(label_entries, records[6].identity.labels)
                     .has_value());
        std::snprintf(records[6].identity.metric_name, sizeof(records[6].identity.metric_name),
                      "observable_uint");
        records[6].kind = metrics::MetricKind::ObservableCounter;
        records[6].concurrency = ST;
        records[6].scalar.counter = 77;
        records[6].scalar.is_double = false;
        records[6].validity = metrics::MetricValidity::Gap;
        records[6].gap_reason = metrics::MetricGapReason::Resync;
        records[6].gap_start_ns = 100;
        records[6].gap_end_ns = 200;
        records[6].lost_count = 3;

        std::snprintf(records[7].identity.metric_name, sizeof(records[7].identity.metric_name),
                      "observable_double");
        records[7].kind = metrics::MetricKind::ObservableCounter;
        records[7].concurrency = MT;
        records[7].scalar.gauge_double = 2.5;
        records[7].scalar.is_double = true;
        std::snprintf(records[0].identity.metric_name, sizeof(records[0].identity.metric_name),
                      "counter");
        records[0].kind = metrics::MetricKind::Counter;
        records[0].concurrency = MT;
        records[0].scalar.counter = 7;

        std::snprintf(records[1].identity.metric_name, sizeof(records[1].identity.metric_name),
                      "stats");
        records[1].kind = metrics::MetricKind::DescriptiveStatistics;
        records[1].concurrency = ST;
        records[1].statistics.count = 3;
        records[1].statistics.min = 1.0;
        records[1].statistics.max = 5.0;
        records[1].statistics.mean = 3.0;
        records[1].statistics.stddev = 1.5;
        records[1].statistics.ignored_samples = 2;
        records[1].statistics.dropped_samples = 1;
        records[1].statistics.last_value = 4.0;

        std::snprintf(records[2].identity.metric_name, sizeof(records[2].identity.metric_name),
                      "histogram");
        records[2].kind = metrics::MetricKind::ExplicitHistogram;
        records[2].concurrency = MT;
        records[2].histogram.count = 9;
        records[2].histogram.sum = 42.5;
        records[2].histogram.min = 1.0;
        records[2].histogram.max = 9.0;
        records[2].histogram.p50 = 3.0;
        records[2].histogram.p90 = 5.0;
        records[2].histogram.p99 = 7.0;
        records[2].histogram.p999 = 8.0;
        records[2].histogram.configured_scale = 10;
        records[2].histogram.effective_scale = 7;
        records[2].histogram.ignored_samples = 3;
        records[2].histogram.zero_count = 1;
        records[2].histogram.bucket_count = 2;
        records[2].histogram.buckets_lower[0] = 0.0;
        records[2].histogram.buckets_lower[1] = 1.0;
        records[2].histogram.buckets_count[0] = 4;
        records[2].histogram.buckets_count[1] = 5;

        std::snprintf(records[3].identity.metric_name, sizeof(records[3].identity.metric_name),
                      "state");
        records[3].kind = metrics::MetricKind::State;
        records[3].concurrency = ST;
        std::snprintf(records[3].state.value, sizeof(records[3].state.value), "running");

        std::snprintf(records[4].identity.metric_name, sizeof(records[4].identity.metric_name),
                      "gauge");
        records[4].kind = metrics::MetricKind::Gauge;
        records[4].concurrency = MT;
        records[4].scalar.gauge_int = -11;
        records[4].scalar.is_double = false;

        std::snprintf(records[5].identity.metric_name, sizeof(records[5].identity.metric_name),
                      "exp");
        records[5].kind = metrics::MetricKind::ExponentialHistogram;
        records[5].concurrency = MT;
        records[5].histogram.count = 6;
        records[5].histogram.sum = 21.0;
        records[5].histogram.configured_scale = 10;
        records[5].histogram.effective_scale = 7;
        records[5].histogram.zero_count = 0;
        records[5].histogram.ignored_samples = 0;
        records[5].histogram.bucket_count = 2;
        records[5].histogram.buckets_lower[0] = 0.0;
        records[5].histogram.buckets_lower[1] = 4.0;
        records[5].histogram.buckets_count[0] = 2;
        records[5].histogram.buckets_count[1] = 4;

        metrics::MetricBatchSnapshot batch{};
        const auto stamp = chrono::Timestamp::now();
        batch.stamp = stamp ? *stamp : chrono::Timestamp{};
        batch.records = records;
        batch.record_count = 8;
        batch.record_capacity = 8;
        NX_CHECK(sink.on_event(batch).has_value());
        NX_CHECK(sink.flush().has_value());
    }

    check_sinks_json_full_schema(path);
}

void test_sinks_json_round_trip() {
    // Flat sink records round-trip through from_json_sink_record, including the
    // whole-number double gauge that must keep is_double (spec metric-sinks
    // "Sink records round-trip through the flat reader").
    char path[] = "/tmp/nexigen_metrics_sink_round_trip_XXXXXX";
    const int made = ::mkstemp(path);
    NX_CHECK(made >= 0);
    ::close(made);

    metrics::MetricRecord records[7]{};
    for (auto& record : records) {
        std::snprintf(record.identity.meter_name, sizeof(record.identity.meter_name), "round_trip");
        std::snprintf(record.identity.meter_version, sizeof(record.identity.meter_version), "1.0");
    }

    std::snprintf(records[0].identity.metric_name, sizeof(records[0].identity.metric_name),
                  "counter");
    std::snprintf(records[0].identity.unit, sizeof(records[0].identity.unit), "count");
    records[0].kind = metrics::MetricKind::Counter;
    records[0].concurrency = MT;
    records[0].reset = ResetOnRead;
    records[0].scalar.counter = 42;

    std::snprintf(records[1].identity.metric_name, sizeof(records[1].identity.metric_name),
                  "gauge_int");
    records[1].kind = metrics::MetricKind::Gauge;
    records[1].concurrency = ST;
    records[1].scalar.gauge_int = -7;
    records[1].scalar.is_double = false;

    std::snprintf(records[2].identity.metric_name, sizeof(records[2].identity.metric_name),
                  "gauge_whole");
    records[2].kind = metrics::MetricKind::Gauge;
    records[2].concurrency = MT;
    records[2].scalar.gauge_double = 5.0;
    records[2].scalar.is_double = true;

    std::snprintf(records[3].identity.metric_name, sizeof(records[3].identity.metric_name),
                  "gauge_fractional");
    records[3].kind = metrics::MetricKind::Gauge;
    records[3].concurrency = MT;
    records[3].scalar.gauge_double = 5.5;
    records[3].scalar.is_double = true;

    std::snprintf(records[4].identity.metric_name, sizeof(records[4].identity.metric_name),
                  "statistics");
    records[4].kind = metrics::MetricKind::DescriptiveStatistics;
    records[4].concurrency = ST;
    records[4].statistics.count = 5;
    records[4].statistics.min = -1.0;
    records[4].statistics.max = 2.0;
    records[4].statistics.mean = 0.5;
    records[4].statistics.stddev = 1.5;
    records[4].statistics.ignored_samples = 2;
    records[4].statistics.dropped_samples = 3;

    std::snprintf(records[5].identity.metric_name, sizeof(records[5].identity.metric_name),
                  "histogram");
    records[5].kind = metrics::MetricKind::ExplicitHistogram;
    records[5].concurrency = MT;
    records[5].reset = ResetOnRead;
    records[5].histogram.count = 9;
    records[5].histogram.sum = 42.5;
    records[5].histogram.min = 1.0;
    records[5].histogram.max = 9.0;
    records[5].histogram.p50 = 3.0;
    records[5].histogram.p90 = 5.0;
    records[5].histogram.p99 = 7.0;
    records[5].histogram.p999 = 8.0;
    records[5].histogram.ignored_samples = 3;
    records[5].histogram.zero_count = 1;
    records[5].histogram.effective_scale = 7;
    records[5].histogram.configured_scale = 10;
    records[5].histogram.bucket_count = 2;
    records[5].histogram.buckets_lower[0] = 0.0;
    records[5].histogram.buckets_lower[1] = 1.0;
    records[5].histogram.buckets_count[0] = 4;
    records[5].histogram.buckets_count[1] = 5;

    std::snprintf(records[6].identity.metric_name, sizeof(records[6].identity.metric_name),
                  "state");
    records[6].kind = metrics::MetricKind::State;
    records[6].concurrency = ST;
    std::snprintf(records[6].state.value, sizeof(records[6].state.value), "running");

    {
        metrics::JsonFileMetricSinkConfig config{std::string(path), "", false};
        metrics::JsonFileMetricSink sink{config};
        metrics::MetricBatchSnapshot batch{};
        const auto stamp = chrono::Timestamp::now();
        batch.stamp = stamp ? *stamp : chrono::Timestamp{};
        batch.records = records;
        batch.record_count = 7;
        batch.record_capacity = 7;
        NX_CHECK(sink.on_event(batch).has_value());
        NX_CHECK(sink.flush().has_value());
    }

    std::ifstream input(path);
    NX_CHECK(input.is_open());
    std::string line;
    NX_CHECK(static_cast<bool>(std::getline(input, line)));
    const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
    NX_CHECK(!parsed.is_discarded() && parsed.is_object());
    if (parsed.is_object()) {
        const auto records_it = parsed.find("records");
        NX_CHECK(records_it != parsed.end() && records_it->is_array());
        if (records_it != parsed.end() && records_it->is_array()) {
            NX_CHECK(records_it->size() == 7U);
            std::size_t index = 0;
            for (const auto& entry : *records_it) {
                metrics::MetricRecord back{};
                metrics::from_json_sink_record(entry, back);
                if (index < 7U) {
                    const nlohmann::json expected = records[index];
                    const nlohmann::json actual = back;
                    NX_CHECK(expected == actual);
                    NX_CHECK(back.kind == records[index].kind);
                    if (records[index].kind == metrics::MetricKind::Gauge) {
                        NX_CHECK(back.scalar.is_double == records[index].scalar.is_double);
                    }
                }
                ++index;
            }
            // The whole-number double gauge stays a JSON float, so the reader
            // recovers gauge_double instead of gauge_int.
            NX_CHECK((*records_it)[2]["value"].is_number_float());
            NX_CHECK((*records_it)[2]["value"].get<double>() == 5.0);
        }
    }
    ::unlink(path);
}

void test_sinks_json_bucket_count_clamped() {
    // A caller-supplied record can claim more buckets than the snapshot arrays
    // hold; the sink clamps before indexing (memory-safety hardening).
    char path[] = "/tmp/nexigen_metrics_sink_clamp_XXXXXX";
    const int made = ::mkstemp(path);
    NX_CHECK(made >= 0);
    ::close(made);
    {
        metrics::JsonFileMetricSinkConfig config{std::string(path), "", false};
        metrics::JsonFileMetricSink sink{config};
        metrics::MetricRecord record{};
        std::snprintf(record.identity.metric_name, sizeof(record.identity.metric_name), "clamped");
        record.kind = metrics::MetricKind::ExplicitHistogram;
        record.histogram.bucket_count = 300; // beyond max_snapshot_buckets
        for (std::size_t i = 0; i < metrics::max_snapshot_buckets; ++i) {
            record.histogram.buckets_lower[i] = static_cast<double>(i);
            record.histogram.buckets_count[i] = i;
        }
        metrics::MetricBatchSnapshot batch{};
        const auto stamp = chrono::Timestamp::now();
        batch.stamp = stamp ? *stamp : chrono::Timestamp{};
        batch.records = &record;
        batch.record_count = 1;
        batch.record_capacity = 1;
        NX_CHECK(sink.on_event(batch).has_value());
        NX_CHECK(sink.flush().has_value());
    }
    std::ifstream input(path);
    NX_CHECK(input.is_open());
    std::string line;
    NX_CHECK(static_cast<bool>(std::getline(input, line)));
    const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
    NX_CHECK(!parsed.is_discarded() && parsed.is_object());
    if (parsed.is_object()) {
        const auto& record = parsed["records"][0];
        NX_CHECK(record["bucket_count"] == metrics::max_snapshot_buckets);
        NX_CHECK(record["buckets_lower"].size() == metrics::max_snapshot_buckets);
        NX_CHECK(record["buckets_count"].size() == metrics::max_snapshot_buckets);
    }
    ::unlink(path);
}

void test_sinks_console_observable() {
    int fds[2]{-1, -1};
    NX_CHECK(::pipe(fds) == 0);
    metrics::MetricRecord records[2]{};
    records[0].kind = metrics::MetricKind::ObservableCounter;
    records[0].scalar.counter = 17U;
    records[0].scalar.is_double = false;
    records[1].kind = metrics::MetricKind::ObservableCounter;
    records[1].scalar.gauge_double = 2.5;
    records[1].scalar.is_double = true;
    metrics::MetricBatchSnapshot batch{};
    batch.records = records;
    batch.record_count = 2;
    batch.record_capacity = 2;
    metrics::ConsoleMetricSink console{fds[1]};
    NX_CHECK(console.on_event(batch).has_value());
    NX_CHECK(console.flush().has_value());
    ::close(fds[1]);
    char buffer[2048];
    const ssize_t bytes = ::read(fds[0], buffer, sizeof(buffer) - 1U);
    NX_CHECK(bytes > 0);
    if (bytes > 0) {
        buffer[bytes] = '\0';
        const std::string_view text(buffer, static_cast<std::size_t>(bytes));
        NX_CHECK(text.find("ObservableCounter") != std::string_view::npos);
        NX_CHECK(text.find("17") != std::string_view::npos);
        NX_CHECK(text.find("2.5") != std::string_view::npos);
    }
    ::close(fds[0]);
}

void test_sinks_json() {
    char path[] = "/tmp/nexigen_metrics_sink_XXXXXX";
    test_sinks_console_observable();
    test_sinks_json_tempfile(path);
    test_sinks_json_file(path);
    test_sinks_json_full_schema();
    test_sinks_json_round_trip();
    test_sinks_json_bucket_count_clamped();
    test_sinks_json_open_failure();
    test_sinks_json_composite();
    ::unlink(path);
}

void test_sinks_time_base_source() {
    chrono::TimeBaseClock::detach();
    const std::string name = nexigen::tests::publish_test_time_base(
        "metrics-offset", 3'600'000'000'000LL, /*calibrated=*/true);
    NX_CHECK(!name.empty());

    const std::string path = "/tmp/opencode/metrics_tb_source_" +
                             std::to_string(static_cast<long>(::getpid())) + ".jsonl";
    ::unlink(path.c_str());
    metrics::JsonFileMetricSinkConfig config{};
    config.path = path;
    config.append = false;
    metrics::JsonFileMetricSink sink{config};
    metrics::MetricBatchSnapshot batch{};
    const auto stamp = chrono::Timestamp::now();
    NX_CHECK(stamp.has_value());
    const std::uint64_t mono = stamp ? stamp->nanoseconds() : 0U;
    batch.stamp = chrono::Timestamp{mono};
    batch.utc_ns = 42; // deliberately wrong: the base owns UTC
    NX_CHECK(sink.on_event(batch).has_value());
    NX_CHECK(sink.flush().has_value());

    std::ifstream input{path};
    NX_CHECK(input.is_open());
    std::string line;
    NX_CHECK(static_cast<bool>(std::getline(input, line)));
    const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
    NX_CHECK(!parsed.is_discarded());
    if (parsed.is_object()) {
        char expected[31];
        chrono::format_utc_iso8601_ns(static_cast<std::int64_t>(mono) + 3'600'000'000'000LL,
                                      expected);
        NX_CHECK(parsed.at("timestamp").get<std::string>() == std::string_view(expected, 30U));
        NX_CHECK(parsed.at("mono_ns").get<std::uint64_t>() == mono);
    }
    ::unlink(path.c_str());

    chrono::TimeBaseClock::detach();
    nexigen::tests::install_test_time_base();
}

} // namespace

void suite_sinks_null_console() {
    run_suite("sinks_null_console", test_sinks_null_console);
}

void suite_sinks_json() {
    run_suite("sinks_json", test_sinks_json);
    run_suite("sinks_time_base_source", test_sinks_time_base_source);
}
