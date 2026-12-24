// nexigen::tools::probe — GpuMetric L2 metric vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::tools::probe {

/// @brief GpuMetric L2 metric enumerator.
enum class GpuMetric : std::uint8_t {
    UtilizationPercent, ///< utilization percent.
    MemoryUsedBytes,    ///< memory used bytes.
    MemoryTotalBytes,   ///< memory total bytes.
    TemperatureCelsius, ///< temperature Celsius.
    PowerWatts,         ///< power watts.
};

/// @brief Canonical name of a GpuMetric enumerator.
/// @param value Enumerator to render.
/// @return Static-storage name.
[[nodiscard]] constexpr std::string_view to_string(GpuMetric value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical GpuMetric name.
/// @param name Spelling to parse.
/// @param out Destination, unchanged on failure.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, GpuMetric& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer emitting the canonical string.
/// @param j Destination value.
/// @param value Enumerator to serialize.
void to_json(nlohmann::json& j, GpuMetric value);

/// @brief ADL JSON reader, non-throwing and leave-on-failure.
/// @param j Source value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, GpuMetric& value) noexcept;

/// @brief Stable metric name used in series labels/catalog.
/// @param value Metric enumerator.
/// @return Static metric name.
[[nodiscard]] std::string_view metric_name(GpuMetric value) noexcept;

/// @brief Unit string for a metric.
/// @param value Metric enumerator.
/// @return Static unit string.
[[nodiscard]] std::string_view metric_unit(GpuMetric value) noexcept;

} // namespace nexigen::tools::probe

namespace nexigen::core {
/// @brief Vocabulary table for `nexigen::tools::probe::GpuMetric`.
template <> struct EnumTraits<nexigen::tools::probe::GpuMetric> {
    /// @brief One table row.
    struct Entry {
        nexigen::tools::probe::GpuMetric value;
        std::string_view name;
    };
    /// @brief Rows in declaration order.
    static constexpr std::array<Entry, 5> entries{{
        {nexigen::tools::probe::GpuMetric::UtilizationPercent, "UtilizationPercent"},
        {nexigen::tools::probe::GpuMetric::MemoryUsedBytes, "MemoryUsedBytes"},
        {nexigen::tools::probe::GpuMetric::MemoryTotalBytes, "MemoryTotalBytes"},
        {nexigen::tools::probe::GpuMetric::TemperatureCelsius, "TemperatureCelsius"},
        {nexigen::tools::probe::GpuMetric::PowerWatts, "PowerWatts"},
    }};
    /// @brief Fallback name.
    static constexpr std::string_view fallback = "Unknown";
};
} // namespace nexigen::core
