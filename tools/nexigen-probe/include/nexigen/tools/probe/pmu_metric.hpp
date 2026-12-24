// nexigen::tools::probe — PmuMetric L2 metric vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::tools::probe {

/// @brief PmuMetric L2 metric enumerator.
enum class PmuMetric : std::uint8_t {
    L1dReferences,      ///< L1D read references.
    L1dMisses,          ///< L1D read misses.
    LlcReferences,      ///< LLC read references.
    LlcMisses,          ///< LLC read misses.
    BranchInstructions, ///< branch instructions.
    BranchMisses,       ///< branch misses.
    Cycles,             ///< CPU cycles.
    Instructions,       ///< instructions.
};

/// @brief Canonical name of a PmuMetric enumerator.
/// @param value Enumerator to render.
/// @return Static-storage name.
[[nodiscard]] constexpr std::string_view to_string(PmuMetric value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical PmuMetric name.
/// @param name Spelling to parse.
/// @param out Destination, unchanged on failure.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, PmuMetric& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer emitting the canonical string.
/// @param j Destination value.
/// @param value Enumerator to serialize.
void to_json(nlohmann::json& j, PmuMetric value);

/// @brief ADL JSON reader, non-throwing and leave-on-failure.
/// @param j Source value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, PmuMetric& value) noexcept;

/// @brief Stable metric name used in series labels/catalog.
/// @param value Metric enumerator.
/// @return Static metric name.
[[nodiscard]] std::string_view metric_name(PmuMetric value) noexcept;

/// @brief Unit string for a metric.
/// @param value Metric enumerator.
/// @return Static unit string.
[[nodiscard]] std::string_view metric_unit(PmuMetric value) noexcept;

} // namespace nexigen::tools::probe

namespace nexigen::core {
/// @brief Vocabulary table for `nexigen::tools::probe::PmuMetric`.
template <> struct EnumTraits<nexigen::tools::probe::PmuMetric> {
    /// @brief One table row.
    struct Entry {
        nexigen::tools::probe::PmuMetric value;
        std::string_view name;
    };
    /// @brief Rows in declaration order.
    static constexpr std::array<Entry, 8> entries{{
        {nexigen::tools::probe::PmuMetric::L1dReferences, "L1dReferences"},
        {nexigen::tools::probe::PmuMetric::L1dMisses, "L1dMisses"},
        {nexigen::tools::probe::PmuMetric::LlcReferences, "LlcReferences"},
        {nexigen::tools::probe::PmuMetric::LlcMisses, "LlcMisses"},
        {nexigen::tools::probe::PmuMetric::BranchInstructions, "BranchInstructions"},
        {nexigen::tools::probe::PmuMetric::BranchMisses, "BranchMisses"},
        {nexigen::tools::probe::PmuMetric::Cycles, "Cycles"},
        {nexigen::tools::probe::PmuMetric::Instructions, "Instructions"},
    }};
    /// @brief Fallback name.
    static constexpr std::string_view fallback = "Unknown";
};
} // namespace nexigen::core
