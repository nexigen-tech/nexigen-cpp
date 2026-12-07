// nexigen-videoview — live frame source over the capture hand-off (change
// video-streams).
#pragma once

#include <string>
#include <string_view>

#include "frame_handoff.hpp"
#include "frame_source.hpp"

namespace nexigen::videoview {

/// @brief Live source: the decode thread fills a hand-off, the UI pulls it.
class LiveFrameSource final : public FrameSource {
public:
    /// @brief Bind a source to a stream and its hand-off.
    /// @param stream_name Selected stream name.
    /// @param handoff Hand-off filled by the capture thread.
    LiveFrameSource(std::string stream_name, FrameHandoff& handoff);

    /// @brief Copy the newest decoded frame.
    /// @param out Destination.
    /// @return `true` when a frame was copied.
    bool acquire_latest(DecodedFrame& out) noexcept override;

    /// @brief Live has no timeline; the call is a no-op.
    /// @param capture_mono_ns Ignored.
    /// @return `false` (there is no seekable timeline in Live mode).
    bool seek(std::uint64_t capture_mono_ns) noexcept override;

    /// @brief Resume live display.
    void play() noexcept override;
    /// @brief Pause live display (capture keeps the newest frame).
    void pause() noexcept override;
    /// @brief Selected stream name.
    [[nodiscard]] std::string_view stream_name() const noexcept override;
    /// @brief Whether live display is running.
    [[nodiscard]] bool playing() const noexcept override;

private:
    std::string stream_name_{}; ///< Selected stream.
    FrameHandoff& handoff_;     ///< Borrowed hand-off.
    bool playing_{true};        ///< Live display running.
};

} // namespace nexigen::videoview
