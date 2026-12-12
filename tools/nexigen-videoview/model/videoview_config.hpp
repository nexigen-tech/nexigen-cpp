// nexigen-videoview — persisted configuration (change video-streams).
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>

#include "alias_entry.hpp"
#include "resource_settings.hpp"
#include "stream_registry.hpp"
#include "viewer_state.hpp"

namespace nexigen::videoview {

/// @brief Every setting the viewer persists.
struct VideoViewConfig {
    std::string service_name{"Nexigen/Video"};                  ///< Live schema service fallback.
    ResourceSettings resources{};                               ///< Memory/CPU budget.
    std::uint32_t max_streams{8};                               ///< Bounded live registry size.
    std::uint64_t stream_ttl_ns{StreamRegistry::kDefaultTtlNs}; ///< Live-entry TTL.
    std::uint64_t storm_rate{1000U};               ///< Incoming frame rate that enters ECO.
    nexigen::runtime::ThreadSpec capture_thread{}; ///< Capture thread placement.
    nexigen::runtime::ThreadSpec decode_thread{};  ///< Decode thread placement.
    std::vector<AliasEntry> aliases{};             ///< Persisted display aliases.
    ViewerState state{};                           ///< Mode, selection, layout.

    /// @brief Validate ranges before startup.
    /// @return `Status{}` when usable, `InvalidArgument` otherwise.
    [[nodiscard]] nexigen::core::Status validate() const noexcept;

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable settings.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of `VideoViewConfig::to_string`.
/// @param config Configuration to render.
/// @return The same text.
[[nodiscard]] inline std::string to_string(const VideoViewConfig& config) {
    return config.to_string();
}

/// @brief ADL JSON writer.
/// @param j Destination object.
/// @param config Configuration to serialize.
void to_json(nlohmann::json& j, const VideoViewConfig& config);

/// @brief Non-throwing ADL JSON reader.
/// @param j Source object.
/// @param config Destination; ill-typed fields remain unchanged.
void from_json(const nlohmann::json& j, VideoViewConfig& config) noexcept;

/// @brief Resolve the default configuration path.
/// @return `$XDG_CONFIG_HOME/nexigen/videoview.json`, `$HOME/.config/...`, or
///         `./videoview.json`.
[[nodiscard]] std::string default_config_path();

/// @brief Load configuration, leaving defaults for a missing file.
/// @param path Configuration file.
/// @param config Destination.
/// @param warning Set when the file exists but cannot be parsed.
/// @return `Status{}` on success or a missing file.
[[nodiscard]] nexigen::core::Status load_config(const std::string& path, VideoViewConfig& config,
                                                bool& warning) noexcept;

/// @brief Persist configuration atomically.
/// @param path Destination file.
/// @param config Configuration to write.
/// @return `Status{}` on success.
[[nodiscard]] nexigen::core::Status save_config(const std::string& path,
                                                const VideoViewConfig& config) noexcept;

} // namespace nexigen::videoview

/// @brief `std::formatter` for `VideoViewConfig`.
template <>
struct std::formatter<nexigen::videoview::VideoViewConfig> : std::formatter<std::string_view> {
    /// @brief Format the diagnostic text.
    template <class Ctx>
    auto format(const nexigen::videoview::VideoViewConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
