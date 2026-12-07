// nexigen-videoview — common live/offline frame-source surface (change
// video-streams).
#pragma once

#include <cstdint>
#include <string_view>

#include "decoded_frame.hpp"

namespace nexigen::videoview {

/// @brief Where the next frame comes from, shared by Live and Replay modes.
///
/// Both sources expose the same acquire/seek/play/pause surface so the UI does
/// not branch on the mode when pulling a frame.
class FrameSource {
public:
    virtual ~FrameSource() = default;
    FrameSource(const FrameSource&) = delete;
    FrameSource& operator=(const FrameSource&) = delete;

    /// @brief Copy the newest decoded frame, if one is ready.
    /// @param out Destination frame.
    /// @return `true` when a frame was copied.
    [[nodiscard]] virtual bool acquire_latest(DecodedFrame& out) noexcept = 0;

    /// @brief Seek to a capture time.
    /// @param capture_mono_ns Target capture timestamp.
    /// @return `true` when the seek was accepted.
    virtual bool seek(std::uint64_t capture_mono_ns) noexcept = 0;

    /// @brief Resume playback (or live capture).
    virtual void play() noexcept = 0;

    /// @brief Pause playback; live capture keeps the newest frame.
    virtual void pause() noexcept = 0;

    /// @brief Displayed stream name.
    /// @return Wire stream name.
    [[nodiscard]] virtual std::string_view stream_name() const noexcept = 0;

    /// @brief Whether playback is currently running.
    /// @return `true` when playing.
    [[nodiscard]] virtual bool playing() const noexcept = 0;

protected:
    FrameSource() = default;
};

} // namespace nexigen::videoview
