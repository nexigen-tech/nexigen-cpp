// nexigen::observe — observer run mode (live, offline, snapshot).
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::observe {

/// @brief Run mode selected by CLI or JSON configuration.
enum class ObserveRunMode : std::uint8_t {
    Live,     ///< Live COM subscriptions and host collection.
    Offline,  ///< Durable artifacts only; no COM node or shared memory.
    Snapshot, ///< Headless one-shot snapshot (stdout or explicit file).
};

/// @brief Canonical lowercase name of a run mode.
[[nodiscard]] constexpr std::string_view to_string(ObserveRunMode mode) noexcept {
    switch (mode) {
        case ObserveRunMode::Live:     return "live";
        case ObserveRunMode::Offline:  return "offline";
        case ObserveRunMode::Snapshot: return "snapshot";
    }
    return "live";
}

/// @brief Parse a canonical run-mode string; leaves `out` unchanged on failure.
[[nodiscard]] constexpr bool from_string(std::string_view text, ObserveRunMode& out) noexcept {
    if (text == "live") {
        out = ObserveRunMode::Live;
        return true;
    }
    if (text == "offline") {
        out = ObserveRunMode::Offline;
        return true;
    }
    if (text == "snapshot") {
        out = ObserveRunMode::Snapshot;
        return true;
    }
    return false;
}

/// @brief Serialize a run mode as its canonical lowercase string.
void to_json(nlohmann::json& j, ObserveRunMode mode);
/// @brief Parse a run mode without throwing.
void from_json(const nlohmann::json& j, ObserveRunMode& out) noexcept;

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::ObserveRunMode> : std::formatter<std::string_view> {
    template <class Ctx> auto format(nexigen::observe::ObserveRunMode value, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::observe::to_string(value), ctx);
    }
};
