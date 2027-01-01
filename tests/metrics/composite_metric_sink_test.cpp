// Split from metrics_test.cpp: nexigen::metrics composite sink.

#include "metrics_test_support.hpp"

namespace {

namespace {

/// Minimal movable sink probe: counts deliveries and can be told to fail.
struct ProbeSink {
    int batches{0};
    int flushes{0};
    core::Status batch_status{};
    core::Status flush_status{};

    [[nodiscard]] core::Status on_event(const metrics::MetricBatchSnapshot&) noexcept {
        ++batches;
        return batch_status;
    }
    [[nodiscard]] core::Status flush() noexcept {
        ++flushes;
        return flush_status;
    }
};
static_assert(metrics::concepts::MetricSink<ProbeSink>);

/// Recording probe that captures the delivered batch contents.
struct CapturingSink {
    int batches{0};
    std::uint32_t record_count{0};
    std::uint64_t counter{0};

    [[nodiscard]] core::Status on_event(const metrics::MetricBatchSnapshot& batch) noexcept {
        ++batches;
        record_count = batch.record_count;
        if (batch.records != nullptr && batch.record_count > 0U) {
            counter = batch.records[0].scalar.counter;
        }
        return {};
    }
    [[nodiscard]] core::Status flush() noexcept { return {}; }
};
static_assert(metrics::concepts::MetricSink<CapturingSink>);

} // namespace

void test_composite_injection() {
    // A two-record batch for the fan-out checks.
    metrics::MetricRecord records[2]{};
    std::snprintf(records[0].identity.meter_name, sizeof(records[0].identity.meter_name), "engine");
    std::snprintf(records[0].identity.meter_version, sizeof(records[0].identity.meter_version),
                  "1.2.0");
    std::snprintf(records[0].identity.metric_name, sizeof(records[0].identity.metric_name), "hits");
    records[0].kind = metrics::MetricKind::Counter;
    records[0].scalar.counter = 7;
    std::snprintf(records[1].identity.meter_name, sizeof(records[1].identity.meter_name), "engine");
    std::snprintf(records[1].identity.meter_version, sizeof(records[1].identity.meter_version),
                  "1.2.0");
    std::snprintf(records[1].identity.metric_name, sizeof(records[1].identity.metric_name),
                  "latency");
    records[1].kind = metrics::MetricKind::Gauge;
    records[1].scalar.gauge_double = 12.5;
    records[1].scalar.is_double = true;

    metrics::MetricBatchSnapshot batch{};
    batch.records = records;
    batch.record_count = 2;
    batch.record_capacity = 2;

    const auto line_count = [](const char* path) {
        std::FILE* const file = std::fopen(path, "rb");
        if (file == nullptr) {
            return -1;
        }
        int lines = 0;
        int ch = 0;
        while ((ch = std::fgetc(file)) != EOF) {
            if (ch == '\n') {
                ++lines;
            }
        }
        std::fclose(file);
        return lines;
    };

    // Construction with configured members: the exact composite from the
    // pipeline example builds around a path-configured JSON file sink.
    char json_path[] = "/tmp/nexigen_metrics_composite_XXXXXX";
    const int json_fd = ::mkstemp(json_path);
    NX_CHECK(json_fd >= 0);
    ::close(json_fd);
    char console_path[] = "/tmp/nexigen_metrics_console_XXXXXX";
    const int console_fd = ::mkstemp(console_path);
    NX_CHECK(console_fd >= 0);

    metrics::CompositeMetricSink<metrics::ConsoleMetricSink, metrics::JsonFileMetricSink,
                                 metrics::NullMetricSink>
        composite{metrics::ConsoleMetricSink{console_fd},
                  metrics::JsonFileMetricSink{
                      metrics::JsonFileMetricSinkConfig{std::string(json_path), "", false}},
                  metrics::NullMetricSink{}};

    // Typed and indexed access name the same member.
    // @scenario metrics/metric-sinks#Typed and indexed access
    NX_CHECK(&composite.get<0>() == &composite.get<metrics::ConsoleMetricSink>());
    NX_CHECK(&composite.get<1>() == &composite.get<metrics::JsonFileMetricSink>());

    // Every member receives each batch exactly once: the JSON member emits
    // one line per batch, the console member one line per record.
    NX_CHECK(composite.on_event(batch).has_value());
    NX_CHECK(composite.on_event(batch).has_value());
    NX_CHECK(composite.flush().has_value());
    NX_CHECK(line_count(json_path) == 2);
    NX_CHECK(line_count(console_path) == 4);

    // First failure wins without starving the rest: the console member fails
    // (fd = -1 -> SystemError) but the JSON member still writes its line.
    char json2_path[] = "/tmp/nexigen_metrics_composite2_XXXXXX";
    const int json2_fd = ::mkstemp(json2_path);
    NX_CHECK(json2_fd >= 0);
    ::close(json2_fd);
    metrics::CompositeMetricSink<metrics::ConsoleMetricSink, metrics::JsonFileMetricSink,
                                 metrics::NullMetricSink>
        flaky{metrics::ConsoleMetricSink{-1},
              metrics::JsonFileMetricSink{
                  metrics::JsonFileMetricSinkConfig{std::string(json2_path), "", false}},
              metrics::NullMetricSink{}};
    const Status flaky_status = flaky.on_event(batch);
    NX_CHECK(!flaky_status.has_value());
    NX_CHECK(flaky_status.error() == ErrorCode::SystemError);
    NX_CHECK(line_count(json2_path) == 1);

    // Aggregated flush and exact delivery counts over probes.
    metrics::CompositeMetricSink<ProbeSink, ProbeSink> probes{ProbeSink{}, ProbeSink{}};
    probes.get<0>().batch_status = std::unexpected(ErrorCode::InvalidArgument);
    probes.get<1>().flush_status = std::unexpected(ErrorCode::SystemError);
    // @scenario metrics/metric-sinks#One failing sink does not starve the rest
    const Status probe_batch = probes.on_event(batch);
    NX_CHECK(!probe_batch.has_value());
    NX_CHECK(probe_batch.error() == ErrorCode::InvalidArgument);
    NX_CHECK(probes.get<0>().batches == 1);
    NX_CHECK(probes.get<1>().batches == 1);
    // @scenario metrics/metric-sinks#Composite flush aggregates
    const Status probe_flush = probes.flush();
    NX_CHECK(!probe_flush.has_value());
    NX_CHECK(probe_flush.error() == ErrorCode::SystemError);
    NX_CHECK(probes.get<0>().flushes == 1);
    NX_CHECK(probes.get<1>().flushes == 1);

    ::unlink(json_path);
    ::unlink(json2_path);
    ::unlink(console_path);
    ::close(console_fd);
}

// --- Records racing a ResetOnRead swap land exactly once (design D9): the
// window sum over concurrent polls equals the recorded count exactly.

void test_composite_three_member_fanout() {
    metrics::MetricRecord record{};
    std::snprintf(record.identity.metric_name, sizeof(record.identity.metric_name), "fanout");
    record.kind = metrics::MetricKind::Counter;
    record.scalar.counter = 7;
    metrics::MetricBatchSnapshot batch{};
    batch.records = &record;
    batch.record_count = 1;
    batch.record_capacity = 1;

    metrics::CompositeMetricSink<CapturingSink, CapturingSink, CapturingSink> composite{
        CapturingSink{}, CapturingSink{}, CapturingSink{}};
    // @scenario metrics/metric-sinks#Every sink receives every batch
    NX_CHECK(composite.on_event(batch).has_value());
    NX_CHECK(composite.get<0>().batches == 1);
    NX_CHECK(composite.get<1>().batches == 1);
    NX_CHECK(composite.get<2>().batches == 1);
    NX_CHECK(composite.get<0>().record_count == 1U && composite.get<1>().record_count == 1U &&
             composite.get<2>().record_count == 1U);
    NX_CHECK(composite.get<0>().counter == 7U && composite.get<1>().counter == 7U &&
             composite.get<2>().counter == 7U);
}

} // namespace

void suite_composite_injection() {
    run_suite("composite_injection", test_composite_injection);
    run_suite("composite_three_member_fanout", test_composite_three_member_fanout);
}
