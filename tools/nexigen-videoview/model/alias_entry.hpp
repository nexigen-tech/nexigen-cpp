// nexigen-videoview — stream display alias (change video-streams).
#pragma once

#include <format>
#include <string>

#include <nlohmann/json.hpp>

namespace nexigen::videoview {

/// @brief Persisted mapping from a wire stream name to a human label.
struct AliasEntry {
    std::string name{};  ///< Wire `safe_id` stream name.
    std::string label{}; ///< Display label.

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable alias.
    [[nodiscard]] std::string to_string() const {
        return std::format("AliasEntry(name={}, label={})", name, label);
    }
};

/// @brief Free diagnostic mirror of `AliasEntry::to_string`.
/// @param entry Alias to render.
/// @return The same text.
[[nodiscard]] inline std::string to_string(const AliasEntry& entry) {
    return entry.to_string();
}

/// @brief ADL JSON writer.
/// @param j Destination object.
/// @param entry Alias to serialize.
inline void to_json(nlohmann::json& j, const AliasEntry& entry) {
    j = nlohmann::json{{"name", entry.name}, {"label", entry.label}};
}

/// @brief Non-throwing ADL JSON reader.
/// @param j Source object.
/// @param entry Destination; ill-typed fields remain unchanged.
inline void from_json(const nlohmann::json& j, AliasEntry& entry) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto read = [&j](const char* key, std::string& out) {
        const auto it = j.find(key);
        if (it != j.end() && it->is_string()) {
            out = it->get<std::string>();
        }
    };
    read("name", entry.name);
    read("label", entry.label);
}

} // namespace nexigen::videoview

/// @brief `std::formatter` for `AliasEntry`.
template <>
struct std::formatter<nexigen::videoview::AliasEntry> : std::formatter<std::string_view> {
    /// @brief Format the diagnostic text.
    template <class Ctx> auto format(const nexigen::videoview::AliasEntry& entry, Ctx& ctx) const {
        const std::string text = entry.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
