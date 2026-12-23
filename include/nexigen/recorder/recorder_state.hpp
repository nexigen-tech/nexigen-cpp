// nexigen::recorder — recorder lifecycle state vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_engine.hpp>

namespace nexigen::recorder {

/// @brief Lifecycle state published in `RecorderStatus`.
///
/// @note Spec `recorder/telemetry-capture`, requirement "Recorder status
///       vocabulary and serialization".
enum class RecorderState : std::uint8_t {
    Starting,  ///< Initializing session and subscriptions.
    Recording, ///< Ready and recording enabled streams.
    Degraded,  ///< Recording but degraded (I/O or gap condition).
    Stopped,   ///< Shut down.
};

} // namespace nexigen::recorder

namespace nexigen::core {

/// @brief Canonical name table for `RecorderState`.
template <> struct EnumTraits<nexigen::recorder::RecorderState> {
    /// @brief One value/name pair.
    struct Entry {
        nexigen::recorder::RecorderState value; ///< Enumerator.
        std::string_view name;                  ///< Canonical name.
    };
    /// @brief Canonical table.
    static constexpr std::array<Entry, 4> entries{{
        {nexigen::recorder::RecorderState::Starting, "Starting"},
        {nexigen::recorder::RecorderState::Recording, "Recording"},
        {nexigen::recorder::RecorderState::Degraded, "Degraded"},
        {nexigen::recorder::RecorderState::Stopped, "Stopped"},
    }};
};

} // namespace nexigen::core

namespace nexigen::recorder {

/// @brief Canonical name of a recorder state.
[[nodiscard]] constexpr std::string_view to_string(RecorderState value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical recorder-state name.
[[nodiscard]] constexpr bool from_string(std::string_view name, RecorderState& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer for a recorder state.
void to_json(nlohmann::json& j, RecorderState value);

/// @brief ADL JSON reader for a recorder state, strictly non-throwing.
void from_json(const nlohmann::json& j, RecorderState& value) noexcept;

} // namespace nexigen::recorder

/// @brief Formats a recorder state as its canonical name.
template <>
struct std::formatter<nexigen::recorder::RecorderState> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::recorder::RecorderState value, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(nexigen::recorder::to_string(value), ctx);
    }
};
