// nexigen-videoview — offline replay thread (change video-streams).
#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <thread>

#include "capture_stats.hpp"
#include "decoded_frame.hpp"
#include "frame_handoff.hpp"
#include "offline_frame_source.hpp"

namespace nexigen::videoview {

/// @brief Drives an `OfflineFrameSource` on a worker thread.
///
/// Control methods only publish atomic requests; the worker is the sole owner
/// of the source, so seek/pause/step never race frame reads. The source keeps
/// only frame metadata plus one decoded frame, so replay stays bounded.
class ReplayThread {
public:
    /// @brief Construct a stopped replay thread.
    /// @param handoff Destination hand-off.
    ReplayThread(FrameHandoff& handoff, std::uint32_t max_width = 1920U,
                 std::uint32_t max_height = 1080U);

    ReplayThread(const ReplayThread&) = delete;
    ReplayThread& operator=(const ReplayThread&) = delete;
    ~ReplayThread();

    /// @brief Open a session/stream and start the worker.
    /// @param session_directory Session root.
    /// @param stream_name Stream to replay.
    /// @return `true` when the stream was found.
    bool open(const std::string& session_directory, std::string_view stream_name);

    /// @brief Stop and join the worker.
    void stop() noexcept;

    /// @brief Request a seek to a capture time.
    /// @param capture_mono_ns Target capture time.
    /// @return `true` when the stream has frames.
    bool seek(std::uint64_t capture_mono_ns) noexcept;

    /// @brief Resume playback.
    void play() noexcept;
    /// @brief Pause playback.
    void pause() noexcept;
    /// @brief Whether playback is running.
    [[nodiscard]] bool playing() const noexcept { return !paused_.load(std::memory_order_relaxed); }
    /// @brief Advance exactly one frame while paused.
    /// @return `true` when a frame was published.
    bool step();

    /// @brief Snapshot of the replay counters.
    /// @return Current counters.
    [[nodiscard]] CaptureStats stats() const noexcept;

    /// @brief Indexed frame count.
    /// @return Frames in the stream.
    [[nodiscard]] std::size_t frame_count() const noexcept {
        return frame_count_.load(std::memory_order_relaxed);
    }
    /// @brief First capture timestamp.
    /// @return Earliest frame time.
    [[nodiscard]] std::uint64_t first_capture_ns() const noexcept {
        return first_capture_.load(std::memory_order_relaxed);
    }
    /// @brief Last capture timestamp.
    /// @return Latest frame time.
    [[nodiscard]] std::uint64_t last_capture_ns() const noexcept {
        return last_capture_.load(std::memory_order_relaxed);
    }
    /// @brief Current playhead.
    /// @return Last decoded capture time.
    [[nodiscard]] std::uint64_t position_ns() const noexcept {
        return position_.load(std::memory_order_relaxed);
    }
    /// @brief Selected stream name.
    [[nodiscard]] std::string_view stream_name() const noexcept { return stream_name_; }

private:
    /// @brief Worker acquisition loop.
    void run();
    /// @brief Apply a pending seek request (worker only).
    bool apply_seek();
    /// @brief Publish one frame and update counters (worker only).
    void publish(const DecodedFrame& frame, bool paced);

    FrameHandoff& handoff_;     ///< Destination hand-off.
    OfflineFrameSource source_; ///< Replay source (worker-owned).
    std::string stream_name_{}; ///< Selected stream.
    std::thread thread_{};      ///< Worker.
    std::atomic<bool> stop_{false};
    std::atomic<bool> paused_{false};
    std::atomic<std::uint64_t> seek_target_{UINT64_MAX};
    std::atomic<std::uint64_t> step_request_{0U};
    std::atomic<std::uint64_t> step_completed_{0U};
    std::atomic<std::uint64_t> frame_count_{0U};
    std::atomic<std::uint64_t> first_capture_{0U};
    std::atomic<std::uint64_t> last_capture_{0U};
    std::atomic<std::uint64_t> position_{0U};
    std::atomic<std::uint64_t> published_{0U};
    std::atomic<std::uint64_t> rejected_{0U};
};

} // namespace nexigen::videoview
