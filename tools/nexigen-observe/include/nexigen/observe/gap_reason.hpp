// nexigen::observe — time-series discontinuity reason vocabulary.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::observe {

/// @brief Mapped reason for a series gap or sample discontinuity.
enum class GapReason : std::uint8_t {
    IoxRingOverflow,
    StreamDiscontinuity,
    LiveRingOverflow,
    RecorderUnavailable,
    ClientResync,
    MetricBufferOverflow,
    MetricSourceUnavailable,
    MetricCounterReset,
    MetricBackpressure,
    MetricResync,
    MetricInvalidSample,
    MetricOverflow,
    MetricInternalError,
    Unknown,
};

/// @brief Canonical name of a gap reason.
[[nodiscard]] constexpr std::string_view to_string(GapReason reason) noexcept {
    switch (reason) {
        case GapReason::IoxRingOverflow:         return "IoxRingOverflow";
        case GapReason::StreamDiscontinuity:     return "StreamDiscontinuity";
        case GapReason::LiveRingOverflow:        return "LiveRingOverflow";
        case GapReason::RecorderUnavailable:     return "RecorderUnavailable";
        case GapReason::ClientResync:            return "ClientResync";
        case GapReason::MetricBufferOverflow:    return "MetricBufferOverflow";
        case GapReason::MetricSourceUnavailable: return "MetricSourceUnavailable";
        case GapReason::MetricCounterReset:      return "MetricCounterReset";
        case GapReason::MetricBackpressure:      return "MetricBackpressure";
        case GapReason::MetricResync:            return "MetricResync";
        case GapReason::MetricInvalidSample:     return "MetricInvalidSample";
        case GapReason::MetricOverflow:          return "MetricOverflow";
        case GapReason::MetricInternalError:     return "MetricInternalError";
        case GapReason::Unknown:                 return "Unknown";
    }
    return "Unknown";
}

/// @brief Parse a canonical gap-reason name.
[[nodiscard]] constexpr bool from_string(std::string_view name, GapReason& out) noexcept {
    for (const GapReason value :
         {GapReason::IoxRingOverflow, GapReason::StreamDiscontinuity, GapReason::LiveRingOverflow,
          GapReason::RecorderUnavailable, GapReason::ClientResync, GapReason::MetricBufferOverflow,
          GapReason::MetricSourceUnavailable, GapReason::MetricCounterReset,
          GapReason::MetricBackpressure, GapReason::MetricResync, GapReason::MetricInvalidSample,
          GapReason::MetricOverflow, GapReason::MetricInternalError, GapReason::Unknown}) {
        if (to_string(value) == name) {
            out = value;
            return true;
        }
    }
    return false;
}

/// @brief Serialize a gap reason as its canonical name.
void to_json(nlohmann::json& j, GapReason reason);
/// @brief Parse a gap reason without throwing.
void from_json(const nlohmann::json& j, GapReason& out) noexcept;

} // namespace nexigen::observe

template <> struct std::formatter<nexigen::observe::GapReason> : std::formatter<std::string_view> {
    template <class Ctx> auto format(nexigen::observe::GapReason value, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::observe::to_string(value), ctx);
    }
};
