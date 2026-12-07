// nexigen-videoview — offline replay source over SessionReader (change
// video-streams).
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/recorder/session_reader.hpp>
#include <nexigen/recorder/wire_types.hpp>

#include "frame_source.hpp"

namespace nexigen::videoview {

/// @brief Replay one recorded stream with a bounded, metadata-only index.
///
/// Opening the source reads `VideoFrameRef` metadata (no payload) and keeps one
/// frame in memory at a time; a seek binary-searches the reference index, so a
/// multi-gigabyte recording never has to be preloaded.
class OfflineFrameSource final : public FrameSource {
public:
    /// @brief Construct an unopened source.
    /// @param max_width Largest decodable width.
    /// @param max_height Largest decodable height.
    explicit OfflineFrameSource(std::uint32_t max_width = 1920U,
                                std::uint32_t max_height = 1080U) noexcept;

    /// @brief Open a session directory and index one recorded stream.
    /// @param session_directory Session root containing `session.json`.
    /// @param stream_name Stream name, service path, or channel id.
    /// @return `true` when the stream was found and indexed.
    bool open(const std::string& session_directory, std::string_view stream_name) noexcept;

    /// @brief Copy the next frame in capture-time order.
    /// @param out Destination.
    /// @return `true` when a frame was decoded.
    bool acquire_latest(DecodedFrame& out) noexcept override;

    /// @brief Seek to the frame nearest a capture time.
    /// @param capture_mono_ns Target capture timestamp.
    /// @return `true` when a frame exists.
    bool seek(std::uint64_t capture_mono_ns) noexcept override;

    /// @brief Resume playback.
    void play() noexcept override;
    /// @brief Pause playback; the cursor stops advancing.
    void pause() noexcept override;
    /// @brief Selected stream name.
    [[nodiscard]] std::string_view stream_name() const noexcept override;
    /// @brief Whether playback is running.
    [[nodiscard]] bool playing() const noexcept override;

    /// @brief Advance exactly one frame while paused.
    /// @param out Destination frame.
    /// @return `true` when a frame was decoded.
    bool step_forward(DecodedFrame& out) noexcept;

    /// @brief Indexed frame count.
    /// @return Number of frame references.
    [[nodiscard]] std::size_t frame_count() const noexcept { return refs_.size(); }
    /// @brief First capture timestamp.
    /// @return Earliest frame time, or zero.
    [[nodiscard]] std::uint64_t first_capture_ns() const noexcept { return first_capture_ns_; }
    /// @brief Last capture timestamp.
    /// @return Latest frame time, or zero.
    [[nodiscard]] std::uint64_t last_capture_ns() const noexcept { return last_capture_ns_; }
    /// @brief Capture time of the last decoded frame.
    /// @return Timestamp, or zero before the first frame.
    [[nodiscard]] std::uint64_t position_ns() const noexcept { return position_ns_; }
    /// @brief Frames rejected while decoding.
    /// @return Rejection counter.
    [[nodiscard]] std::uint64_t decode_rejections() const noexcept { return decode_rejections_; }

private:
    /// @brief Decode the reference at `index`.
    /// @return `true` on success.
    bool decode_at(std::size_t index, DecodedFrame& out) noexcept;

    nexigen::recorder::SessionReader* reader_{nullptr}; ///< Opened session (owned via unique_ptr).
    std::unique_ptr<nexigen::recorder::SessionReader> owned_reader_{}; ///< Reader storage.
    std::vector<nexigen::recorder::VideoFrameRef> refs_{}; ///< Capture-time ordered metadata.
    std::string stream_name_{};                            ///< Selected stream.
    std::uint32_t channel_id_{0U};                         ///< Declared channel.
    nexigen::recorder::VideoCodec dataset_codec_{nexigen::recorder::VideoCodec::Unknown};
    std::uint32_t dataset_width_{0U};     ///< Declared width fallback.
    std::uint32_t dataset_height_{0U};    ///< Declared height fallback.
    std::uint32_t max_width_{1920U};      ///< Decode bound.
    std::uint32_t max_height_{1080U};     ///< Decode bound.
    std::size_t cursor_{0U};              ///< Next reference.
    std::size_t current_{0U};             ///< Last decoded reference.
    bool has_current_{false};             ///< A frame has been decoded.
    std::uint64_t first_capture_ns_{0U};  ///< First frame time.
    std::uint64_t last_capture_ns_{0U};   ///< Last frame time.
    std::uint64_t position_ns_{0U};       ///< Last decoded time.
    std::uint64_t decode_rejections_{0U}; ///< Rejected frames.
    bool playing_{false};                 ///< Playback running.
};

} // namespace nexigen::videoview
