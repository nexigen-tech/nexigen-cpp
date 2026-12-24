// nexigen::tools::probe — NvmeMetric L2 metric vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::tools::probe {

/// @brief NvmeMetric L2 metric enumerator.
enum class NvmeMetric : std::uint8_t {
    DataUnitsRead,      ///< data units read.
    DataUnitsWritten,   ///< data units written.
    HostReadCommands,   ///< host read commands.
    HostWriteCommands,  ///< host write commands.
    TemperatureCelsius, ///< temperature in Celsius.
    PercentageUsed,     ///< percentage used.
    MediaErrors,        ///< media errors.
    CriticalWarning,    ///< critical warning.
};

/// @brief Canonical name of a NvmeMetric enumerator.
/// @param value Enumerator to render.
/// @return Static-storage name.
[[nodiscard]] constexpr std::string_view to_string(NvmeMetric value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical NvmeMetric name.
/// @param name Spelling to parse.
/// @param out Destination, unchanged on failure.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, NvmeMetric& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer emitting the canonical string.
/// @param j Destination value.
/// @param value Enumerator to serialize.
void to_json(nlohmann::json& j, NvmeMetric value);

/// @brief ADL JSON reader, non-throwing and leave-on-failure.
/// @param j Source value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, NvmeMetric& value) noexcept;

/// @brief Stable metric name used in series labels/catalog.
/// @param value Metric enumerator.
/// @return Static metric name.
[[nodiscard]] std::string_view metric_name(NvmeMetric value) noexcept;

/// @brief Unit string for a metric.
/// @param value Metric enumerator.
/// @return Static unit string.
[[nodiscard]] std::string_view metric_unit(NvmeMetric value) noexcept;

} // namespace nexigen::tools::probe

namespace nexigen::core {
/// @brief Vocabulary table for `nexigen::tools::probe::NvmeMetric`.
template <> struct EnumTraits<nexigen::tools::probe::NvmeMetric> {
    /// @brief One table row.
    struct Entry {
        nexigen::tools::probe::NvmeMetric value;
        std::string_view name;
    };
    /// @brief Rows in declaration order.
    static constexpr std::array<Entry, 8> entries{{
        {nexigen::tools::probe::NvmeMetric::DataUnitsRead, "DataUnitsRead"},
        {nexigen::tools::probe::NvmeMetric::DataUnitsWritten, "DataUnitsWritten"},
        {nexigen::tools::probe::NvmeMetric::HostReadCommands, "HostReadCommands"},
        {nexigen::tools::probe::NvmeMetric::HostWriteCommands, "HostWriteCommands"},
        {nexigen::tools::probe::NvmeMetric::TemperatureCelsius, "TemperatureCelsius"},
        {nexigen::tools::probe::NvmeMetric::PercentageUsed, "PercentageUsed"},
        {nexigen::tools::probe::NvmeMetric::MediaErrors, "MediaErrors"},
        {nexigen::tools::probe::NvmeMetric::CriticalWarning, "CriticalWarning"},
    }};
    /// @brief Fallback name.
    static constexpr std::string_view fallback = "Unknown";
};
} // namespace nexigen::core
