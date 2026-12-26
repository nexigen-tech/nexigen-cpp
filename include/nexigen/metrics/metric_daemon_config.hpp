// nexigen::metrics — MetricsDaemon construction-time configuration (change
// add-metrics-daemon; spec metrics/metrics-daemon "MetricsDaemon
// configuration"; design D8).
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::metrics {

/// @brief `MetricsDaemon` construction-time configuration.
///
/// Validated at startup; invalid values are rejected before any thread,
/// subscriber, or listener is created. The type is a plain value aggregate; the
/// daemon copies it and never mutates the caller's instance. The configuration
/// is history-only: it has no HTTP bind, port, endpoint, or worker fields, and
/// retired HTTP JSON keys are ignored on input.
///
/// @note Spec `metrics/metrics-daemon`, requirement "MetricsDaemon
///       configuration".
struct MetricDaemonConfig {
    std::string service_name{com::run_scoped_service(
        "Metrics", "Nexigen/Metrics/nexigen")};                ///< Subscription service (≤ 511 B).
    std::string storage_directory{"/var/log/nexigen/metrics"}; ///< Absolute history root.
    std::uint64_t max_storage_mb{50};                          ///< History quota (0 = unbounded).
    std::uint32_t batch_flush_interval_ms{500};                ///< History flush timer (ms).
    std::uint32_t max_metrics{256};                 ///< Bounded frame-window/subscriber capacity.
    nexigen::runtime::ThreadSpec bg_cpu_affinity{}; ///< Drain worker affinity.

    /// @brief Render the configuration as a cold-path diagnostic string.
    ///
    /// @return Text naming the service, storage directory, quotas, and drain
    ///         thread affinity.
    /// @note Spec `metrics/metrics-daemon`, requirement "MetricsDaemon
    ///       diagnostics"; diagnostic only (project mandate 9).
    [[nodiscard]] std::string to_string() const {
        std::string out = "MetricDaemonConfig(service=" + service_name;
        out += ", storage=" + storage_directory;
        out += ", max_storage_mb=" + std::to_string(max_storage_mb);
        out += ", flush_interval_ms=" + std::to_string(batch_flush_interval_ms);
        out += ", max_metrics=" + std::to_string(max_metrics);
        out += ", bg_affinity=" + bg_cpu_affinity.to_string() + ")";
        return out;
    }

    /// @brief Validate the fields the daemon needs before constructing anything.
    ///
    /// Rejects an empty or oversized service name, a storage directory that is
    /// empty, relative, or oversized, and a non-empty `bg_cpu_affinity` spec
    /// that fails its own validation.
    ///
    /// @return `Ok` when the configuration is usable; otherwise the error arm
    ///         carries `core::ErrorCode::InvalidArgument` (or the propagated
    ///         `bg_cpu_affinity` failure).
    /// @note Spec `metrics/metrics-daemon`, requirement "MetricsDaemon
    ///       configuration".
    [[nodiscard]] core::Status validate() const noexcept;
};

/// @brief Free diagnostic helper mirroring `MetricDaemonConfig::to_string()`.
///
/// @param config Configuration to render.
/// @return The same text the member returns.
/// @note Spec `metrics/metrics-daemon`, requirement "MetricsDaemon
///       diagnostics"; diagnostic only (project mandate 9).
[[nodiscard]] inline std::string to_string(const MetricDaemonConfig& config) {
    return config.to_string();
}

/// @brief Immutable validated metrics-daemon configuration.
///
/// Constructible only through `make_validated_metric_daemon_config()`; the raw
/// `MetricDaemonConfig` remains an untrusted construction DTO. All fields are
/// private with read-only accessors consumed by `nexigen-metricsd`.
class ValidatedMetricDaemonConfig {
public:
    ValidatedMetricDaemonConfig(const ValidatedMetricDaemonConfig&) = default;
    ValidatedMetricDaemonConfig& operator=(const ValidatedMetricDaemonConfig&) = default;
    ValidatedMetricDaemonConfig(ValidatedMetricDaemonConfig&&) noexcept = default;
    ValidatedMetricDaemonConfig& operator=(ValidatedMetricDaemonConfig&&) noexcept = default;

    /// @brief Validated subscription service name.
    [[nodiscard]] const std::string& service_name() const noexcept { return service_name_; }
    /// @brief Validated absolute history root directory.
    [[nodiscard]] const std::string& storage_directory() const noexcept {
        return storage_directory_;
    }
    /// @brief Validated history quota in megabytes (`0` = unbounded).
    [[nodiscard]] std::uint64_t max_storage_mb() const noexcept { return max_storage_mb_; }
    /// @brief Validated history flush interval in milliseconds.
    [[nodiscard]] std::uint32_t batch_flush_interval_ms() const noexcept {
        return batch_flush_interval_ms_;
    }
    /// @brief Validated bounded frame-window/subscriber capacity.
    [[nodiscard]] std::uint32_t max_metrics() const noexcept { return max_metrics_; }
    /// @brief Validated drain worker affinity specification.
    [[nodiscard]] const nexigen::runtime::ThreadSpec& bg_cpu_affinity() const noexcept {
        return bg_cpu_affinity_;
    }

    /// @brief Cold-path diagnostic rendering of every validated field.
    ///
    /// @return The same field order and spelling as `MetricDaemonConfig::to_string()`.
    /// @note Project mandate 9; the body lives in `metric_daemon_config.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedMetricDaemonConfig() noexcept = default;

    std::string service_name_;
    std::string storage_directory_;
    std::uint64_t max_storage_mb_{0};
    std::uint32_t batch_flush_interval_ms_{0};
    std::uint32_t max_metrics_{0};
    nexigen::runtime::ThreadSpec bg_cpu_affinity_;

    friend core::Result<ValidatedMetricDaemonConfig>
    make_validated_metric_daemon_config(const MetricDaemonConfig&, std::string_view*) noexcept;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedMetricDaemonConfig::to_string()`.
///
/// @param config Validated configuration to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const ValidatedMetricDaemonConfig& config) {
    return config.to_string();
}

/// @brief Validate a raw metrics-daemon config into an immutable value.
///
/// Applies the shared daemon service/storage/affinity invariant rules in their
/// canonical order. Failure leaves no partially validated value.
///
/// @param config Raw construction DTO to validate.
/// @param failure_field Optional sink receiving `"service_name"`,
///        `"storage_directory"` or `"bg_cpu_affinity"` on failure.
/// @return The immutable validated config, or the propagated error code.
/// @note Cold path only.
[[nodiscard]] core::Result<ValidatedMetricDaemonConfig>
make_validated_metric_daemon_config(const MetricDaemonConfig& config,
                                    std::string_view* failure_field = nullptr) noexcept;

/// @brief Write the daemon configuration as JSON (cold path).
///
/// @param j Output JSON object with every remaining configuration field.
/// @param config Configuration to serialize.
/// @note Spec `metrics/metrics-daemon`, requirement "MetricsDaemon diagnostics";
///       JSON only (project mandate 10).
void to_json(nlohmann::json& j, const MetricDaemonConfig& config);
/// @brief Parse a daemon configuration from JSON without throwing.
///
/// Values are assembled into a default-constructed configuration first, so
/// fields that are missing or wrongly typed keep their defaults; the assembled
/// value then replaces `out`. Retired HTTP keys are ignored as unknown fields.
///
/// @param j JSON object to read.
/// @param out Destination, replaced by the assembled configuration.
/// @note Spec `metrics/metrics-daemon`, requirement "MetricsDaemon diagnostics".
/// @note Cold-path JSON only (project mandate 10); safe under
///       `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, MetricDaemonConfig& out) noexcept;

} // namespace nexigen::metrics

/// @brief `std::formatter` for `MetricDaemonConfig`, rendering its diagnostics.
///
/// @note Project mandate 11; formatting is cold path only.
template <>
struct std::formatter<nexigen::metrics::MetricDaemonConfig> : std::formatter<std::string_view> {
    /// @brief Format the configuration through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param config Configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::metrics::MetricDaemonConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

/// @brief `std::formatter` for `ValidatedMetricDaemonConfig`.
///
/// @note Project mandate 11; formatting is cold path only.
template <>
struct std::formatter<nexigen::metrics::ValidatedMetricDaemonConfig>
    : std::formatter<std::string_view> {
    /// @brief Format the validated configuration through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param config Validated configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::metrics::ValidatedMetricDaemonConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
