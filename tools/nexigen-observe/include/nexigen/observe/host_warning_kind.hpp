// nexigen::observe — host hardware warning kind vocabulary.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::observe {

/// @brief Hardware warning classification.
enum class HostWarningKind : std::uint8_t {
    IrqRate,
    IrqImbalance,
    SoftirqRate,
    RtCoreOverlap,
    SensorThreshold,
};

/// @brief Canonical name of a host warning kind.
[[nodiscard]] constexpr std::string_view to_string(HostWarningKind kind) noexcept {
    switch (kind) {
        case HostWarningKind::IrqRate:         return "IrqRate";
        case HostWarningKind::IrqImbalance:    return "IrqImbalance";
        case HostWarningKind::SoftirqRate:     return "SoftirqRate";
        case HostWarningKind::RtCoreOverlap:   return "RtCoreOverlap";
        case HostWarningKind::SensorThreshold: return "SensorThreshold";
    }
    return "Unknown";
}

/// @brief Parse a canonical host warning kind.
[[nodiscard]] constexpr bool from_string(std::string_view name, HostWarningKind& out) noexcept {
    for (const HostWarningKind value :
         {HostWarningKind::IrqRate, HostWarningKind::IrqImbalance, HostWarningKind::SoftirqRate,
          HostWarningKind::RtCoreOverlap, HostWarningKind::SensorThreshold}) {
        if (to_string(value) == name) {
            out = value;
            return true;
        }
    }
    return false;
}

/// @brief Serialize a host warning kind as its canonical name.
void to_json(nlohmann::json& j, HostWarningKind kind);
/// @brief Parse a host warning kind without throwing.
void from_json(const nlohmann::json& j, HostWarningKind& out) noexcept;

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::HostWarningKind> : std::formatter<std::string_view> {
    template <class Ctx> auto format(nexigen::observe::HostWarningKind value, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::observe::to_string(value), ctx);
    }
};
