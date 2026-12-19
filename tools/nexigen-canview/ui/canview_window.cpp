/// @file canview_window.cpp
/// @brief Public canview desktop entry point: GLFW/ImGui lifecycle, dock layout,
///        splash, resource pacing, workspace frame loop and `run_gui`.
#include "canview_window.hpp"
#include "canview_ui_state.hpp"

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <GL/gl.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <imgui_internal.h>
#include <implot.h>

#include "jetbrains_mono_asset.hpp"
#include "pane_table.hpp"
#include <nexigen/viewer/process_time.hpp>
#include <nexigen/viewer/resource_guard.hpp>
#include <nexigen/viewer/splash_image.hpp>
#include <nexigen/viewer/theme.hpp>

namespace nexigen::canview {

namespace {

bool init_window(GLFWwindow*& window, float scale, bool hidden, const std::string& ini_path) {
    if (glfwInit() == GLFW_FALSE) {
        std::fprintf(stderr, "canview: cannot initialise GLFW\n");
        return false;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, hidden ? GLFW_FALSE : GLFW_TRUE);
    window = glfwCreateWindow(static_cast<int>(1600.0F * scale), static_cast<int>(900.0F * scale),
                              "nexigen-canview", nullptr, nullptr);
    if (window == nullptr) {
        glfwTerminate();
        return false;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImPlot::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = ini_path.c_str();
    viewer::apply_dark_theme();
    ImGui::GetStyle().ScaleAllSizes(scale);
    ImFontConfig font_config{};
    font_config.FontDataOwnedByAtlas = false;
    io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(assets::kJetBrainsMono.data()),
                                   static_cast<int>(assets::kJetBrainsMono.size()), 16.0F * scale,
                                   &font_config);
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");
    return true;
}

void shutdown_window(GLFWwindow* window) {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImPlot::DestroyContext();
    ImGui::DestroyContext();
    if (window != nullptr) {
        glfwDestroyWindow(window);
    }
    glfwTerminate();
}

void begin_frame() {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void end_frame(GLFWwindow* window) {
    ImGui::Render();
    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    glViewport(0, 0, width, height);
    const ImVec4 clear{0.05F, 0.055F, 0.065F, 1.0F};
    glClearColor(clear.x, clear.y, clear.z, clear.w);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glfwSwapBuffers(window);
}

} // namespace

float resolve_scale(const CliOptions& options) {
    if (options.ui_scale > 0.0F) {
        return options.ui_scale;
    }
    float scale_x = 1.0F;
    if (GLFWmonitor* monitor = glfwGetPrimaryMonitor(); monitor != nullptr) {
        float scale_y = 1.0F;
        glfwGetMonitorContentScale(monitor, &scale_x, &scale_y);
        scale_x = scale_x > scale_y ? scale_x : scale_y;
    }
    return std::clamp(scale_x, 1.0F, 4.0F);
}

std::string layout_ini_path() {
    std::string path = default_config_path();
    if (const std::size_t slash = path.find_last_of('/'); slash != std::string::npos) {
        path.resize(slash);
        std::error_code error;
        std::filesystem::create_directories(path, error);
        return path + "/canview-layout.ini";
    }
    return "canview-layout.ini";
}

bool show_splash(GLFWwindow* window, const CliOptions& options,
                 std::optional<viewer::SplashImage>& splash) {
    if (!splash.has_value() && !options.ui_splash_test) {
        return false;
    }
    const auto started = std::chrono::steady_clock::now();
    std::size_t frames = 0U;
    while (std::chrono::steady_clock::now() - started < std::chrono::seconds(1)) {
        glfwPollEvents();
        begin_frame();
        if (splash.has_value()) {
            viewer::draw_splash(*splash, 1.0F);
        }
        end_frame(window);
        ++frames;
    }
    if (!options.ui_splash_test) {
        return false;
    }
    std::printf("UI_SPLASH texture=%d width=%d height=%d frames=%zu elapsed_ms=1000 fallback=%d\n",
                splash.has_value() && splash->valid() ? 1 : 0,
                splash.has_value() ? splash->width() : 0, splash.has_value() ? splash->height() : 0,
                frames, splash.has_value() ? 0 : 1);
    return true;
}

void observe_resources(UiState& state, std::uint64_t now) {
    const std::uint64_t cpu = viewer::process_cpu_ns();
    std::uint64_t rate = 0U;
    const std::uint64_t received = state.ring->tail();
    if (state.last_rate_time != 0U && now > state.last_rate_time) {
        rate = (received - state.last_rate_count) * 1'000'000'000ULL / (now - state.last_rate_time);
    }
    state.last_rate_count = received;
    state.last_rate_time = now;
    state.last_cpu_ns = cpu;
    static_cast<void>(state.guard.observe(now, cpu, rate));
}

void step_background(UiState& state) {
    if (CanView* focused = state.model->focused(); focused != nullptr) {
        pump_find(*focused);
    }
    pump_import(state);
    pump_export(state);
    if (state.reindexer != nullptr && state.reindexer->active()) {
        static_cast<void>(state.reindexer->step(*state.ring));
        if (!state.reindexer->active()) {
            refresh_registry_views(state);
        }
    }
}

bool layout_has_docking(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return false;
    }
    const std::string content((std::istreambuf_iterator<char>(file)),
                              std::istreambuf_iterator<char>());
    return content.find("DockId=") != std::string::npos &&
           content.find("canview-view-") != std::string::npos;
}

void build_dock_layout(ImGuiID dockspace_id, UiState& state) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::DockBuilderRemoveNode(dockspace_id);
    ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace_id, viewport->Size);

    ImGuiID main_id = dockspace_id;
    const ImGuiID toolbar_id =
        ImGui::DockBuilderSplitNode(main_id, ImGuiDir_Up, 0.075F, nullptr, &main_id);
    const ImGuiID left_id =
        ImGui::DockBuilderSplitNode(main_id, ImGuiDir_Left, 0.28F, nullptr, &main_id);
    const ImGuiID bottom_id =
        ImGui::DockBuilderSplitNode(main_id, ImGuiDir_Down, 0.28F, nullptr, &main_id);
    ImGuiID inspector_id = bottom_id;
    const ImGuiID heatmap_id =
        ImGui::DockBuilderSplitNode(inspector_id, ImGuiDir_Right, 0.5F, nullptr, &inspector_id);
    ImGuiID channels_id = left_id;
    const ImGuiID status_id =
        ImGui::DockBuilderSplitNode(channels_id, ImGuiDir_Down, 0.42F, nullptr, &channels_id);

    const std::string toolbar_label(pane_label("draw_toolbar"));
    const std::string channels_label(pane_label("draw_channels"));
    const std::string status_label(pane_label("draw_status"));
    const std::string inspector_label(pane_label("draw_inspector"));
    const std::string heatmap_label(pane_label("draw_heatmap"));
    ImGui::DockBuilderDockWindow(toolbar_label.c_str(), toolbar_id);
    ImGui::DockBuilderDockWindow(channels_label.c_str(), channels_id);
    ImGui::DockBuilderDockWindow(status_label.c_str(), status_id);
    ImGui::DockBuilderDockWindow(inspector_label.c_str(), inspector_id);
    ImGui::DockBuilderDockWindow(heatmap_label.c_str(), heatmap_id);
    for (const auto& entry : state.model->views()) {
        if (entry->live()) {
            const std::string title = view_window_label(*entry);
            ImGui::DockBuilderDockWindow(title.c_str(), main_id);
        }
    }
    ImGui::DockBuilderFinish(dockspace_id);
}

namespace {

void workspace_pump(UiState& state, std::uint64_t now) {
    observe_resources(state, now);
    ingest_ingress(state, now);
    step_background(state);
    state.hovered_seq.reset();
}

void workspace_draw(UiState& state, const CliOptions& options, const CanViewConfig& config,
                    GLFWwindow* window, std::uint64_t now) {
    begin_frame();
    const ImGuiID dockspace_id = ImGui::DockSpaceOverViewport(
        0, ImGui::GetMainViewport(), ImGuiDockNodeFlags_PassthruCentralNode);
    if (!state.dock_built) {
        if (state.layout_needs_build) {
            build_dock_layout(dockspace_id, state);
        }
        state.dock_built = true;
    }
    if (ImGui::IsAnyItemActive() || ImGui::GetIO().WantTextInput) {
        state.guard.note_input();
    }
    if (state.guard.recompute_due(now)) {
        state.model->step_rebuilds();
    }
    handle_hotkeys(state);
    draw_toolbar(state, config, options);
    draw_channels(state, config);
    draw_clone_modal(state);
    draw_rename_modal(state);
    for (const auto& entry : state.model->views()) {
        draw_view(state, *entry, config);
    }
    if (state.close_view.has_value()) {
        static_cast<void>(state.model->remove_view(*state.close_view));
        state.close_view.reset();
    }
    draw_inspector(state);
    draw_status(state, config);
    draw_heatmap(state, config);
    end_frame(window);
}

void workspace_pace(const UiState& state, const CliOptions& options, std::uint64_t now) {
    const std::uint64_t target_fps = state.guard.mode() == viewer::ResourceMode::Eco
                                         ? std::max(5U, std::min(10U, options.ui_fps / 2U))
                                         : options.ui_fps;
    const std::uint64_t target_ns = 1'000'000'000ULL / target_fps;
    const std::uint64_t elapsed_ns = monotonic_ns() - now;
    if (elapsed_ns < target_ns) {
        std::this_thread::sleep_for(std::chrono::nanoseconds(target_ns - elapsed_ns));
    }
}

} // namespace

std::size_t workspace_loop(UiState& state, const CliOptions& options, const CanViewConfig& config,
                           GLFWwindow* window) {
    std::size_t frames = 0U;
    while (!glfwWindowShouldClose(window) && !g_stop.load(std::memory_order_relaxed)) {
        glfwPollEvents();
        const std::uint64_t now = monotonic_ns();
        workspace_pump(state, now);
        workspace_draw(state, options, config, window, now);
        ++frames;
        workspace_pace(state, options, now);
        if (options.ui_smoke && frames >= 2U) {
            break;
        }
    }
    return frames;
}

void shutdown_state(UiState& state) {
    if (state.import_running) {
        state.import_cancel.store(true, std::memory_order_relaxed);
        if (state.import_future.valid()) {
            state.import_future.wait();
        }
        state.import_running = false;
    }
    if (state.export_writer != nullptr) {
        state.export_writer->cancel();
        state.export_writer.reset();
        state.export_decoder.reset();
        state.export_router = nullptr;
        state.export_registry.reset();
    }
    if (state.capture != nullptr) {
        state.capture->stop();
    }
}

bool is_model_script(const CliOptions& options) {
    return options.ui_actions_test || options.ui_view_test || options.ui_focus_test ||
           options.ui_input_test;
}

bool open_window(GLFWwindow*& window, const CliOptions& options, float scale,
                 const std::string& layout_path) {
    if (!init_window(window, scale, options.ui_smoke || options.ui_splash_test, layout_path)) {
        return false;
    }
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    std::signal(SIGHUP, on_signal);
    g_stop.store(false, std::memory_order_relaxed);
    if (options.ui_scale > 0.0F) {
        std::printf("UI_SCALE scale=%.2f\n", static_cast<double>(options.ui_scale));
    }
    return true;
}

std::optional<viewer::SplashImage> load_splash() {
    if (auto loaded = viewer::SplashImage::load_embedded(); loaded) {
        return std::optional<viewer::SplashImage>{std::move(*loaded)};
    }
    return std::nullopt;
}

void run_workspace(UiState& state, const CliOptions& options, const CanViewConfig& config,
                   GLFWwindow* window) {
    std::optional<viewer::SplashImage> splash = load_splash();
    const bool splash_only = show_splash(window, options, splash);
    splash.reset();
    if (splash_only) {
        return;
    }
    const std::size_t frames = workspace_loop(state, options, config, window);
    if (options.ui_smoke) {
        std::printf("UI_SMOKE views=%zu frames=%zu ready=1\n", state.model->views().size(), frames);
    }
}

void finish_gui(UiState& state, CanViewConfig& config, GLFWwindow* window) {
    shutdown_state(state);
    config.views = state.model->to_json();
    shutdown_window(window);
}

int run_gui(const CliOptions& options, CanViewConfig& config) {
    UiState state{};
    if (!initialize(state, options, config)) {
        std::fprintf(stderr, "canview: %s\n", state.status.c_str());
        return 1;
    }
    if (is_model_script(options)) {
        return run_model_script(options, state);
    }
    const float scale = resolve_scale(options);
    const std::string layout_path = layout_ini_path();
    state.layout_needs_build = !layout_has_docking(layout_path);
    GLFWwindow* window = nullptr;
    if (!open_window(window, options, scale, layout_path)) {
        return 1;
    }
    run_workspace(state, options, config, window);
    finish_gui(state, config, window);
    return 0;
}

} // namespace nexigen::canview
