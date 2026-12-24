// nexigen::tools::probe — ResctrlMetric L2 metric vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::tools::probe {

/// @brief ResctrlMetric L2 metric enumerator.
enum class ResctrlMetric : std::uint8_t {
    LlcOccupancyBytes, ///< L3 occupancy in bytes.
    MbmTotalBytes,     ///< total memory bandwidth bytes.
    MbmLocalBytes,     ///< local memory bandwidth bytes.
};

/// @brief Canonical name of a ResctrlMetric enumerator.
/// @param value Enumerator to render.
/// @return Static-storage name.
[[nodiscard]] constexpr std::string_view to_string(ResctrlMetric value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical ResctrlMetric name.
/// @param name Spelling to parse.
/// @param out Destination, unchanged on failure.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, ResctrlMetric& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer emitting the canonical string.
/// @param j Destination value.
/// @param value Enumerator to serialize.
void to_json(nlohmann::json& j, ResctrlMetric value);

/// @brief ADL JSON reader, non-throwing and leave-on-failure.
/// @param j Source value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ResctrlMetric& value) noexcept;

/// @brief Stable metric name used in series labels/catalog.
/// @param value Metric enumerator.
/// @return Static metric name.
[[nodiscard]] std::string_view metric_name(ResctrlMetric value) noexcept;

/// @brief Unit string for a metric.
/// @param value Metric enumerator.
/// @return Static unit string.
[[nodiscard]] std::string_view metric_unit(ResctrlMetric value) noexcept;

} // namespace nexigen::tools::probe

namespace nexigen::core {
/// @brief Vocabulary table for `nexigen::tools::probe::ResctrlMetric`.
template <> struct EnumTraits<nexigen::tools::probe::ResctrlMetric> {
    /// @brief One table row.
    struct Entry {
        nexigen::tools::probe::ResctrlMetric value;
        std::string_view name;
    };
    /// @brief Rows in declaration order.
    static constexpr std::array<Entry, 3> entries{{
        {nexigen::tools::probe::ResctrlMetric::LlcOccupancyBytes, "LlcOccupancyBytes"},
        {nexigen::tools::probe::ResctrlMetric::MbmTotalBytes, "MbmTotalBytes"},
        {nexigen::tools::probe::ResctrlMetric::MbmLocalBytes, "MbmLocalBytes"},
    }};
    /// @brief Fallback name.
    static constexpr std::string_view fallback = "Unknown";
};
} // namespace nexigen::core
