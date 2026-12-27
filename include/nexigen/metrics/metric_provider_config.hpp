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
struct MetricsSettingsStaging;
} // namespace detail

/// @brief Provider instrument capacities grouped as one immutable policy value.
///
/// Private storage, read-only accessors, a nested `Builder` and a strict static
/// `from_json` factory; the flat JSON keys on the provider JSON remain `max_*`.
///
/// @note Spec `metrics/metric-provider`, requirement "Pre-allocated aligned
///       metric registry".
class MetricCapacityConfig {
public:
    /// @brief Fluent staged construction of an immutable capacity policy.
    class Builder {
    public:
        Builder() = default;
        explicit Builder(const MetricCapacityConfig& seed) noexcept;

        Builder& set_max_meters(std::uint32_t value) noexcept;
        Builder& set_max_counters(std::uint32_t value) noexcept;
        Builder& set_max_gauges(std::uint32_t value) noexcept;
        Builder& set_max_states(std::uint32_t value) noexcept;
        Builder& set_max_statistics(std::uint32_t value) noexcept;
        Builder& set_max_explicit_histograms(std::uint32_t value) noexcept;
        Builder& set_max_exponential_histograms(std::uint32_t value) noexcept;
        Builder& set_max_observable_counters(std::uint32_t value) noexcept;
        [[nodiscard]] core::Result<MetricCapacityConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        std::uint32_t max_meters_{16};
        std::uint32_t max_counters_{64};
        std::uint32_t max_gauges_{64};
        std::uint32_t max_states_{16};
        std::uint32_t max_statistics_{32};
        std::uint32_t max_explicit_histograms_{16};
        std::uint32_t max_exponential_histograms_{8};
        std::uint32_t max_observable_counters_{64};

        friend class MetricCapacityConfig;
    };

    MetricCapacityConfig() noexcept = default;
    MetricCapacityConfig(const MetricCapacityConfig&) = default;
    MetricCapacityConfig& operator=(const MetricCapacityConfig&) = default;
    MetricCapacityConfig(MetricCapacityConfig&&) noexcept = default;
    MetricCapacityConfig& operator=(MetricCapacityConfig&&) noexcept = default;

    /// @brief Parse and validate a capacity policy document (cold path).
    [[nodiscard]] static core::Result<MetricCapacityConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Meter capacity.
    [[nodiscard]] std::uint32_t max_meters() const noexcept { return max_meters_; }
    /// @brief Counter capacity.
    [[nodiscard]] std::uint32_t max_counters() const noexcept { return max_counters_; }
    /// @brief Gauge capacity.
    [[nodiscard]] std::uint32_t max_gauges() const noexcept { return max_gauges_; }
    /// @brief State-gauge capacity.
    [[nodiscard]] std::uint32_t max_states() const noexcept { return max_states_; }
    /// @brief Descriptive-statistics capacity.
    [[nodiscard]] std::uint32_t max_statistics() const noexcept { return max_statistics_; }
    /// @brief Explicit-histogram capacity.
    [[nodiscard]] std::uint32_t max_explicit_histograms() const noexcept {
        return max_explicit_histograms_;
    }
    /// @brief Exponential-histogram capacity.
    [[nodiscard]] std::uint32_t max_exponential_histograms() const noexcept {
        return max_exponential_histograms_;
    }
    /// @brief Observable-counter capacity.
    [[nodiscard]] std::uint32_t max_observable_counters() const noexcept {
        return max_observable_counters_;
    }

    /// @brief Render the capacity policy as a cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const;

    /// @brief Return a copy with `max_meters_` replaced (immutable update helper).
    [[nodiscard]] MetricCapacityConfig with_max_meters(std::uint32_t value) const noexcept {
        MetricCapacityConfig out = *this;
        out.max_meters_ = value;
        return out;
    }
    /// @brief Return a copy with `max_counters_` replaced (immutable update helper).
    [[nodiscard]] MetricCapacityConfig with_max_counters(std::uint32_t value) const noexcept {
        MetricCapacityConfig out = *this;
        out.max_counters_ = value;
        return out;
    }
    /// @brief Return a copy with `max_gauges_` replaced (immutable update helper).
    [[nodiscard]] MetricCapacityConfig with_max_gauges(std::uint32_t value) const noexcept {
        MetricCapacityConfig out = *this;
        out.max_gauges_ = value;
        return out;
    }
    /// @brief Return a copy with `max_states_` replaced (immutable update helper).
    [[nodiscard]] MetricCapacityConfig with_max_states(std::uint32_t value) const noexcept {
        MetricCapacityConfig out = *this;
        out.max_states_ = value;
        return out;
    }
    /// @brief Return a copy with `max_statistics_` replaced (immutable update helper).
    [[nodiscard]] MetricCapacityConfig with_max_statistics(std::uint32_t value) const noexcept {
        MetricCapacityConfig out = *this;
        out.max_statistics_ = value;
        return out;
    }
    /// @brief Return a copy with `max_explicit_histograms_` replaced (immutable update helper).
    [[nodiscard]] MetricCapacityConfig
    with_max_explicit_histograms(std::uint32_t value) const noexcept {
        MetricCapacityConfig out = *this;
        out.max_explicit_histograms_ = value;
        return out;
    }
    /// @brief Return a copy with `max_exponential_histograms_` replaced (immutable update helper).
    [[nodiscard]] MetricCapacityConfig
    with_max_exponential_histograms(std::uint32_t value) const noexcept {
        MetricCapacityConfig out = *this;
        out.max_exponential_histograms_ = value;
        return out;
    }
    /// @brief Return a copy with `max_observable_counters_` replaced (immutable update helper).
    [[nodiscard]] MetricCapacityConfig
    with_max_observable_counters(std::uint32_t value) const noexcept {
        MetricCapacityConfig out = *this;
        out.max_observable_counters_ = value;
        return out;
    }

private:
    std::uint32_t max_meters_{16};
    std::uint32_t max_counters_{64};
    std::uint32_t max_gauges_{64};
    std::uint32_t max_states_{16};
    std::uint32_t max_statistics_{32};
    std::uint32_t max_explicit_histograms_{16};
    std::uint32_t max_exponential_histograms_{8};
    std::uint32_t max_observable_counters_{64};

    friend class Builder;
    friend struct detail::MetricsSettingsStaging;
};

/// @brief Free diagnostic helper mirroring `MetricCapacityConfig::to_string()`.
[[nodiscard]] inline std::string to_string(const MetricCapacityConfig& capacity) {
    return capacity.to_string();
}

/// @brief Write the capacity policy as flat `max_*` JSON keys (cold path).
void to_json(nlohmann::json& j, const MetricCapacityConfig& capacity);

/// @brief Immutable validated provider configuration.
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
template <>
struct std::formatter<nexigen::metrics::ValidatedMetricProviderConfig>
    : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::metrics::ValidatedMetricProviderConfig& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
