// nexigen::metrics — single private metrics-config invariant unit (ADR 0115).
//
// Private to src/metrics translation units; never installed or included from a
// public header. Provider capacity/interval/placement, daemon
// service/storage/affinity and sink service/app-id/run-scope rules live here
// once and are shared by the make_validated_*_config factories and legacy
// compatibility methods. Field tokens and precedence preserve pre-change
// validation behavior.
#pragma once

#include <cstdint>
#include <limits>
#include <string_view>

#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/metrics/detail/kind_registry.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>
#include <nexigen/metrics/metric_daemon_config.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>

namespace nexigen::metrics::config_validation {

inline constexpr std::size_t kMaxServiceNameBytes = 511U;
inline constexpr std::size_t kMaxStorageDirectoryBytes = 511U;

/// @brief First provider capacity rule failure, or empty when valid.
///
/// Mirrors the historical `MetricProviderConfig::validate()` order exactly:
/// the seven instrument-kind capacities in `MetricKind` order against
/// `max_instruments_per_kind`, their total against `uint32_t`, and the
/// pre-allocated registry block against the 1 GiB ceiling. `max_meters` is
/// bounded by the block ceiling through `registry_block_bytes`.
[[nodiscard]] inline std::string_view
metric_provider_config_error(const MetricProviderConfig& cfg) noexcept {
    const std::uint32_t capacities[metric_kind_count] = {
        cfg.capacity.max_counters,
        cfg.capacity.max_gauges,
        cfg.capacity.max_statistics,
        cfg.capacity.max_explicit_histograms,
        cfg.capacity.max_exponential_histograms,
        cfg.capacity.max_states,
        cfg.capacity.max_observable_counters,
    };
    std::uint64_t total = 0U;
    for (const std::uint32_t capacity : capacities) {
        if (capacity > MetricProviderConfig::max_instruments_per_kind) {
            return "capacity";
        }
        total += capacity;
    }
    if (total > std::numeric_limits<std::uint32_t>::max()) {
        return "capacity";
    }
    if (detail::registry_block_bytes(cfg) > detail::max_registry_block_bytes) {
        return "capacity";
    }
    return {};
}

/// @brief Provider config status using the shared invariant unit.
[[nodiscard]] inline core::Status
metric_provider_config_status(const MetricProviderConfig& cfg,
                              std::string_view* failure_field = nullptr) noexcept {
    const std::string_view reason = metric_provider_config_error(cfg);
    if (reason.empty()) {
        return {};
    }
    if (failure_field != nullptr) {
        *failure_field = reason;
    }
    return std::unexpected(core::ErrorCode::InvalidArgument);
}

/// @brief Daemon config status using the shared invariant unit.
[[nodiscard]] inline core::Status
metric_daemon_config_status(const MetricDaemonConfig& cfg,
                            std::string_view* failure_field = nullptr) noexcept {
    if (cfg.service_name.empty() || cfg.service_name.size() > kMaxServiceNameBytes) {
        if (failure_field != nullptr) {
            *failure_field = "service_name";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (cfg.storage_directory.empty() || cfg.storage_directory.front() != '/' ||
        cfg.storage_directory.size() > kMaxStorageDirectoryBytes) {
        if (failure_field != nullptr) {
            *failure_field = "storage_directory";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (cfg.bg_cpu_affinity.has_requests()) {
        const core::Status valid = cfg.bg_cpu_affinity.validate();
        if (!valid) {
            if (failure_field != nullptr) {
                *failure_field = "bg_cpu_affinity";
            }
            return valid;
        }
    }
    return {};
}

/// @brief Sink config status using the shared invariant unit.
[[nodiscard]] inline core::Status
metric_sink_config_status(const Iceoryx2MetricSinkConfig& cfg,
                          std::string_view* failure_field = nullptr) noexcept {
    if (cfg.service_name.empty() || cfg.service_name.size() > kMaxServiceNameBytes) {
        if (failure_field != nullptr) {
            *failure_field = "service_name";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!com::run_scope_detail::env_scope_accepts_service(cfg.service_name)) {
        if (failure_field != nullptr) {
            *failure_field = "service_name";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (cfg.app_id.empty()) {
        if (failure_field != nullptr) {
            *failure_field = "app_id";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

} // namespace nexigen::metrics::config_validation
