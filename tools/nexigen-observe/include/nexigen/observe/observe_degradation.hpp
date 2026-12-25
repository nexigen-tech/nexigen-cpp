// nexigen::observe — infrastructure degradation vocabulary.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::observe {

/// @brief Named infrastructure degradation causes.
enum class ObserveDegradation : std::uint8_t {
    TimeBaseLost,
    UtcUnresolved,
    SmUnavailable,
    SmStale,
    PhmUnavailable,
    RecorderUnavailable,
    EmUnavailable,
    EmStale,
    ProbeUnavailable,
};

/// @brief Canonical PascalCase name of a degradation.
[[nodiscard]] constexpr std::string_view to_string(ObserveDegradation value) noexcept {
    switch (value) {
        case ObserveDegradation::TimeBaseLost:        return "TimeBaseLost";
        case ObserveDegradation::UtcUnresolved:       return "UtcUnresolved";
        case ObserveDegradation::SmUnavailable:       return "SmUnavailable";
        case ObserveDegradation::SmStale:             return "SmStale";
        case ObserveDegradation::PhmUnavailable:      return "PhmUnavailable";
        case ObserveDegradation::RecorderUnavailable: return "RecorderUnavailable";
        case ObserveDegradation::EmUnavailable:       return "EmUnavailable";
        case ObserveDegradation::EmStale:             return "EmStale";
        case ObserveDegradation::ProbeUnavailable:    return "ProbeUnavailable";
    }
    return "Unknown";
}

/// @brief Parse a canonical degradation name.
[[nodiscard]] constexpr bool from_string(std::string_view name, ObserveDegradation& out) noexcept {
    for (const ObserveDegradation value :
         {ObserveDegradation::TimeBaseLost, ObserveDegradation::UtcUnresolved,
          ObserveDegradation::SmUnavailable, ObserveDegradation::SmStale,
          ObserveDegradation::PhmUnavailable, ObserveDegradation::RecorderUnavailable,
          ObserveDegradation::EmUnavailable, ObserveDegradation::EmStale,
          ObserveDegradation::ProbeUnavailable}) {
        if (to_string(value) == name) {
            out = value;
            return true;
        }
    }
    return false;
}

/// @brief Serialize a degradation as its canonical name.
void to_json(nlohmann::json& j, ObserveDegradation value);
/// @brief Parse a degradation without throwing.
void from_json(const nlohmann::json& j, ObserveDegradation& out) noexcept;

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::ObserveDegradation> : std::formatter<std::string_view> {
    template <class Ctx> auto format(nexigen::observe::ObserveDegradation value, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::observe::to_string(value), ctx);
    }
};
