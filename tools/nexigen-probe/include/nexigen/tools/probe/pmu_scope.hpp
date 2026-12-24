// nexigen::tools::probe — PmuScope L2 metric vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::tools::probe {

/// @brief PmuScope L2 metric enumerator.
enum class PmuScope : std::uint8_t {
    Cpu,     ///< per-CPU scope.
    Cgroup,  ///< per-cgroup scope.
    Process, ///< per-process scope.
};

/// @brief Canonical name of a PmuScope enumerator.
/// @param value Enumerator to render.
/// @return Static-storage name.
[[nodiscard]] constexpr std::string_view to_string(PmuScope value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical PmuScope name.
/// @param name Spelling to parse.
/// @param out Destination, unchanged on failure.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, PmuScope& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer emitting the canonical string.
/// @param j Destination value.
/// @param value Enumerator to serialize.
void to_json(nlohmann::json& j, PmuScope value);

/// @brief ADL JSON reader, non-throwing and leave-on-failure.
/// @param j Source value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, PmuScope& value) noexcept;

/// @brief Stable metric name used in series labels/catalog.
/// @param value Metric enumerator.
/// @return Static metric name.
[[nodiscard]] std::string_view metric_name(PmuScope value) noexcept;

/// @brief Unit string for a metric.
/// @param value Metric enumerator.
/// @return Static unit string.
[[nodiscard]] std::string_view metric_unit(PmuScope value) noexcept;

} // namespace nexigen::tools::probe

namespace nexigen::core {
/// @brief Vocabulary table for `nexigen::tools::probe::PmuScope`.
template <> struct EnumTraits<nexigen::tools::probe::PmuScope> {
    /// @brief One table row.
    struct Entry {
        nexigen::tools::probe::PmuScope value;
        std::string_view name;
    };
    /// @brief Rows in declaration order.
    static constexpr std::array<Entry, 3> entries{{
        {nexigen::tools::probe::PmuScope::Cpu, "Cpu"},
        {nexigen::tools::probe::PmuScope::Cgroup, "Cgroup"},
        {nexigen::tools::probe::PmuScope::Process, "Process"},
    }};
    /// @brief Fallback name.
    static constexpr std::string_view fallback = "Unknown";
};
} // namespace nexigen::core
