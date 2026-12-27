/// @file
/// @brief Definitions support for the COM-free infrastructure policies.
///
/// Includes the concrete console/file/null loggers, metric/trace sinks and
/// settings headers and defines the `ConsolePolicy`, `FilePolicy` and
/// `NullPolicy` static hooks declared in the public policy headers. Built-in
/// policy units and consumers that call the hooks include this installed
/// support header; the declaration headers stay free of the concrete
/// implementation and parser includes.
///
/// @note COM-free and installed in both COM modes; not public API.
/// @note Spec `app/compile-surface`, requirement "Policy headers are
///       declaration surfaces with definitions support".
#pragma once

#include <optional>
#include <string>

#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/app/policies/file_policy.hpp>
#include <nexigen/app/policies/null_policy.hpp>
#include <nexigen/app/telemetry_identity.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/console_logger.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <nexigen/logging/null_logger.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/console_metric_sink.hpp>
#include <nexigen/metrics/json_file_metric_sink.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/tracing/console_trace_sink.hpp>
#include <nexigen/tracing/json_file_trace_sink.hpp>
#include <nexigen/tracing/null_trace_sink.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

namespace nexigen::app::policies {

// --- ConsolePolicy hooks ----------------------------------------------------

inline core::Status
ConsolePolicy::emplace_logger(std::optional<Logger>& out, const logging::Settings& settings,
                              const TelemetryIdentity& /*identity*/,
                              const nexigen::runtime::CpuSet& background_cpus) noexcept {
    out.emplace();
    return out->initialize(settings, background_cpus);
}

inline core::Status ConsolePolicy::emplace_metrics_sink(std::optional<MetricsSink>& out,
                                                        const metrics::Settings&,
                                                        const TelemetryIdentity&) noexcept {
    out.emplace();
    return {};
}

inline core::Status ConsolePolicy::emplace_trace_sink(std::optional<TraceSink>& out,
                                                      const tracing::Settings&,
                                                      const TelemetryIdentity&) noexcept {
    out.emplace(1);
    return {};
}

// --- FilePolicy hooks -------------------------------------------------------

inline core::Status
FilePolicy::emplace_logger(std::optional<Logger>& out, const logging::Settings& settings,
                           const TelemetryIdentity& identity,
                           const nexigen::runtime::CpuSet& background_cpus) noexcept {
    const core::Status capacity = logging::check_capacity<Logger::capacity(), Logger::max_threads(),
                                                          Logger::message_capacity()>(settings);
    if (!capacity) {
        return capacity;
    }
    const auto base = logging::make_validated_file_logger_config(settings);
    if (!base) {
        return std::unexpected(base.error());
    }
    nexigen::runtime::ThreadSpec thread = base->worker_thread();
    thread.set_cpus(background_cpus);
    logging::ValidatedFileLoggerConfig::Builder builder;
    builder.set_app_name(std::string(identity.app_name));
    builder.set_base_dir(std::string(base->base_dir()));
    builder.set_file_name(std::string(base->file_name()));
    builder.set_policy(base->policy());
    builder.set_throttle(base->throttle());
    builder.set_file(base->file());
    builder.set_worker_thread(thread);
    const auto validated = builder.build();
    if (!validated) {
        return std::unexpected(validated.error());
    }
    out.emplace();
    return out->initialize(*validated);
}

inline core::Status FilePolicy::emplace_metrics_sink(std::optional<MetricsSink>& out,
                                                     const metrics::Settings& settings,
                                                     const TelemetryIdentity& identity) noexcept {
    if (settings.sinks().file().path.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    metrics::JsonFileMetricSinkConfig config = settings.sinks().file();
    config.app_name = std::string(identity.app_name);
    out.emplace(config);
    return {};
}

inline core::Status FilePolicy::emplace_trace_sink(std::optional<TraceSink>& out,
                                                   const tracing::Settings& settings,
                                                   const TelemetryIdentity& identity) noexcept {
    if (settings.sinks().file().path.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    tracing::JsonFileTraceSinkConfig config = settings.sinks().file();
    config.app_name = std::string(identity.app_name);
    out.emplace(config);
    return {};
}

// --- NullPolicy hooks -------------------------------------------------------

inline core::Status NullPolicy::emplace_logger(std::optional<Logger>& out, const logging::Settings&,
                                               const TelemetryIdentity&,
                                               const nexigen::runtime::CpuSet&) noexcept {
    out.emplace();
    return {};
}

inline core::Status NullPolicy::emplace_metrics_sink(std::optional<MetricsSink>& out,
                                                     const metrics::Settings&,
                                                     const TelemetryIdentity&) noexcept {
    out.emplace();
    return {};
}

inline core::Status NullPolicy::emplace_trace_sink(std::optional<TraceSink>& out,
                                                   const tracing::Settings&,
                                                   const TelemetryIdentity&) noexcept {
    out.emplace();
    return {};
}

} // namespace nexigen::app::policies
