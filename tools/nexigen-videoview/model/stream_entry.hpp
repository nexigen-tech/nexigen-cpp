// nexigen-videoview — one named stream-list entry (change video-streams).
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/recorder/recorder_types.hpp>

#include "stream_kind.hpp"

namespace nexigen::videoview {

/// @brief Metadata for one live or offline video stream.
///
/// The list is metadata-only: it carries no pixels, so it can describe a
/// multi-gigabyte recording without reading its payload.
struct StreamEntry {
    std::string name{};                                        ///< Wire `safe_id` stream name.
    std::string alias{};                                       ///< Optional human label.
    StreamKind kind{StreamKind::Live};                         ///< Live or offline.
    recorder::VideoCodec codec{recorder::VideoCodec::Unknown}; ///< Declared codec.
    recorder::BitstreamFormat bitstream{recorder::BitstreamFormat::Unknown}; ///< Framing.
    std::uint32_t width{0};                                                  ///< Coded width.
    std::uint32_t height{0};                                                 ///< Coded height.
    std::uint64_t records{0};        ///< Frames or announcements observed.
    std::uint64_t first_event_ns{0}; ///< Earliest capture time.
    std::uint64_t last_event_ns{0};  ///< Latest capture time.
    std::uint64_t last_seen_ns{0};   ///< Monotonic time of the last announcement.
    bool duplicate{false};           ///< Two producers announced the same name.

    /// @brief Human label for display, falling back to the wire name.
    /// @return `alias` when set, otherwise `name`.
    [[nodiscard]] std::string_view label() const noexcept {
        return alias.empty() ? std::string_view{name} : std::string_view{alias};
    }

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable entry summary.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of `StreamEntry::to_string`.
/// @param entry Entry to render.
/// @return The same text.
[[nodiscard]] inline std::string to_string(const StreamEntry& entry) {
    return entry.to_string();
}

/// @brief ADL JSON writer.
/// @param j Destination object.
/// @param entry Entry to serialize.
void to_json(nlohmann::json& j, const StreamEntry& entry);

/// @brief Non-throwing ADL JSON reader.
/// @param j Source object.
/// @param entry Destination; ill-typed fields remain unchanged.
void from_json(const nlohmann::json& j, StreamEntry& entry) noexcept;

} // namespace nexigen::videoview

/// @brief `std::formatter` for `StreamEntry`.
template <>
struct std::formatter<nexigen::videoview::StreamEntry> : std::formatter<std::string_view> {
    /// @brief Format the diagnostic text.
    template <class Ctx> auto format(const nexigen::videoview::StreamEntry& entry, Ctx& ctx) const {
        const std::string text = entry.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
