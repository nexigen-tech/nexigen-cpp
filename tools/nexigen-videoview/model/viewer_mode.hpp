// nexigen-videoview — Live/Replay mode vocabulary (change video-streams).
#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

namespace nexigen::videoview {

/// @brief Whether the shared list shows live discovery or a recorded session.
enum class ViewerMode : std::uint8_t {
    Live,  ///< Schema-channel discovery.
    Replay ///< Opened recorded session.
};

} // namespace nexigen::videoview

namespace nexigen::core {

/// @brief Vocabulary table for `ViewerMode`.
template <> struct EnumTraits<nexigen::videoview::ViewerMode> {
    /// @brief One table row.
    struct Entry {
        nexigen::videoview::ViewerMode value; ///< Enumerator.
        std::string_view name;                ///< Canonical wire name.
    };
    /// @brief Table covering every enumerator.
    static constexpr std::array<Entry, 2> entries{{
        {nexigen::videoview::ViewerMode::Live, "live"},
        {nexigen::videoview::ViewerMode::Replay, "replay"},
    }};
};

} // namespace nexigen::core

namespace nexigen::videoview {

/// @brief Canonical name of a viewer mode.
/// @param mode Mode to render.
/// @return Static-storage name.
[[nodiscard]] constexpr std::string_view to_string(ViewerMode mode) noexcept {
    return nexigen::core::enum_name(mode);
}

/// @brief Parse a canonical viewer-mode name.
/// @param name Candidate spelling.
/// @param out Destination, untouched on a miss.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, ViewerMode& out) noexcept {
    return nexigen::core::enum_value(name, out);
}

/// @brief ADL JSON writer.
/// @param j Destination value.
/// @param mode Mode to serialize.
inline void to_json(nlohmann::json& j, ViewerMode mode) {
    j = to_string(mode);
}

/// @brief Non-throwing ADL JSON reader.
/// @param j Source value.
/// @param out Destination, untouched on invalid input.
inline void from_json(const nlohmann::json& j, ViewerMode& out) noexcept {
    if (!j.is_string()) {
        return;
    }
    static_cast<void>(from_string(j.get_ref<const nlohmann::json::string_t&>(), out));
}

} // namespace nexigen::videoview

/// @brief `std::formatter` for `ViewerMode`.
template <>
struct std::formatter<nexigen::videoview::ViewerMode> : std::formatter<std::string_view> {
    /// @brief Format the canonical name.
    template <class Ctx> auto format(nexigen::videoview::ViewerMode mode, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::videoview::to_string(mode), ctx);
    }
};
