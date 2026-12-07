// nexigen-videoview — command-line implementation (change video-streams).
#include "cli.hpp"

#include <array>
#include <string_view>
#include <utility>

namespace nexigen::videoview {

std::string_view usage_text() noexcept {
    return "usage: nexigen-videoview [--config FILE] [--session DIR] [--stream NAME]\n"
           "                        [--ui-smoke] [--ui-views] [--ui-focus] [--ui-splash]\n"
           "                        [--ui-actions] [--version] [--help]\n"
           "\n"
           "  --config FILE   load and persist settings from FILE\n"
           "  --session DIR   open a recorded session for Replay mode\n"
           "  --stream NAME   select a stream by name\n"
           "  --ui-smoke      render one frame and exit\n"
           "  --version       print the version and exit\n"
           "  --help          print this help and exit\n";
}

std::string_view version_text() noexcept {
    return "nexigen-videoview 1.0.0\n";
}

namespace {

enum class Match { NotHandled, Handled, Failed };

bool take_value(int argc, char* argv[], int& index, std::string& out) {
    if (index + 1 >= argc) {
        return false;
    }
    out = argv[++index];
    return true;
}

[[nodiscard]] Match handle_value_option(std::string_view arg, int argc, char* argv[], int& index,
                                        CliOptions& options) {
    if (arg != "--config" && arg != "--session" && arg != "--stream") {
        return Match::NotHandled;
    }
    std::string value;
    if (!take_value(argc, argv, index, value)) {
        return Match::Failed;
    }
    if (arg == "--config") {
        options.config_path = std::move(value);
        options.config_given = true;
    } else if (arg == "--session") {
        options.session = std::move(value);
        options.session_given = true;
    } else {
        options.stream = std::move(value);
        options.stream_given = true;
    }
    return Match::Handled;
}

[[nodiscard]] bool handle_flag(std::string_view arg, CliOptions& options) noexcept {
    struct Flag {
        std::string_view name;
        bool CliOptions::* member;
    };
    constexpr std::array<Flag, 5> flags{{
        {"--ui-smoke", &CliOptions::ui_smoke},
        {"--ui-views", &CliOptions::ui_views},
        {"--ui-focus", &CliOptions::ui_focus},
        {"--ui-splash", &CliOptions::ui_splash},
        {"--ui-actions", &CliOptions::ui_actions},
    }};
    for (const auto& flag : flags) {
        if (arg == flag.name) {
            options.*(flag.member) = true;
            return true;
        }
    }
    return false;
}

} // namespace

nexigen::core::Result<CliOptions> parse_cli(int argc, char* argv[]) {
    CliOptions options{};
    for (int index = 1; index < argc; ++index) {
        const std::string_view arg = argv[index];
        if (arg == "--help" || arg == "-h") {
            options.help = true;
            return options;
        }
        if (arg == "--version") {
            options.version = true;
            return options;
        }
        const Match value = handle_value_option(arg, argc, argv, index, options);
        if (value == Match::Failed) {
            return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
        }
        if (value == Match::Handled || handle_flag(arg, options)) {
            continue;
        }
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
    return options;
}

} // namespace nexigen::videoview
