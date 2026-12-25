// nexigen::observe — time-base metadata embedded in every envelope.
#pragma once

#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::observe {

/// @brief Resolved/unresolved time-base summary.
struct TimeBaseInfo {
    bool resolved{false};                        ///< Whether UTC is resolved.
    std::optional<std::int64_t> utc_offset_ns{}; ///< Hub - UTC offset when resolved.
    std::string status{"unavailable"};           ///< Time-base status name.
    std::string sync_mode{"standalone"};         ///< Sync mode name.
    std::uint64_t generation{0};                 ///< Observed block generation.

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const TimeBaseInfo& value) {
    return value.to_string();
}

/// @brief Serialize time-base metadata.
void to_json(nlohmann::json& j, const TimeBaseInfo& info);
/// @brief Parse time-base metadata without throwing.
void from_json(const nlohmann::json& j, TimeBaseInfo& out) noexcept;

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::TimeBaseInfo> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::observe::TimeBaseInfo& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
