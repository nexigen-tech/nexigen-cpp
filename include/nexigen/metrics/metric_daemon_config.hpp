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

/// @brief Immutable validated metrics-daemon configuration.
///
/// Constructible through the nested `Builder` or validated `from_json` (the
/// former raw `MetricDaemonConfig` DTO is removed, ADR 0120). All fields are
/// private with read-only accessors consumed by `nexigen-metricsd`.
class ValidatedMetricDaemonConfig {
public:
    /// @brief Fluent staged construction of an immutable daemon configuration.
    class Builder {
    public:
        Builder() = default;

        Builder& set_service_name(std::string value) noexcept;
        Builder& set_storage_directory(std::string value) noexcept;
        Builder& set_max_storage_mb(std::uint64_t value) noexcept;
        Builder& set_batch_flush_interval_ms(std::uint32_t value) noexcept;
        Builder& set_max_metrics(std::uint32_t value) noexcept;
        Builder& set_bg_cpu_affinity(nexigen::runtime::ThreadSpec value) noexcept;
        [[nodiscard]] core::Result<ValidatedMetricDaemonConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        std::string service_name_{com::run_scoped_service("Metrics", "Nexigen/Metrics/nexigen")};
        std::string storage_directory_{"/var/log/nexigen/metrics"};
        std::uint64_t max_storage_mb_{50};
        std::uint32_t batch_flush_interval_ms_{500};
        std::uint32_t max_metrics_{256};
        nexigen::runtime::ThreadSpec bg_cpu_affinity_{};

        friend class ValidatedMetricDaemonConfig;
    };

    ValidatedMetricDaemonConfig(const ValidatedMetricDaemonConfig&) = default;
    ValidatedMetricDaemonConfig& operator=(const ValidatedMetricDaemonConfig&) = default;
    ValidatedMetricDaemonConfig(ValidatedMetricDaemonConfig&&) noexcept = default;
    ValidatedMetricDaemonConfig& operator=(ValidatedMetricDaemonConfig&&) noexcept = default;

    /// @brief Parse and validate a daemon configuration from JSON (cold path).
    [[nodiscard]] static core::Result<ValidatedMetricDaemonConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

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
    /// @return The same field order and spelling as the historical config diagnostic.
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

    friend class Builder;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedMetricDaemonConfig::to_string()`.
///
/// @param config Validated configuration to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const ValidatedMetricDaemonConfig& config) {
    return config.to_string();
}

/// @brief Write the validated daemon configuration as JSON (cold path).
void to_json(nlohmann::json& j, const ValidatedMetricDaemonConfig& config);

} // namespace nexigen::metrics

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
