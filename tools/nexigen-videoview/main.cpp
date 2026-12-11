// nexigen-videoview — realtime named video viewer (change video-streams).
//
// Lists live or recorded video streams, shows one at a time, decodes raw codecs
// off the render thread, and stays inside the configured memory/CPU budget.
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>

#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/core/result.hpp>

#include "backend/viewer_controller.hpp"
#include "cli.hpp"
#include "model/viewer_state.hpp"
#include "model/videoview_config.hpp"

#if defined(NEXIGEN_VIDEOVIEW_GUI)
#include "ui/videoview_window.hpp"
#endif

namespace {

namespace videoview = nexigen::videoview;

[[nodiscard]] std::uint64_t monotonic_now_ns() noexcept {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

/// @brief Give the default ThreadSpecs their stable worker names.
void ensure_thread_names(videoview::VideoViewConfig& config) {
    if (config.capture_thread.name().empty()) {
        static_cast<void>(config.capture_thread.set_name("videoview-capture"));
    }
    if (config.decode_thread.name().empty()) {
        static_cast<void>(config.decode_thread.set_name("videoview-decode"));
    }
}

int run(const videoview::CliOptions& options) {
    videoview::VideoViewConfig config{};
    const std::string config_path =
        options.config_given ? options.config_path : videoview::default_config_path();
    bool warning = false;
    static_cast<void>(videoview::load_config(config_path, config, warning));
    if (warning) {
        std::fprintf(stderr, "nexigen-videoview: ignoring corrupt configuration %s\n",
                     config_path.c_str());
    }
    if (options.stream_given) {
        config.state.selected_stream = options.stream;
    }
    ensure_thread_names(config);
    if (!config.validate()) {
        std::fprintf(stderr, "nexigen-videoview: invalid configuration\n");
        return 1;
    }

    const std::string run_id(nexigen::com::run_id_from_env());
    videoview::ViewerController controller(config, run_id);
    if (!controller.initialize()) {
        std::fprintf(stderr, "nexigen-videoview: %.*s\n",
                     static_cast<int>(controller.status_message().size()),
                     controller.status_message().data());
        return 1;
    }

    if (options.session_given) {
        if (!controller.open_session(options.session, options.stream)) {
            std::fprintf(stderr, "nexigen-videoview: %.*s\n",
                         static_cast<int>(controller.status_message().size()),
                         controller.status_message().data());
            return 1;
        }
    } else if (options.stream_given) {
        static_cast<void>(controller.add_live_stream(options.stream, monotonic_now_ns()));
        if (!controller.select_stream(options.stream)) {
            std::fprintf(stderr, "nexigen-videoview: %.*s\n",
                         static_cast<int>(controller.status_message().size()),
                         controller.status_message().data());
            return 1;
        }
    }

    int exit_code = 0;
#if defined(NEXIGEN_VIDEOVIEW_GUI)
    videoview::VideoViewWindow window(controller);
    videoview::WindowOptions window_options{};
    window_options.smoke = options.ui_smoke;
    window_options.views = options.ui_views;
    window_options.focus = options.ui_focus;
    window_options.splash = options.ui_splash;
    window_options.actions = options.ui_actions;
    exit_code = window.run(window_options);
#else
    std::fprintf(stderr, "nexigen-videoview: GUI support is not built\n");
    exit_code = 1;
#endif
    return exit_code;
}

} // namespace

int main(int argc, char* argv[]) {
    const auto parsed = videoview::parse_cli(argc, argv);
    if (!parsed.has_value()) {
        std::fputs(videoview::usage_text().data(), stderr);
        return 2;
    }
    if (parsed->help) {
        std::fputs(videoview::usage_text().data(), stdout);
        return 0;
    }
    if (parsed->version) {
        std::fputs(videoview::version_text().data(), stdout);
        return 0;
    }
    return run(*parsed);
}
