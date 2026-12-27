// nexigen::metrics — single private metrics-config invariant unit (ADR 0115/0120).
//
// Private to src/metrics translation units; never installed or included from a
// public header. Provider capacity/interval/placement, daemon
// service/storage/affinity and sink service/app-id/run-scope rules live here
// once and are shared by nested builders and validated JSON factories.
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

[[nodiscard]] inline std::string_view
metric_capacity_config_error(const MetricCapacityConfig& capacity) noexcept {
    const std::uint32_t capacities[metric_kind_count] = {
        capacity.max_counters(),
        capacity.max_gauges(),
        capacity.max_statistics(),
        capacity.max_explicit_histograms(),
        capacity.max_exponential_histograms(),
        capacity.max_states(),
        capacity.max_observable_counters(),
    };
    std::uint64_t total = 0U;
    for (const std::uint32_t value : capacities) {
        if (value > ValidatedMetricProviderConfig::max_instruments_per_kind) {
            return "capacity";
        }
        total += value;
    }
    if (total > std::numeric_limits<std::uint32_t>::max()) {
        return "capacity";
    }
    if (detail::registry_block_bytes(capacity) > detail::max_registry_block_bytes) {
        return "capacity";
    }
    return {};
}

[[nodiscard]] inline std::string_view
metric_provider_config_error(const ValidatedMetricProviderConfig& cfg) noexcept {
    return metric_capacity_config_error(cfg.capacity());
}

[[nodiscard]] inline core::Status
metric_provider_config_status(const ValidatedMetricProviderConfig& cfg,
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

[[nodiscard]] inline core::Status
metric_daemon_config_status(const ValidatedMetricDaemonConfig& cfg,
                            std::string_view* failure_field = nullptr) noexcept {
    if (cfg.service_name().empty() || cfg.service_name().size() > kMaxServiceNameBytes) {
        if (failure_field != nullptr) {
            *failure_field = "service_name";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (cfg.storage_directory().empty() || cfg.storage_directory().front() != '/' ||
        cfg.storage_directory().size() > kMaxStorageDirectoryBytes) {
        if (failure_field != nullptr) {
            *failure_field = "storage_directory";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (cfg.bg_cpu_affinity().has_requests()) {
        const core::Status valid = cfg.bg_cpu_affinity().validate();
        if (!valid) {
            if (failure_field != nullptr) {
                *failure_field = "bg_cpu_affinity";
            }
            return valid;
        }
    }
    return {};
}

[[nodiscard]] inline core::Status
metric_sink_config_status(const ValidatedIceoryx2MetricSinkConfig& cfg,
                          std::string_view* failure_field = nullptr) noexcept {
    if (cfg.service_name().empty() || cfg.service_name().size() > kMaxServiceNameBytes) {
        if (failure_field != nullptr) {
            *failure_field = "service_name";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!com::run_scope_detail::env_scope_accepts_service(cfg.service_name())) {
        if (failure_field != nullptr) {
            *failure_field = "service_name";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (cfg.app_id().empty()) {
        if (failure_field != nullptr) {
            *failure_field = "app_id";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

} // namespace nexigen::metrics::config_validation
