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
    logging::Iceoryx2LoggerConfig config{};
    config.app_id = effective_id(identity);
    config.worker_thread.set_cpus(background_cpus);
    const core::Status applied = logging::apply_to(settings, config);
    if (!applied) {
        return applied;
    }
    const auto validated = logging::make_validated_iceoryx2_logger_config(config);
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
    metrics::Iceoryx2MetricSinkConfig config{};
    if (!settings.sinks.iceoryx2.service_name.empty()) {
        config.service_name = settings.sinks.iceoryx2.service_name;
    }
    config.subscriber_max_buffer_size = settings.sinks.iceoryx2.subscriber_max_buffer_size;
    config.app_id = effective_id(identity);
    if (const core::Status valid = config.validate(); !valid) {
        return valid;
    }
    out.emplace(config, node);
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
    tracing::Iceoryx2TraceSinkConfig config{};
    if (!settings.sinks.iceoryx2.service_name.empty()) {
        config.service_name = settings.sinks.iceoryx2.service_name;
    }
    config.subscriber_max_buffer_depth = settings.sinks.iceoryx2.subscriber_max_buffer_depth;
    config.app_id = effective_id(identity);
    const auto validated = tracing::make_validated_iceoryx2_trace_sink_config(config);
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
