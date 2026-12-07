// nexigen-videoview — memory/CPU budget settings (change video-streams).
#pragma once

#include <cstdint>
#include <format>
#include <string>

#include <nlohmann/json.hpp>

namespace nexigen::videoview {

/// @brief Budget and throttling values persisted with the viewer.
struct ResourceSettings {
    std::uint32_t max_memory_mb{256};    ///< Hard model budget in MiB.
    std::uint32_t cpu_limit_percent{50}; ///< Process CPU share that enters ECO.
    std::uint32_t eco_frame_rate{15};    ///< Render rate in ECO mode.

    /// @brief Whether the values are usable.
    /// @return `true` for a non-zero budget and rate and a CPU limit <= 100.
    [[nodiscard]] bool valid() const noexcept {
        return max_memory_mb > 0U && eco_frame_rate > 0U && cpu_limit_percent <= 100U;
    }

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable settings.
    [[nodiscard]] std::string to_string() const {
        return std::format("ResourceSettings(max_memory_mb={}, cpu_limit_percent={}, "
                           "eco_frame_rate={})",
                           max_memory_mb, cpu_limit_percent, eco_frame_rate);
    }
};

/// @brief Free diagnostic mirror of `ResourceSettings::to_string`.
/// @param settings Settings to render.
/// @return The same text.
[[nodiscard]] inline std::string to_string(const ResourceSettings& settings) {
    return settings.to_string();
}

/// @brief ADL JSON writer.
/// @param j Destination object.
/// @param settings Settings to serialize.
inline void to_json(nlohmann::json& j, const ResourceSettings& settings) {
    j = nlohmann::json{{"max_memory_mb", settings.max_memory_mb},
                       {"cpu_limit_percent", settings.cpu_limit_percent},
                       {"eco_frame_rate", settings.eco_frame_rate}};
}

/// @brief Non-throwing ADL JSON reader.
/// @param j Source object.
/// @param settings Destination; ill-typed fields remain unchanged.
inline void from_json(const nlohmann::json& j, ResourceSettings& settings) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto read = [&j](const char* key, std::uint32_t& out) {
        const auto it = j.find(key);
        if (it != j.end() && it->is_number_unsigned()) {
            out = it->get<std::uint32_t>();
        }
    };
    read("max_memory_mb", settings.max_memory_mb);
    read("cpu_limit_percent", settings.cpu_limit_percent);
    read("eco_frame_rate", settings.eco_frame_rate);
}

} // namespace nexigen::videoview

/// @brief `std::formatter` for `ResourceSettings`.
template <>
struct std::formatter<nexigen::videoview::ResourceSettings> : std::formatter<std::string_view> {
    /// @brief Format the diagnostic text.
    template <class Ctx>
    auto format(const nexigen::videoview::ResourceSettings& settings, Ctx& ctx) const {
        const std::string text = settings.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
