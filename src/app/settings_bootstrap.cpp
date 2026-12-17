/// @file
/// @brief Shared, policy-independent application bootstrap helpers.
///
/// These cold-path functions live in the library rather than in the header:
/// every `Application<Policy>` instantiation calls them, and none of them
/// prints a failure. The cause travels back as `ApplicationCreateError` text;
/// the CLI layer decides what to show.
///
/// @note Spec `app/compile-surface`, requirement "Library headers do not write
///       to stderr".
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nexigen/app/application_create_error.hpp>
#include <nexigen/app/app_settings.hpp>
#include <nexigen/app/command_line.hpp>
#include <nexigen/app/detail/application_impl_definitions.hpp>
#include <nexigen/com/pubsub/loss_info.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

namespace nexigen::app::detail {
namespace {

[[nodiscard]] ApplicationCreateError invalid_argument(std::string message) {
    return ApplicationCreateError{core::ErrorCode::InvalidArgument, std::move(message)};
}

[[nodiscard]] bool is_identity_option(std::string_view name) noexcept {
    return name == "--app-name" || name == "-an" || name == "--app-id" || name == "-ai" ||
           name == "--log-level" || name == "-lgl";
}

[[nodiscard]] std::optional<ApplicationCreateError>
apply_identity_value(std::string_view name, std::string_view value,
                     app::CommandLineOptions& options) {
    if (name == "--app-name" || name == "-an") {
        options.app_name = std::string(value);
        return std::nullopt;
    }
    if (name == "--app-id" || name == "-ai") {
        options.app_id = std::string(value);
        return std::nullopt;
    }
    core::LogLevel level = core::LogLevel::Info;
    if (!core::from_string(value, level)) {
        return invalid_argument("app: invalid --log-level\n");
    }
    options.log_level = level;
    return std::nullopt;
}

[[nodiscard]] std::optional<ApplicationCreateError>
apply_adjacent_short(std::string_view token, app::CommandLineOptions& options, bool& handled) {
    handled = false;
    if (token.size() > 3U && token.starts_with("-ai") && token[3] != '=') {
        options.app_id = std::string(token.substr(3));
        handled = true;
        return std::nullopt;
    }
    if (token.size() > 3U && token.starts_with("-an") && token[3] != '=') {
        options.app_name = std::string(token.substr(3));
        handled = true;
        return std::nullopt;
    }
    if (token.size() > 4U && token.starts_with("-lgl") && token[4] != '=') {
        handled = true;
        return apply_identity_value("--log-level", token.substr(4), options);
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<ApplicationCreateError>
consume_identity_token(int argc, const char* const argv[], int& i,
                       app::CommandLineOptions& options) {
    const std::string_view token = argv[i] == nullptr ? std::string_view{} : argv[i];
    bool adjacent = false;
    if (auto error = apply_adjacent_short(token, options, adjacent); error) {
        return error;
    }
    if (adjacent) {
        return std::nullopt;
    }
    std::string_view name = token;
    std::string_view value{};
    const std::size_t equals = token.find('=');
    if (equals != std::string_view::npos) {
        name = token.substr(0, equals);
        value = token.substr(equals + 1);
    }
    if (!is_identity_option(name)) {
        return invalid_argument("app: unknown option " + std::string(name) + "\n");
    }
    if (value.empty()) {
        if (i + 1 >= argc || argv[i + 1] == nullptr) {
            return invalid_argument("app: " + std::string(name) + " requires a value\n");
        }
        value = argv[++i];
    }
    return apply_identity_value(name, value, options);
}

[[nodiscard]] core::Result<LoadedSettings, ApplicationCreateError>
parse_identity_only(int argc, const char* const argv[], app::Settings& out) {
    app::CommandLineOptions options{};
    for (int i = 1; i < argc; ++i) {
        const std::string_view token = argv[i] == nullptr ? std::string_view{} : argv[i];
        if (token == "--") {
            if (i + 1 < argc) {
                return std::unexpected(invalid_argument("app: unexpected positional argument\n"));
            }
            break;
        }
        if (token == "-h" || token == "--help") {
            print_usage();
            return LoadedSettings{out, true};
        }
        if (auto error = consume_identity_token(argc, argv, i, options); error) {
            return std::unexpected(*error);
        }
    }
    app::apply_to(options, out);
    if (!options.app_id.empty() && out.app_id.empty()) {
        return std::unexpected(invalid_argument("app: invalid --app-id\n"));
    }
    return LoadedSettings{out, false};
}

} // namespace

std::size_t loss_count(const com::LossInfo& loss) noexcept {
    return loss.lost_count;
}

std::string format_settings_diagnostics(const Settings& settings) {
    std::string text;
    const auto append = [&text](const std::vector<core::SettingsDiagnostic>& diagnostics) {
        for (const core::SettingsDiagnostic& diagnostic : diagnostics) {
            text += "app: settings diagnostic ";
            text += diagnostic.to_string();
            text += "\n";
        }
    };
    append(settings.logging.diagnostics);
    append(settings.metrics.diagnostics);
    append(settings.tracing().diagnostics);
    append(settings.chrono.diagnostics);
    return text;
}

void print_usage() noexcept {
    constexpr std::string_view usage =
        "Usage: <program> --app-id <id> [--app-name <name>] [--log-level <level>]\n"
        "       [--settings <dir>]\n"
        "Defaults and NEXIGEN_* overrides apply when no settings directory is supplied.\n";
    static_cast<void>(std::fwrite(usage.data(), 1U, usage.size(), stdout));
}

core::Result<LoadedSettings, ApplicationCreateError>
load_or_default_settings(int argc, const char* const argv[], std::string_view app_name) noexcept {
    bool has_directory = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view token = argv[i] == nullptr ? std::string_view{} : argv[i];
        if (token == "--") {
            break;
        }
        if (token.starts_with("-s") || token.starts_with("--settings")) {
            has_directory = true;
            break;
        }
    }
    LoadedSettings loaded{};
    if (has_directory) {
        auto parsed = app::parse_command_line(argc, argv);
        if (!parsed) {
            return std::unexpected(invalid_argument("app: " + parsed.error().to_string() + "\n"));
        }
        if (parsed->help) {
            print_usage();
            loaded.help_requested = true;
            return loaded;
        }
        auto result = app::load_app_settings(*parsed, loaded.settings);
        if (!result) {
            return std::unexpected(ApplicationCreateError{
                result.error(), format_settings_diagnostics(loaded.settings) +
                                    "app: settings failed: " +
                                    std::string(core::to_string(result.error())) + "\n"});
        }
        return loaded;
    }

    loaded.settings = app::Settings::create(std::string(app_name));
    // The aggregate default has metric harvesting disabled (interval 0). A
    // standalone quickstart still expects its counters to reach the recorder,
    // so the no-settings path enables the normal one-second harvest cadence. A
    // supplied settings file keeps whatever it says.
    loaded.settings.metrics.options.collect_interval = std::chrono::seconds{1};
    auto parsed = parse_identity_only(argc, argv, loaded.settings);
    if (!parsed) {
        return std::unexpected(parsed.error());
    }
    return *parsed;
}

} // namespace nexigen::app::detail
