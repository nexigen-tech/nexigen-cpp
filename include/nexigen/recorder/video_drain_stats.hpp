// nexigen-recd — video drain counters (change video-as-com-stream; spec
// recorder/video-storage "Run-scoped video capture").
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace nexigen::recorder {

/// @brief Counters for the video drain path.
///
/// Diagnostic only; the drain is single-threaded, so the counters are plain
/// integers. `config_fallbacks` counts epochs written without a matching
/// producer-announced `VideoStreamConfig` descriptor.
struct VideoDrainStats {
    std::uint64_t samples_received{0};   ///< Video samples pulled from the transport.
    std::uint64_t malformed_samples{0};  ///< Samples rejected by `parse_video_frame`.
    std::uint64_t malformed_configs{0};  ///< Rejected `VideoStreamConfig` descriptors.
    std::uint64_t unannounced_frames{0}; ///< Frames seen before the frame schema arrived.
    std::uint64_t config_fallbacks{0};   ///< Epochs configured from the frame header only.
    std::uint64_t write_failures{0};     ///< `append_video` rejections.
    std::uint64_t discovery_failures{0}; ///< Announced streams that could not be opened.
    std::uint64_t unmatched_configs{0};  ///< Configs naming a stream not subscribed.

    /// @brief Render the cold-path diagnostic string.
    /// @return Human-readable counter summary.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    [[nodiscard]] std::string to_string() const {
        return std::format("VideoDrainStats(samples={}, malformed={}, malformed_configs={}, "
                           "unannounced={}, config_fallbacks={}, write_failures={}, "
                           "discovery_failures={}, unmatched_configs={})",
                           samples_received, malformed_samples, malformed_configs,
                           unannounced_frames, config_fallbacks, write_failures, discovery_failures,
                           unmatched_configs);
    }
};

/// @brief Free helper mirroring `VideoDrainStats::to_string`.
/// @param stats Counters to render.
/// @return The diagnostic string.
[[nodiscard]] inline std::string to_string(const VideoDrainStats& stats) {
    return stats.to_string();
}

} // namespace nexigen::recorder

/// @brief Formats video drain counters as their diagnostic string.
/// @note Mandate 11 (universal `std::formatter`); allocates, so cold path only.
template <>
struct std::formatter<nexigen::recorder::VideoDrainStats> : std::formatter<std::string_view> {
    /// @brief Write the counter diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param stats Counters to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::recorder::VideoDrainStats& stats, Ctx& ctx) const {
        const std::string text = stats.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
