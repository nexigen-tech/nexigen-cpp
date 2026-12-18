/// @file logview_ui_state.hpp
/// @brief Private shared state and cross-TU declarations for the logview GUI.
///
/// This header is private to `tools/nexigen-logview/ui/` and is never installed.
/// It holds the complete `ViewUiState`/`UiState` layouts shared by the
/// decomposed UI translation units and declares only the helpers that cross a
/// module seam. The public `logview_window.hpp` surface (`UiOptions`, `run_ui`)
/// is unchanged.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>

#include <imgui.h>

#include "backend/capture_thread.hpp"
#include "logview_window.hpp"
#include "ui_actions.hpp"

struct GLFWwindow;

namespace nexigen::logview {

/// @brief Per-view UI state: filter/find buffers and scroll/auto-follow state.
struct ViewUiState : ui::ViewScrollState {
    char filter_buf[512]{}; ///< Editable message-text filter buffer.
    char find_buf[128]{};   ///< Editable find query buffer.
    bool focus_find{false}; ///< Whether to focus the find input on the next frame.
};

/// @brief Shared mutable state for one run of the logview GUI.
struct UiState {
    CaptureThread* capture{nullptr};               ///< Active capture thread, when attached.
    CaptureStats capture_stats{};                  ///< Latest capture thread counters.
    std::string status{};                          ///< Status line shown in the toolbar.
    std::string ini_path{};                        ///< Persisted ImGui layout path.
    char save_path[512]{};                         ///< Save-export path input buffer.
    char open_path[512]{};                         ///< Open-import path input buffer.
    bool open_save{false};                         ///< Open the save modal on the next frame.
    bool open_open{false};                         ///< Open the file modal on the next frame.
    bool open_colors{false};                       ///< Open the colors modal on the next frame.
    bool clone_open{false};                        ///< Open the clone modal on the next frame.
    ViewId clone_target{0};                        ///< Source view of the pending clone.
    CloneMode clone_mode{CloneMode::Live};         ///< Clone mode.
    CloneOptions clone_options{};                  ///< Copy-state options for the pending clone.
    std::string clone_status{};                    ///< Clone error or clipping status text.
    ViewId save_view_id{0};                        ///< View exported by the save modal.
    ExportFormat save_format{ExportFormat::Jsonl}; ///< Selected export format.
    std::unordered_map<ViewId, ViewUiState> view_ui{};  ///< Per-view UI state.
    std::unordered_map<ViewId, ImGuiID> pending_dock{}; ///< Pending dock targets.
    ViewId float_view{0};                               ///< View to float on the next frame.
    std::uint64_t last_rejected{0};                     ///< Last observed capture rejection count.
    int smoke_frames{0};                                ///< Frames rendered for smoke/focus runs.
    bool first_frame{true};                             ///< Whether the first frame is pending.
    bool live{true};                                    ///< Whether live capture is attached.
    bool input_test{false};                             ///< Scripted input test active.
    bool log_view_focused{false};                       ///< Whether any log window has focus.
    bool auto_open_sources_popup{false};                ///< Open the sources popup this frame.
    bool force_eco{false};                              ///< Force the ECO badge for view tests.
    bool seen_pause_badge{false};                       ///< Observed the pause badge.
    bool seen_view_counters{false};                     ///< Observed the per-view counters.
    bool seen_eco_badge{false};                         ///< Observed the ECO badge.
    bool seen_floating_view{false};                     ///< Observed a floating view.
    std::size_t docked_views{0};                        ///< Docked log windows observed.
    std::optional<std::uint64_t> inspected_seq{};       ///< Inspected record sequence.
    bool seen_inspector_meta{false};                    ///< Observed inspector metadata.
    bool seen_navigation_controls{false};               ///< Observed navigation controls.
    bool seen_auto_scroll_active{false};                ///< Observed active auto-scroll.
    std::size_t navigation_hit_areas{0};                ///< Navigation hit areas observed.
    std::size_t splash_frames{0};                       ///< Frames rendered during the splash.
    double splash_elapsed_seconds{0.0};                 ///< Splash elapsed time in seconds.
    bool splash_aspect_fit{false};                      ///< Observed aspect-fit splash draw.
    std::size_t splash_ingested{0};                     ///< Records ingested during the splash.
    bool splash_input_ignored{true};                    ///< Splash ignored injected input.
    bool splash_input_test{false};                      ///< Scripted splash input test active.
    bool splash_ingest_test{false};                     ///< Scripted splash ingest test active.
    std::size_t splash_expected_views{0};               ///< View count expected after splash.
    int splash_workspace_frames{0};                     ///< Workspace frames after the splash.
    std::optional<std::uint64_t> expected_inspected_seq{}; ///< Expected inspect seq.
    ViewId view_test_focus_id{0};                          ///< View focused by the view test.
    bool view_test{false};                                 ///< Scripted view test active.
    int view_test_phase{0};                                ///< Current view-test phase index.
    std::array<ImVec2, 3> nav_rect_min{};                  ///< Navigation control rect minima.
    std::array<ImVec2, 3> nav_rect_max{};                  ///< Navigation control rect maxima.
    bool nav_rects_valid{false};                           ///< Navigation rects captured.
    bool view_test_toggle_off{false};                      ///< Auto-scroll toggled off by the test.
    bool view_test_toggle_on{false};                       ///< Auto-scroll toggled on by the test.
    bool view_test_wheel_off{false};                       ///< Wheel turned auto-scroll off.
    bool inject_wheel{false};                       ///< Inject a wheel event on the next frame.
    float inject_wheel_y{0.0F};                     ///< Injected wheel delta.
    bool focus_test_active{false};                  ///< Scripted focus test active.
    int focus_phase{0};                             ///< Current focus-test phase index.
    ViewId focus_view_id{0};                        ///< View driven by the focus test.
    std::uint64_t focus_before{0};                  ///< Bookmark count before the focus test.
    bool focus_ok{false};                           ///< Focused bookmark observation.
    bool focus_unfocused_ok{false};                 ///< Unfocused bookmark observation.
    bool focus_nav_unfocused_ok{false};             ///< Unfocused navigation observation.
    bool focus_nav_last_ok{false};                  ///< Last-record navigation observation.
    bool focus_nav_first_ok{false};                 ///< First-record navigation observation.
    ViewId focus_next_view{0};                      ///< View to focus on the next frame.
    bool focus_sources_next{false};                 ///< Focus the sources panel next frame.
    int input_phase{0};                             ///< Current input-test phase index.
    int input_phase_frames{0};                      ///< Frames spent in the current phase.
    bool capture_copy_rect{false};                  ///< Capture the copy-button rect.
    bool copy_rect_valid{false};                    ///< Copy-button rect captured.
    ImVec2 copy_rect_min{};                         ///< Copy-button rect minimum.
    ImVec2 copy_rect_max{};                         ///< Copy-button rect maximum.
    bool capture_open_modal_rect{false};            ///< Capture the open-button rect.
    bool open_modal_rect_valid{false};              ///< Open-button rect captured.
    ImVec2 open_modal_rect_min{};                   ///< Open-button rect minimum.
    ImVec2 open_modal_rect_max{};                   ///< Open-button rect maximum.
    bool copied{false};                             ///< Inspector copy observed.
    bool truncated{false};                          ///< Selected payload truncation observed.
    bool open_clicked{false};                       ///< Open modal confirmed in the test.
    bool layout_loaded{false};                      ///< Persisted layout exists at startup.
    std::optional<std::uint64_t> hovered_seq{};     ///< Hovered record sequence.
    bool inject_mouse_pos{false};                   ///< Inject a mouse position event.
    bool inject_mouse_down{false};                  ///< Inject a left-button down event.
    bool inject_mouse_up{false};                    ///< Inject a left-button up event.
    bool inject_right_down{false};                  ///< Inject a right-button down event.
    bool inject_right_up{false};                    ///< Inject a right-button up event.
    ImVec2 inject_pos{};                            ///< Injected mouse position.
    bool id_conflict_detected{false};               ///< ImGui reported an ID conflict.
    bool capture_row_rects{false};                  ///< Capture table row rectangles.
    std::size_t row_rect_count{0};                  ///< Captured row-rectangle count.
    std::array<ImVec2, 4> row_rect_min{};           ///< Row rectangle minima.
    std::array<ImVec2, 4> row_rect_max{};           ///< Row rectangle maxima.
    std::array<std::uint64_t, 4> row_seqs{};        ///< Row record sequences.
    bool menu_open_for_tests{false};                ///< Open the row menu for the target.
    std::optional<std::uint64_t> menu_target_seq{}; ///< Menu target sequence.
    bool capture_menu_rects{false};                 ///< Capture context-menu item rects.
    bool menu_message_rect_valid{false};            ///< Message menu rect captured.
    bool menu_record_rect_valid{false};             ///< Record menu rect captured.
    ImVec2 menu_message_rect_min{};                 ///< Message menu rect minimum.
    ImVec2 menu_message_rect_max{};                 ///< Message menu rect maximum.
    ImVec2 menu_record_rect_min{};                  ///< Record menu rect minimum.
    ImVec2 menu_record_rect_max{};                  ///< Record menu rect maximum.
    bool menu_message_copied{false};                ///< Message copy menu action observed.
    bool menu_record_copied{false};                 ///< Record copy menu action observed.
};

/// @brief Convert a model color to an ImGui color.
/// @param color Model RGBA color.
/// @return Equivalent ImGui color.
ImVec4 to_imgui(const Rgba& color);

/// @brief Monotonic raw-clock timestamp in nanoseconds.
/// @return Nanoseconds since an arbitrary origin, or zero on clock failure.
std::uint64_t monotonic_now_ns() noexcept;

/// @brief Process CPU time in nanoseconds.
/// @return Process CPU time, or zero on clock failure.
std::uint64_t process_cpu_ns() noexcept;

/// @brief Directory part of a path.
/// @param path File path.
/// @return Substring before the last `/`, or `"."` when none exists.
std::string parent_directory(const std::string& path);

/// @brief ImGui window title for one log view.
/// @param view View owning the window.
/// @return Title with the hidden view identity.
std::string window_title(const LogView& view);

/// @brief Dock id of the focused log window.
/// @param model View model supplying the focused view.
/// @return Dock id, or zero when no focused window exists.
ImGuiID focused_dock_id(LogViewModel& model);

/// @brief Per-view UI state, initialized from the view defaults on first use.
/// @param state Shared UI state.
/// @param view View whose state is requested.
/// @return Mutable per-view UI state.
ViewUiState& ui_for(UiState& state, const LogView& view);

// --- logview_controls.cpp seams ---
/// @brief Draw the top-level toolbar window.
/// @param model View model supplying actions and counters.
/// @param state UI state receiving dialog flags and status.
void draw_global_toolbar(LogViewModel& model, UiState& state);

/// @brief Draw the sources panel window.
/// @param model View model supplying the application registry.
/// @param state UI state receiving focus/dock requests.
void draw_sources(LogViewModel& model, UiState& state);

/// @brief Draw all controls of one log view above its records table.
/// @param model View model owning filter/find operations.
/// @param view View whose controls are drawn.
/// @param state Shared UI state.
/// @param ui Per-view UI state.
void draw_local_controls(LogViewModel& model, LogView& view, UiState& state, ViewUiState& ui);

// --- logview_table.cpp seams ---
/// @brief Delta of one record relative to the view's selected mode.
/// @param view View supplying delta mode and time anchor.
/// @param record Record to measure.
/// @return Delta in nanoseconds, or zero when not applicable.
std::int64_t selected_delta(const LogView& view, const RecordView& record);

/// @brief Draw one log window and its records table.
/// @param model View model supplying the row renderer.
/// @param view View whose window is drawn.
/// @param state UI state receiving focus and hover observations.
/// @return `true` when the window close button was pressed.
bool draw_log_view(LogViewModel& model, LogView& view, UiState& state);

// --- logview_panels.cpp seams ---
/// @brief Draw the inspector window for the focused view's selection.
/// @param model View model supplying the focused view.
/// @param state UI state receiving inspector observations.
void draw_inspector(LogViewModel& model, UiState& state);

/// @brief Draw the minimized activity map window.
/// @param model View model supplying the focused view.
void draw_minimap(LogViewModel& model);

/// @brief Draw the runtime status window.
/// @param model View model supplying captured runtime settings.
/// @param state UI state supplying capture counters and live status.
void draw_status(LogViewModel& model, UiState& state);

/// @brief Draw the empty-workspace prompt when no views are open.
/// @param model View model supplying view creation.
/// @param state UI state receiving view-creation failures.
void draw_workspace(LogViewModel& model, UiState& state);

// --- logview_modals.cpp seams ---
/// @brief Dispatch the save, open, colors and clone modal windows.
/// @param model View model owning the modal operations.
/// @param state UI state carrying modal flags and inputs.
void draw_modals(LogViewModel& model, UiState& state);

// --- logview_window.cpp seams used by the UI-test module ---
/// @brief Shut down ImGui, GLFW and the GUI window.
/// @param window Window to destroy; may be `nullptr`.
void shutdown_gui(GLFWwindow* window);

// --- logview_ui_tests.cpp seams used by the production window ---
/// @brief Run the scripted view and focus tests before opening the window.
/// @param model View model under test.
/// @param state UI state used by the scripts.
/// @param options Parsed command line.
/// @return `false` when a scripted test failed.
bool run_pre_gui_tests(LogViewModel& model, UiState& state, const UiOptions& options);

/// @brief Run the scripted `--actions-test` round and shut the GUI down.
/// @param model View model under test.
/// @param options Parsed command line.
/// @param window GUI window.
/// @param capture Capture thread; may be `nullptr`.
/// @return The actions-test verdict.
int run_actions_test(LogViewModel& model, const UiOptions& options, GLFWwindow* window,
                     CaptureThread* capture);

/// @brief Build one synthetic frame for the scripted splash-ingest test.
/// @param index Zero-based record index.
/// @return Synthetic informational frame.
nexigen::logging::LogFrame splash_test_frame(std::size_t index);

/// @brief Inject queued scripted input events into ImGui for this frame.
/// @param state UI state carrying pending input flags.
void inject_ui_input(UiState& state);

/// @brief Drive the scripted input test's phase machine.
/// @param model View model supplying rows and focused view.
/// @param state UI state carrying input phases and observations.
/// @return `true` when the scripted input run finished.
bool drive_input_script(LogViewModel& model, UiState& state);

/// @brief Advance the scripted view-test phase table.
/// @param model View model supplying the focused test view.
/// @param state UI state carrying the view-test phase and observations.
void drive_view_test(LogViewModel& model, UiState& state);

/// @brief Inject focus-script key events for the current phase.
/// @param model View model supplying the focused view.
/// @param state UI state carrying the focus-script phase.
void update_focus_script_input(LogViewModel& model, UiState& state);

/// @brief Advance the focus-script state machine for the current frame.
/// @param model View model supplying the focused view.
/// @param state UI state carrying focus-script phase and observations.
void update_focus_test_state(LogViewModel& model, UiState& state);

/// @brief Print scripted observations, shut down and compute the exit code.
/// @param model View model supplying the final counts.
/// @param state UI state holding the observations.
/// @param options Parsed command line.
/// @param window GUI window to shut down.
/// @param capture Capture thread to stop; may be `nullptr`.
/// @return Process exit code.
int report_ui_result(LogViewModel& model, UiState& state, const UiOptions& options,
                     GLFWwindow* window, CaptureThread* capture);

} // namespace nexigen::logview
