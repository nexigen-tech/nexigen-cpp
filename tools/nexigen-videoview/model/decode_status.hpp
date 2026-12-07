// nexigen-videoview — decode outcome vocabulary (change video-streams).
#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>

namespace nexigen::videoview {

/// @brief Outcome of decoding one raw video payload.
enum class DecodeStatus : std::uint8_t {
    Ok,               ///< Pixels were written.
    UnsupportedCodec, ///< Compressed or unknown codec; decode is deferred.
    InvalidPayload,   ///< Too short, malformed, or dimensions do not match.
    FrameTooLarge,    ///< Dimensions exceed the pre-allocated buffers.
};

} // namespace nexigen::videoview

namespace nexigen::core {

/// @brief Vocabulary table for `DecodeStatus`.
template <> struct EnumTraits<nexigen::videoview::DecodeStatus> {
    /// @brief One table row.
    struct Entry {
        nexigen::videoview::DecodeStatus value; ///< Enumerator.
        std::string_view name;                  ///< Canonical wire name.
    };
    /// @brief Table covering every enumerator.
    static constexpr std::array<Entry, 4> entries{{
        {nexigen::videoview::DecodeStatus::Ok, "ok"},
        {nexigen::videoview::DecodeStatus::UnsupportedCodec, "unsupported-codec"},
        {nexigen::videoview::DecodeStatus::InvalidPayload, "invalid-payload"},
        {nexigen::videoview::DecodeStatus::FrameTooLarge, "frame-too-large"},
    }};
};

} // namespace nexigen::core

namespace nexigen::videoview {

/// @brief Canonical name of a decode status.
/// @param status Status to render.
/// @return Static-storage name.
[[nodiscard]] constexpr std::string_view to_string(DecodeStatus status) noexcept {
    return nexigen::core::enum_name(status);
}

/// @brief Parse a canonical decode-status name.
/// @param name Candidate spelling.
/// @param out Destination, untouched on a miss.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, DecodeStatus& out) noexcept {
    return nexigen::core::enum_value(name, out);
}

/// @brief ADL JSON writer.
/// @param j Destination value.
/// @param status Status to serialize.
inline void to_json(nlohmann::json& j, DecodeStatus status) {
    j = to_string(status);
}

/// @brief Non-throwing ADL JSON reader.
/// @param j Source value.
/// @param out Destination, untouched on invalid input.
inline void from_json(const nlohmann::json& j, DecodeStatus& out) noexcept {
    if (!j.is_string()) {
        return;
    }
    static_cast<void>(from_string(j.get_ref<const nlohmann::json::string_t&>(), out));
}

} // namespace nexigen::videoview

/// @brief `std::formatter` for `DecodeStatus`.
template <>
struct std::formatter<nexigen::videoview::DecodeStatus> : std::formatter<std::string_view> {
    /// @brief Format the canonical name.
    template <class Ctx> auto format(nexigen::videoview::DecodeStatus status, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::videoview::to_string(status), ctx);
    }
};
