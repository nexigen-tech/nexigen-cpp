// nexigen::metrics — per-kind registry descriptor table (detail).
//
// One row per `MetricKind`, indexed by the enum value, pairs the worst-case
// object size with the configuration field that caps it. The provider's layout
// computation and `ValidatedMetricProviderConfig` builder/factory validation both use this table,
// so the bytes validation measures are exactly the bytes allocation reserves.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include <nexigen/metrics/detail/layout.hpp>
#include <nexigen/metrics/detail/registry_slot.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>
#include <nexigen/metrics/metric_record.hpp>

namespace nexigen::metrics {

class Meter;

namespace detail {

/// @brief Per-kind registry descriptor: object budget and configured capacity.
///
/// One row per `MetricKind`, indexed by the enum value, so the object size and
/// the configuration field can never drift into different orders.
struct KindInfo {
    std::size_t object_size{0}; ///< Worst-case bytes of one kind object.
    /// Capacity accessor capping this kind.
    std::uint32_t (MetricCapacityConfig::*capacity)() const noexcept {nullptr};
};

/// @brief The single kind descriptor table, in `MetricKind` enum order.
inline constexpr std::array<KindInfo, metric_kind_count> kKindInfo{{
    {max_counter_size, &MetricCapacityConfig::max_counters},
    {max_gauge_size, &MetricCapacityConfig::max_gauges},
    {max_statistics_size, &MetricCapacityConfig::max_statistics},
    {max_explicit_histogram_size, &MetricCapacityConfig::max_explicit_histograms},
    {max_exponential_histogram_size, &MetricCapacityConfig::max_exponential_histograms},
    {max_state_size, &MetricCapacityConfig::max_states},
    {max_observable_counter_size, &MetricCapacityConfig::max_observable_counters},
}};
static_assert(kKindInfo.size() == metric_kind_count,
              "the kind descriptor table must cover every MetricKind");

/// @brief Aligned registry block bytes for the given per-kind capacities.
///
/// Shared by `ValidatedMetricProviderConfig` builder/factory validation and the provider
/// constructor so the validation and the allocation can never disagree.
///
/// @param capacities Per-kind capacities in enum order.
/// @param record_capacity Total harvest record count.
/// @param max_meters Meter capacity.
/// @return Aligned byte count (fits `std::uint64_t` for every accepted config).
[[nodiscard]] inline std::uint64_t
layout_bytes(const std::array<std::uint32_t, metric_kind_count>& capacities,
             std::uint64_t record_capacity, std::uint32_t max_meters) noexcept {
    std::uint64_t total = 0U;
    for (std::size_t i = 0; i < metric_kind_count; ++i) {
        const std::size_t capacity = static_cast<std::size_t>(capacities[i]);
        total += align_up(capacity * sizeof(SlotMeta));
        total += align_up(capacity * kKindInfo[i].object_size);
    }
    total += align_up(static_cast<std::size_t>(max_meters) * sizeof(Meter*));
    total += align_up(static_cast<std::size_t>(max_meters) * max_meter_size);
    total += align_up(static_cast<std::size_t>(record_capacity) * sizeof(MetricRecord));
    total += align_up(static_cast<std::size_t>(record_capacity) * sizeof(std::uint32_t));
    return total;
}

/// @brief Exact registry block bytes a configuration would request.
///
/// Uses the same per-kind descriptor table and alignment as the provider, so
/// `ValidatedMetricProviderConfig` builder/factory validation can reject a configuration that would
/// exceed the documented block ceiling before any allocation.
///
/// @param config Configuration to measure.
/// @return Aligned byte count for the complete registry block.
[[nodiscard]] inline std::uint64_t
registry_block_bytes(const MetricCapacityConfig& capacity) noexcept {
    std::array<std::uint32_t, metric_kind_count> capacities{};
    std::uint64_t records = 0U;
    for (std::size_t i = 0; i < metric_kind_count; ++i) {
        capacities[i] = (capacity.*(kKindInfo[i].capacity))();
        records += capacities[i];
    }
    return layout_bytes(capacities, records, capacity.max_meters());
}

} // namespace detail
} // namespace nexigen::metrics
