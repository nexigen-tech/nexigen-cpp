// nexigen::metrics — uniform cold-path value of any instrument kind (design D2;
// spec metrics/snapshot-format "MetricValue is the uniform value type").
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/metrics/histogram_snapshot.hpp>
#include <nexigen/metrics/state_value.hpp>
#include <nexigen/metrics/statistics_snapshot.hpp>

namespace nexigen::metrics {

namespace detail {

/// @brief The six instrument value alternatives shared by `MetricValue`.
using MetricValueVariant = std::variant<std::uint64_t, std::int64_t, double, StatisticsSnapshot,
                                        HistogramSnapshot, StateValue>;

} // namespace detail

/// @brief Uniform value of any instrument kind.
///
/// Publicly derives from the six-alternative `std::variant` so `std::visit` and
/// `std::get` work directly, while the user-defined class can carry the mandated
/// member `to_string()` and a `std::formatter` specialization. Cold path only:
/// the histogram alternative makes this a large value.
///
/// @note Spec `metrics/snapshot-format`, requirement "MetricValue is the uniform
///       value type".
class MetricValue : public detail::MetricValueVariant {
public:
    /// @brief Inherit the variant's converting constructors.
    using detail::MetricValueVariant::MetricValueVariant;

    /// @brief Render the held alternative and its value as diagnostics.
    ///
    /// @return Text naming the alternative and carrying its value; allocates,
    ///         cold path only.
    /// @note Project mandate 9 (`to_string`).
    [[nodiscard]] std::string to_string() const;
};

static_assert(std::is_base_of_v<detail::MetricValueVariant, MetricValue>);

/// @brief Free diagnostic helper mirroring `MetricValue::to_string()`.
///
/// @param value Value to render.
/// @return The same text as the member function.
/// @note Project mandate 9.
[[nodiscard]] inline std::string to_string(const MetricValue& value) {
    return value.to_string();
}

/// @brief Serialize a `MetricValue` as a tagged object.
///
/// Writes `{"type": <alternative>, "value": <payload>}` where the type is one of
/// `counter`, `gauge_int`, `gauge_double`, `statistics`, `histogram`, or `state`.
///
/// @param j Destination JSON value.
/// @param value Value to serialize.
/// @note Spec `metrics/snapshot-format`, requirement "MetricValue is the uniform
///       value type"; project mandate 10.
void to_json(nlohmann::json& j, const MetricValue& value);

/// @brief Parse a `MetricValue` from its tagged object without throwing.
///
/// A missing or wrong-typed tag/payload leaves `out` untouched. The histogram,
/// statistics, and state payloads are parsed through their canonical readers.
///
/// @param j Source JSON value.
/// @param out Destination, updated only for a complete valid alternative.
/// @note Spec `metrics/snapshot-format`, requirement "MetricValue is the uniform
///       value type"; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, MetricValue& out) noexcept;

} // namespace nexigen::metrics

/// @brief `std::formatter` for `MetricValue`, rendering its diagnostics.
///
/// @note Project mandate 11; formatting is cold path only.
template <>
struct std::formatter<nexigen::metrics::MetricValue> : std::formatter<std::string_view> {
    /// @brief Format the value through its `to_string()` text.
    ///
    /// @tparam Ctx Output context type supplied by `std::format`.
    /// @param value Value to render.
    /// @param ctx Destination formatting context.
    /// @return Iterator past the last written character.
    template <class Ctx> auto format(const nexigen::metrics::MetricValue& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
