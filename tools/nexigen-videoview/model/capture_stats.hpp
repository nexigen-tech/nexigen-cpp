// nexigen-videoview — capture/decode counters (change video-streams).
#pragma once

#include <cstdint>
#include <format>
#include <string>

#include <nlohmann/json.hpp>

namespace nexigen::videoview {

/// @brief Counters exposed in the status pane.
struct CaptureStats {
    std::uint64_t frames_received{0};   ///< Samples pulled from the transport.
    std::uint64_t frames_decoded{0};    ///< Frames decoded and published.
    std::uint64_t frames_dropped{0};    ///< Frames superseded in the hand-off.
    std::uint64_t decode_rejections{0}; ///< Unsupported/malformed/oversized frames.
    std::uint64_t transport_errors{0};  ///< Receive failures.
    std::uint64_t handoff_depth{0};     ///< Published but not yet displayed.
    std::uint64_t last_decode_ns{0};    ///< Last decode duration.
    std::uint64_t total_decode_ns{0};   ///< Accumulated decode duration.

    /// @brief Mean decode duration.
    /// @return Nanoseconds per decoded frame, or zero.
    [[nodiscard]] std::uint64_t average_decode_ns() const noexcept {
        return frames_decoded == 0U ? 0U : total_decode_ns / frames_decoded;
    }

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable counters.
    [[nodiscard]] std::string to_string() const {
        return std::format("CaptureStats(received={}, decoded={}, dropped={}, rejections={}, "
                           "transport_errors={}, depth={}, decode_ns={}, avg_decode_ns={})",
                           frames_received, frames_decoded, frames_dropped, decode_rejections,
                           transport_errors, handoff_depth, last_decode_ns, average_decode_ns());
    }
};

/// @brief Free diagnostic mirror of `CaptureStats::to_string`.
/// @param stats Counters to render.
/// @return The same text.
[[nodiscard]] inline std::string to_string(const CaptureStats& stats) {
    return stats.to_string();
}

/// @brief ADL JSON writer.
/// @param j Destination object.
/// @param stats Counters to serialize.
inline void to_json(nlohmann::json& j, const CaptureStats& stats) {
    j = nlohmann::json{{"frames_received", stats.frames_received},
                       {"frames_decoded", stats.frames_decoded},
                       {"frames_dropped", stats.frames_dropped},
                       {"decode_rejections", stats.decode_rejections},
                       {"transport_errors", stats.transport_errors},
                       {"handoff_depth", stats.handoff_depth},
                       {"last_decode_ns", stats.last_decode_ns},
                       {"total_decode_ns", stats.total_decode_ns}};
}

/// @brief Non-throwing ADL JSON reader.
/// @param j Source object.
/// @param stats Destination; ill-typed fields remain unchanged.
inline void from_json(const nlohmann::json& j, CaptureStats& stats) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto read = [&j](const char* key, std::uint64_t& out) {
        const auto it = j.find(key);
        if (it != j.end() && it->is_number_unsigned()) {
            out = it->get<std::uint64_t>();
        }
    };
    read("frames_received", stats.frames_received);
    read("frames_decoded", stats.frames_decoded);
    read("frames_dropped", stats.frames_dropped);
    read("decode_rejections", stats.decode_rejections);
    read("transport_errors", stats.transport_errors);
    read("handoff_depth", stats.handoff_depth);
    read("last_decode_ns", stats.last_decode_ns);
    read("total_decode_ns", stats.total_decode_ns);
}

} // namespace nexigen::videoview

/// @brief `std::formatter` for `CaptureStats`.
template <>
struct std::formatter<nexigen::videoview::CaptureStats> : std::formatter<std::string_view> {
    /// @brief Format the diagnostic text.
    template <class Ctx>
    auto format(const nexigen::videoview::CaptureStats& stats, Ctx& ctx) const {
        const std::string text = stats.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
