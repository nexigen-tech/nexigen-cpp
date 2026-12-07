// nexigen-videoview — where a stream entry came from (change video-streams).
#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

namespace nexigen::videoview {

/// @brief Source of a stream-list entry.
enum class StreamKind : std::uint8_t {
    Live,   ///< Discovered on the run's schema channel.
    Offline ///< Read from an opened recorded session.
};

} // namespace nexigen::videoview

namespace nexigen::core {

/// @brief Vocabulary table for `StreamKind`.
template <> struct EnumTraits<nexigen::videoview::StreamKind> {
    /// @brief One table row.
    struct Entry {
        nexigen::videoview::StreamKind value; ///< Enumerator.
        std::string_view name;                ///< Canonical wire name.
    };
    /// @brief Table covering every enumerator.
    static constexpr std::array<Entry, 2> entries{{
        {nexigen::videoview::StreamKind::Live, "live"},
        {nexigen::videoview::StreamKind::Offline, "offline"},
    }};
};

} // namespace nexigen::core

namespace nexigen::videoview {

/// @brief Canonical name of a stream kind.
/// @param kind Kind to render.
/// @return Static-storage name.
[[nodiscard]] constexpr std::string_view to_string(StreamKind kind) noexcept {
    return nexigen::core::enum_name(kind);
}

/// @brief Parse a canonical stream-kind name.
/// @param name Candidate spelling.
/// @param out Destination, untouched on a miss.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, StreamKind& out) noexcept {
    return nexigen::core::enum_value(name, out);
}

/// @brief ADL JSON writer.
/// @param j Destination value.
/// @param kind Kind to serialize.
inline void to_json(nlohmann::json& j, StreamKind kind) {
    j = to_string(kind);
}

/// @brief Non-throwing ADL JSON reader.
/// @param j Source value.
/// @param out Destination, untouched on invalid input.
inline void from_json(const nlohmann::json& j, StreamKind& out) noexcept {
    if (!j.is_string()) {
        return;
    }
    static_cast<void>(from_string(j.get_ref<const nlohmann::json::string_t&>(), out));
}

} // namespace nexigen::videoview

/// @brief `std::formatter` for `StreamKind`.
template <>
struct std::formatter<nexigen::videoview::StreamKind> : std::formatter<std::string_view> {
    /// @brief Format the canonical name.
    template <class Ctx> auto format(nexigen::videoview::StreamKind kind, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::videoview::to_string(kind), ctx);
    }
};
