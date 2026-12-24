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

/// @brief Provider configuration: collection period, background pool, and capacities.
///
/// A zero `collect_interval` disables the background harvester, leaving
/// `collect_now()` as the only trigger. `background_cpus` is the app-level pool
/// applied once at startup; it carries affinity only. Capacities are reserved
/// once at initialization, so the registry never grows during recording or
/// harvesting. The type is a plain value aggregate; the provider copies it at
/// construction.
///
/// @note Spec `metrics/metric-provider`, requirement "Background harvesting and
///       collection period".
/// @note Spec `metrics/metric-provider`, requirement "Pre-allocated aligned
///       metric registry".
struct MetricProviderConfig {
    std::chrono::nanoseconds collect_interval{0}; ///< Harvest period; zero disables.
    /// Background core pool for the harvester; empty inherits the app placement.
    nexigen::runtime::CpuSet background_cpus{};
    std::uint32_t max_meters{16};                ///< Meter capacity.
    std::uint32_t max_counters{64};              ///< Counter capacity.
    std::uint32_t max_gauges{64};                ///< Gauge capacity.
    std::uint32_t max_states{16};                ///< State-gauge capacity.
    std::uint32_t max_statistics{32};            ///< Descriptive-statistics capacity.
    std::uint32_t max_explicit_histograms{16};   ///< Explicit-histogram capacity.
    std::uint32_t max_exponential_histograms{8}; ///< Exponential-histogram capacity.
    std::uint32_t max_observable_counters{64};   ///< Observable-counter capacity.
    /// @brief Deliver every registered metric in every batch (default `true`).
    ///
    /// When `false`, change-detection publishing is enabled: a harvest omits
    /// instruments whose value has not changed since the previous batch and
    /// reports the omitted count.
    /// @note Spec `metrics/metric-provider`, requirement "Harvest
    ///       change-detection publishing".
    bool publish_unchanged{true};

    /// @brief Maximum instruments the configuration may request of one kind.
    static constexpr std::uint32_t max_instruments_per_kind{65'536U};

    /// @brief Validate the capacity fields before the provider allocates.
    ///
    /// Rejects a per-kind capacity above `max_instruments_per_kind`, a
    /// record-count total that does not fit `std::uint32_t`, and a computed
    /// registry block above `detail::max_registry_block_bytes` (1 GiB). The
    /// block size reuses the provider's own kind table and alignment, so
    /// validation and allocation cannot disagree.
    ///
    /// @return `Ok` when the capacities are usable; otherwise
    ///         `core::ErrorCode::InvalidArgument`.
    /// @note Spec `metrics/metric-provider`, requirement "Provider configuration
    ///       is validated before allocation".
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Render the configuration as a cold-path diagnostic string.
    ///
    /// @return Text describing the interval, background pool, and capacities.
    /// @note Spec `metrics/metric-provider`, requirement "Provider configuration
    ///       serialization"; diagnostic only (project mandate 9).
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic helper mirroring `MetricProviderConfig::to_string()`.
///
/// @param config Configuration to render.
/// @return The same text the member returns.
/// @note Spec `metrics/metric-provider`, requirement "Provider configuration
///       serialization"; diagnostic only (project mandate 9).
[[nodiscard]] std::string to_string(const MetricProviderConfig& config);

namespace detail {

/// @brief Exact registry block bytes a configuration would request.
///
/// Uses the same per-kind descriptor table and alignment as the provider, so
/// `MetricProviderConfig::validate()` can reject a configuration that would
/// exceed the documented block ceiling before any allocation.
///
/// @param config Configuration to measure.
/// @return Aligned byte count for the complete registry block.
/// @note Spec `metrics/metric-provider`, requirement "Provider configuration is
///       validated before allocation".
[[nodiscard]] std::uint64_t registry_block_bytes(const MetricProviderConfig& config) noexcept;

} // namespace detail

/// @brief Write the provider configuration as JSON (cold path).
///
/// @param j Output JSON object with the interval in nanoseconds, the background
///        CPU set, and every capacity.
/// @param config Configuration to serialize.
/// @note Spec `metrics/metric-provider`, requirement "Provider configuration
///       serialization"; JSON only (project mandate 10).
void to_json(nlohmann::json& j, const MetricProviderConfig& config);
/// @brief Parse a provider configuration from JSON without throwing.
///
/// Reads numeric fields with type checks, clamps `collect_interval_ns` to a
/// representable `std::chrono::nanoseconds` range, and leaves unspecified
/// capacities unchanged. Legacy placement inputs are ignored.
///
/// @param j JSON object to read.
/// @param out Destination, fields updated independently.
/// @note Spec `metrics/snapshot-format`, requirement "MetricProviderConfig
///       deserialization uses safe nlohmann accessors".
/// @note Cold-path JSON only (project mandate 10); safe under
///       `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, MetricProviderConfig& out) noexcept;

} // namespace nexigen::metrics

/// @brief `std::formatter` for `MetricProviderConfig`, rendering its diagnostics.
///
/// @note Project mandate 11; formatting is cold path only.
template <>
struct std::formatter<nexigen::metrics::MetricProviderConfig> : std::formatter<std::string_view> {
    /// @brief Format the configuration through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param value Configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::metrics::MetricProviderConfig& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
