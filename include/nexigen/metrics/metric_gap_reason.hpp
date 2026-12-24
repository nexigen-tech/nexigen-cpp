// nexigen::metrics — MetricGapReason enum.
#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_engine.hpp>

namespace nexigen::metrics {

/// @brief Reason carried by a gap or unavailable `MetricRecord`.
///
/// The generic vocabulary is independent of any probe protocol: bridges map
/// probe-specific failures onto these values. Numeric values are append-only
/// and wire-stable.
///
/// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Explicit gap and
///       reset frame publication".
enum class MetricGapReason : std::uint8_t {
    None,              ///< No gap reason (valid records).
    BufferOverflow,    ///< A buffer overflowed and lost observations.
    SourceUnavailable, ///< The data source was unavailable.
    CounterReset,      ///< An absolute source counter reset.
    Backpressure,      ///< Downstream backpressure dropped observations.
    Resync,            ///< A resynchronization skipped observations.
    InvalidSample,     ///< A sample was invalid and rejected.
    Overflow,          ///< A numeric or range overflow lost observations.
    InternalError,     ///< An internal error interrupted observations.
};

/// @brief Number of `MetricGapReason` enumerators.
inline constexpr std::size_t metric_gap_reason_count = 9U;
static_assert(metric_gap_reason_count ==
                  static_cast<std::size_t>(MetricGapReason::InternalError) + 1U,
              "metric_gap_reason_count must cover every MetricGapReason enumerator");

} // namespace nexigen::metrics

namespace nexigen::core {

/// @brief Vocabulary table mapping `MetricGapReason` enumerators to names.
///
/// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Explicit gap and
///       reset frame publication".
template <> struct EnumTraits<nexigen::metrics::MetricGapReason> {
    /// @brief One enumerator/name pair of the vocabulary table.
    struct Entry {
        nexigen::metrics::MetricGapReason value; ///< Enumerator being named.
        std::string_view name;                   ///< Canonical PascalCase spelling.
    };
    /// @brief Canonical enumerator table, in declaration order.
    static constexpr std::array<Entry, 9> entries{{
        {nexigen::metrics::MetricGapReason::None, "None"},
        {nexigen::metrics::MetricGapReason::BufferOverflow, "BufferOverflow"},
        {nexigen::metrics::MetricGapReason::SourceUnavailable, "SourceUnavailable"},
        {nexigen::metrics::MetricGapReason::CounterReset, "CounterReset"},
        {nexigen::metrics::MetricGapReason::Backpressure, "Backpressure"},
        {nexigen::metrics::MetricGapReason::Resync, "Resync"},
        {nexigen::metrics::MetricGapReason::InvalidSample, "InvalidSample"},
        {nexigen::metrics::MetricGapReason::Overflow, "Overflow"},
        {nexigen::metrics::MetricGapReason::InternalError, "InternalError"},
    }};
};

} // namespace nexigen::core

namespace nexigen::metrics {

/// @brief Canonical PascalCase name of a gap reason.
///
/// @param value Reason to render.
/// @return Static-storage view; unknown values render `"Unknown"`.
/// @note Project mandate 9; constexpr and allocation-free.
[[nodiscard]] constexpr std::string_view to_string(MetricGapReason value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical gap-reason spelling.
///
/// @param name Candidate spelling; exact and case-sensitive.
/// @param out Destination, unchanged on failure.
/// @return `true` when matched.
/// @note Spec `metrics/policy-enums`, requirement "Constexpr policy names".
[[nodiscard]] constexpr bool from_string(std::string_view name, MetricGapReason& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief Serialize a gap reason as its canonical JSON string.
///
/// @param j Destination JSON value.
/// @param value Reason to serialize.
/// @note Project mandate 10; cold path only.
void to_json(nlohmann::json& j, MetricGapReason value);

/// @brief Parse a gap reason from JSON without throwing.
///
/// @param j Source JSON value; non-strings and unknown spellings leave `value`
///        unchanged.
/// @param value Destination.
/// @note Project mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, MetricGapReason& value) noexcept;

} // namespace nexigen::metrics

/// @brief `std::formatter` for `MetricGapReason`, rendering its canonical name.
///
/// @note Project mandate 11; cold path only.
template <>
struct std::formatter<nexigen::metrics::MetricGapReason> : std::formatter<std::string_view> {
    /// @brief Format the reason through `to_string()`.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param value Value to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx> auto format(nexigen::metrics::MetricGapReason value, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::metrics::to_string(value), ctx);
    }
};
