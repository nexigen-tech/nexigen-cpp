// nexigen-videoview — command-line parsing (change video-streams).
#pragma once

#include <string>
#include <string_view>

#include <nexigen/core/result.hpp>

namespace nexigen::videoview {

/// @brief Parsed command line.
struct CliOptions {
    std::string config_path{}; ///< `--config`; empty means the default path.
    bool config_given{false};  ///< Whether `--config` was supplied.
    std::string session{};     ///< `--session` directory.
    bool session_given{false}; ///< Whether `--session` was supplied.
    std::string stream{};      ///< `--stream` name.
    bool stream_given{false};  ///< Whether `--stream` was supplied.
    bool ui_smoke{false};      ///< Open one frame and exit.
    bool ui_views{false};      ///< Exercise Live/Replay list switching.
    bool ui_focus{false};      ///< Exercise keyboard focus routing.
    bool ui_splash{false};     ///< Render the startup placeholder and exit.
    bool ui_actions{false};    ///< Exercise selection/seek actions.
    bool help{false};          ///< `--help` was requested.
    bool version{false};       ///< `--version` was requested.
};

/// @brief Stable usage text.
/// @return Multi-line help ending in a newline.
[[nodiscard]] std::string_view usage_text() noexcept;

/// @brief Stable version text.
/// @return `nexigen-videoview <version>` plus a newline.
[[nodiscard]] std::string_view version_text() noexcept;

/// @brief Parse the command line.
/// @param argc Argument count.
/// @param argv Argument vector.
/// @return Parsed options or `InvalidArgument` on an unknown/malformed flag.
[[nodiscard]] nexigen::core::Result<CliOptions> parse_cli(int argc, char* argv[]);

} // namespace nexigen::videoview
