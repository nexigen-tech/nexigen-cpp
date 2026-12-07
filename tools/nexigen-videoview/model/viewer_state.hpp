// nexigen-videoview — persisted viewer state (change video-streams).
#pragma once

#include <format>
#include <string>

#include <nlohmann/json.hpp>

#include "viewer_mode.hpp"

namespace nexigen::videoview {

/// @brief Mode, selection, and layout that survive a restart.
struct ViewerState {
    ViewerMode mode{ViewerMode::Live}; ///< Live discovery or replay.
    std::string selected_stream{};     ///< Active stream name.
    std::string layout{"single"};      ///< Pane layout identifier.
    std::string last_session{};        ///< Last opened session directory.

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable state.
    [[nodiscard]] std::string to_string() const {
        return std::format("ViewerState(mode={}, selected_stream={}, layout={}, last_session={})",
                           videoview::to_string(mode), selected_stream, layout, last_session);
    }
};

/// @brief Free diagnostic mirror of `ViewerState::to_string`.
/// @param state State to render.
/// @return The same text.
[[nodiscard]] inline std::string to_string(const ViewerState& state) {
    return state.to_string();
}

/// @brief ADL JSON writer.
/// @param j Destination object.
/// @param state State to serialize.
inline void to_json(nlohmann::json& j, const ViewerState& state) {
    j = nlohmann::json{{"mode", state.mode},
                       {"selected_stream", state.selected_stream},
                       {"layout", state.layout},
                       {"last_session", state.last_session}};
}

/// @brief Non-throwing ADL JSON reader.
/// @param j Source object.
/// @param state Destination; ill-typed fields remain unchanged.
inline void from_json(const nlohmann::json& j, ViewerState& state) noexcept {
    if (!j.is_object()) {
        return;
    }
    if (const auto it = j.find("mode"); it != j.end() && it->is_string()) {
        static_cast<void>(from_string(it->get_ref<const std::string&>(), state.mode));
    }
    const auto read_string = [&j](const char* key, std::string& out) {
        const auto it = j.find(key);
        if (it != j.end() && it->is_string()) {
            out = it->get<std::string>();
        }
    };
    read_string("selected_stream", state.selected_stream);
    read_string("layout", state.layout);
    read_string("last_session", state.last_session);
}

} // namespace nexigen::videoview

/// @brief `std::formatter` for `ViewerState`.
template <>
struct std::formatter<nexigen::videoview::ViewerState> : std::formatter<std::string_view> {
    /// @brief Format the diagnostic text.
    template <class Ctx> auto format(const nexigen::videoview::ViewerState& state, Ctx& ctx) const {
        const std::string text = state.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
