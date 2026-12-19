// nexigen-videoview — CLI contract tests (change video-streams).
#include <string>
#include <string_view>
#include <vector>

#include "cli.hpp"
#include "suite.hpp"

namespace nexigen::videoview::tests {

namespace {

[[nodiscard]] core::Result<CliOptions> parse(std::vector<std::string> arguments) {
    std::vector<char*> pointers;
    pointers.reserve(arguments.size());
    for (auto& argument : arguments) {
        pointers.push_back(argument.data());
    }
    return parse_cli(static_cast<int>(pointers.size()), pointers.data());
}

} // namespace

void test_cli() {
    NX_CHECK(usage_text().find("--session") != std::string_view::npos);
    NX_CHECK(usage_text().find("--stream") != std::string_view::npos);
    NX_CHECK(version_text() == "nexigen-videoview 1.0.0\n");

    const auto help = parse({"nexigen-videoview", "--help"});
    NX_CHECK(help.has_value() && help->help);
    const auto version = parse({"nexigen-videoview", "--version"});
    NX_CHECK(version.has_value() && version->version);

    const auto session = parse({"nexigen-videoview", "--session", "/tmp/session"});
    NX_CHECK(session.has_value() && session->session_given);
    NX_CHECK(session.has_value() && session->session == "/tmp/session");
    const auto stream = parse({"nexigen-videoview", "--stream", "rear"});
    NX_CHECK(stream.has_value() && stream->stream_given);
    NX_CHECK(stream.has_value() && stream->stream == "rear");
    const auto configured = parse({"nexigen-videoview", "--config", "/tmp/viewer.json"});
    NX_CHECK(configured.has_value() && configured->config_given);
    NX_CHECK(configured.has_value() && configured->config_path == "/tmp/viewer.json");

    const auto unknown = parse({"nexigen-videoview", "--no-such-option"});
    NX_CHECK(!unknown.has_value());
    const auto missing = parse({"nexigen-videoview", "--session"});
    NX_CHECK(!missing.has_value());
    const auto scripts = parse({"nexigen-videoview", "--ui-smoke", "--ui-views", "--ui-focus",
                                "--ui-splash", "--ui-actions"});
    NX_CHECK(scripts.has_value() && scripts->ui_smoke && scripts->ui_views && scripts->ui_focus &&
             scripts->ui_splash && scripts->ui_actions);
}

} // namespace nexigen::videoview::tests
