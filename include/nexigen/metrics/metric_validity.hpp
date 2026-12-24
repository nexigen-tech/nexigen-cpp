// nexigen::metrics — MetricValidity enum.
#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_engine.hpp>

namespace nexigen::metrics {

/// @brief Validity classification attached to a harvested `MetricRecord`.
///
/// `Valid` records carry an active payload; `Gap` records describe a bounded
/// interval where observations were lost; `Unavailable` records mark a series
/// whose source could not provide a value. The numeric values are append-only
/// and travel inside the fixed `MetricFrame` layout.
///
/// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Explicit gap and
///       reset frame publication".
enum class MetricValidity : std::uint8_t {
    Valid,       ///< Payload carries a normally harvested observation.
    Gap,         ///< A bounded interval of observations was lost.
    Unavailable, ///< The source could not provide a value.
};

/// @brief Number of `MetricValidity` enumerators.
inline constexpr std::size_t metric_validity_count = 3U;
static_assert(metric_validity_count == static_cast<std::size_t>(MetricValidity::Unavailable) + 1U,
              "metric_validity_count must cover every MetricValidity enumerator");

} // namespace nexigen::metrics

namespace nexigen::core {

/// @brief Vocabulary table mapping `MetricValidity` enumerators to names.
///
/// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Explicit gap and
///       reset frame publication".
template <> struct EnumTraits<nexigen::metrics::MetricValidity> {
    /// @brief One enumerator/name pair of the vocabulary table.
    struct Entry {
        nexigen::metrics::MetricValidity value; ///< Enumerator being named.
        std::string_view name;                  ///< Canonical PascalCase spelling.
    };
    /// @brief Canonical enumerator table, in declaration order.
    static constexpr std::array<Entry, 3> entries{{
        {nexigen::metrics::MetricValidity::Valid, "Valid"},
        {nexigen::metrics::MetricValidity::Gap, "Gap"},
        {nexigen::metrics::MetricValidity::Unavailable, "Unavailable"},
    }};
};

} // namespace nexigen::core

namespace nexigen::metrics {

/// @brief Canonical PascalCase name of a metric-validity value.
///
/// @param value Validity to render.
/// @return Static-storage view; unknown values render `"Unknown"`.
/// @note Project mandate 9; constexpr and allocation-free.
[[nodiscard]] constexpr std::string_view to_string(MetricValidity value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical metric-validity spelling.
///
/// @param name Candidate spelling; exact and case-sensitive.
/// @param out Destination, unchanged on failure.
/// @return `true` when matched.
/// @note Spec `metrics/policy-enums`, requirement "Constexpr policy names".
[[nodiscard]] constexpr bool from_string(std::string_view name, MetricValidity& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief Serialize a validity value as its canonical JSON string.
///
/// @param j Destination JSON value.
/// @param value Validity to serialize.
/// @note Project mandate 10; cold path only.
void to_json(nlohmann::json& j, MetricValidity value);

/// @brief Parse a validity value from JSON without throwing.
///
/// @param j Source JSON value; non-strings and unknown spellings leave `value`
///        unchanged.
/// @param value Destination.
/// @note Project mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, MetricValidity& value) noexcept;

} // namespace nexigen::metrics

/// @brief `std::formatter` for `MetricValidity`, rendering its canonical name.
///
/// @note Project mandate 11; cold path only.
template <>
struct std::formatter<nexigen::metrics::MetricValidity> : std::formatter<std::string_view> {
    /// @brief Format the validity through `to_string()`.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param value Value to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx> auto format(nexigen::metrics::MetricValidity value, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::metrics::to_string(value), ctx);
    }
};
