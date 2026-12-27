/// @file
/// @brief Definitions support for the COM-gated Iceoryx2 telemetry policy.
///
/// Includes the concrete Iceoryx2 logger/metric/trace sinks, the settings
/// headers, the transport node and the JSON parser, and defines the shared-node
/// provider, the three policy hooks and the template JSON pair declared in
/// `nexigen/app/policies/iceoryx2_policy.hpp`. Built-in policy units and
/// consumers that call the hooks or serialize the policy include this installed
/// support header.
///
/// @note COM-only and installed only in COM packages; not public API.
/// @note Spec `app/compile-surface`, requirement "Policy headers are
///       declaration surfaces with definitions support".
#pragma once

#include <optional>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/app/policies/iceoryx2_policy.hpp>
#include <nexigen/app/telemetry_identity.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/iceoryx2_logger.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/tracing/iceoryx2_trace_sink.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

namespace nexigen::app::policies {

inline com::Node* iceoryx2_shared_node() noexcept {
    static std::optional<com::Node> node = []() -> std::optional<com::Node> {
        auto created = com::Node::create();
        if (!created.has_value()) {
            return std::nullopt;
        }
        return std::optional<com::Node>{std::move(*created)};
    }();
    return node.has_value() ? &*node : nullptr;
}

inline com::Node* SharedNodeProvider::get() noexcept {
    return iceoryx2_shared_node();
}

template <char A, char B, char C, char D, class NodeProvider>
core::Status Iceoryx2Policy<A, B, C, D, NodeProvider>::emplace_logger(
    std::optional<Logger>& out, const logging::Settings& settings,
    const TelemetryIdentity& identity, const nexigen::runtime::CpuSet& background_cpus) noexcept {
    const core::Status capacity = logging::check_capacity<Logger::capacity(), Logger::max_threads(),
                                                          Logger::message_capacity()>(settings);
    if (!capacity) {
        return capacity;
    }
    const auto base = logging::make_validated_iceoryx2_logger_config(settings);
    if (!base) {
        return std::unexpected(base.error());
    }
    nexigen::runtime::ThreadSpec thread = base->worker_thread();
    thread.set_cpus(background_cpus);
    logging::ValidatedIceoryx2LoggerConfig::Builder builder;
    builder.set_service_name(std::string(base->service_name()));
    builder.set_app_id(effective_id(identity));
    builder.set_max_subscribers(base->max_subscribers());
    builder.set_history_size(base->history_size());
    builder.set_policy(base->policy());
    builder.set_throttle(base->throttle());
    builder.set_worker_thread(thread);
    const auto validated = builder.build();
    if (!validated) {
        return std::unexpected(validated.error());
    }
    out.emplace();
    return out->initialize(*validated);
}

template <char A, char B, char C, char D, class NodeProvider>
core::Status Iceoryx2Policy<A, B, C, D, NodeProvider>::emplace_metrics_sink(
    std::optional<MetricsSink>& out, const metrics::Settings& settings,
    const TelemetryIdentity& identity) noexcept {
    com::Node* node = NodeProvider::get();
    if (node == nullptr) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    metrics::ValidatedIceoryx2MetricSinkConfig::Builder builder;
    if (!settings.sinks().iceoryx2().service_name.empty()) {
        builder.set_service_name(settings.sinks().iceoryx2().service_name);
    }
    builder.set_subscriber_max_buffer_size(settings.sinks().iceoryx2().subscriber_max_buffer_size);
    builder.set_app_id(effective_id(identity));
    const auto validated = builder.build();
    if (!validated) {
        return std::unexpected(validated.error());
    }
    out.emplace(*validated, node);
    return out->start();
}

template <char A, char B, char C, char D, class NodeProvider>
core::Status Iceoryx2Policy<A, B, C, D, NodeProvider>::emplace_trace_sink(
    std::optional<TraceSink>& out, const tracing::Settings& settings,
    const TelemetryIdentity& identity) noexcept {
    com::Node* node = NodeProvider::get();
    if (node == nullptr) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    tracing::ValidatedIceoryx2TraceSinkConfig::Builder builder;
    if (!settings.sinks().iceoryx2().service_name.empty()) {
        builder.set_service_name(settings.sinks().iceoryx2().service_name);
    }
    builder.set_subscriber_max_buffer_depth(
        settings.sinks().iceoryx2().subscriber_max_buffer_depth);
    builder.set_app_id(effective_id(identity));
    const auto validated = builder.build();
    if (!validated) {
        return std::unexpected(validated.error());
    }
    out.emplace(*validated, node);
    return {};
}

template <char A, char B, char C, char D, class NodeProvider>
inline void to_json(nlohmann::json& j, const Iceoryx2Policy<A, B, C, D, NodeProvider>&) {
    j = nlohmann::json{
        {"type", "Iceoryx2Policy"},
        {"app_id", std::string(Iceoryx2Policy<A, B, C, D, NodeProvider>::k_tag, 4U)}};
}

template <char A, char B, char C, char D, class NodeProvider>
inline void from_json(const nlohmann::json&, Iceoryx2Policy<A, B, C, D, NodeProvider>&) noexcept {}

} // namespace nexigen::app::policies
