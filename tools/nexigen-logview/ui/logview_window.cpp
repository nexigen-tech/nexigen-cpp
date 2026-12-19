#include "logview_window.hpp"
#include "logview_ui_state.hpp"
#include "pane_table.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include <GL/gl.h>
#include <GLFW/glfw3.h>

#include <imgui.h>
#include <imgui_internal.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>

#include "backend/capture_thread.hpp"
#include "logview_config.hpp"
#include "ui_actions.hpp"
#include <nexigen/viewer/process_time.hpp>
#include <nexigen/viewer/resource_guard.hpp>
#include <nexigen/viewer/splash_image.hpp>
#include <nexigen/viewer/theme.hpp>
#include "ui_scale.hpp"

#if __has_include("jetbrains_mono_asset.hpp")
#include "jetbrains_mono_asset.hpp"
#define NEXIGEN_LOGVIEW_HAS_FONT 1
#else
#define NEXIGEN_LOGVIEW_HAS_FONT 0
#endif

namespace nexigen::logview {

bool init_gui(UiState& state, const UiOptions& options, GLFWwindow*& window) {
    glfwSetErrorCallback([](int code, const char* description) {
        std::fprintf(stderr, "nexigen-logview: glfw error %d: %s\n", code, description);
    });
    if (glfwInit() == GLFW_FALSE) {
        std::fprintf(stderr, "nexigen-logview: cannot initialise GLFW\n");
        return false;
    }
    float scale = options.ui_scale;
    if (scale <= 0.0F) {
        float scale_x = 1.0F;
        float scale_y = 1.0F;
        if (GLFWmonitor* monitor = glfwGetPrimaryMonitor(); monitor != nullptr) {
            glfwGetMonitorContentScale(monitor, &scale_x, &scale_y);
        }
        scale = clamp_auto_ui_scale(scale_x > scale_y ? scale_x : scale_y);
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, options.smoke ? GLFW_FALSE : GLFW_TRUE);
    window = glfwCreateWindow(static_cast<int>(std::lround(1600.0F * scale)),
                              static_cast<int>(std::lround(900.0F * scale)), "nexigen-logview",
                              nullptr, nullptr);
    if (window == nullptr) {
        glfwTerminate();
        std::fprintf(stderr, "nexigen-logview: cannot create a window\n");
        return false;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = state.ini_path.c_str();
    viewer::apply_dark_theme();
    ImGui::GetStyle().ScaleAllSizes(scale);
#if NEXIGEN_LOGVIEW_HAS_FONT
    ImFontConfig font_config{};
    font_config.FontDataOwnedByAtlas = false;
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(assets::kJetBrainsMono.data()),
                                   static_cast<int>(assets::kJetBrainsMono.size()), 16.0F * scale,
                                   &font_config);
#endif
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");
    return true;
}

void shutdown_gui(GLFWwindow* window) {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    if (window != nullptr) {
        glfwDestroyWindow(window);
    }
    glfwTerminate();
}

void draw_default_layout(ImGuiID dockspace, const LogViewModel& model) {
    // Rebuild from a clean node so a stale layout from an older viewer version
    // cannot accumulate dock depth across smoke runs or upgrades.
    ImGui::DockBuilderRemoveNode(dockspace);
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->Size);
    ImGuiID main = dockspace;
    ImGuiID top = ImGui::DockBuilderSplitNode(main, ImGuiDir_Up, 0.08F, nullptr, &main);
    ImGuiID bottom = ImGui::DockBuilderSplitNode(main, ImGuiDir_Down, 0.28F, nullptr, &main);
    ImGuiID left = ImGui::DockBuilderSplitNode(main, ImGuiDir_Left, 0.22F, nullptr, &main);
    ImGuiID right = ImGui::DockBuilderSplitNode(main, ImGuiDir_Right, 0.12F, nullptr, &main);
    const std::string toolbar_label(pane_label("draw_global_toolbar"));
    const std::string sources_label(pane_label("draw_sources"));
    const std::string minimap_label(pane_label("draw_minimap"));
    const std::string inspector_label(pane_label("draw_inspector"));
    const std::string status_label(pane_label("draw_status"));
    ImGui::DockBuilderDockWindow(toolbar_label.c_str(), top);
    for (std::size_t i = 0; i < model.view_count(); ++i) {
        if (const LogView* view = model.view_at(i); view != nullptr) {
            ImGui::DockBuilderDockWindow(window_title(*view).c_str(), main);
        }
    }
    ImGui::DockBuilderDockWindow(sources_label.c_str(), left);
    ImGui::DockBuilderDockWindow(minimap_label.c_str(), right);
    ImGui::DockBuilderDockWindow(inspector_label.c_str(), bottom);
    ImGui::DockBuilderDockWindow(status_label.c_str(), bottom);
    ImGui::DockBuilderFinish(dockspace);
}

void process_model_frame(LogViewModel& model, UiState& state, CaptureThread* capture) {
    if (capture != nullptr) {
        state.capture_stats = capture->stats();
        static_cast<void>(model.drain(capture->ingress(), state.capture_stats.overflow));
        if (state.capture_stats.rejected > state.last_rejected) {
            model.note_rejected(state.capture_stats.rejected - state.last_rejected);
            state.last_rejected = state.capture_stats.rejected;
        }
    }
    const std::uint64_t now_ns = monotonic_now_ns();
    static_cast<void>(model.tick(now_ns, viewer::process_cpu_ns()));
    if (!model.guard().recompute_due(now_ns)) {
        return;
    }
    model.step_filter_rebuilds(20'000U);
    model.step_finds(20'000U);
    if (model.importing()) {
        model.step_import(2'000U);
    }
    if (model.exporting()) {
        model.step_export(1'024U);
    }
}

void handle_copy_shortcut(LogViewModel& model, UiState& state) {
    if (!ImGui::GetIO().KeyCtrl || !ImGui::IsKeyPressed(ImGuiKey_C)) {
        return;
    }
    LogView* view = model.focused_view();
    if (view == nullptr) {
        return;
    }
    const auto seq = state.hovered_seq.has_value() ? state.hovered_seq : view->last_selected();
    if (!seq.has_value() || !view->history().find(*seq).has_value()) {
        return;
    }
    view->select_only(*seq);
    const std::string text = ui::copy_selected(model);
    if (!text.empty()) {
        ImGui::SetClipboardText(text.c_str());
        state.status = "record copied";
    }
}

void handle_bookmark_shortcut(LogViewModel& model, UiState& state) {
    LogView* view = model.focused_view();
    if (view == nullptr) {
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_F2)) {
        if (const auto seq = view->last_selected(); seq.has_value()) {
            static_cast<void>(view->toggle_bookmark(*seq));
        }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_F3)) {
        const auto seq = ImGui::GetIO().KeyShift ? view->previous_bookmark(view->last_selected())
                                                 : view->next_bookmark(view->last_selected());
        if (seq.has_value()) {
            view->select_only(*seq);
            ui_for(state, *view).scroll_to = seq;
        }
    }
}

void handle_attention_shortcut(LogViewModel& model, UiState& state) {
    LogView* view = model.focused_view();
    if (view == nullptr || !ImGui::IsKeyPressed(ImGuiKey_F4)) {
        return;
    }
    const auto seq = ImGui::GetIO().KeyShift ? view->previous_attention(view->last_selected())
                                             : view->next_attention(view->last_selected());
    if (seq.has_value()) {
        view->select_only(*seq);
        ui_for(state, *view).scroll_to = seq;
    }
}

/// @brief Toggle pause when Space is pressed.
void handle_pause_shortcut(LogView& view) {
    if (ImGui::IsKeyPressed(ImGuiKey_Space)) {
        view.set_paused(!view.paused());
    }
}

/// @brief Anchor T0 to the selected frame when T is pressed.
void handle_anchor_shortcut(LogView& view) {
    if (!ImGui::IsKeyPressed(ImGuiKey_T)) {
        return;
    }
    const auto seq = view.last_selected();
    if (!seq.has_value()) {
        return;
    }
    const auto record = view.history().find(*seq);
    if (!record.has_value() || !record->is_frame()) {
        return;
    }
    view.time().set_anchor(static_cast<std::int64_t>(record->frame->timestamp_ns));
}

/// @brief Handle Ctrl+Home/Ctrl+End navigation shortcuts.
void handle_navigation_shortcuts(LogView& view, UiState& state, const ImGuiIO& io) {
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Home)) {
        ui::navigate_first(view, ui_for(state, view));
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_End)) {
        ui::navigate_last(view, ui_for(state, view));
    }
}

/// @brief Handle Ctrl+A select-all and Ctrl+F find-focus shortcuts.
void handle_selection_shortcuts(LogView& view, UiState& state, const ImGuiIO& io) {
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A)) {
        view.select_all_visible();
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F)) {
        ui_for(state, view).focus_find = true;
    }
}

void handle_view_shortcuts(LogViewModel& model, UiState& state) {
    LogView* view = model.focused_view();
    if (view == nullptr) {
        return;
    }
    handle_pause_shortcut(*view);
    handle_anchor_shortcut(*view);
    const ImGuiIO& io = ImGui::GetIO();
    handle_navigation_shortcuts(*view, state, io);
    handle_selection_shortcuts(*view, state, io);
}

void handle_shortcuts(LogViewModel& model, UiState& state) {
    if (!ui::shortcuts_allowed(state.log_view_focused, ImGui::GetIO().WantTextInput)) {
        return;
    }
    handle_view_shortcuts(model, state);
    handle_bookmark_shortcut(model, state);
    handle_attention_shortcut(model, state);
    handle_copy_shortcut(model, state);
}

void present_frame(GLFWwindow* window) {
    ImGui::Render();
    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    glViewport(0, 0, width, height);
    glClearColor(0.06F, 0.07F, 0.08F, 1.0F);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glfwSwapBuffers(window);
}

bool run_splash(GLFWwindow* window, LogViewModel& model, UiState& state, CaptureThread* capture,
                const viewer::SplashImage& image, double seconds) {
    const auto start = std::chrono::steady_clock::now();
    const auto deadline = start + std::chrono::duration<double>(seconds);
    while (!glfwWindowShouldClose(window) && std::chrono::steady_clock::now() < deadline) {
        glfwPollEvents();
        if (glfwWindowShouldClose(window)) {
            break;
        }
        process_model_frame(model, state, capture);
        if (state.splash_ingest_test && state.splash_ingested < 50U) {
            model.ingest_frame(splash_test_frame(state.splash_ingested), 0U);
            ++state.splash_ingested;
        }
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        if (state.splash_input_test) {
            ImGuiIO& io = ImGui::GetIO();
            if (state.splash_frames == 0U) {
                io.AddMousePosEvent(io.DisplaySize.x * 0.5F, io.DisplaySize.y * 0.5F);
                io.AddMouseButtonEvent(0, true);
                io.AddKeyEvent(ImGuiKey_Space, true);
            } else if (state.splash_frames == 1U) {
                io.AddMouseButtonEvent(0, false);
                io.AddKeyEvent(ImGuiKey_Space, false);
            }
        }
        ImGui::NewFrame();
        viewer::draw_splash(image, 1.0F);
        state.splash_aspect_fit = true;
        if (state.splash_input_test && (ImGui::IsAnyItemHovered() || ImGui::IsAnyItemActive())) {
            state.splash_input_ignored = false;
        }
        present_frame(window);
        ++state.splash_frames;
        state.splash_elapsed_seconds =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    }
    return !glfwWindowShouldClose(window);
}

/// @brief Prepare the UI state for one run.
///
/// @param state UI state to initialize.
/// @param model View model supplying the open views.
/// @param options Parsed command line.
void initialize_ui_state(UiState& state, LogViewModel& model, const UiOptions& options) {
    state.live = options.live;
    state.input_test = options.input_test;
    state.view_test = options.view_test;
    state.splash_input_test =
        options.splash_test && std::getenv("NEXIGEN_LOGVIEW_SPLASH_TEST_INPUT") != nullptr;
    state.splash_ingest_test =
        options.splash_test && std::getenv("NEXIGEN_LOGVIEW_SPLASH_TEST_INGEST") != nullptr;
    state.ini_path = parent_directory(default_config_path()) + "/logview-layout.ini";
    {
        std::error_code error;
        state.layout_loaded = std::filesystem::exists(state.ini_path, error);
        std::filesystem::create_directories(parent_directory(state.ini_path), error);
    }
    for (std::size_t i = 0; i < model.view_count(); ++i) {
        if (const LogView* view = model.view_at(i); view != nullptr) {
            static_cast<void>(ui_for(state, *view));
        }
    }
    std::snprintf(state.save_path, sizeof(state.save_path), "/tmp/nexigen-logview-export.jsonl");
    std::snprintf(state.open_path, sizeof(state.open_path), "%s", options.open_path.c_str());
}

/// @brief Start the capture thread when the run is live.
///
/// @param model View model supplying the service configuration.
/// @param state UI state receiving a capture failure status.
/// @param options Parsed command line.
/// @return The capture thread, or `nullptr` when not live or unavailable.
std::unique_ptr<CaptureThread> start_capture(LogViewModel& model, UiState& state,
                                             const UiOptions& options) {
    if (!options.live) {
        return nullptr;
    }
    auto capture =
        std::make_unique<CaptureThread>(model.config().service_name, model.config().capture_thread);
    const auto started = capture->start();
    if (!started) {
        state.status =
            "capture unavailable: " + std::string(nexigen::core::to_string(started.error()));
        return nullptr;
    }
    return capture;
}

/// @brief Whether the run starts without showing the splash screen.
///
/// @param options Parsed command line.
/// @return `true` for smoke and scripted runs.
bool splash_skipped(const UiOptions& options) {
    return options.smoke || options.actions_test || options.input_test || options.view_test ||
           options.focus_test;
}

/// @brief Result of loading the splash asset.
struct SplashLoad {
    std::optional<viewer::SplashImage> image{}; ///< Loaded image, when available.
    bool exit{false};                           ///< Whether the process must exit now.
    int exit_code{0};                           ///< Exit code for the early exit.
};

/// @brief Load the splash image when the run asks for one.
///
/// @param options Parsed command line.
/// @param window GUI window to shut down on an early exit.
/// @param capture Capture thread to stop on an early exit; may be `nullptr`.
/// @param skip_splash Whether this run skips the splash.
/// @return The loaded image or an early-exit request.
SplashLoad load_splash(const UiOptions& options, GLFWwindow* window, CaptureThread* capture,
                       bool skip_splash) {
    SplashLoad result{};
    if (!options.splash_test && skip_splash) {
        return result;
    }
    auto loaded = viewer::SplashImage::load_embedded();
    if (options.splash_test && std::getenv("NEXIGEN_LOGVIEW_SPLASH_TEST_FAIL") != nullptr) {
        loaded = std::unexpected(nexigen::core::ErrorCode::CorruptData);
    }
    if (loaded) {
        result.image.emplace(std::move(*loaded));
        return result;
    }
    std::fprintf(stderr, "nexigen-logview: splash unavailable: %s\n",
                 std::string(nexigen::core::to_string(loaded.error())).c_str());
    if (!options.splash_test) {
        return result;
    }
    std::printf("UI_SPLASH fallback=1\n");
    if (capture != nullptr) {
        capture->stop();
    }
    shutdown_gui(window);
    result.exit = true;
    return result;
}

/// @brief Show the splash screen (or run its test) before the workspace.
///
/// @param model View model supplying the records shown during the splash.
/// @param state UI state carrying the splash counters.
/// @param options Parsed command line.
/// @param window GUI window.
/// @param capture Capture thread; may be `nullptr`.
/// @param skip_splash Whether this run skips the splash.
/// @param splash Loaded splash image; released after the phase.
/// @param exit_code Receives the early exit code.
/// @return `false` when the process must exit, with `exit_code` set.
bool run_splash_phase(LogViewModel& model, UiState& state, const UiOptions& options,
                      GLFWwindow* window, CaptureThread* capture, bool skip_splash,
                      std::optional<viewer::SplashImage>& splash, int& exit_code) {
    if (options.splash_test) {
        if (!splash.has_value()) {
            if (capture != nullptr) {
                capture->stop();
            }
            shutdown_gui(window);
            exit_code = 1;
            return false;
        }
        state.splash_expected_views = model.view_count();
        const bool completed = run_splash(window, model, state, capture, *splash, 1.0);
        std::printf("UI_SPLASH width=%d height=%d texture=%d frames=%zu elapsed_ms=%.1f "
                    "aspect_fit=%d records=%zu ingested=%zu input_ignored=%d\n",
                    splash->width(), splash->height(), splash->valid() ? 1 : 0, state.splash_frames,
                    state.splash_elapsed_seconds * 1000.0, state.splash_aspect_fit,
                    model.display_count(), state.splash_ingested,
                    state.splash_input_ignored ? 1 : 0);
        splash.reset();
        if (completed) {
            // Fall through to a short workspace session so the test can confirm the
            // workspace appears and the records ingested during the splash are present.
            return true;
        }
        if (capture != nullptr) {
            capture->stop();
        }
        shutdown_gui(window);
        exit_code = 0;
        return false;
    }
    if (skip_splash || !splash.has_value()) {
        return true;
    }
    const bool completed = run_splash(window, model, state, capture, *splash, 1.0);
    splash.reset();
    if (completed) {
        return true;
    }
    if (capture != nullptr) {
        capture->stop();
    }
    shutdown_gui(window);
    exit_code = 0;
    return false;
}

/// @brief Draw one workspace frame: dockspace, windows and per-view tables.
///
/// @param model View model supplying the views.
/// @param state UI state carrying the layout and script flags.
/// @param options Parsed command line.
/// @param layout_done Whether the default layout was already applied.
void draw_workspace_frame(LogViewModel& model, UiState& state, const UiOptions& options,
                          bool& layout_done) {
    const ImGuiID dockspace = ImGui::DockSpaceOverViewport();
    if (!layout_done) {
        layout_done = true;
        std::error_code layout_error;
        if (options.smoke || options.view_test ||
            !std::filesystem::exists(state.ini_path, layout_error)) {
            draw_default_layout(dockspace, model);
        }
    }
    draw_global_toolbar(model, state);
    draw_sources(model, state);
    draw_workspace(model, state);
    std::vector<ViewId> close_views;
    for (std::size_t i = 0; i < model.view_count(); ++i) {
        LogView* view = model.view_at(i);
        if (view == nullptr) {
            break;
        }
        if (draw_log_view(model, *view, state)) {
            close_views.push_back(view->id());
        }
    }
    for (const ViewId id : close_views) {
        static_cast<void>(model.close_view(id));
        state.view_ui.erase(id);
        state.pending_dock.erase(id);
        state.log_view_focused = false;
    }
    if (options.view_test && state.view_test_focus_id != 0) {
        model.focus_view(state.view_test_focus_id);
    }
    if (options.view_test) {
        drive_view_test(model, state);
    }
}

/// @brief Whether the current frame finishes a scripted run.
///
/// @param options Parsed command line.
/// @param state UI state carrying the scripted-run counters.
/// @return `true` when the smoke/view/focus/splash run is complete.
bool frame_test_done(const UiOptions& options, UiState& state) {
    if (options.smoke) {
        return ++state.smoke_frames >= 2;
    }
    if (options.view_test) {
        return state.view_test_phase >= 10;
    }
    if (options.focus_test) {
        return ++state.smoke_frames >= 12;
    }
    if (options.splash_test) {
        return state.splash_workspace_frames >= 6;
    }
    return false;
}

/// @brief Pump window events at the rate the resource guard allows.
///
/// @param model View model supplying the guard mode.
void pump_window_events(LogViewModel& model) {
    if (model.guard().mode() == viewer::ResourceMode::Eco) {
        glfwWaitEventsTimeout(1.0 / 15.0);
    } else {
        glfwPollEvents();
    }
}

/// @brief Run the interactive frame loop until the window closes or a test ends.
///
/// @param model View model under test.
/// @param state UI state mutated across frames.
/// @param options Parsed command line.
/// @param window GUI window.
/// @param capture Capture thread; may be `nullptr`.
void run_frame_loop(LogViewModel& model, UiState& state, const UiOptions& options,
                    GLFWwindow* window, CaptureThread* capture) {
    bool layout_done = false;
    while (glfwWindowShouldClose(window) == GLFW_FALSE) {
        pump_window_events(model);
        if (glfwWindowShouldClose(window) != GLFW_FALSE) {
            break;
        }
        process_model_frame(model, state, capture);
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        inject_ui_input(state);
        if (options.focus_test) {
            update_focus_script_input(model, state);
        }
        ImGui::NewFrame();
        state.log_view_focused = false;
        draw_workspace_frame(model, state, options, layout_done);
        if (options.focus_test && state.focus_test_active) {
            update_focus_test_state(model, state);
        }
        draw_inspector(model, state);
        draw_minimap(model);
        draw_status(model, state);
        draw_modals(model, state);
        if (state.input_test && ImGui::GetCurrentContext()->DebugDrawIdConflictsId != 0) {
            state.id_conflict_detected = true;
        }
        handle_shortcuts(model, state);
        const bool input_done = drive_input_script(model, state);
        present_frame(window);
        if (options.splash_test) {
            ++state.splash_workspace_frames;
        }
        const bool test_done = frame_test_done(options, state);
        if (input_done || test_done) {
            break;
        }
    }
}

int run_ui(LogViewModel& model, const UiOptions& options) {
    UiState state{};
    initialize_ui_state(state, model, options);
    if (!run_pre_gui_tests(model, state, options)) {
        return 1;
    }
    GLFWwindow* window = nullptr;
    if (!init_gui(state, options, window)) {
        return 1;
    }
    std::unique_ptr<CaptureThread> capture = start_capture(model, state, options);
    state.capture = capture.get();
    const bool skip_splash = splash_skipped(options);
    SplashLoad splash = load_splash(options, window, capture.get(), skip_splash);
    if (splash.exit) {
        return splash.exit_code;
    }
    int exit_code = 0;
    if (!run_splash_phase(model, state, options, window, capture.get(), skip_splash, splash.image,
                          exit_code)) {
        return exit_code;
    }
    if (options.actions_test) {
        return run_actions_test(model, options, window, capture.get());
    }
    run_frame_loop(model, state, options, window, capture.get());
    return report_ui_result(model, state, options, window, capture.get());
}

} // namespace nexigen::logview
