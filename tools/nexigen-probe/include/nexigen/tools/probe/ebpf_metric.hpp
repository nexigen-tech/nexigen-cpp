// nexigen::tools::probe — EbpfMetric L2 metric vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::tools::probe {

/// @brief EbpfMetric L2 metric enumerator.
enum class EbpfMetric : std::uint8_t {
    NetworkRxBytes,  ///< cgroup network receive bytes.
    NetworkTxBytes,  ///< cgroup network transmit bytes.
    BlockReadBytes,  ///< cgroup block read bytes.
    BlockWriteBytes, ///< cgroup block write bytes.
    OffCpuNs,        ///< cgroup off-CPU nanoseconds.
};

/// @brief Canonical name of a EbpfMetric enumerator.
/// @param value Enumerator to render.
/// @return Static-storage name.
[[nodiscard]] constexpr std::string_view to_string(EbpfMetric value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical EbpfMetric name.
/// @param name Spelling to parse.
/// @param out Destination, unchanged on failure.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, EbpfMetric& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer emitting the canonical string.
/// @param j Destination value.
/// @param value Enumerator to serialize.
void to_json(nlohmann::json& j, EbpfMetric value);

/// @brief ADL JSON reader, non-throwing and leave-on-failure.
/// @param j Source value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, EbpfMetric& value) noexcept;

/// @brief Stable metric name used in series labels/catalog.
/// @param value Metric enumerator.
/// @return Static metric name.
[[nodiscard]] std::string_view metric_name(EbpfMetric value) noexcept;

/// @brief Unit string for a metric.
/// @param value Metric enumerator.
/// @return Static unit string.
[[nodiscard]] std::string_view metric_unit(EbpfMetric value) noexcept;

} // namespace nexigen::tools::probe

namespace nexigen::core {
/// @brief Vocabulary table for `nexigen::tools::probe::EbpfMetric`.
template <> struct EnumTraits<nexigen::tools::probe::EbpfMetric> {
    /// @brief One table row.
    struct Entry {
        nexigen::tools::probe::EbpfMetric value;
        std::string_view name;
    };
    /// @brief Rows in declaration order.
    static constexpr std::array<Entry, 5> entries{{
        {nexigen::tools::probe::EbpfMetric::NetworkRxBytes, "NetworkRxBytes"},
        {nexigen::tools::probe::EbpfMetric::NetworkTxBytes, "NetworkTxBytes"},
        {nexigen::tools::probe::EbpfMetric::BlockReadBytes, "BlockReadBytes"},
        {nexigen::tools::probe::EbpfMetric::BlockWriteBytes, "BlockWriteBytes"},
        {nexigen::tools::probe::EbpfMetric::OffCpuNs, "OffCpuNs"},
    }};
    /// @brief Fallback name.
    static constexpr std::string_view fallback = "Unknown";
};
} // namespace nexigen::core
