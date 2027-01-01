// nexigen::metrics — MetricsDaemon detail components: history writer
// (change add-metrics-daemon; spec metrics/metrics-daemon).
// No com dependency, so it runs in the standard metrics suite.

#include "metrics_test_support.hpp"

#include <cstdio>
#include <cstring>
#include <string>

#include <unistd.h>

#include <nexigen/metrics/detail/history_writer.hpp>
#include <nexigen/metrics/metric_frame.hpp>

namespace {

metrics::MetricFrame make_counter(const char* app, const char* metric, std::uint64_t value) {
    metrics::MetricFrame frame{};
    std::memcpy(frame.app_id, app, 4);
    frame.pid = 42;
    std::snprintf(frame.record.identity.meter_name, sizeof(frame.record.identity.meter_name),
                  "meter");
    std::snprintf(frame.record.identity.meter_version, sizeof(frame.record.identity.meter_version),
                  "1.0");
    std::snprintf(frame.record.identity.metric_name, sizeof(frame.record.identity.metric_name),
                  "%s", metric);
    frame.record.kind = metrics::MetricKind::Counter;
    frame.record.scalar.counter = value;
    return frame;
}

void test_history_append_and_rotation() {
    char path[] = "/tmp/nexigen_metrics_history_XXXXXX";
    const int fd = ::mkstemp(path);
    NX_CHECK(fd >= 0);
    if (fd < 0) {
        return;
    }
    ::close(fd);

    metrics::MetricFrame frame = make_counter("LIDR", "hist_metric", 11);
    const std::string line = metrics::detail::build_history_line(&frame, 1);
    // @scenario metrics/metrics-daemon#Window is appended as JSON
    NX_CHECK(line.find("hist_metric") != std::string::npos);
    NX_CHECK(line.find("\"record_count\":1") != std::string::npos);

    // A tiny quota forces rotation after the first line fills the file.
    metrics::detail::HistoryWriter writer{path, 64};
    NX_CHECK(writer.open());
    NX_CHECK(writer.append(line + "\n"));
    NX_CHECK(writer.append(line + "\n"));
    writer.flush();
    writer.close();

    const std::string rotated = std::string(path) + ".1";
    NX_CHECK(::access(rotated.c_str(), F_OK) == 0); // rotation happened
    ::unlink(path);
    ::unlink(rotated.c_str());
}

void test_history_new_metric_fields() {
    metrics::MetricFrame frame = make_counter("LIDR", "gap_metric", 11);
    const std::array<nexigen::contracts::MetricLabels::Entry, 1> entries{{{"cpu", "0"}}};
    NX_CHECK(
        nexigen::contracts::MetricLabels::build(entries, frame.record.identity.labels).has_value());
    frame.record.kind = metrics::MetricKind::DescriptiveStatistics;
    frame.record.validity = metrics::MetricValidity::Gap;
    frame.record.gap_reason = metrics::MetricGapReason::Resync;
    frame.record.gap_start_ns = 100U;
    frame.record.gap_end_ns = 200U;
    frame.record.lost_count = 3U;
    frame.record.statistics.count = 2U;
    frame.record.statistics.min = 1.0;
    frame.record.statistics.max = 3.0;
    frame.record.statistics.mean = 2.0;
    frame.record.statistics.last_value = 3.0;
    const std::string line = metrics::detail::build_history_line(&frame, 1);
    const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
    NX_CHECK(!parsed.is_discarded() && parsed.is_object());
    NX_CHECK(parsed["records"].size() == 1U);
    const auto& record_json = parsed["records"][0];
    NX_CHECK(record_json["identity"]["labels"].size() == 1U);
    NX_CHECK(record_json["identity"]["labels"][0]["key"] == "cpu");
    NX_CHECK(record_json["identity"]["labels"][0]["value"] == "0");
    NX_CHECK(record_json["validity"] == "Gap");
    NX_CHECK(record_json["gap_reason"] == "Resync");
    NX_CHECK(record_json["gap_start_ns"] == 100U);
    NX_CHECK(record_json["gap_end_ns"] == 200U);
    NX_CHECK(record_json["lost_count"] == 3U);
    NX_CHECK(record_json["statistics"]["last_value"] == 3.0);

    metrics::MetricRecord decoded[1]{};
    metrics::MetricBatchSnapshot batch{};
    batch.records = decoded;
    batch.record_capacity = 1U;
    metrics::from_json(parsed, batch);
    NX_CHECK(batch.record_count == 1U);
    NX_CHECK(decoded[0].identity.labels.count == 1U);
    NX_CHECK(decoded[0].validity == metrics::MetricValidity::Gap);
    NX_CHECK(decoded[0].gap_reason == metrics::MetricGapReason::Resync);
    NX_CHECK(decoded[0].statistics.last_value == 3.0);

    // Hostile history JSON keeps the destination unchanged.
    metrics::MetricRecord kept[1]{};
    kept[0] = decoded[0];
    metrics::MetricBatchSnapshot hostile_batch{};
    hostile_batch.records = kept;
    hostile_batch.record_capacity = 1U;
    metrics::from_json(
        nlohmann::json{{"record_count", 999U},
                       {"records", nlohmann::json::array({nlohmann::json{
                                       {"kind", 5}, {"validity", 7}, {"gap_start_ns", "x"}}})}},
        hostile_batch);
    NX_CHECK(hostile_batch.record_count <= 1U);
    NX_CHECK(kept[0].validity == decoded[0].validity);
    NX_CHECK(kept[0].gap_start_ns == decoded[0].gap_start_ns);
}

void test_history_flush_shutdown() {
    char path[] = "/tmp/nexigen_metrics_history_flush_XXXXXX";
    const int fd = ::mkstemp(path);
    NX_CHECK(fd >= 0);
    if (fd < 0) {
        return;
    }
    ::close(fd);
    metrics::MetricFrame frame = make_counter("LIDR", "flush_metric", 3);
    const std::string line = metrics::detail::build_history_line(&frame, 1) + "\n";
    metrics::detail::HistoryWriter writer{path, 1U << 20};
    NX_CHECK(writer.open());
    NX_CHECK(writer.append(line));
    writer.flush();
    std::ifstream file(path);
    const std::string content((std::istreambuf_iterator<char>(file)),
                              std::istreambuf_iterator<char>());
    // @scenario metrics/metrics-daemon#Shutdown flushes history
    NX_CHECK(content.find("flush_metric") != std::string::npos);
    writer.close();
    ::unlink(path);
}

void test_daemon_components() {
    test_history_append_and_rotation();
    test_history_new_metric_fields();
    test_history_flush_shutdown();
}

} // namespace

void suite_daemon_components() {
    run_suite("daemon_components", test_daemon_components);
}
