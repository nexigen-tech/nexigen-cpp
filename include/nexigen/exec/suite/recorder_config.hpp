// nexigen::exec — suite recorder section configuration.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>

namespace nexigen::exec {

/// @brief Cold-path value type for the suite manifest `recorder` section.
///
/// @note Spec `exec/app-suite`, requirement "Recorder section drives the
///       generated recd.json".
struct RecorderConfig {
    std::string process{};                               ///< RootFG application name.
    std::string session_root{};                          ///< Session root directory.
    std::uint64_t max_segment_bytes{1ULL << 30U};        ///< Segment byte cap (1 GiB).
    std::uint64_t retention_bytes{0};                    ///< Retained bytes (0 = unlimited).
    bool logs{true};                                     ///< Capture logs.
    bool metrics{true};                                  ///< Capture metrics.
    bool traces{true};                                   ///< Capture traces.
    bool events{true};                                   ///< Capture typed events.
    bool video{false};                                   ///< Discover video topics.
    std::vector<std::string> video_services{};           ///< Explicit video topics.
    std::vector<std::string> video_raw_services{};       ///< Explicit raw video topics.
    std::uint64_t video_frame_buffer_bytes{4ULL << 20U}; ///< Video frame buffer (4 MiB).
    std::string time_base_segment{};                     ///< Time-base segment for late attach.

    /// @brief Validate standalone value constraints.
    [[nodiscard]] core::Status validate() const noexcept;
    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free `to_string` helper mirroring the member.
[[nodiscard]] inline std::string to_string(const RecorderConfig& config) {
    return config.to_string();
}

/// @brief ADL JSON writer for the recorder section.
void to_json(nlohmann::json& j, const RecorderConfig& config);
/// @brief Hostile-input-safe JSON reader; wrong-typed input leaves `config` unchanged.
void from_json(const nlohmann::json& j, RecorderConfig& config) noexcept;

} // namespace nexigen::exec

template <>
struct std::formatter<nexigen::exec::RecorderConfig> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::exec::RecorderConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
