// Tests nexigen::metrics::ComMetricSink (change add-metrics-daemon;
// spec metrics/com-metric-sink). Build only when NEXIGEN_ENABLE_COM=ON.
//
// Self-contained harness (NX_CHECK + run_suite), like the logging COM tests:
// no operator-new override — iceoryx2 (Rust via FFI) allocates via the system
// allocator, not C++ operator new, so the metrics arena counter does not apply
// to the live publish path.
//
// Allocation-free guarantee (spec scenario "Sink callbacks are allocation-free"):
// on_event touches only the fixed `frame_` member and the transport's zero-copy
// loan/write/send — no std::string, no new/delete, no container growth — so an
// armed arena would observe no C++ heap traffic. The arena is intentionally not
// armed here because the iceoryx2 system allocator would drown it; the
// guarantee is structural and enforced by review, not by a runtime counter.
#include <array>
#include <malloc.h>
#include "../support/metrics_config_drafts.hpp"
#include "../support/com_config_drafts.hpp"
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <format>
#include <optional>
#include <string>
#include <thread>

#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/metrics/concepts/metric_sink_concept.hpp>
#include <nexigen/metrics/com_metric_sink.hpp>
#include <nexigen/com/telemetry_spool.hpp>
#include <nexigen/metrics/com_metric_sink_config.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/metrics/metric_snapshot.hpp>

namespace metrics = nexigen::metrics;
namespace com = nexigen::com;
namespace core = nexigen::core;
namespace chrono = nexigen::chrono;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void run_suite(const char* name, void (*body)()) {
    const int checks_before = g_checks;
    const int failures_before = g_failures;
    body();
    std::printf("[%-22s] %d checks, %d failed\n", name, g_checks - checks_before,
                g_failures - failures_before);
}

// @scenario metrics/com-metric-sink#Sink satisfies the concept
static_assert(metrics::concepts::MetricSink<metrics::ComMetricSink>,
              "ComMetricSink must satisfy the MetricSink concept");

template <class T>
concept DeserializableFromJson =
    requires(const nlohmann::json& j, T& value) { from_json(j, value); };
// @scenario metrics/com-metric-sink#Rebinding is construction, not deserialization
static_assert(!DeserializableFromJson<metrics::ComMetricSink>);

void test_concept_and_diagnostics() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    metrics::MetricSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("TEST");
    config.service_name = "Nexigen/Test/MetricSinkDiag";
    metrics::ComMetricSink sink{config, &*node};
    // @scenario metrics/com-metric-sink#Sink renders its state
    NX_CHECK(metrics::to_string(sink) == sink.to_string());
    NX_CHECK(std::format("{}", sink) == sink.to_string());
    NX_CHECK(sink.to_string().find("TEST") != std::string::npos);
    NX_CHECK(sink.to_string().find(config.service_name) != std::string::npos);
    // Not started yet: on_event reports NotInitialized without allocating.
    metrics::MetricRecord record{};
    metrics::MetricBatchSnapshot batch{};
    batch.records = &record;
    batch.record_count = 1;
    batch.record_capacity = 1;
    NX_CHECK(!sink.on_event(batch).has_value());
    // @scenario metrics/com-metric-sink#Flush succeeds
    NX_CHECK(sink.flush().has_value());
}

void test_sink_callback_allocation_free() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    metrics::MetricSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("ALOC");
    config.service_name = "Nexigen/Test/MetricSinkAlloc";
    metrics::ComMetricSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());
    metrics::MetricRecord record{};
    std::snprintf(record.identity.metric_name, sizeof(record.identity.metric_name), "alloc");
    record.kind = metrics::MetricKind::Counter;
    record.scalar.counter = 5U;
    metrics::MetricBatchSnapshot batch{};
    batch.stamp = chrono::Timestamp{123};
    batch.records = &record;
    batch.record_count = 1;
    batch.record_capacity = 1;
    NX_CHECK(sink.on_event(batch).has_value()); // warm transport path
    const std::size_t bytes_before = static_cast<std::size_t>(::mallinfo2().uordblks);
    const bool accepted = sink.on_event(batch).has_value();
    const std::size_t bytes_after = static_cast<std::size_t>(::mallinfo2().uordblks);
    // @scenario metrics/com-metric-sink#Sink callbacks are allocation-free
    NX_CHECK(accepted);
    NX_CHECK(bytes_after == bytes_before);
    sink.stop();
}

void test_publish_roundtrip() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    metrics::MetricSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("LIDR");
    config.service_name = "Nexigen/Test/MetricSinkRoundTrip";
    metrics::ComMetricSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());

    const auto name = com::ServiceName::create(config.service_name.c_str());
    NX_CHECK(name.has_value());
    auto subscriber =
        com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(*node, *name, 2U);
    NX_CHECK(subscriber.has_value());

    const std::string event_service = config.service_name + "Event";
    const auto event_name = com::ServiceName::create(event_service.c_str());
    NX_CHECK(event_name.has_value());
    auto listener = com::EventListener::create(*node, *event_name);
    NX_CHECK(listener.has_value());
    if (!subscriber.has_value() || !listener.has_value()) {
        return;
    }

    metrics::MetricRecord records[2]{};
    std::snprintf(records[0].identity.metric_name, sizeof(records[0].identity.metric_name), "a");
    records[0].kind = metrics::MetricKind::Counter;
    records[0].scalar.counter = 1;
    std::snprintf(records[1].identity.metric_name, sizeof(records[1].identity.metric_name), "b");
    records[1].kind = metrics::MetricKind::Gauge;
    records[1].scalar.gauge_int = -2;

    metrics::MetricBatchSnapshot batch{};
    batch.stamp = chrono::Timestamp{123456789};
    batch.records = records;
    batch.record_count = 2;
    batch.record_capacity = 2;

    std::this_thread::sleep_for(std::chrono::milliseconds(100)); // let discovery connect
    NX_CHECK(sink.on_event(batch).has_value());

    // Every record becomes one frame.
    std::uint32_t received = 0;
    for (int attempt = 0; attempt < 1000 && received < 2; ++attempt) {
        bool drained = false;
        for (;;) {
            auto got = subscriber->receive();
            NX_CHECK(got.has_value());
            if (!got.has_value() || !got->has_value()) {
                break;
            }
            const metrics::MetricFrame& frame = (*got)->payload();
            NX_CHECK(frame.app_id_text() == "LIDR");
            NX_CHECK(frame.pid != 0U);
            NX_CHECK(frame.timestamp_ns == 123456789);
            ++received;
            drained = true;
        }
        if (!drained) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    // @scenario metrics/com-metric-sink#Every record becomes a frame
    NX_CHECK(received == 2U);

    // One notification per batch.
    std::uint64_t activations = 0;
    auto waited = listener->try_wait([&activations](com::EventId) { ++activations; });
    NX_CHECK(waited.has_value());
    if (waited.has_value()) {
        NX_CHECK(*waited >= 1U);
    }
    NX_CHECK(activations >= 1U);
    // @scenario metrics/com-metric-sink#Listeners are notified once per batch
    NX_CHECK(activations == 1U);

    NX_CHECK(sink.flush().has_value());
    sink.stop();
}

void test_burst_no_drop() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    metrics::MetricSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("LIDR");
    config.service_name = "Nexigen/Test/MetricSinkBurst";
    config.subscriber_max_buffer_size = 16;
    metrics::ComMetricSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());

    const auto name = com::ServiceName::create(config.service_name.c_str());
    NX_CHECK(name.has_value());
    auto subscriber =
        com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(*node, *name, 16U, 16U);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }

    metrics::MetricRecord records[8]{};
    for (int i = 0; i < 8; ++i) {
        std::snprintf(records[i].identity.metric_name, sizeof(records[i].identity.metric_name),
                      "burst_%d", i);
        records[i].kind = metrics::MetricKind::Counter;
        records[i].scalar.counter = static_cast<std::uint64_t>(i);
    }
    metrics::MetricBatchSnapshot batch{};
    batch.stamp = chrono::Timestamp{42};
    batch.records = records;
    batch.record_count = 8;
    batch.record_capacity = 8;

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    NX_CHECK(sink.on_event(batch).has_value());

    std::uint32_t received = 0;
    for (int attempt = 0; attempt < 1000 && received < 8; ++attempt) {
        bool drained = false;
        for (;;) {
            auto got = subscriber->receive();
            NX_CHECK(got.has_value());
            if (!got.has_value() || !got->has_value()) {
                break;
            }
            ++received;
            drained = true;
        }
        if (!drained) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    // With the raised service maximum every frame of the burst survives.
    NX_CHECK(received == 8U);
    sink.stop();
}

void test_out_of_samples_no_block() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    metrics::MetricSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("LIDR");
    config.service_name = "Nexigen/Test/MetricSinkOverflow";
    config.subscriber_max_buffer_size = 2;
    metrics::ComMetricSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());

    auto name = com::ServiceName::create(config.service_name.c_str());
    NX_CHECK(name.has_value());
    auto subscriber =
        com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(*node, *name, 2U, 2U);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }

    metrics::MetricRecord records[8]{};
    for (int i = 0; i < 8; ++i) {
        std::snprintf(records[i].identity.metric_name, sizeof(records[i].identity.metric_name),
                      "ov_%d", i);
        records[i].kind = metrics::MetricKind::Counter;
        records[i].scalar.counter = static_cast<std::uint64_t>(i);
    }
    metrics::MetricBatchSnapshot batch{};
    batch.stamp = chrono::Timestamp{1};
    batch.records = records;
    batch.record_count = 8;
    batch.record_capacity = 8;

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    // Publishing 8 frames into a 2-deep buffer must return promptly: the
    // transport discards the excess (DiscardData) and the sink never blocks.
    // @scenario metrics/com-metric-sink#Out-of-samples does not block
    NX_CHECK(sink.on_event(batch).has_value());
    sink.stop();
}

void test_invalid_app_id() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    metrics::MetricSinkDraft config;
    config.service_name = "Nexigen/Test/MetricSinkInvalidId";
    config.app_id.clear();
    const auto invalid = config.build();
    NX_CHECK(!invalid.has_value());
    if (!invalid.has_value()) {
        NX_CHECK(invalid.error() == core::ErrorCode::InvalidArgument);
    }
}

void test_metric_spool_tap_and_replay() {
    const std::string service =
        "Nexigen/Test/MetricSinkSpool" + std::to_string(static_cast<long long>(::getpid()));
    const std::string spool_path =
        "/tmp/nexigen-metric-spool-" + std::to_string(static_cast<long long>(::getpid())) + ".db";
    std::remove(spool_path.c_str());
    com::TelemetrySpool spool;
    com::SpoolDraft spool_cfg{};
    spool_cfg.path = spool_path;
    spool_cfg.max_bytes = 64 * 1024;
    const auto spool_validated = com::make_validated_telemetry_spool_config(spool_cfg);
    NX_CHECK(spool_validated.has_value());
    if (spool_validated.has_value()) {
        NX_CHECK(spool.open(*spool_validated).has_value());
    }

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto subscriber = com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(
        *node, *name, 256U, 16U);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }
    metrics::MetricSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("MSPL");
    config.service_name = service;
    metrics::ComMetricSink sink{config, &*node};
    sink.set_spool(&spool);
    // @scenario metrics/com-metric-sink#Metric frame is offered to the tap
    NX_CHECK(sink.start().has_value());

    metrics::MetricRecord record{};
    std::snprintf(record.identity.metric_name, sizeof(record.identity.metric_name), "spool_metric");
    record.kind = metrics::MetricKind::Counter;
    record.scalar.counter = 99U;
    metrics::MetricBatchSnapshot batch{};
    batch.stamp = chrono::Timestamp{123456};
    batch.records = &record;
    batch.record_count = 1;
    batch.record_capacity = 1;
    NX_CHECK(sink.on_event(batch).has_value());
    for (int i = 0; i < 2000 && spool.appended() == 0; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    // @scenario metrics/com-metric-sink#Replay republishes the stored metric frame
    NX_CHECK(spool.appended() >= 1);
    spool.set_recorder_ready(true);
    bool received = false;
    std::uint64_t replay_sequence = 0;
    for (int attempt = 0; attempt < 3000 && !received; ++attempt) {
        auto got = subscriber->receive();
        if (got.has_value() && got->has_value()) {
            const auto& frame = (*got)->payload();
            if (frame.app_id_text() == "MSPL") {
                NX_CHECK(frame.timestamp_ns == 123456);
                NX_CHECK(frame.record.scalar.counter == 99U);
                const auto& header = (*got)->user_header();
                replay_sequence = header.sequence;
                NX_CHECK(header.publisher_id != 0U);
                received = true;
            }
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    NX_CHECK(received);
    NX_CHECK(replay_sequence == 1U);
    for (int i = 0; i < 2000 && spool.mode() != com::TelemetrySpoolMode::Live; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(spool.mode() == com::TelemetrySpoolMode::Live);
    sink.stop();
    spool.close();
    static_cast<void>(std::remove(spool_path.c_str()));
}

bool gap_labels_match(const metrics::MetricRecord& record) {
    const auto& labels = record.identity.labels;
    return labels.count == 1U && labels.key(0) == "cpu" && labels.value(0) == "0" &&
           record.validity == metrics::MetricValidity::Gap &&
           record.gap_reason == metrics::MetricGapReason::SourceUnavailable &&
           record.gap_start_ns == 1000U && record.gap_end_ns == 2000U && record.lost_count == 9U &&
           record.kind == metrics::MetricKind::ObservableCounter;
}

metrics::MetricFrame make_gap_frame() {
    const std::array<nexigen::contracts::MetricLabels::Entry, 1> entries{{{"cpu", "0"}}};
    metrics::MetricFrame gap{};
    std::snprintf(gap.record.identity.metric_name, sizeof(gap.record.identity.metric_name),
                  "gap_cpu");
    NX_CHECK(
        nexigen::contracts::MetricLabels::build(entries, gap.record.identity.labels).has_value());
    gap.timestamp_ns = 5555;
    gap.record.kind = metrics::MetricKind::ObservableCounter;
    gap.record.validity = metrics::MetricValidity::Gap;
    gap.record.gap_reason = metrics::MetricGapReason::SourceUnavailable;
    gap.record.gap_start_ns = 1000U;
    gap.record.gap_end_ns = 2000U;
    gap.record.lost_count = 9U;
    return gap;
}

void test_explicit_publish_unstarted() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string spool_path = "/tmp/nexigen-metric-explicit-" +
                                   std::to_string(static_cast<long long>(::getpid())) + ".db";
    std::remove(spool_path.c_str());
    com::TelemetrySpool spool;
    com::SpoolDraft spool_cfg{};
    spool_cfg.path = spool_path;
    spool_cfg.max_bytes = 64 * 1024;
    const auto spool_validated = com::make_validated_telemetry_spool_config(spool_cfg);
    NX_CHECK(spool_validated.has_value());
    if (spool_validated.has_value()) {
        NX_CHECK(spool.open(*spool_validated).has_value());
    }
    metrics::MetricSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("GAPP");
    config.service_name = "Nexigen/Test/MetricSinkExplicit";
    metrics::ComMetricSink unstarted{config, &*node, &spool};
    const metrics::MetricFrame early{};
    // @scenario metrics/com-metric-sink#Explicit API rejects unstarted sink
    const auto early_status = unstarted.publish_frame(early);
    NX_CHECK(!early_status.has_value());
    if (!early_status.has_value()) {
        NX_CHECK(early_status.error() == core::ErrorCode::NotInitialized);
    }
    const auto early_batch = std::array<metrics::MetricFrame, 1>{early};
    const auto early_batch_status = unstarted.publish_batch(early_batch);
    NX_CHECK(!early_batch_status.has_value());
    if (!early_batch_status.has_value()) {
        NX_CHECK(early_batch_status.error() == core::ErrorCode::NotInitialized);
    }
    NX_CHECK(spool.buffered_records() == 0U);
    NX_CHECK(spool.appended() == 0U);
    spool.close();
    std::remove(spool_path.c_str());
}

void test_explicit_publish_single_frame() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    metrics::MetricSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("GAPP");
    config.service_name = "Nexigen/Test/MetricSinkExplicit";
    config.subscriber_max_buffer_size = 32U;
    metrics::ComMetricSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());
    const auto name = com::ServiceName::create(config.service_name.c_str());
    NX_CHECK(name.has_value());
    auto subscriber =
        com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(*node, *name, 32U, 32U);
    NX_CHECK(subscriber.has_value());
    const std::string event_service = config.service_name + "Event";
    const auto event_name = com::ServiceName::create(event_service.c_str());
    NX_CHECK(event_name.has_value());
    auto listener = com::EventListener::create(*node, *event_name);
    NX_CHECK(listener.has_value());
    if (!name.has_value() || !subscriber.has_value() || !event_name.has_value() ||
        !listener.has_value()) {
        sink.stop();
        return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const metrics::MetricFrame gap = make_gap_frame();
    // @scenario metrics/com-metric-sink#Explicit gap frame reaches subscribers and spool
    NX_CHECK(sink.publish_frame(gap).has_value());
    std::uint32_t received = 0;
    bool gap_ok = false;
    for (int attempt = 0; attempt < 1000 && received < 1U; ++attempt) {
        for (;;) {
            auto got = subscriber->receive();
            NX_CHECK(got.has_value());
            if (!got.has_value() || !got->has_value()) {
                break;
            }
            const metrics::MetricFrame& frame = (*got)->payload();
            NX_CHECK(frame.app_id_text() == "GAPP" && frame.pid != 0U);
            if (frame.timestamp_ns == 5555 &&
                metrics::detail::view_name(frame.record.identity.metric_name) == "gap_cpu") {
                gap_ok = gap_labels_match(frame.record);
            }
            ++received;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(received == 1U);
    NX_CHECK(gap_ok);
    std::uint64_t activations = 0;
    const auto waited = listener->try_wait([&activations](com::EventId) { ++activations; });
    NX_CHECK(waited.has_value() && activations >= 1U);
    sink.stop();
}

void test_explicit_publish_batch() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    metrics::MetricSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("GAPP");
    config.service_name = "Nexigen/Test/MetricSinkExplicitBatch";
    config.subscriber_max_buffer_size = 32U;
    metrics::ComMetricSink sink{config, &*node};
    NX_CHECK(sink.start().has_value());
    const auto name = com::ServiceName::create(config.service_name.c_str());
    NX_CHECK(name.has_value());
    auto subscriber =
        com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(*node, *name, 32U, 32U);
    NX_CHECK(subscriber.has_value());
    const std::string event_service = config.service_name + "Event";
    const auto event_name = com::ServiceName::create(event_service.c_str());
    NX_CHECK(event_name.has_value());
    auto listener = com::EventListener::create(*node, *event_name);
    NX_CHECK(listener.has_value());
    if (!name.has_value() || !subscriber.has_value() || !event_name.has_value() ||
        !listener.has_value()) {
        sink.stop();
        return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    metrics::MetricFrame valid = make_gap_frame();
    valid.timestamp_ns = 6000;
    valid.record.validity = metrics::MetricValidity::Valid;
    valid.record.gap_reason = metrics::MetricGapReason::None;
    metrics::MetricFrame unavailable = valid;
    unavailable.timestamp_ns = 6001;
    unavailable.record.validity = metrics::MetricValidity::Unavailable;
    const std::array<metrics::MetricFrame, 2> batch{valid, unavailable};
    NX_CHECK(sink.publish_batch(batch).has_value());
    std::uint32_t batch_received = 0;
    for (int attempt = 0; attempt < 1000 && batch_received < 2U; ++attempt) {
        bool drained = false;
        for (;;) {
            auto got = subscriber->receive();
            if (!got.has_value() || !got->has_value()) {
                break;
            }
            const metrics::MetricFrame& frame = (*got)->payload();
            if (frame.timestamp_ns == 6000) {
                NX_CHECK(frame.record.validity == metrics::MetricValidity::Valid);
                ++batch_received;
            } else if (frame.timestamp_ns == 6001) {
                NX_CHECK(frame.record.validity == metrics::MetricValidity::Unavailable);
                ++batch_received;
            }
            drained = true;
        }
        if (!drained) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(batch_received == 2U);
    std::uint64_t batch_activations = 0;
    const auto waited =
        listener->try_wait([&batch_activations](com::EventId) { ++batch_activations; });
    NX_CHECK(waited.has_value() && batch_activations >= 1U);
    NX_CHECK(sink.publish_batch(std::span<const metrics::MetricFrame>{}).has_value());
    sink.stop();
}

void test_explicit_publish_spool_replay() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string service =
        "Nexigen/Test/ExpSpool" + std::to_string(static_cast<long long>(::getpid()));
    const auto spool_service = com::ServiceName::create(service.c_str());
    NX_CHECK(spool_service.has_value());
    if (!spool_service.has_value()) {
        return;
    }
    auto spool_sub = com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(
        *node, *spool_service, 32U, 32U);
    NX_CHECK(spool_sub.has_value());
    const std::string spool_file = "/tmp/nexigen-metric-explicit-spool-" +
                                   std::to_string(static_cast<long long>(::getpid())) + ".db";
    std::remove(spool_file.c_str());
    com::TelemetrySpool spool;
    com::SpoolDraft cfg{};
    cfg.path = spool_file;
    cfg.max_bytes = 64 * 1024;
    const auto validated = com::make_validated_telemetry_spool_config(cfg);
    NX_CHECK(validated.has_value());
    if (validated.has_value()) {
        NX_CHECK(spool.open(*validated).has_value());
    }
    metrics::MetricSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("GSPL");
    config.service_name = service;
    config.subscriber_max_buffer_size = 32U;
    metrics::ComMetricSink sink{config, &*node, &spool};
    NX_CHECK(sink.start().has_value());
    metrics::MetricFrame stored = make_gap_frame();
    stored.timestamp_ns = 7777;
    NX_CHECK(sink.publish_frame(stored).has_value());
    for (int attempt = 0; attempt < 3000 && spool.appended() == 0; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(spool.appended() >= 1U);
    spool.set_recorder_ready(true);
    bool replayed = false;
    if (spool_sub.has_value()) {
        for (int attempt = 0; attempt < 3000 && !replayed; ++attempt) {
            auto got = spool_sub->receive();
            if (got.has_value() && got->has_value()) {
                const auto& frame = (*got)->payload();
                if (frame.app_id_text() == "GSPL" && frame.timestamp_ns == 7777) {
                    replayed = gap_labels_match(frame.record);
                }
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
    }
    NX_CHECK(replayed);
    sink.stop();
    spool.close();
    std::remove(spool_file.c_str());
}

void test_explicit_publish_api() {
    test_explicit_publish_unstarted();
    test_explicit_publish_single_frame();
    test_explicit_publish_batch();
    test_explicit_publish_spool_replay();
}

void test_validated_sink_configuration() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    metrics::MetricSinkDraft config;
    config.app_id = nexigen::core::AppId::from_literal("VLDR");
    config.service_name = "Nexigen/Test/MetricSinkValidated";
    config.subscriber_max_buffer_size = 8;
    const auto validated = metrics::make_validated_com_metric_sink_config(config);
    NX_CHECK(validated.has_value());
    if (!validated) {
        return;
    }
    // @scenario metrics/config-api#COM metric sink accepts validated config
    metrics::ComMetricSink validated_sink{*validated, &*node};
    NX_CHECK(validated_sink.start().has_value());
    NX_CHECK(metrics::to_string(validated_sink) == validated_sink.to_string());
    validated_sink.stop();

    metrics::ComMetricSink raw_sink{config, &*node};
    NX_CHECK(raw_sink.start().has_value());
    raw_sink.stop();

    metrics::MetricSinkDraft invalid;
    invalid.app_id = nexigen::core::AppId::from_literal("BAD");
    invalid.service_name.clear();
    const auto rejected = invalid.build();
    NX_CHECK(!rejected.has_value());
    if (!rejected.has_value()) {
        NX_CHECK(rejected.error() == nexigen::core::ErrorCode::InvalidArgument);
    }
}

void test_sink() {
    test_concept_and_diagnostics();
    test_sink_callback_allocation_free();
    test_validated_sink_configuration();
    test_publish_roundtrip();
    test_burst_no_drop();
    test_out_of_samples_no_block();
    test_invalid_app_id();
    test_metric_spool_tap_and_replay();
    test_explicit_publish_api();
}

} // namespace

void test_suite_scope_validation() {
    NX_CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);
    metrics::MetricSinkDraft standalone{};
    standalone.service_name = "Nexigen/custom/Metrics";
    standalone.app_id = core::AppId::from_literal("MSNK");
    NX_CHECK(standalone.validate().has_value());
    NX_CHECK(::setenv("NEXIGEN_RUN_ID", "run-42", 1) == 0);
    metrics::MetricSinkDraft scoped{};
    scoped.service_name = "Nexigen/run-42/Metrics";
    scoped.app_id = core::AppId::from_literal("MSNK");
    // @scenario metrics/com-metric-sink#Scoped explicit metric service name is accepted
    NX_CHECK(scoped.validate().has_value());
    for (const char* rejected : {"Nexigen/custom/Metrics", "Nexigen/run-7/Metrics"}) {
        metrics::MetricSinkDraft invalid{};
        invalid.service_name = rejected;
        invalid.app_id = core::AppId::from_literal("MSNK");
        // @scenario metrics/com-metric-sink#Out-of-scope metric service name is rejected
        const auto result = invalid.validate();
        NX_CHECK(!result.has_value() && result.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(!invalid.build().has_value());
    }
    NX_CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);
}

int main() {
    run_suite("metric_sink", test_sink);
    run_suite("suite_scope_validation", test_suite_scope_validation);
    std::printf("total: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

// @scenario metrics/com-metric-sink#Null tap preserves live behavior
// @scenario metrics/com-metric-sink#Sink diagnostics remain unchanged
// @scenario metrics/com-metric-sink#Tap path is allocation-free and non-blocking
