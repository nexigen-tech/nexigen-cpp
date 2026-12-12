// nexigen-videoview — GLFW/ImGui window and pane loop (change video-streams).
#pragma once

#include <cstdint>
#include <string_view>

#include "capture_stats.hpp"
#include "decoded_frame.hpp"
#include <nexigen/viewer/resource_guard.hpp>
#include "viewer_controller.hpp"

struct GLFWwindow;

namespace nexigen::videoview {

/// @brief Scripted UI checks driven by the CLI under Xvfb.
struct WindowOptions {
    bool smoke{false};   ///< Render one frame and exit.
    bool views{false};   ///< Exercise the shared Live/Replay list.
    bool focus{false};   ///< Exercise keyboard focus routing.
    bool splash{false};  ///< Render the placeholder and exit.
    bool actions{false}; ///< Exercise selection and seek actions.
};

/// @brief Owning window state with the fixed pane table and frame loop.
class VideoViewWindow {
public:
    /// @brief Bind the window to the viewer controller.
    /// @param controller Source owner, registry, and configuration.
    explicit VideoViewWindow(ViewerController& controller);

    VideoViewWindow(const VideoViewWindow&) = delete;
    VideoViewWindow& operator=(const VideoViewWindow&) = delete;
    ~VideoViewWindow();

    /// @brief Open the window (or run headless scripted checks) and loop.
    /// @param options Scripted check selection.
    /// @return Process exit code.
    int run(const WindowOptions& options);

private:
    /// @brief Create GLFW/ImGui state.
    /// @return `true` when the window is usable.
    bool initialize();
    /// @brief Destroy GLFW/ImGui state.
    void shutdown() noexcept;
    /// @brief Fixed phase sequence.
    void frame_loop();

    /// @brief Dispatch one pane by its stable id.
    /// @param id Pane identifier.
    void draw_pane(std::string_view id);
    /// @brief Draw the metadata-only stream list.
    void draw_stream_list();
    /// @brief Draw the single-video pane.
    void draw_video();
    /// @brief Draw replay transport controls.
    void draw_controls();
    /// @brief Draw the stats pane.
    void draw_stats();

    /// @brief Copy the newest frame and upload it to GL.
    void upload_frame();
    /// @brief Run one scripted check and print its marker.
    /// @param options Scripted check selection.
    /// @return `true` when a check consumed the frame budget.
    bool run_scripted(const WindowOptions& options);
    /// @brief Sample CPU/rate and throttle the next frame in ECO.
    void apply_resource_guard();
    /// @brief Build the resource guard configuration from the viewer config.
    [[nodiscard]] viewer::ResourceGuardConfig guard_config() const;

    ViewerController& controller_;  ///< Source owner and registry.
    GLFWwindow* window_{nullptr};   ///< GLFW window.
    unsigned int texture_{0U};      ///< GL video texture.
    DecodedFrame frame_{};          ///< Last copied frame.
    bool has_frame_{false};         ///< Whether `frame_` is valid.
    int frames_{0};                 ///< Rendered frame counter.
    bool scripted_done_{false};     ///< Scripted check completed.
    viewer::ResourceGuard guard_{}; ///< CPU/rate throttling.
    std::uint64_t last_observe_ns_{0U};
    std::uint64_t last_cpu_ns_{0U};
    int last_rate_frames_{0};
};

} // namespace nexigen::videoview
