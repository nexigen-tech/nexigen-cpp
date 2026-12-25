// nexigen::observe — aligned time series with optional statistics arrays.
#pragma once

#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/observe/series_gap.hpp>

namespace nexigen::observe {

/// @brief Time series payload: parallel mono/UTC/value arrays plus gaps.
struct TimeSeries {
    std::vector<std::int64_t> t_mono_ns{};           ///< Monotonic timestamps.
    std::vector<std::int64_t> t_utc_ns{};            ///< UTC or `INT64_MIN` (null) per sample.
    std::vector<double> values{};                    ///< Scalar value or statistics `last_value`.
    std::vector<SeriesGap> gaps{};                   ///< Explicit discontinuities.
    std::optional<std::vector<double>> min_values{}; ///< Optional aligned min stats.
    std::optional<std::vector<double>> max_values{}; ///< Optional aligned max stats.
    std::optional<std::vector<double>> stddev_values{};       ///< Optional aligned stddev stats.
    std::optional<std::vector<std::uint64_t>> count_values{}; ///< Optional aligned counts.

    /// @brief Whether optional statistics arrays are aligned with the samples.
    [[nodiscard]] bool aligned() const noexcept;
    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const TimeSeries& series) {
    return series.to_string();
}

/// @brief Serialize a time series (unresolved UTC becomes JSON null).
void to_json(nlohmann::json& j, const TimeSeries& series);
/// @brief Parse a time series without throwing; invalid arrays leave it unchanged.
void from_json(const nlohmann::json& j, TimeSeries& out) noexcept;

} // namespace nexigen::observe

template <> struct std::formatter<nexigen::observe::TimeSeries> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::observe::TimeSeries& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
