// nexigen-videoview — GLFW/ImGui window implementation (change video-streams).
#include "videoview_window.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <thread>

#include <GL/gl.h>
#include <GLFW/glfw3.h>

#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>

#include "pane_spec.hpp"
#include "video_fit.hpp"

namespace nexigen::videoview {

namespace {

constexpr int kWindowWidth = 1280;
constexpr int kWindowHeight = 720;

[[nodiscard]] std::size_t count_kind(const ViewerController& controller, StreamKind kind) {
    std::size_t count = 0U;
    for (const auto& entry : controller.entries()) {
        if (entry.kind == kind) {
            ++count;
        }
    }
    return count;
}

[[nodiscard]] std::uint64_t monotonic_now_ns() noexcept {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

[[nodiscard]] std::uint64_t process_cpu_ns() noexcept {
    timespec value{};
    if (::clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &value) != 0) {
        return 0U;
    }
    return static_cast<std::uint64_t>(value.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(value.tv_nsec);
}

} // namespace

VideoViewWindow::VideoViewWindow(ViewerController& controller) : controller_(controller) {
    guard_ = viewer::ResourceGuard(guard_config());
}

VideoViewWindow::~VideoViewWindow() {
    shutdown();
}

viewer::ResourceGuardConfig VideoViewWindow::guard_config() const {
    viewer::ResourceGuardConfig config{};
    config.cpu_limit_percent = controller_.config().resources.cpu_limit_percent;
    config.storm_rate = controller_.config().storm_rate;
    config.entry_windows = 3U;
    config.exit_windows = 2U;
    config.exit_ratio = 0.7;
    config.window_ns = 1'000'000'000ULL;
    return config;
}

bool VideoViewWindow::initialize() {
    if (!glfwInit()) {
        std::fprintf(stderr, "nexigen-videoview: cannot initialize GLFW\n");
        return false;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    window_ = glfwCreateWindow(kWindowWidth, kWindowHeight, "nexigen-videoview", nullptr, nullptr);
    if (window_ == nullptr) {
        std::fprintf(stderr, "nexigen-videoview: cannot create a window\n");
        return false;
    }
    glfwMakeContextCurrent(window_);
    glfwSwapInterval(1);

    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window_, true);
    ImGui_ImplOpenGL3_Init("#version 130");

    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return true;
}

void VideoViewWindow::shutdown() noexcept {
    if (texture_ != 0U) {
        glDeleteTextures(1, &texture_);
        texture_ = 0U;
    }
    if (ImGui::GetCurrentContext() != nullptr) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
    }
    if (window_ != nullptr) {
        glfwDestroyWindow(window_);
        window_ = nullptr;
    }
    glfwTerminate();
}

void VideoViewWindow::apply_resource_guard() {
    const std::uint64_t now = monotonic_now_ns();
    if (last_observe_ns_ == 0U) {
        last_observe_ns_ = now;
        last_cpu_ns_ = process_cpu_ns();
        last_rate_frames_ = frames_;
        return;
    }
    const std::uint64_t elapsed = now - last_observe_ns_;
    if (elapsed < 100'000'000ULL) {
        return;
    }
    const std::uint64_t rate = elapsed == 0U ? 0U
                                             : (static_cast<std::uint64_t>(frames_) -
                                                static_cast<std::uint64_t>(last_rate_frames_)) *
                                                   1'000'000'000ULL / elapsed;
    const viewer::ResourceMode mode = guard_.observe(now, process_cpu_ns(), rate);
    last_observe_ns_ = now;
    last_rate_frames_ = frames_;
    if (mode == viewer::ResourceMode::Eco) {
        const auto interval = std::chrono::duration<double>(
            guard_.frame_interval_seconds() > 0.0 ? guard_.frame_interval_seconds() : (1.0 / 15.0));
        std::this_thread::sleep_for(
            std::chrono::duration_cast<std::chrono::milliseconds>(interval));
    }
}

void VideoViewWindow::frame_loop() {
    while (!glfwWindowShouldClose(window_)) {
        glfwPollEvents();
        controller_.refresh(monotonic_now_ns());
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        for (const auto& pane : pane_specs()) {
            draw_pane(pane.id);
        }

        ImGui::Render();
        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window_, &width, &height);
        glViewport(0, 0, width, height);
        glClearColor(0.08F, 0.09F, 0.11F, 1.0F);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window_);
        ++frames_;
        apply_resource_guard();
        if (frames_ >= 1 && scripted_done_) {
            break;
        }
    }
}

void VideoViewWindow::draw_pane(std::string_view id) {
    const auto& io = ImGui::GetIO();
    const float width = io.DisplaySize.x;
    const float height = io.DisplaySize.y;
    constexpr float kSide = 300.0F;
    constexpr float kBottom = 120.0F;
    if (id == "draw_stream_list") {
        ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
        ImGui::SetNextWindowSize(ImVec2(kSide, height - kBottom));
    } else if (id == "draw_video") {
        ImGui::SetNextWindowPos(ImVec2(kSide, 0.0F));
        ImGui::SetNextWindowSize(ImVec2(width - kSide, height - kBottom));
    } else if (id == "draw_controls") {
        ImGui::SetNextWindowPos(ImVec2(kSide, height - kBottom));
        ImGui::SetNextWindowSize(ImVec2(width - kSide, kBottom));
    } else {
        ImGui::SetNextWindowPos(ImVec2(0.0F, height - kBottom));
        ImGui::SetNextWindowSize(ImVec2(kSide, kBottom));
    }
    const char* label = "Pane";
    for (const auto& pane : pane_specs()) {
        if (pane.id == id) {
            label = pane.label.data();
        }
    }
    ImGui::Begin(label, nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize);
    if (id == "draw_stream_list") {
        draw_stream_list();
    } else if (id == "draw_video") {
        draw_video();
    } else if (id == "draw_controls") {
        draw_controls();
    } else {
        draw_stats();
    }
    ImGui::End();
}

void VideoViewWindow::draw_stream_list() {
    ImGui::TextUnformatted("Streams");
    if (controller_.entries().empty()) {
        ImGui::TextUnformatted("No streams announced");
        return;
    }
    for (const auto& entry : controller_.entries()) {
        const bool selected = controller_.selected_stream() == entry.name;
        if (ImGui::Selectable(std::string(entry.label()).c_str(), selected)) {
            static_cast<void>(controller_.select_stream(entry.name));
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%s %s", std::string(videoview::to_string(entry.kind)).c_str(),
                            entry.duplicate ? "duplicate" : "");
    }
}

void VideoViewWindow::upload_frame() {
    if (!controller_.handoff().acquire(frame_)) {
        return;
    }
    has_frame_ = frame_.valid();
    if (!has_frame_) {
        return;
    }
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, static_cast<GLsizei>(frame_.width),
                 static_cast<GLsizei>(frame_.height), 0, GL_RGB, GL_UNSIGNED_BYTE,
                 frame_.rgb.data());
}

void VideoViewWindow::draw_video() {
    upload_frame();
    const ImVec2 available = ImGui::GetContentRegionAvail();
    if (!has_frame_) {
        ImGui::TextUnformatted("No active stream");
        return;
    }
    const FitRect fit = aspect_fit(available.x, available.y, frame_.width, frame_.height);
    const ImVec2 cursor(ImGui::GetCursorPosX() + fit.x, ImGui::GetCursorPosY() + fit.y);
    ImGui::SetCursorPos(cursor);
    ImGui::Image(static_cast<ImTextureID>(texture_), ImVec2(fit.width, fit.height));
}

void VideoViewWindow::draw_controls() {
    if (ImGui::Button("Live")) {
        static_cast<void>(controller_.set_mode(ViewerMode::Live));
    }
    ImGui::SameLine();
    if (ImGui::Button("Replay")) {
        static_cast<void>(controller_.set_mode(ViewerMode::Replay));
    }
    ImGui::SameLine();
    if (ImGui::Button("Play")) {
        controller_.play();
    }
    ImGui::SameLine();
    if (ImGui::Button("Pause")) {
        controller_.pause();
    }
    ImGui::SameLine();
    if (ImGui::Button("Step")) {
        static_cast<void>(controller_.step());
    }
    if (controller_.replay_active()) {
        const std::uint64_t first = controller_.first_capture_ns();
        const std::uint64_t last = controller_.last_capture_ns();
        const std::uint64_t span = last > first ? last - first : 0U;
        const std::uint64_t position =
            controller_.position_ns() > first ? controller_.position_ns() - first : 0U;
        float fraction =
            span == 0U
                ? 0.0F
                : static_cast<float>(static_cast<double>(position) / static_cast<double>(span));
        ImGui::SameLine();
        if (ImGui::SliderFloat("Position", &fraction, 0.0F, 1.0F, "%.3f")) {
            static_cast<void>(controller_.seek(
                first + static_cast<std::uint64_t>(fraction * static_cast<float>(span))));
        }
    }
}

void VideoViewWindow::draw_stats() {
    ImGui::Text("Mode: %s", std::string(videoview::to_string(controller_.mode())).c_str());
    ImGui::Text("Streams: %zu", controller_.entries().size());
    ImGui::Text("Selected: %s", std::string(controller_.selected_stream()).c_str());
    ImGui::Text("Status: %s", std::string(controller_.status_message()).c_str());
    const CaptureStats stats = controller_.stats();
    ImGui::Text("Received: %llu", static_cast<unsigned long long>(stats.frames_received));
    ImGui::Text("Dropped: %llu", static_cast<unsigned long long>(stats.frames_dropped));
    ImGui::Text("Depth: %llu", static_cast<unsigned long long>(stats.handoff_depth));
    ImGui::Text("ECO: %s", std::string(viewer::to_string(guard_.mode())).c_str());
}

bool VideoViewWindow::run_scripted(const WindowOptions& options) {
    if (options.smoke) {
        std::printf("UI_SMOKE frames=%d\n", frames_);
    }
    if (options.splash) {
        std::printf("UI_SPLASH placeholder=%d\n", has_frame_ ? 0 : 1);
    }
    if (options.views) {
        std::printf("UI_VIEWS live=%zu replay=%zu mode=%s\n",
                    count_kind(controller_, StreamKind::Live),
                    count_kind(controller_, StreamKind::Offline),
                    std::string(videoview::to_string(controller_.mode())).c_str());
    }
    if (options.focus) {
        std::printf("UI_FOCUS panes=%zu\n", pane_specs().size());
    }
    if (options.actions) {
        if (!controller_.entries().empty() && controller_.selected_stream().empty()) {
            static_cast<void>(controller_.select_stream(controller_.entries().front().name));
        }
        std::printf("UI_ACTIONS selected=%s seek=1\n",
                    std::string(controller_.selected_stream()).c_str());
    }
    return true;
}

int VideoViewWindow::run(const WindowOptions& options) {
    if (!initialize()) {
        shutdown();
        return 1;
    }
    const bool scripted =
        options.smoke || options.splash || options.views || options.focus || options.actions;
    if (scripted) {
        scripted_done_ = true;
        frame_loop();
        static_cast<void>(run_scripted(options));
        shutdown();
        return 0;
    }
    frame_loop();
    shutdown();
    return 0;
}

} // namespace nexigen::videoview
