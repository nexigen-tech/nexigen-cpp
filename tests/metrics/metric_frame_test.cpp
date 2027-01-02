// nexigen::metrics — MetricFrame wire type (change add-metrics-daemon;
// spec metrics/com-metric-sink "MetricFrame wire type").

#include "metrics_test_support.hpp"

#include <cstddef>

#include <nexigen/metrics/metric_frame.hpp>

namespace {

void test_metric_frame_layout() {
    // @scenario metrics/com-metric-sink#Frame is a fixed-size POD
    // @scenario metrics/com-metric-sink#Old layout is not accepted
    static_assert(std::is_trivially_copyable_v<metrics::MetricFrame>);
    static_assert(sizeof(metrics::MetricFrame) == 5664U);
    static_assert(sizeof(metrics::MetricFrame) != 4488U);
    static_assert(offsetof(metrics::MetricFrame, record) == 32U);
    static_assert(sizeof(metrics::MetricFrame) ==
                  offsetof(metrics::MetricFrame, record) + sizeof(metrics::MetricRecord));
    static_assert(alignof(metrics::MetricFrame) <= 64U);
    // The frame is app_id + pid + timestamp_ns + one record, naturally aligned.
    NX_CHECK(sizeof(metrics::MetricFrame) ==
             offsetof(metrics::MetricFrame, record) + sizeof(metrics::MetricRecord));
    NX_CHECK(offsetof(metrics::MetricFrame, record) == 32U);
    NX_CHECK(alignof(metrics::MetricFrame) == alignof(metrics::MetricRecord));
}

void test_metric_frame_serialization() {
    // @scenario metrics/com-metric-sink#Frame serialization round-trip
    metrics::MetricFrame frame{};
    frame.app_id[0] = 'L';
    frame.app_id[1] = 'I';
    frame.app_id[2] = 'D';
    frame.app_id[3] = 'R';
    frame.pid = 42;
    frame.timestamp_ns = 123456789;
    std::snprintf(frame.record.identity.metric_name, sizeof(frame.record.identity.metric_name),
                  "latency_us");
    frame.record.kind = metrics::MetricKind::Counter;
    frame.record.scalar.counter = 7;
    const std::array<nexigen::contracts::MetricLabels::Entry, 1> entries{{{"cpu", "0"}}};
    NX_CHECK(
        nexigen::contracts::MetricLabels::build(entries, frame.record.identity.labels).has_value());
    frame.record.validity = metrics::MetricValidity::Gap;
    frame.record.gap_reason = metrics::MetricGapReason::Resync;
    frame.record.gap_start_ns = 100U;
    frame.record.gap_end_ns = 200U;
    frame.record.lost_count = 3U;

    NX_CHECK(frame.app_id_text() == "LIDR");

    metrics::MetricFrame full{};
    std::memcpy(full.app_id, "CN_LOOP_1_FULL16", 16U);
    NX_CHECK(full.app_id_text().size() == 16U);
    const nlohmann::json full_json = full;
    metrics::MetricFrame full_back{};
    metrics::from_json(full_json, full_back);
    NX_CHECK(full_back.app_id_text() == "CN_LOOP_1_FULL16");

    const nlohmann::json j = frame;
    NX_CHECK(j.is_object());
    NX_CHECK(j.at("app_id").get<std::string>() == "LIDR");
    NX_CHECK(j.at("pid").get<std::uint32_t>() == 42U);

    metrics::MetricFrame parsed{};
    metrics::from_json(j, parsed);
    // @scenario quality/code-structure#Consumers still link and round-trip
    NX_CHECK(parsed.app_id_text() == "LIDR");
    NX_CHECK(parsed.pid == 42U);
    NX_CHECK(parsed.timestamp_ns == 123456789);
    NX_CHECK(parsed.record.kind == metrics::MetricKind::Counter);
    NX_CHECK(parsed.record.scalar.counter == 7U);
    NX_CHECK(metrics::detail::view_name(parsed.record.identity.metric_name) == "latency_us");
    NX_CHECK(parsed.record.identity.labels.count == 1U);
    NX_CHECK(parsed.record.identity.labels.key(0) == "cpu");
    NX_CHECK(parsed.record.identity.labels.value(0) == "0");
    NX_CHECK(parsed.record.validity == metrics::MetricValidity::Gap);
    NX_CHECK(parsed.record.gap_reason == metrics::MetricGapReason::Resync);
    NX_CHECK(parsed.record.gap_start_ns == 100U);
    NX_CHECK(parsed.record.gap_end_ns == 200U);
    NX_CHECK(parsed.record.lost_count == 3U);

    // @scenario metrics/com-metric-sink#Sixteen-byte identifier travels whole
    metrics::MetricFrame named{};
    std::memcpy(named.app_id, "CN_LOOP_1", 9U);
    NX_CHECK(named.app_id_text() == "CN_LOOP_1");
    const nlohmann::json named_json = named;
    NX_CHECK(named_json["app_id"] == "CN_LOOP_1");
    metrics::MetricFrame named_back{};
    metrics::from_json(named_json, named_back);
    NX_CHECK(named_back.app_id_text() == "CN_LOOP_1");
}

void test_metric_frame_diagnostics() {
    // @scenario metrics/com-metric-sink#Frame diagnostics contract
    metrics::MetricFrame frame{};
    frame.app_id[0] = 'N';
    frame.app_id[1] = 'X';
    frame.pid = 7;
    std::snprintf(frame.record.identity.metric_name, sizeof(frame.record.identity.metric_name),
                  "m");
    NX_CHECK(!frame.to_string().empty());
    NX_CHECK(metrics::to_string(frame) == frame.to_string());
    NX_CHECK(std::format("{}", frame) == frame.to_string());
}

void test_metric_frame() {
    test_metric_frame_layout();
    test_metric_frame_serialization();
    test_metric_frame_diagnostics();
}

} // namespace

void suite_metric_frame() {
    run_suite("metric_frame", test_metric_frame);
}
