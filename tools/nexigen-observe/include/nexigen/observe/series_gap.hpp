// nexigen::observe — one gap interval of a time series.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/observe/gap_reason.hpp>

namespace nexigen::observe {

/// @brief One explicit gap bound on monotonic time.
struct SeriesGap {
    GapReason reason{GapReason::Unknown}; ///< Why the gap exists.
    std::int64_t start_mono_ns{0};        ///< Inclusive start mono timestamp.
    std::int64_t end_mono_ns{0};          ///< Inclusive end mono timestamp.

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const SeriesGap& gap) {
    return gap.to_string();
}

/// @brief Serialize a gap.
void to_json(nlohmann::json& j, const SeriesGap& gap);
/// @brief Parse a gap without throwing.
void from_json(const nlohmann::json& j, SeriesGap& out) noexcept;

} // namespace nexigen::observe

template <> struct std::formatter<nexigen::observe::SeriesGap> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::observe::SeriesGap& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
