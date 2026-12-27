// nexigen::metrics — provider configuration (design D14; spec
// metrics/metric-provider).
#pragma once

#include <chrono>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/metrics/metric_kind.hpp>

namespace nexigen::metrics {

namespace detail {
class MetricProviderImpl;
} // namespace detail

/// @brief Provider instrument capacities grouped as one policy value.
///
/// Each field caps one instrument kind (or the meter table for `max_meters`).
/// The registry reserves these slots once at initialization; the flat JSON
/// keys on the provider JSON remain `max_*` and map to this nested policy.
///
/// @note Spec `metrics/metric-provider`, requirement "Pre-allocated aligned
///       metric registry".
struct MetricCapacityConfig {
    std::uint32_t max_meters{16};                ///< Meter capacity.
    std::uint32_t max_counters{64};              ///< Counter capacity.
    std::uint32_t max_gauges{64};                ///< Gauge capacity.
    std::uint32_t max_states{16};                ///< State-gauge capacity.
    std::uint32_t max_statistics{32};            ///< Descriptive-statistics capacity.
    std::uint32_t max_explicit_histograms{16};   ///< Explicit-histogram capacity.
    std::uint32_t max_exponential_histograms{8}; ///< Exponential-histogram capacity.
    std::uint32_t max_observable_counters{64};   ///< Observable-counter capacity.

    /// @brief Render the capacity policy as a cold-path diagnostic string.
    ///
    /// @return Text naming every capacity field and value.
    /// @note Project mandate 9; diagnostic only.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic helper mirroring `MetricCapacityConfig::to_string()`.
///
/// @param capacity Capacity policy to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const MetricCapacityConfig& capacity) {
    return capacity.to_string();
}

/// @brief Immutable validated provider configuration.
///
/// Constructible through the nested `Builder`, validated `from_json` or the
/// `make_validated_metric_provider_config()` settings factory (the former raw
/// `MetricProviderConfig` DTO is removed, ADR 0120). Every field is stored
/// privately and exposed through read-only accessors; the provider initialized
/// from this value uses the accessors without re-running config invariants.
class ValidatedMetricProviderConfig {
public:
    /// @brief Maximum instruments one config may request of one kind.
    static constexpr std::uint32_t max_instruments_per_kind{65536U};

    /// @brief Fluent staged construction of an immutable provider configuration.
    class Builder {
    public:
        Builder() = default;

        Builder& set_collect_interval(std::chrono::nanoseconds value) noexcept;
        Builder& set_background_cpus(nexigen::runtime::CpuSet value) noexcept;
        Builder& set_capacity(MetricCapacityConfig value) noexcept;
        Builder& set_publish_unchanged(bool value) noexcept;
        [[nodiscard]] core::Result<ValidatedMetricProviderConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        std::chrono::nanoseconds collect_interval_{0};
        nexigen::runtime::CpuSet background_cpus_{};
        MetricCapacityConfig capacity_{};
        bool publish_unchanged_{true};

        friend class ValidatedMetricProviderConfig;
    };

    ValidatedMetricProviderConfig(const ValidatedMetricProviderConfig&) = default;
    ValidatedMetricProviderConfig& operator=(const ValidatedMetricProviderConfig&) = default;
    ValidatedMetricProviderConfig(ValidatedMetricProviderConfig&&) noexcept = default;
    ValidatedMetricProviderConfig& operator=(ValidatedMetricProviderConfig&&) noexcept = default;

    /// @brief Parse and validate a provider configuration from JSON (cold path).
    [[nodiscard]] static core::Result<ValidatedMetricProviderConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Validated collection interval; zero disables background harvesting.
    [[nodiscard]] std::chrono::nanoseconds collect_interval() const noexcept {
        return collect_interval_;
    }
    /// @brief Validated background CPU set.
    [[nodiscard]] const nexigen::runtime::CpuSet& background_cpus() const noexcept {
        return background_cpus_;
    }
    /// @brief Validated grouped capacity policy.
    [[nodiscard]] const MetricCapacityConfig& capacity() const noexcept { return capacity_; }
    /// @brief Validated change-detection publish flag.
    [[nodiscard]] bool publish_unchanged() const noexcept { return publish_unchanged_; }

    /// @brief Cold-path diagnostic rendering of every validated field.
    ///
    /// @return The same field order and spelling as the historical provider config.
    /// @note Project mandate 9; the body lives in `metric_provider_config.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedMetricProviderConfig() noexcept = default;

    std::chrono::nanoseconds collect_interval_{};
    nexigen::runtime::CpuSet background_cpus_{};
    MetricCapacityConfig capacity_{};
    bool publish_unchanged_{true};

    friend class Builder;
    friend class detail::MetricProviderImpl;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedMetricProviderConfig::to_string()`.
///
/// @param config Validated configuration to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const ValidatedMetricProviderConfig& config) {
    return config.to_string();
}

namespace detail {

/// @brief Exact registry block bytes a configuration would request.
[[nodiscard]] std::uint64_t
registry_block_bytes(const ValidatedMetricProviderConfig& config) noexcept;

} // namespace detail

/// @brief Write the validated provider configuration as JSON (cold path).
void to_json(nlohmann::json& j, const ValidatedMetricProviderConfig& config);

} // namespace nexigen::metrics

/// @brief `std::formatter` for `ValidatedMetricProviderConfig`.
///
/// @note Project mandate 11; formatting is cold path only.
template <>
struct std::formatter<nexigen::metrics::ValidatedMetricProviderConfig>
    : std::formatter<std::string_view> {
    /// @brief Format the validated configuration through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param value Validated configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::metrics::ValidatedMetricProviderConfig& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
