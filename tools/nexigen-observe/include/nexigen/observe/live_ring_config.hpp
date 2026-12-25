// nexigen::observe — bounded live ring configuration.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>

namespace nexigen::observe {

/// @brief Bounds of the bounded live model (no persistent TSDB).
struct LiveRingConfig {
    std::uint32_t sample_interval_ms{1000U}; ///< Sampling cadence (100..60000).
    std::uint32_t window_minutes{60U};       ///< Retained window (1..1440).
    std::uint32_t max_series{128U};          ///< Series budget (1..1024).
    std::uint32_t event_slots{2048U};        ///< Event ring slots (fixed default).
    std::uint32_t gaps_per_series{32U};      ///< Gap slots per series (fixed default).

    /// @brief Validate all bounds.
    [[nodiscard]] core::Status validate() const noexcept;
    /// @brief Samples retained for the window at the configured cadence.
    [[nodiscard]] std::uint32_t window_samples() const noexcept;
    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const LiveRingConfig& config) {
    return config.to_string();
}

/// @brief Serialize live-ring configuration.
void to_json(nlohmann::json& j, const LiveRingConfig& config);
/// @brief Parse live-ring configuration without throwing.
void from_json(const nlohmann::json& j, LiveRingConfig& out) noexcept;
/// @brief Strict parse that rejects unknown keys and wrong types.
[[nodiscard]] bool from_json_strict(const nlohmann::json& j, LiveRingConfig& out) noexcept;

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::LiveRingConfig> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::observe::LiveRingConfig& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
