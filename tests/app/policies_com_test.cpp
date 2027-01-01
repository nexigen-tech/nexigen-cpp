// nexigen::app policy tests for the COM-gated ComPolicy.

#include "app_test_support.hpp"
#include "../support/metrics_config_drafts.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string_view>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/app/detail/com_policy_impl.hpp>
#include <nexigen/app/detail/policies_impl.hpp>
#include <nexigen/app/policies/com_policy.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/logging/log_frame.hpp>
#include <nexigen/logging/log_service_options.hpp>
#include <nexigen/metrics/metric_batch_snapshot.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/metrics/metric_record.hpp>
#include <nexigen/tracing/span_frame.hpp>
#include <nexigen/tracing/span_record.hpp>

namespace {

namespace com = nexigen::com;

using Policy = app::policies::ComPolicy<'P', 'A', 'L', 'T'>;

struct FailingNodeProvider {
    [[nodiscard]] static com::Node* get() noexcept { return nullptr; }
};
using FailingPolicy = app::policies::ComPolicy<'F', 'A', 'I', 'L', FailingNodeProvider>;

const app::TelemetryIdentity& policy_identity() {
    static const app::TelemetryIdentity identity{
        "policy-com", nexigen::core::AppId::from_literal("CN_LOOP_1_FULL16")};
    return identity;
}

static_assert(app::TelemetryCorePolicy<Policy>);
static_assert(app::TelemetryCorePolicy<FailingPolicy>);

void test_effective_id() {
    const app::TelemetryIdentity fallback{"name", nexigen::core::AppId{}};
    // @scenario app/policies#Template tag is the standalone fallback
    NX_CHECK(Policy::effective_id(fallback).text() == "PALT");

    const app::TelemetryIdentity runtime{"name", nexigen::core::AppId::from_literal("CN_LOOP_1")};
    NX_CHECK(Policy::effective_id(runtime).text() == "CN_LOOP_1");

    const app::TelemetryIdentity full{"name",
                                      nexigen::core::AppId::from_literal("ABCDEFGHIJKLMNOP")};
    // @scenario app/policies#Full-width identifiers travel unchanged
    NX_CHECK(Policy::effective_id(full).size() == 16);
}

void test_iceoryx2_diagnostics() {
    Policy policy;
    const std::string text = policy.to_string();
    // @scenario app/policies#COM policy diagnostics include the tag
    NX_CHECK(text == "ComPolicy(app_id=PALT)");
    NX_CHECK(std::format("{}", policy) == text);
    nlohmann::json json = policy;
    NX_CHECK(json.at("type") == "ComPolicy");
    NX_CHECK(json.at("app_id") == "PALT");
    Policy restored;
    from_json(json, restored);
    NX_CHECK(restored.to_string() == text);

    FailingPolicy failing;
    NX_CHECK(failing.to_string() == "ComPolicy(app_id=FAIL)");
    NX_CHECK(std::format("{}", failing) == failing.to_string());
    nlohmann::json failing_json = failing;
    NX_CHECK(failing_json.at("app_id") == "FAIL");
    from_json(failing_json, failing);
}

void test_iceoryx2_log_frame() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto service = com::ServiceName::create("Nexigen/Log/nexigen");
    NX_CHECK(service.has_value());
    if (!service.has_value()) {
        return;
    }
    auto subscriber = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        *node, *service, logging::log_service_options());
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }

    logging::Settings settings{};
    settings =
        settings.with_options(settings.options().with_initial_log_level(core::LogLevel::Info));
    std::optional<Policy::Logger> logger;
    NX_CHECK(Policy::emplace_logger(logger, settings, policy_identity()).has_value());
    NX_CHECK(logger.has_value());
    if (!logger.has_value()) {
        return;
    }
    for (int i = 0; i < 500 && !logger->writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    NX_CHECK(logger->writer_started());
    NX_CHECK(logger->writer_start_code() == core::ErrorCode::Ok);

    logger->info("com policy {}", 42);
    NX_CHECK(logger->flush().has_value());

    std::optional<com::Sample<logging::LogFrame, com::TransportHeader>> received_frame;
    for (int i = 0; i < 1000 && !received_frame.has_value(); ++i) {
        auto received = subscriber->receive();
        NX_CHECK(received.has_value());
        if (received.has_value() && received->has_value()) {
            received_frame = std::move(*received);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds{5});
        }
    }
    NX_CHECK(received_frame.has_value());
    if (received_frame.has_value()) {
        // @scenario app/policies#Missing sink section uses defaults
        // @scenario app/policies#Logs become LogFrames
        NX_CHECK(received_frame->payload().app_id_text() == "CN_LOOP_1_FULL16");
        NX_CHECK(received_frame->payload().payload_text() == "com policy 42");
        NX_CHECK(received_frame->payload().log_level == core::LogLevel::Info);
    }
}

void test_iceoryx2_node_failure() {
    std::optional<FailingPolicy::MetricsSink> metric_sink;
    // @scenario app/policies#Shared node failure is a status
    const core::Status metric_status =
        FailingPolicy::emplace_metrics_sink(metric_sink, metrics::Settings{}, policy_identity());
    NX_CHECK(!metric_status.has_value());
    NX_CHECK(metric_status.error() == core::ErrorCode::SystemError);
    NX_CHECK(!metric_sink.has_value());

    std::optional<FailingPolicy::TraceSink> trace_sink;
    const core::Status trace_status =
        FailingPolicy::emplace_trace_sink(trace_sink, tracing::Settings{}, policy_identity());
    NX_CHECK(!trace_status.has_value());
    NX_CHECK(trace_status.error() == core::ErrorCode::SystemError);
    NX_CHECK(!trace_sink.has_value());
}

void test_iceoryx2_metric_frame() {
    std::optional<Policy::MetricsSink> sink;
    NX_CHECK(
        Policy::emplace_metrics_sink(sink, metrics::Settings{}, policy_identity()).has_value());
    NX_CHECK(sink.has_value());
    if (!sink.has_value()) return;

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) return;
    const auto service = com::ServiceName::create("Nexigen/Metrics/nexigen");
    NX_CHECK(service.has_value());
    if (!service.has_value()) return;
    auto subscriber =
        com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(*node, *service);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) return;

    metrics::MetricRecord record{};
    record.kind = metrics::MetricKind::Counter;
    record.scalar.counter = 42;
    metrics::MetricBatchSnapshot batch{};
    batch.records = &record;
    batch.record_count = 1;
    batch.record_capacity = 1;
    NX_CHECK(sink->on_event(batch).has_value());

    std::optional<com::Sample<metrics::MetricFrame, com::TransportHeader>> received_frame;
    for (int i = 0; i < 1000 && !received_frame.has_value(); ++i) {
        auto received = subscriber->receive();
        NX_CHECK(received.has_value());
        if (received.has_value() && received->has_value()) {
            received_frame = std::move(*received);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds{5});
        }
    }
    NX_CHECK(received_frame.has_value());
    if (received_frame.has_value()) {
        // @scenario app/policies#Metrics and spans become MetricFrame and SpanFrame
        NX_CHECK(received_frame->payload().app_id_text() == "CN_LOOP_1_FULL16");
        NX_CHECK(received_frame->payload().record.kind == metrics::MetricKind::Counter);
        NX_CHECK(received_frame->payload().record.scalar.counter == 42U);
    }
}

void test_iceoryx2_trace_frame() {
    std::optional<Policy::TraceSink> sink;
    NX_CHECK(Policy::emplace_trace_sink(sink, tracing::Settings{}, policy_identity()).has_value());
    NX_CHECK(sink.has_value());
    if (!sink.has_value()) return;
    NX_CHECK(sink->start().has_value());

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) return;
    const auto service = com::ServiceName::create("Nexigen/Tracing/nexigen");
    NX_CHECK(service.has_value());
    if (!service.has_value()) return;
    auto subscriber =
        com::Subscriber<tracing::SpanFrame, com::TransportHeader>::create(*node, *service);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) return;

    tracing::SpanRecord record{};
    record.kind = tracing::SpanKind::Internal;
    record.status = tracing::SpanStatus::Unset;
    record.start = *chrono::Timestamp::now();
    record.end = record.start;
    record.file_name = "policies_com_test.cpp";
    record.function_name = "test_iceoryx2_trace_frame";
    record.line = 1;
    std::snprintf(record.name, sizeof(record.name), "policy span");
    NX_CHECK(sink->on_event(record).has_value());

    std::optional<com::Sample<tracing::SpanFrame, com::TransportHeader>> received_frame;
    for (int i = 0; i < 1000 && !received_frame.has_value(); ++i) {
        auto received = subscriber->receive();
        NX_CHECK(received.has_value());
        if (received.has_value() && received->has_value()) {
            received_frame = std::move(*received);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds{5});
        }
    }
    NX_CHECK(received_frame.has_value());
    if (received_frame.has_value()) {
        NX_CHECK(received_frame->payload().app_id_text() == "CN_LOOP_1_FULL16");
        NX_CHECK(received_frame->payload().name_view() == "policy span");
    }
}

void test_iceoryx2_policy_rejects_excess_capacity() {
    logging::Settings settings{};
    settings = settings.with_ring_capacity_set(true);
    settings = settings.with_options(settings.options().with_spsc_ring_buffer_capacity(1U << 20U));
    std::optional<Policy::Logger> logger;
    const core::Status status = Policy::emplace_logger(logger, settings, policy_identity());
    // @scenario app/policies#COM policy rejects excess capacities
    NX_CHECK(!status.has_value());
    if (!status.has_value()) {
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(!logger.has_value()); // rejected before construction, node or worker

    logging::Settings message_settings{};
    message_settings = message_settings.with_message_capacity_set(true);
    message_settings =
        message_settings.with_options(message_settings.options().with_message_capacity(
            static_cast<std::uint32_t>(Policy::Logger::message_capacity() + 1U)));
    std::optional<Policy::Logger> message_logger;
    const core::Status message_status =
        Policy::emplace_logger(message_logger, message_settings, policy_identity());
    NX_CHECK(!message_status.has_value());
    if (!message_status.has_value()) {
        NX_CHECK(message_status.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(!message_logger.has_value());
}

[[nodiscard]] std::optional<std::uint64_t> query_buffer_depth(const std::string& service,
                                                              com::Node& node) {
    std::uint64_t max_subscribers = 0;
    std::uint64_t max_publishers = 0;
    std::uint64_t max_nodes = 0;
    std::uint64_t buffer_depth = 0;
    std::uint64_t history = 0;
    bool safe_overflow = false;
    if (!com::query_pub_sub_service_shape(node, service.c_str(), &max_subscribers, &max_publishers,
                                          &max_nodes, &buffer_depth, &history, &safe_overflow)) {
        return std::nullopt;
    }
    return buffer_depth;
}

[[nodiscard]] std::optional<tracing::SpanFrame>
await_span(com::Subscriber<tracing::SpanFrame, com::TransportHeader>& subscriber) {
    std::optional<tracing::SpanFrame> received;
    for (int i = 0; i < 1000 && !received.has_value(); ++i) {
        auto got = subscriber.receive();
        if (got.has_value() && got->has_value()) {
            received = (*got)->payload();
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    return received;
}

void configured_logger_sink_settings() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string service_name =
        "Nexigen/Test/PolicyLogSink/" + std::to_string(static_cast<long>(::getpid()));
    const auto service = com::ServiceName::create(service_name.c_str());
    NX_CHECK(service.has_value());
    auto subscriber = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        *node, *service, logging::log_service_options());
    logging::Settings settings{};
    settings =
        settings.with_options(settings.options().with_initial_log_level(core::LogLevel::Info));
    {
        auto iceoryx2 = settings.sinks().com();
        iceoryx2.service_name = service_name;
        iceoryx2.throttle = nexigen::test_support::throttle_config(true, 1U, 1'000'000'000ULL);
        settings = settings.with_sinks(settings.sinks().with_com(std::move(iceoryx2)));
    }
    std::optional<Policy::Logger> logger;
    NX_CHECK(Policy::emplace_logger(logger, settings, policy_identity()).has_value());
    NX_CHECK(subscriber.has_value() && logger.has_value());
    if (!subscriber.has_value() || !logger.has_value()) {
        return;
    }
    for (int i = 0; i < 500 && !logger->writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(logger->writer_started());
    logger->info("configured logger {}", 1);
    logger->info("configured logger {}", 2);
    // @scenario app/policies#COM logger receives sink settings
    NX_CHECK(logger->dropped().rate_limited == 1U);
    NX_CHECK(logger->flush().has_value());
    std::optional<logging::LogFrame> frame;
    for (int i = 0; i < 1000 && !frame.has_value(); ++i) {
        auto got = subscriber->receive();
        if (got.has_value() && got->has_value()) {
            frame = (*got)->payload();
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(frame.has_value());
    if (frame.has_value()) {
        NX_CHECK(frame->app_id_text() == "CN_LOOP_1_FULL16");
        NX_CHECK(frame->payload_text() == "configured logger 1");
    }
}

void configured_metric_sink_settings() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string service_name =
        "Nexigen/Test/PolicyMetricSink/" + std::to_string(static_cast<long>(::getpid()));
    metrics::Settings settings{};
    {
        auto iceoryx2 = settings.sinks().com();
        iceoryx2.service_name = service_name;
        iceoryx2.subscriber_max_buffer_size = 64U;
        settings = settings.with_sinks(settings.sinks().with_com(std::move(iceoryx2)));
    }
    std::optional<Policy::MetricsSink> sink;
    NX_CHECK(Policy::emplace_metrics_sink(sink, settings, policy_identity()).has_value());
    NX_CHECK(sink.has_value());
    if (!sink.has_value()) {
        return;
    }
    // @scenario app/policies#COM metric sink receives sink settings
    NX_CHECK(query_buffer_depth(service_name, *node) == std::optional<std::uint64_t>{64U});
    const auto service = com::ServiceName::create(service_name.c_str());
    NX_CHECK(service.has_value());
    auto subscriber =
        com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(*node, *service);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }
    metrics::MetricRecord record{};
    record.kind = metrics::MetricKind::Counter;
    record.scalar.counter = 77U;
    metrics::MetricBatchSnapshot batch{};
    batch.records = &record;
    batch.record_count = 1;
    batch.record_capacity = 1;
    NX_CHECK(sink->on_event(batch).has_value());
    std::optional<metrics::MetricFrame> frame;
    for (int i = 0; i < 1000 && !frame.has_value(); ++i) {
        auto got = subscriber->receive();
        if (got.has_value() && got->has_value()) {
            frame = (*got)->payload();
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(frame.has_value());
    if (frame.has_value()) {
        NX_CHECK(frame->app_id_text() == "CN_LOOP_1_FULL16");
        NX_CHECK(frame->record.scalar.counter == 77U);
    }
}

void configured_trace_sink_settings() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string service_name =
        "Nexigen/Test/PolicyTraceSink/" + std::to_string(static_cast<long>(::getpid()));
    tracing::Settings settings{};
    {
        auto iceoryx2 = settings.sinks().com();
        iceoryx2.service_name = service_name;
        iceoryx2.subscriber_max_buffer_depth = 64U;
        settings = settings.with_sinks(settings.sinks().with_com(std::move(iceoryx2)));
    }
    std::optional<Policy::TraceSink> sink;
    NX_CHECK(Policy::emplace_trace_sink(sink, settings, policy_identity()).has_value());
    NX_CHECK(sink.has_value());
    if (!sink.has_value()) {
        return;
    }
    // @scenario app/policies#COM trace sink receives sink settings
    NX_CHECK(sink->config().service_name() == service_name);
    NX_CHECK(sink->config().subscriber_max_buffer_depth() == 64U);
    NX_CHECK(sink->config().app_id().text() == "CN_LOOP_1_FULL16");
    NX_CHECK(sink->start().has_value());
    const auto service = com::ServiceName::create(service_name.c_str());
    NX_CHECK(service.has_value());
    auto subscriber =
        com::Subscriber<tracing::SpanFrame, com::TransportHeader>::create(*node, *service);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }
    tracing::SpanRecord record{};
    record.kind = tracing::SpanKind::Internal;
    record.status = tracing::SpanStatus::Unset;
    record.start = *chrono::Timestamp::now();
    record.end = record.start;
    record.file_name = "policies_com_test.cpp";
    record.function_name = "configured_trace_sink_settings";
    record.line = 1;
    std::snprintf(record.name, sizeof(record.name), "configured trace");
    NX_CHECK(sink->on_event(record).has_value());
    const auto frame = await_span(*subscriber);
    NX_CHECK(frame.has_value());
    if (frame.has_value()) {
        NX_CHECK(frame->app_id_text() == "CN_LOOP_1_FULL16");
        NX_CHECK(frame->name_view() == "configured trace");
    }
}

void test_iceoryx2_nested_sink_settings() {
    configured_logger_sink_settings();
    configured_metric_sink_settings();
    configured_trace_sink_settings();
}

void run_scoped_logger_service(const std::string& run_id) {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string log_service = "Nexigen/" + run_id + "/Log";
    const auto service = com::ServiceName::create(log_service.c_str());
    auto subscriber = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        *node, *service, logging::log_service_options());
    logging::Settings settings{};
    settings =
        settings.with_options(settings.options().with_initial_log_level(core::LogLevel::Info));
    std::optional<Policy::Logger> logger;
    NX_CHECK(Policy::emplace_logger(logger, settings, policy_identity()).has_value());
    NX_CHECK(subscriber.has_value() && logger.has_value());
    if (!subscriber.has_value() || !logger.has_value()) {
        return;
    }
    for (int i = 0; i < 500 && !logger->writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    logger->info("run scoped log");
    NX_CHECK(logger->flush().has_value());
    std::optional<logging::LogFrame> frame;
    for (int i = 0; i < 1000 && !frame.has_value(); ++i) {
        auto got = subscriber->receive();
        if (got.has_value() && got->has_value()) {
            frame = (*got)->payload();
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    // @scenario app/policies#Run-scoped policy names match the recorder
    NX_CHECK(frame.has_value());
}

void run_scoped_metric_service(const std::string& run_id) {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    metrics::Settings settings{};
    std::optional<Policy::MetricsSink> sink;
    NX_CHECK(Policy::emplace_metrics_sink(sink, settings, policy_identity()).has_value());
    const std::string metric_service = "Nexigen/" + run_id + "/Metrics";
    const auto service = com::ServiceName::create(metric_service.c_str());
    auto subscriber =
        com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(*node, *service);
    NX_CHECK(subscriber.has_value() && sink.has_value());
    if (!subscriber.has_value() || !sink.has_value()) {
        return;
    }
    metrics::MetricRecord record{};
    record.kind = metrics::MetricKind::Counter;
    record.scalar.counter = 5U;
    metrics::MetricBatchSnapshot batch{};
    batch.records = &record;
    batch.record_count = 1;
    batch.record_capacity = 1;
    NX_CHECK(sink->on_event(batch).has_value());
    std::optional<metrics::MetricFrame> frame;
    for (int i = 0; i < 1000 && !frame.has_value(); ++i) {
        auto got = subscriber->receive();
        if (got.has_value() && got->has_value()) {
            frame = (*got)->payload();
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(frame.has_value());
}

void run_scoped_trace_service(const std::string& run_id) {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    tracing::Settings settings{};
    std::optional<Policy::TraceSink> sink;
    NX_CHECK(Policy::emplace_trace_sink(sink, settings, policy_identity()).has_value());
    NX_CHECK(sink.has_value());
    if (!sink.has_value()) {
        return;
    }
    NX_CHECK(sink->start().has_value());
    const std::string trace_service = "Nexigen/" + run_id + "/Tracing";
    const auto service = com::ServiceName::create(trace_service.c_str());
    auto subscriber =
        com::Subscriber<tracing::SpanFrame, com::TransportHeader>::create(*node, *service);
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }
    tracing::SpanRecord record{};
    record.kind = tracing::SpanKind::Internal;
    record.status = tracing::SpanStatus::Unset;
    record.start = *chrono::Timestamp::now();
    record.end = record.start;
    record.file_name = "policies_com_test.cpp";
    record.function_name = "run_scoped_trace_service";
    record.line = 1;
    std::snprintf(record.name, sizeof(record.name), "run scoped trace");
    NX_CHECK(sink->on_event(record).has_value());
    NX_CHECK(await_span(*subscriber).has_value());
}

void run_scoped_sink_override_contract(const std::string& run_id) {
    // @scenario app/policies#Scoped explicit sink service name is accepted
    {
        logging::Settings settings{};
        {
            auto iceoryx2 = settings.sinks().com();
            iceoryx2.service_name = "Nexigen/" + run_id + "/CustomLog";
            settings = settings.with_sinks(settings.sinks().with_com(std::move(iceoryx2)));
        }
        std::optional<Policy::Logger> logger;
        NX_CHECK(Policy::emplace_logger(logger, settings, policy_identity()).has_value());
        metrics::Settings metric_settings{};
        {
            auto iceoryx2 = metric_settings.sinks().com();
            iceoryx2.service_name = "Nexigen/" + run_id + "/CustomMetrics";
            metric_settings =
                metric_settings.with_sinks(metric_settings.sinks().with_com(std::move(iceoryx2)));
        }
        std::optional<Policy::MetricsSink> metric_sink;
        NX_CHECK(Policy::emplace_metrics_sink(metric_sink, metric_settings, policy_identity())
                     .has_value());
        tracing::Settings trace_settings{};
        {
            auto iceoryx2 = trace_settings.sinks().com();
            iceoryx2.service_name = "Nexigen/" + run_id + "/CustomTracing";
            trace_settings =
                trace_settings.with_sinks(trace_settings.sinks().with_com(std::move(iceoryx2)));
        }
        std::optional<Policy::TraceSink> trace_sink;
        NX_CHECK(
            Policy::emplace_trace_sink(trace_sink, trace_settings, policy_identity()).has_value());
        NX_CHECK(trace_sink.has_value());
    }
    // @scenario app/policies#Out-of-scope sink service name is rejected in suite mode
    for (const char* out_of_scope : {"Nexigen/custom/Metrics", "Nexigen/run-7/Metrics"}) {
        metrics::Settings settings{};
        {
            auto iceoryx2 = settings.sinks().com();
            iceoryx2.service_name = out_of_scope;
            settings = settings.with_sinks(settings.sinks().with_com(std::move(iceoryx2)));
        }
        std::optional<Policy::MetricsSink> sink;
        const core::Status result = Policy::emplace_metrics_sink(sink, settings, policy_identity());
        NX_CHECK(!result.has_value() && result.error() == core::ErrorCode::InvalidArgument);
    }
    for (const char* out_of_scope : {"Nexigen/custom/Tracing", "Nexigen/run-7/Tracing"}) {
        tracing::Settings settings{};
        {
            auto iceoryx2 = settings.sinks().com();
            iceoryx2.service_name = out_of_scope;
            settings = settings.with_sinks(settings.sinks().with_com(std::move(iceoryx2)));
        }
        std::optional<Policy::TraceSink> sink;
        const core::Status result = Policy::emplace_trace_sink(sink, settings, policy_identity());
        NX_CHECK(!result.has_value() && result.error() == core::ErrorCode::InvalidArgument);
    }
    for (const char* out_of_scope : {"Nexigen/Log/nexigen", "Nexigen/run-7/Log"}) {
        logging::Settings settings{};
        {
            auto iceoryx2 = settings.sinks().com();
            iceoryx2.service_name = out_of_scope;
            settings = settings.with_sinks(settings.sinks().with_com(std::move(iceoryx2)));
        }
        std::optional<Policy::Logger> logger;
        const core::Status result = Policy::emplace_logger(logger, settings, policy_identity());
        NX_CHECK(!result.has_value() && result.error() == core::ErrorCode::InvalidArgument);
    }
}

void explicit_sink_service_override() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string explicit_service =
        "Nexigen/Test/PolicyExplicitMetric/" + std::to_string(static_cast<long>(::getpid()));
    metrics::Settings settings{};
    {
        auto iceoryx2 = settings.sinks().com();
        iceoryx2.service_name = explicit_service;
        settings = settings.with_sinks(settings.sinks().with_com(std::move(iceoryx2)));
    }
    std::optional<Policy::MetricsSink> sink;
    NX_CHECK(Policy::emplace_metrics_sink(sink, settings, policy_identity()).has_value());
    const auto service = com::ServiceName::create(explicit_service.c_str());
    auto subscriber =
        com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(*node, *service);
    NX_CHECK(subscriber.has_value() && sink.has_value());
    if (!subscriber.has_value() || !sink.has_value()) {
        return;
    }
    metrics::MetricRecord record{};
    record.kind = metrics::MetricKind::Counter;
    record.scalar.counter = 6U;
    metrics::MetricBatchSnapshot batch{};
    batch.records = &record;
    batch.record_count = 1;
    batch.record_capacity = 1;
    NX_CHECK(sink->on_event(batch).has_value());
    std::optional<metrics::MetricFrame> frame;
    for (int i = 0; i < 1000 && !frame.has_value(); ++i) {
        auto got = subscriber->receive();
        if (got.has_value() && got->has_value()) {
            frame = (*got)->payload();
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    // @scenario app/policies#Explicit sink service name overrides the default
    NX_CHECK(frame.has_value());
    if (frame.has_value()) {
        NX_CHECK(frame->record.scalar.counter == 6U);
    }
}

void unscoped_policy_names_match_recorder_defaults() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto log_service = com::ServiceName::create("Nexigen/Log/nexigen");
    auto subscriber = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        *node, *log_service, logging::log_service_options());
    logging::Settings settings{};
    settings =
        settings.with_options(settings.options().with_initial_log_level(core::LogLevel::Info));
    std::optional<Policy::Logger> logger;
    NX_CHECK(Policy::emplace_logger(logger, settings, policy_identity()).has_value());
    NX_CHECK(subscriber.has_value() && logger.has_value());
    if (!subscriber.has_value() || !logger.has_value()) {
        return;
    }
    for (int i = 0; i < 500 && !logger->writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const long pid = static_cast<long>(::getpid());
    const std::string marker = std::format("unscoped default {}", pid);
    logger->info("unscoped default {}", pid);
    NX_CHECK(logger->flush().has_value());
    bool matched = false;
    for (int i = 0; i < 1000 && !matched; ++i) {
        auto got = subscriber->receive();
        if (got.has_value() && got->has_value()) {
            matched = std::string((*got)->payload().payload_text()) == marker;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    // @scenario app/policies#Unscoped policy names match the recorder defaults
    NX_CHECK(matched);
    metrics::Settings metric_settings{};
    std::optional<Policy::MetricsSink> metric_sink;
    NX_CHECK(
        Policy::emplace_metrics_sink(metric_sink, metric_settings, policy_identity()).has_value());
    NX_CHECK(metric_sink.has_value());
    if (metric_sink.has_value()) {
        NX_CHECK(metric_sink->to_string().find("Nexigen/Metrics/nexigen") != std::string::npos);
    }
    tracing::Settings trace_settings{};
    std::optional<Policy::TraceSink> trace_sink;
    NX_CHECK(Policy::emplace_trace_sink(trace_sink, trace_settings, policy_identity()).has_value());
    NX_CHECK(trace_sink.has_value());
    if (trace_sink.has_value()) {
        NX_CHECK(trace_sink->config().service_name() == "Nexigen/Tracing/nexigen");
    }
}

void test_iceoryx2_run_scoped_service_names() {
    const std::string run_id = "policy-run-" + std::to_string(static_cast<long>(::getpid()));
    NX_CHECK(::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1) == 0);
    run_scoped_logger_service(run_id);
    run_scoped_metric_service(run_id);
    run_scoped_trace_service(run_id);
    run_scoped_sink_override_contract(run_id);
    NX_CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);
    explicit_sink_service_override();
    unscoped_policy_names_match_recorder_defaults();
}

} // namespace

// --- Anti-spam policy mapping (change wire-logging-suppression) ---
void test_iceoryx2_anti_spam_policy() {
    const std::string service_name = "Nexigen/Log/nexigen";
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto service = com::ServiceName::create(service_name.c_str());
    NX_CHECK(service.has_value());
    auto subscriber = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        *node, *service, logging::log_service_options());
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }
    // Drain retained history from earlier suites before installing the
    // publisher under test.
    for (int i = 0; i < 100; ++i) {
        auto retained = subscriber->receive();
        if (!retained.has_value() || !retained->has_value()) {
            break;
        }
    }

    logging::Settings settings{};
    settings = settings.with_options(
        settings.options()
            .with_initial_log_level(core::LogLevel::Info)
            .with_spam_protection(settings.options()
                                      .spam_protection()
                                      .with_enable_repeat_suppression(true)
                                      .with_max_messages_per_sec_per_shard(0)));
    std::optional<Policy::Logger> logger;
    NX_CHECK(Policy::emplace_logger(logger, settings, policy_identity()).has_value());
    NX_CHECK(logger.has_value());
    if (!logger.has_value()) {
        return;
    }
    for (int i = 0; i < 500 && !logger->writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    NX_CHECK(logger->writer_started());

    for (int i = 0; i < 10; ++i) {
        logger->info("same com policy line");
    }
    NX_CHECK(logger->flush().has_value());

    std::size_t frames = 0U;
    for (int i = 0; i < 200; ++i) {
        auto received = subscriber->receive();
        NX_CHECK(received.has_value());
        if (received.has_value() && received->has_value()) {
            ++frames;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds{2});
        }
    }
    NX_CHECK(frames == 1U);
}

void test_policy_logger_meter_binding() {
    metrics::NullMetricSink null_sink{};
    metrics::MetricProvider provider{metrics::MetricProviderDraft{}, null_sink};
    auto null_meter = provider.get_meter("logging-null", "1");
    auto console_meter = provider.get_meter("logging-console", "1");
    auto file_meter = provider.get_meter("logging-file", "1");
    auto com_meter = provider.get_meter("logging-com", "1");
    NX_CHECK(null_meter.has_value() && console_meter.has_value() && file_meter.has_value() &&
             com_meter.has_value());
    if (!null_meter.has_value() || !console_meter.has_value() || !file_meter.has_value() ||
        !com_meter.has_value()) {
        return;
    }

    std::optional<app::policies::NullPolicy::Logger> null_logger;
    NX_CHECK(app::policies::NullPolicy::emplace_logger(null_logger, logging::Settings{},
                                                       policy_identity())
                 .has_value());
    NX_CHECK(null_logger.has_value());
    if (null_logger.has_value()) {
        NX_CHECK(null_logger->bind_meter(*null_meter).has_value());
    }

    std::optional<app::policies::ConsolePolicy::Logger> console_logger;
    NX_CHECK(app::policies::ConsolePolicy::emplace_logger(console_logger, logging::Settings{},
                                                          policy_identity())
                 .has_value());
    NX_CHECK(console_logger.has_value());
    if (console_logger.has_value()) {
        // @scenario app/policies#Logger policy binds the infrastructure meter
        NX_CHECK(console_logger->bind_meter(*console_meter).has_value());
        static_cast<void>(console_logger->quiesce());
    }

    const std::string root = unique_path("app-policy-meter");
    logging::Settings file_settings{};
    file_settings =
        file_settings.with_sinks(file_settings.sinks().with_file(logging::FileSinkSettings{root}));
    std::optional<app::policies::FilePolicy::Logger> file_logger;
    NX_CHECK(
        app::policies::FilePolicy::emplace_logger(file_logger, file_settings, policy_identity())
            .has_value());
    NX_CHECK(file_logger.has_value());
    if (file_logger.has_value()) {
        NX_CHECK(file_logger->bind_meter(*file_meter).has_value());
        static_cast<void>(file_logger->quiesce());
    }
    std::error_code error;
    std::filesystem::remove_all(root, error);

    std::optional<Policy::Logger> com_logger;
    NX_CHECK(
        Policy::emplace_logger(com_logger, logging::Settings{}, policy_identity()).has_value());
    NX_CHECK(com_logger.has_value());
    if (com_logger.has_value()) {
        NX_CHECK(com_logger->bind_meter(*com_meter).has_value());
        static_cast<void>(com_logger->quiesce());
    }
}

int main() {
    run_suite("iceoryx2_policy_effective_id", test_effective_id);
    run_suite("iceoryx2_policy_diagnostics", test_iceoryx2_diagnostics);
    run_suite("iceoryx2_policy_log_frame", test_iceoryx2_log_frame);
    run_suite("iceoryx2_policy_node_failure", test_iceoryx2_node_failure);
    run_suite("iceoryx2_policy_metric_frame", test_iceoryx2_metric_frame);
    run_suite("iceoryx2_policy_trace_frame", test_iceoryx2_trace_frame);
    run_suite("iceoryx2_policy_capacity", test_iceoryx2_policy_rejects_excess_capacity);
    run_suite("policy_logger_meter_binding", test_policy_logger_meter_binding);
    run_suite("iceoryx2_nested_sink_settings", test_iceoryx2_nested_sink_settings);
    run_suite("iceoryx2_run_scoped_names", test_iceoryx2_run_scoped_service_names);
    run_suite("iceoryx2_policy_anti_spam", test_iceoryx2_anti_spam_policy);
    std::printf("app policies com: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
