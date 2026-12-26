// nexigen::tracing — single private tracing-config invariant unit (ADR 0116).
//
// Private to src/tracing translation units; never installed or included from a
// public header. Provider pool/rate/poll/placement, daemon
// service/name/interval/storage and sink service/app-id/run-scope rules live
// here once and are shared by the make_validated_*_config factories and legacy
// compatibility methods. Field tokens and precedence preserve pre-change
// validation behavior.
#pragma once

#include <cstdint>
#include <string_view>

#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/worker_tuning.hpp>
#include <nexigen/tracing/iceoryx2_trace_sink_config.hpp>
#include <nexigen/tracing/trace_daemon_config.hpp>
#include <nexigen/tracing/tracer_provider_config.hpp>

namespace nexigen::tracing::config_validation {

inline constexpr std::size_t kMaxServiceNameBytes = 255U;
inline constexpr std::size_t kMaxAppNameBytes = 63U;
inline constexpr std::size_t kEventSuffixSize = 5U; // "Event"
inline constexpr std::size_t kMaxSinkServiceNameBytes = kMaxServiceNameBytes - kEventSuffixSize;

/// @brief First provider config rule failure, or empty when valid.
///
/// Order: pool bound, rate-budget pair (both zero is unlimited, otherwise both
/// fields must be positive), poll interval against the shared WorkerTuning
/// bounds, and CPU-only placement validation.
[[nodiscard]] inline std::string_view
tracer_provider_config_error(const TracerProviderConfig& cfg) noexcept {
    if (cfg.max_tracers < 1U || cfg.max_tracers > max_tracers_limit) {
        return "max_tracers";
    }
    if (cfg.max_spans_per_window != 0ULL || cfg.window_ns != 0ULL) {
        if (cfg.max_spans_per_window == 0ULL) {
            return "max_spans_per_window";
        }
        if (cfg.window_ns == 0ULL) {
            return "window_ns";
        }
    }
    if (cfg.worker_poll_interval_us < nexigen::runtime::WorkerTuning::min_poll_interval_us ||
        cfg.worker_poll_interval_us > nexigen::runtime::WorkerTuning::max_poll_interval_us) {
        return "worker_poll_interval_us";
    }
    nexigen::runtime::ThreadSpec placement{};
    placement.set_cpus(cfg.background_cpus);
    if (!placement.validate()) {
        return "background_cpus";
    }
    return {};
}

/// @brief First daemon config rule failure, or empty when valid.
///
/// Matches the historical inline `TraceDaemonConfig::validate()` order exactly.
/// The background thread spec is not rejected here (it is applied best-effort
/// at startup as before).
namespace detail {

[[nodiscard]] inline std::string_view
trace_daemon_service_names_error(const TraceDaemonConfig& cfg) noexcept {
    if (cfg.service_name.empty() || cfg.service_name.size() > kMaxServiceNameBytes) {
        return "service_name";
    }
    if (cfg.recovery_service_name.empty() ||
        cfg.recovery_service_name.size() > kMaxServiceNameBytes) {
        return "recovery_service_name";
    }
    if (cfg.recovery_event_name.empty() || cfg.recovery_event_name.size() > kMaxServiceNameBytes) {
        return "recovery_event_name";
    }
    return {};
}

[[nodiscard]] inline std::string_view
trace_daemon_identity_error(const TraceDaemonConfig& cfg) noexcept {
    if (cfg.app_name.empty() || cfg.app_name.size() > kMaxAppNameBytes) {
        return "app_name";
    }
    if (cfg.time_base_segment_name.empty() || cfg.time_base_segment_name.front() != '/' ||
        cfg.time_base_segment_name.size() > kMaxServiceNameBytes) {
        return "time_base_segment_name";
    }
    return {};
}

[[nodiscard]] inline std::string_view
trace_daemon_storage_error(const TraceDaemonConfig& cfg) noexcept {
    if (cfg.drain_interval_ms < 5U || cfg.drain_interval_ms > 1000U) {
        return "drain_interval_ms";
    }
    if (cfg.ring_capacity_records == 0U) {
        return "ring_capacity_records";
    }
    if (cfg.dump_directory.empty() || cfg.dump_directory.front() != '/') {
        return "dump_directory";
    }
    if (cfg.max_dump_files == 0U) {
        return "max_dump_files";
    }
    return {};
}

} // namespace detail

[[nodiscard]] inline std::string_view
trace_daemon_config_error(const TraceDaemonConfig& cfg) noexcept {
    if (const std::string_view names = detail::trace_daemon_service_names_error(cfg);
        !names.empty()) {
        return names;
    }
    if (const std::string_view identity = detail::trace_daemon_identity_error(cfg);
        !identity.empty()) {
        return identity;
    }
    return detail::trace_daemon_storage_error(cfg);
}

/// @brief First sink config rule failure, or empty when valid.
///
/// Matches the historical inline `Iceoryx2TraceSinkConfig::validate()` order:
/// service-name bound, non-empty app id, then active run-scope acceptance.
[[nodiscard]] inline std::string_view
iceoryx2_trace_sink_config_error(const Iceoryx2TraceSinkConfig& cfg) noexcept {
    if (cfg.service_name.empty() || cfg.service_name.size() > kMaxSinkServiceNameBytes) {
        return "service_name";
    }
    if (cfg.app_id.empty()) {
        return "app_id";
    }
    if (!nexigen::com::run_scope_detail::env_scope_accepts_service(cfg.service_name)) {
        return "service_name";
    }
    return {};
}

namespace detail {

[[nodiscard]] inline core::Status status_of(std::string_view reason,
                                            std::string_view* failure_field) noexcept {
    if (reason.empty()) {
        return {};
    }
    if (failure_field != nullptr) {
        *failure_field = reason;
    }
    return std::unexpected(core::ErrorCode::InvalidArgument);
}

} // namespace detail

/// @brief Provider config status using the shared invariant unit.
[[nodiscard]] inline core::Status
tracer_provider_config_status(const TracerProviderConfig& cfg,
                              std::string_view* failure_field = nullptr) noexcept {
    return detail::status_of(tracer_provider_config_error(cfg), failure_field);
}

/// @brief Daemon config status using the shared invariant unit.
[[nodiscard]] inline core::Status
trace_daemon_config_status(const TraceDaemonConfig& cfg,
                           std::string_view* failure_field = nullptr) noexcept {
    return detail::status_of(trace_daemon_config_error(cfg), failure_field);
}

/// @brief Sink config status using the shared invariant unit.
[[nodiscard]] inline core::Status
iceoryx2_trace_sink_config_status(const Iceoryx2TraceSinkConfig& cfg,
                                  std::string_view* failure_field = nullptr) noexcept {
    return detail::status_of(iceoryx2_trace_sink_config_error(cfg), failure_field);
}

} // namespace nexigen::tracing::config_validation
