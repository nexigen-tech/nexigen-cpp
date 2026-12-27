// nexigen::chrono — single private chrono-config invariant unit (ADR 0117).
//
// Private to src/chrono translation units; never installed or included from a
// public header. Provider worker/interval/kind and time-base daemon
// interval/threshold/thread/domain rules live here once and are shared by the
// make_validated_*_config factories and legacy compatibility methods. Field
// tokens and precedence preserve pre-change validation behavior.
#pragma once

#include <chrono>
#include <string_view>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/chrono/provider_config.hpp>
#include <nexigen/chrono/time_base_daemon_config.hpp>

namespace nexigen::chrono::config_validation {

/// @brief First provider config rule failure, or empty when valid.
///
/// Order follows `ProviderConfig` member order: non-negative collection
/// interval (zero disables the worker), valid worker `ThreadSpec` (CPU-only or
/// empty placement remains valid, invalid policy/priority/apply mode is
/// rejected) and a known `ProviderKind` enumerator.
[[nodiscard]] inline std::string_view provider_config_error(const ProviderConfig& cfg) noexcept {
    if (cfg.collect_interval < std::chrono::nanoseconds{0}) {
        return "collect_interval";
    }
    if (!cfg.worker_thread.validate()) {
        return "worker_thread";
    }
    if (cfg.kind != ProviderKind::daemon && cfg.kind != ProviderKind::manual) {
        return "kind";
    }
    return {};
}

/// @brief First time-base daemon config rule failure, or empty when valid.
///
/// Extracted from the historical `valid_config` predicate in
/// `src/chrono/time_base_daemon_config.cpp`: positive publication interval,
/// non-negative holdover window, positive telemetry spool budget,
/// non-negative time-sync thresholds, valid main/background thread specs and a
/// non-empty name on every declared hardware domain.
[[nodiscard]] inline std::string_view
time_base_daemon_config_error(const TimeBaseDaemonConfig& cfg) noexcept {
    if (cfg.publish_interval <= std::chrono::nanoseconds{0}) {
        return "publish_interval";
    }
    if (cfg.holdover_window < std::chrono::nanoseconds{0}) {
        return "holdover_window";
    }
    if (cfg.telemetry_spool_max_bytes == 0U) {
        return "telemetry_spool_max_bytes";
    }
    if (cfg.time_sync.max_step_ns < 0) {
        return "time_sync.max_step_ns";
    }
    if (cfg.time_sync.max_rate_ppm < 0) {
        return "time_sync.max_rate_ppm";
    }
    if (cfg.time_sync.min_window_ns < 0) {
        return "time_sync.min_window_ns";
    }
    if (!cfg.main_thread.validate()) {
        return "main_thread";
    }
    if (!cfg.bg_thread.validate()) {
        return "bg_thread";
    }
    for (const HardwareDomainConfig& domain : cfg.domains) {
        if (domain.name.empty()) {
            return "domains";
        }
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
provider_config_status(const ProviderConfig& cfg,
                       std::string_view* failure_field = nullptr) noexcept {
    return detail::status_of(provider_config_error(cfg), failure_field);
}

/// @brief Daemon config status using the shared invariant unit.
[[nodiscard]] inline core::Status
time_base_daemon_config_status(const TimeBaseDaemonConfig& cfg,
                               std::string_view* failure_field = nullptr) noexcept {
    return detail::status_of(time_base_daemon_config_error(cfg), failure_field);
}

} // namespace nexigen::chrono::config_validation
