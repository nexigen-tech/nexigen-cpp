// nexigen-logview — reason reported when ECO mode is active.
#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

namespace nexigen::videoview {

/// @brief What pushed the viewer into ECO mode.
enum class EcoTrigger : std::uint8_t {
    None,  ///< Not throttled.
    Cpu,   ///< Process CPU share exceeded the configured limit.
    Storm, ///< Incoming message rate exceeded the storm threshold.
    Both,  ///< CPU and rate both exceeded their thresholds.
};

} // namespace nexigen::videoview

namespace nexigen::core {

/// @brief Vocabulary table for `EcoTrigger`.
template <> struct EnumTraits<nexigen::videoview::EcoTrigger> {
    /// @brief One table row.
    struct Entry {
        nexigen::videoview::EcoTrigger value; ///< Enumerator.
        std::string_view name;                ///< Canonical lowercase wire name.
    };
    /// @brief Table covering every enumerator.
    static constexpr std::array<Entry, 4> entries{{
        {nexigen::videoview::EcoTrigger::None, "none"},
        {nexigen::videoview::EcoTrigger::Cpu, "cpu"},
        {nexigen::videoview::EcoTrigger::Storm, "storm"},
        {nexigen::videoview::EcoTrigger::Both, "both"},
    }};
};

} // namespace nexigen::core

namespace nexigen::videoview {

/// @brief Canonical name of an ECO trigger.
/// @param trigger Trigger to render.
/// @return Static-storage name.
[[nodiscard]] constexpr std::string_view to_string(EcoTrigger trigger) noexcept {
    return nexigen::core::enum_name(trigger);
}

/// @brief Parse a canonical ECO-trigger name.
/// @param name Candidate spelling.
/// @param out Destination, untouched on a miss.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, EcoTrigger& out) noexcept {
    return nexigen::core::enum_value(name, out);
}

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param trigger Trigger to serialize.
inline void to_json(nlohmann::json& j, EcoTrigger trigger) {
    j = to_string(trigger);
}

/// @brief Non-throwing ADL JSON reader.
/// @param j Source JSON value.
/// @param out Destination, untouched on invalid input.
inline void from_json(const nlohmann::json& j, EcoTrigger& out) noexcept {
    if (!j.is_string()) {
        return;
    }
    static_cast<void>(from_string(j.get_ref<const nlohmann::json::string_t&>(), out));
}

} // namespace nexigen::videoview

/// @brief `std::formatter` for `EcoTrigger`.
template <>
struct std::formatter<nexigen::videoview::EcoTrigger> : std::formatter<std::string_view> {
    /// @brief Format the canonical name.
    template <class Ctx> auto format(nexigen::videoview::EcoTrigger trigger, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::videoview::to_string(trigger),
                                                        ctx);
    }
};
