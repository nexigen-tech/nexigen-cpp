// nexigen-videoview — live/replay source owner (change video-streams).
#pragma once

#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "capture_stats.hpp"
#include "frame_handoff.hpp"
#include "capture_thread.hpp"
#include "live_discovery.hpp"
#include "replay_thread.hpp"
#include "stream_entry.hpp"
#include "stream_registry.hpp"
#include "videoview_config.hpp"
#include "viewer_telemetry.hpp"

namespace nexigen::videoview {

/// @brief Owns discovery, the active source, and the shared stream list.
///
/// The window calls into this controller for selection, mode switching, and
/// replay transport, so Live and Replay share one list and one hand-off.
class ViewerController {
public:
    /// @brief Bind a controller to a configuration and run identity.
    /// @param config Effective configuration.
    /// @param run_id Run identity for schema discovery; empty disables it.
    ViewerController(VideoViewConfig& config, std::string run_id);
    ~ViewerController();

    ViewerController(const ViewerController&) = delete;
    ViewerController& operator=(const ViewerController&) = delete;

    /// @brief Start discovery, validate the memory budget, and apply aliases.
    /// @return `true` when the viewer can start.
    bool initialize();

    /// @brief Poll discovery, expire stale entries, and update telemetry.
    /// @param now_ns Current monotonic time.
    void refresh(std::uint64_t now_ns);

    /// @brief Active list (live discovery or opened session).
    /// @return Entries in list order.
    [[nodiscard]] const std::vector<StreamEntry>& entries() const noexcept;

    /// @brief Find an entry by name or alias in the active list.
    /// @param name Stream name or alias.
    /// @return The entry, or `nullptr`.
    [[nodiscard]] const StreamEntry* find(std::string_view name) const noexcept;

    /// @brief Switch between Live discovery and Replay of the opened session.
    /// @param mode Target mode.
    /// @return `true` when the mode changed (or was already active).
    bool set_mode(ViewerMode mode);

    /// @brief Add a live entry when schema discovery is unavailable.
    /// @param name Stream name.
    /// @param now_ns Current monotonic time.
    /// @return `true` when the entry exists after the call.
    bool add_live_stream(std::string_view name, std::uint64_t now_ns);

    /// @brief Open a recorded session for Replay mode.
    /// @param directory Session root.
    /// @param stream_name Optional stream to select after loading.
    /// @return `true` when at least one video stream was found.
    bool open_session(const std::string& directory, std::string_view stream_name = {});

    /// @brief Make one stream active, releasing the previous source.
    /// @param name Stream name or alias.
    /// @return `true` when the source opened.
    bool select_stream(std::string_view name);

    /// @brief Resume the active replay source.
    void play() noexcept;
    /// @brief Pause the active replay source.
    void pause() noexcept;
    /// @brief Step one recorded frame while paused.
    /// @return `true` when a frame was published.
    bool step();
    /// @brief Seek the active replay timeline.
    /// @param capture_mono_ns Target capture time.
    /// @return `true` when accepted.
    bool seek(std::uint64_t capture_mono_ns) noexcept;

    /// @brief Whether the active replay/live display is playing.
    [[nodiscard]] bool playing() const noexcept;
    /// @brief Whether a replay source is active.
    [[nodiscard]] bool replay_active() const noexcept { return replay_ != nullptr; }
    /// @brief Number of source releases performed.
    /// @return Monotonic release counter.
    [[nodiscard]] std::uint64_t source_generation() const noexcept { return source_generation_; }

    /// @brief First capture time of the active replay stream.
    [[nodiscard]] std::uint64_t first_capture_ns() const noexcept;
    /// @brief Last capture time of the active replay stream.
    [[nodiscard]] std::uint64_t last_capture_ns() const noexcept;
    /// @brief Current replay playhead.
    [[nodiscard]] std::uint64_t position_ns() const noexcept;

    /// @brief Current mode.
    [[nodiscard]] ViewerMode mode() const noexcept { return mode_; }
    /// @brief Selected stream name.
    [[nodiscard]] std::string_view selected_stream() const noexcept { return selected_; }
    /// @brief Human-readable startup/status message.
    [[nodiscard]] std::string_view status_message() const noexcept { return status_; }
    /// @brief Latest capture/replay counters.
    [[nodiscard]] CaptureStats stats() const noexcept;
    /// @brief Shared hand-off consumed by the render thread.
    [[nodiscard]] FrameHandoff& handoff() noexcept { return handoff_; }
    /// @brief Viewer-owned telemetry.
    [[nodiscard]] ViewerTelemetry& telemetry() noexcept { return telemetry_; }
    /// @brief Configuration.
    [[nodiscard]] VideoViewConfig& config() noexcept { return config_; }

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable controller summary.
    [[nodiscard]] std::string to_string() const;

private:
    /// @brief Release the active listener/source.
    void release_source() noexcept;
    /// @brief Load offline entries from the opened session.
    bool load_offline_entries();
    /// @brief Apply persisted aliases to both registries.
    void apply_aliases();
    /// @brief Open live capture for one entry.
    bool open_live(const StreamEntry& entry);
    /// @brief Open replay for one entry.
    bool open_replay(const StreamEntry& entry);
    /// @brief Update telemetry from the latest stats snapshot.
    void update_telemetry(const CaptureStats& current);

    VideoViewConfig& config_;                    ///< Configuration.
    std::string run_id_;                         ///< Run identity.
    StreamRegistry live_registry_;               ///< Live discovery entries.
    StreamRegistry offline_registry_;            ///< Opened-session entries.
    std::unique_ptr<LiveDiscovery> discovery_{}; ///< Schema discovery.
    FrameHandoff handoff_{};                     ///< Shared frame hand-off.
    std::unique_ptr<LiveCaptureThread> live_{};  ///< Active live source.
    std::unique_ptr<ReplayThread> replay_{};     ///< Active replay source.
    ViewerTelemetry telemetry_{};                ///< Metrics and logger.
    std::string session_{};                      ///< Opened session root.
    std::string selected_{};                     ///< Active stream name.
    std::string status_{};                       ///< Status message.
    ViewerMode mode_{ViewerMode::Live};          ///< Active mode.
    CaptureStats last_stats_{};                  ///< Telemetry delta baseline.
    std::uint32_t live_codec_{0U};               ///< Last adopted live codec tag.
    std::uint32_t live_width_{0U};               ///< Last adopted live width.
    std::uint32_t live_height_{0U};              ///< Last adopted live height.
    bool live_playing_{true};                    ///< Live display running flag.
    bool session_open_{false};                   ///< A session is available for Replay.
    std::uint64_t source_generation_{0U};        ///< Source-release counter.
};

/// @brief Free diagnostic mirror of `ViewerController::to_string`.
/// @param controller Controller to render.
/// @return The same text.
[[nodiscard]] inline std::string to_string(const ViewerController& controller) {
    return controller.to_string();
}

/// @brief ADL JSON writer for a controller snapshot.
/// @param j Destination object.
/// @param controller Controller to serialize.
inline void to_json(nlohmann::json& j, const ViewerController& controller) {
    j = nlohmann::json{{"mode", controller.mode()},
                       {"selected_stream", controller.selected_stream()},
                       {"status", controller.status_message()},
                       {"replay_active", controller.replay_active()},
                       {"playing", controller.playing()},
                       {"source_generation", controller.source_generation()},
                       {"entries", controller.entries()},
                       {"stats", controller.stats()}};
}

} // namespace nexigen::videoview

/// @brief `std::formatter` for `ViewerController`.
template <>
struct std::formatter<nexigen::videoview::ViewerController> : std::formatter<std::string_view> {
    /// @brief Format the diagnostic text.
    template <class Ctx>
    auto format(const nexigen::videoview::ViewerController& controller, Ctx& ctx) const {
        const std::string text = controller.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
