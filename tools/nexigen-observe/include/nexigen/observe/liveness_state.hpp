// nexigen::observe — derived application/daemon liveness state.
#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_engine.hpp>

namespace nexigen::observe {

/// @brief Derived liveness distinct from EM, `/proc`, and PHM sources.
enum class LivenessState : std::uint8_t {
    Alive,    ///< Fresh EM running/starting and matching `/proc` identity.
    Stale,    ///< Only stale EM/PHM evidence exists.
    Absent,   ///< Terminal EM state or no matching `/proc` identity.
    Unknown,  ///< No usable source.
    Conflict, ///< Sources contradict each other.
};

/// @brief Canonical lowercase name of a liveness state.
[[nodiscard]] constexpr std::string_view to_string(LivenessState state) noexcept {
    switch (state) {
        case LivenessState::Alive:    return "alive";
        case LivenessState::Stale:    return "stale";
        case LivenessState::Absent:   return "absent";
        case LivenessState::Unknown:  return "unknown";
        case LivenessState::Conflict: return "conflict";
    }
    return "unknown";
}

/// @brief Parse a canonical liveness-state name.
[[nodiscard]] constexpr bool from_string(std::string_view name, LivenessState& out) noexcept {
    if (name == "alive") {
        out = LivenessState::Alive;
        return true;
    }
    if (name == "stale") {
        out = LivenessState::Stale;
        return true;
    }
    if (name == "absent") {
        out = LivenessState::Absent;
        return true;
    }
    if (name == "unknown") {
        out = LivenessState::Unknown;
        return true;
    }
    if (name == "conflict") {
        out = LivenessState::Conflict;
        return true;
    }
    return false;
}

/// @brief Serialize a liveness state as its canonical name.
void to_json(nlohmann::json& j, LivenessState state);
/// @brief Parse a liveness state without throwing.
void from_json(const nlohmann::json& j, LivenessState& out) noexcept;

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::LivenessState> : std::formatter<std::string_view> {
    template <class Ctx> auto format(nexigen::observe::LivenessState value, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::observe::to_string(value), ctx);
    }
};
