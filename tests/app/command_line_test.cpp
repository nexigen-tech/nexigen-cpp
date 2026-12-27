// Split from app_test.cpp: nexigen::app command-line parser, mapping and loading.

#include "app_test_support.hpp"

#include <filesystem>
#include <iterator>

namespace {

[[nodiscard]] std::filesystem::path app_repository_root() {
    std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    if (!std::filesystem::exists(root / "README.md")) {
        root = std::filesystem::current_path();
        while (root.has_parent_path() && !std::filesystem::exists(root / "README.md")) {
            root = root.parent_path();
        }
    }
    return root;
}

[[nodiscard]] std::string read_app_repository_file(std::string_view relative) {
    std::ifstream input(app_repository_root() / std::string(relative), std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

void test_command_line_parser_long_options() {
    // Long options: separate and '=' value forms.
    {
        auto parsed = parse_args({"--settings", "/etc/nexigen"});
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            // @scenario app/command-line#Long options accept both value forms
            NX_CHECK(parsed->settings_dir == "/etc/nexigen");
            // @scenario app/command-line#Omitted level records no override
            NX_CHECK(!parsed->log_level.has_value());
            NX_CHECK(!parsed->help);
        }
    }
    {
        auto parsed = parse_args({"--settings=/etc/nexigen"});
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->settings_dir == "/etc/nexigen");
        }
    }
}

void test_command_line_parser_short_forms() {
    // Multi-character short names: separate, adjacent and '=' value forms.
    {
        auto parsed = parse_args({"-s", "/etc/nexigen"});
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->settings_dir == "/etc/nexigen");
        }
    }
    {
        auto parsed = parse_args({"-s/etc/nexigen"});
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->settings_dir == "/etc/nexigen");
        }
    }
    {
        auto parsed = parse_args({"-s=/etc/nexigen"});
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->settings_dir == "/etc/nexigen");
        }
    }
    // @scenario app/command-line#Multi-character short names are recognized
    const auto log_level = parse_args({"-lgl", "warning"});
    NX_CHECK(log_level.has_value());
    if (log_level.has_value()) {
        NX_CHECK(log_level->log_level == core::LogLevel::Warning);
    }
    const auto app_name = parse_args({"-an", "my-app"});
    NX_CHECK(app_name.has_value());
    if (app_name.has_value()) {
        NX_CHECK(app_name->app_name == "my-app");
    }
}

void test_command_line_parser_levels() {
    // Log-level short forms.
    // @scenario app/command-line#Short options accept all value forms
    for (const std::string_view spelling : {"-lgl info", "-lglinfo", "-lgl=info"}) {
        const std::size_t split = spelling.find(' ');
        const std::string_view token = spelling.substr(0, split);
        auto parsed = split == std::string_view::npos
                          ? parse_args({"-s", "/etc/nexigen", token})
                          : parse_args({"-s", "/etc/nexigen", token, spelling.substr(split + 1)});
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->log_level.has_value());
            NX_CHECK(parsed->log_level == core::LogLevel::Info);
        }
    }

    // Every canonical level spelling.
    struct LevelCase {
        std::string_view name;
        core::LogLevel level;
    };
    constexpr LevelCase kLevels[] = {
        {"verbose", core::LogLevel::Verbose}, {"debug", core::LogLevel::Debug},
        {"info", core::LogLevel::Info},       {"warning", core::LogLevel::Warning},
        {"error", core::LogLevel::Error},     {"fatal", core::LogLevel::Fatal},
        {"off", core::LogLevel::Off},
    };
    // @scenario app/command-line#Every canonical level is accepted
    for (const LevelCase& level : kLevels) {
        auto parsed = parse_args({"-s", "/etc/nexigen", "-lgl", level.name});
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->log_level.has_value());
            NX_CHECK(parsed->log_level == level.level);
        }
    }

    // Unknown and mixed-case levels are rejected with the accepted list.
    // @scenario app/command-line#Unknown level is rejected
    for (const std::string_view bad_level : {"chatty", "INFO", ""}) {
        auto parsed = parse_args({"-s", "/etc/nexigen", "--log-level", bad_level});
        NX_CHECK(!parsed.has_value());
        if (!parsed.has_value()) {
            NX_CHECK(has_diagnostic(parsed.error(), "--log-level"));
            NX_CHECK(message_contains(parsed.error(), "verbose"));
            NX_CHECK(message_contains(parsed.error(), "off"));
        }
    }
}

void test_command_line_parser_aliases() {
    // Single-letter aliases are not part of the contract.
    // @scenario app/command-line#Single-letter aliases are rejected
    for (const std::string_view alias : {"-g", "-l", "-L", "-a"}) {
        auto parsed = parse_args({alias, "/etc/nexigen"});
        NX_CHECK(!parsed.has_value());
        if (!parsed.has_value()) {
            NX_CHECK(has_diagnostic(parsed.error(), alias));
        }
    }
}

void test_command_line_parser_argv0() {
    // argv[0] is the program name and is skipped.
    {
        const char* const argv[] = {"my-app", "--help"};
        auto parsed = app::parse_command_line(2, argv);
        // @scenario app/command-line#Program name is not parsed
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->help);
        }
        const char* const dirs[] = {"my-app", "-s", "/etc/nexigen"};
        auto from_argv = app::parse_command_line(3, dirs);
        NX_CHECK(from_argv.has_value());
        if (from_argv.has_value()) {
            NX_CHECK(from_argv->settings_dir == "/etc/nexigen");
        }
        auto no_arguments = app::parse_command_line(1, argv);
        NX_CHECK(no_arguments.has_value());
        if (no_arguments.has_value()) {
            NX_CHECK(no_arguments->settings_dir.empty());
        }
        auto null_argv = app::parse_command_line(0, nullptr);
        NX_CHECK(null_argv.has_value()); // no argv[0]; defaults are a valid request
        if (null_argv.has_value()) {
            NX_CHECK(null_argv->settings_dir.empty());
        }
    }
}

void test_command_line_parser_help() {
    // Help wins over every other argument and never requires a directory.
    // @scenario app/command-line#Help alone succeeds
    for (const std::string_view help_token : {"-h", "--help"}) {
        auto parsed = parse_args({help_token});
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->help);
        }
    }
    {
        auto parsed = parse_args({"--colour", "--settings", "./relative", "--help"});
        // @scenario app/command-line#Help wins over invalid arguments
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->help);
        }
    }
}

void test_command_line_parser_terminator() {
    // Terminator: following tokens are positional; a bare terminator is fine.
    {
        auto parsed = parse_args({"--settings", "./config", "--"});
        // @scenario app/command-line#A bare terminator is accepted
        NX_CHECK(parsed.has_value());
    }
    {
        auto parsed = parse_args({"--settings", "./config", "--", "extra"});
        // @scenario app/command-line#Arguments after the terminator are positional
        NX_CHECK(!parsed.has_value());
        if (!parsed.has_value()) {
            NX_CHECK(has_diagnostic(parsed.error(), "extra"));
        }
    }
    {
        auto parsed = parse_args({"--settings", "./config", "--", "--help"});
        NX_CHECK(!parsed.has_value());
        if (!parsed.has_value()) {
            NX_CHECK(has_diagnostic(parsed.error(), "--help"));
        }
    }
}

void test_command_line_parser_errors() {
    // Unknown, missing, repeated and positional arguments.
    {
        auto parsed = parse_args({"--colour"});
        // @scenario app/command-line#Unknown option is rejected
        NX_CHECK(!parsed.has_value());
        if (!parsed.has_value()) {
            NX_CHECK(has_diagnostic(parsed.error(), "--colour"));
        }
    }
    {
        auto parsed = parse_args({"--settings"});
        // @scenario app/command-line#Missing value is rejected
        NX_CHECK(!parsed.has_value());
        if (!parsed.has_value()) {
            NX_CHECK(has_diagnostic(parsed.error(), "--settings"));
        }
    }
    {
        auto parsed = parse_args({"--settings", "--log-level", "debug"});
        NX_CHECK(!parsed.has_value());
        if (!parsed.has_value()) {
            NX_CHECK(has_diagnostic(parsed.error(), "--settings"));
        }
    }
    {
        auto parsed =
            parse_args({"-s", "/etc/a", "-s", "/etc/b", "-lgl", "debug", "-lgl", "error"});
        // @scenario app/command-line#Repeated option keeps the last value
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->settings_dir == "/etc/b");
            NX_CHECK(parsed->log_level == core::LogLevel::Error);
        }
    }
    {
        auto parsed = parse_args({"--settings", "/etc/a", "--settings=/etc/b"});
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->settings_dir == "/etc/b");
        }
    }
    {
        auto parsed = parse_args({"config"});
        // @scenario app/command-line#Positional argument is rejected
        NX_CHECK(!parsed.has_value());
        if (!parsed.has_value()) {
            NX_CHECK(has_diagnostic(parsed.error(), "config"));
        }
    }
    {
        auto parsed = parse_args({"-"});
        NX_CHECK(!parsed.has_value());
        if (!parsed.has_value()) {
            NX_CHECK(has_diagnostic(parsed.error(), "-"));
        }
    }
}

void test_command_line_parser_directory_validation() {
    // Any directory shape is accepted; empty values and legacy flags are not.
    {
        auto parsed = parse_args({"--settings", "./config"});
        // @scenario app/command-line#Relative directory is accepted
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->settings_dir == "./config");
        }
    }
    {
        auto parsed = parse_args({"--settings", "/etc/nexigen"});
        // @scenario app/command-line#Absolute directory is accepted
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->settings_dir == "/etc/nexigen");
        }
    }
    {
        // @scenario app/application#Missing directories are rejected
        auto parsed = parse_args({"--settings="});
        // @scenario app/command-line#Empty directory value is rejected
        NX_CHECK(!parsed.has_value());
        if (!parsed.has_value()) {
            NX_CHECK(has_diagnostic(parsed.error(), "--settings"));
        }
    }
    {
        auto parsed = parse_args({"--settings", ""});
        NX_CHECK(!parsed.has_value());
        if (!parsed.has_value()) {
            NX_CHECK(has_diagnostic(parsed.error(), "--settings"));
        }
    }
    // @scenario app/command-line#Legacy pair flags are rejected
    for (const std::string_view legacy : {"--global-settings", "--local-settings", "-gs", "-ls"}) {
        auto parsed = parse_args({legacy, "/etc/nexigen"});
        NX_CHECK(!parsed.has_value());
        if (!parsed.has_value()) {
            NX_CHECK(has_diagnostic(parsed.error(), legacy));
        }
    }
}

void test_command_line_parser_required_directory() {
    // The settings directory is optional: defaults plus environment are valid.
    {
        auto parsed = parse_args({});
        // @scenario app/command-line#No settings directory runs on defaults and environment
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->settings_dir.empty());
            const app::AppSettingsPaths paths = app::make_app_settings_paths(*parsed);
            NX_CHECK(paths.logging.file.empty());
            NX_CHECK(paths.metrics.file.empty());
            NX_CHECK(paths.tracing.file.empty());
            NX_CHECK(paths.chrono.file.empty());
            NX_CHECK(paths.supervision.file.empty());
            NX_CHECK(paths.application.file.empty());
        }
    }
    {
        auto parsed = parse_args({"--settings", "/etc/nexigen"});
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->settings_dir == "/etc/nexigen");
        }
    }
    {
        auto parsed = parse_args({"--log-level", "warning"});
        NX_CHECK(parsed.has_value());
        if (parsed.has_value()) {
            NX_CHECK(parsed->settings_dir.empty());
            NX_CHECK(parsed->log_level == core::LogLevel::Warning);
        }
    }
}

void test_command_line_parser_usage() {
    // Usage text names the whole contract.
    const std::string_view usage = app::command_line_usage();
    // @scenario app/command-line#Usage text lists the contract
    for (const std::string_view token :
         {"-s", "--settings", "-lgl", "--log-level", "-h", "--help", "verbose", "off",
          "logging.json", "metrics.json", "tracing.json", "chrono.json", "supervision.json",
          "application.json"}) {
        NX_CHECK(usage.find(token) != std::string_view::npos);
    }
    NX_CHECK(usage.find("--global-settings") == std::string_view::npos);
    NX_CHECK(usage.find("--local-settings") == std::string_view::npos);
}

} // namespace

void test_command_line_parser() {
    test_command_line_parser_long_options();
    test_command_line_parser_short_forms();
    test_command_line_parser_levels();
    test_command_line_parser_aliases();
    test_command_line_parser_argv0();
    test_command_line_parser_help();
    test_command_line_parser_terminator();
    test_command_line_parser_errors();
    test_command_line_parser_directory_validation();
    test_command_line_parser_required_directory();
    test_command_line_parser_usage();
}

// @scenario quality/config-api-immutability#Cross-module overrides use module APIs
void test_command_line_mapping() {
    // @scenario app/command-line#Directory enables the file source
    const auto directory_options = parse_args({"--settings", "./config"});
    NX_CHECK(directory_options.has_value());
    if (directory_options.has_value()) {
        const app::AppSettingsPaths directory_paths =
            app::make_app_settings_paths(*directory_options);
        NX_CHECK(directory_paths.logging.file == "./config/logging.json");
        NX_CHECK(directory_paths.metrics.file == "./config/metrics.json");
        NX_CHECK(directory_paths.tracing.file == "./config/tracing.json");
        NX_CHECK(directory_paths.chrono.file == "./config/chrono.json");
    }

    app::CommandLineOptions options{};
    options.settings_dir = "/etc/nexigen";
    app::AppSettingsPaths paths = app::make_app_settings_paths(options);
    // @scenario app/command-line#One directory produces six paths
    NX_CHECK(paths.logging.file == "/etc/nexigen/logging.json");
    NX_CHECK(paths.metrics.file == "/etc/nexigen/metrics.json");
    NX_CHECK(paths.tracing.file == "/etc/nexigen/tracing.json");
    NX_CHECK(paths.chrono.file == "/etc/nexigen/chrono.json");
    NX_CHECK(paths.supervision.file == "/etc/nexigen/supervision.json");
    NX_CHECK(paths.application.file == "/etc/nexigen/application.json");

    options.settings_dir = "/etc/nexigen/";
    paths = app::make_app_settings_paths(options);
    // @scenario app/command-line#Trailing slash is normalized
    NX_CHECK(paths.logging.file == "/etc/nexigen/logging.json");
    NX_CHECK(paths.metrics.file == "/etc/nexigen/metrics.json");
    NX_CHECK(paths.tracing.file == "/etc/nexigen/tracing.json");
    NX_CHECK(paths.chrono.file == "/etc/nexigen/chrono.json");
    NX_CHECK(paths.supervision.file == "/etc/nexigen/supervision.json");
    NX_CHECK(paths.application.file == "/etc/nexigen/application.json");
    NX_CHECK(paths.logging.file.find("//") == std::string::npos);
    NX_CHECK(paths.supervision.file.find("//") == std::string::npos);

    options.settings_dir.clear();
    paths = app::make_app_settings_paths(options);
    // @scenario app/command-line#Absent directory disables the file source
    NX_CHECK(paths.logging.file.empty());
    NX_CHECK(paths.metrics.file.empty());
    NX_CHECK(paths.tracing.file.empty());
    NX_CHECK(paths.chrono.file.empty());
    NX_CHECK(paths.supervision.file.empty());
    NX_CHECK(paths.application.file.empty());

    app::Settings settings{};
    settings = settings.with_logging(settings.logging().with_options(
        settings.logging().options().with_initial_log_level(core::LogLevel::Debug)));
    options.log_level = core::LogLevel::Warning;
    app::apply_to(options, settings);
    NX_CHECK(settings.logging().options().initial_log_level() == core::LogLevel::Warning);

    options.log_level.reset();
    settings = settings.with_logging(settings.logging().with_options(
        settings.logging().options().with_initial_log_level(core::LogLevel::Error)));
    // @scenario app/command-line#Absent CLI level preserves the loaded value
    app::apply_to(options, settings);
    NX_CHECK(settings.logging().options().initial_log_level() == core::LogLevel::Error);
}

void test_command_line_serialization() {
    const app::CommandLineDiagnostic diagnostic{"--log-level", "bad level"};
    // @scenario app/command-line#Every type renders through to_string and formatter
    NX_CHECK(app::to_string(diagnostic) == diagnostic.to_string());
    NX_CHECK(std::format("{}", diagnostic) == diagnostic.to_string());
    NX_CHECK(diagnostic.to_string().find("--log-level") != std::string::npos);

    app::CommandLineOptions options{};
    options.settings_dir = "/etc/nexigen";
    options.log_level = core::LogLevel::Warning;
    options.help = true;
    NX_CHECK(app::to_string(options) == options.to_string());
    NX_CHECK(std::format("{}", options) == options.to_string());
    NX_CHECK(options.to_string().find("warning") != std::string::npos);

    const app::CommandLineError error{core::ErrorCode::InvalidArgument, {diagnostic}};
    NX_CHECK(app::to_string(error) == error.to_string());
    NX_CHECK(std::format("{}", error) == error.to_string());
    NX_CHECK(error.to_string().find("InvalidArgument") != std::string::npos);
    const app::CommandLineError two_diagnostics{
        core::ErrorCode::InvalidArgument,
        {diagnostic, app::CommandLineDiagnostic{"--settings", "missing"}}};
    NX_CHECK(two_diagnostics.to_string().find("; ") != std::string::npos);

    nlohmann::json diagnostic_json;
    app::to_json(diagnostic_json, diagnostic);
    NX_CHECK(diagnostic_json["option"] == "--log-level");
    NX_CHECK(diagnostic_json["message"] == "bad level");
    app::CommandLineDiagnostic recovered_diagnostic{};
    app::from_json(diagnostic_json, recovered_diagnostic);
    // @scenario app/command-line#Diagnostics and errors round-trip through JSON
    NX_CHECK(recovered_diagnostic.option == diagnostic.option);
    NX_CHECK(recovered_diagnostic.message == diagnostic.message);

    app::CommandLineDiagnostic unchanged_diagnostic{"keep", "keep"};
    app::from_json(nlohmann::json::array(), unchanged_diagnostic);
    NX_CHECK(unchanged_diagnostic.option == "keep");
    app::from_json(nlohmann::json{{"option", 7}}, unchanged_diagnostic);
    NX_CHECK(unchanged_diagnostic.option == "keep");
    app::from_json(nlohmann::json{{"message", "new"}}, unchanged_diagnostic);
    NX_CHECK(unchanged_diagnostic.option.empty());
    NX_CHECK(unchanged_diagnostic.message == "new");

    app::CommandLineDiagnostic defaulted_diagnostic{"keep", "keep"};
    // @scenario app/command-line#Missing fields use defaults
    app::from_json(nlohmann::json::object(), defaulted_diagnostic);
    NX_CHECK(defaulted_diagnostic.option.empty());
    NX_CHECK(defaulted_diagnostic.message.empty());

    // A mistyped message leaves the diagnostic unchanged.
    app::CommandLineDiagnostic bad_message{"keep-option", "keep-message"};
    app::from_json(nlohmann::json{{"message", 7}}, bad_message);
    NX_CHECK(bad_message.option == "keep-option");
    NX_CHECK(bad_message.message == "keep-message");

    nlohmann::json options_json;
    app::to_json(options_json, options);
    NX_CHECK(options_json["settings_dir"] == "/etc/nexigen");
    NX_CHECK(options_json["log_level"] == "warning");
    NX_CHECK(options_json["help"] == true);
    app::CommandLineOptions recovered_options{};
    app::from_json(options_json, recovered_options);
    // @scenario app/command-line#Options round-trip through JSON
    NX_CHECK(recovered_options.settings_dir == "/etc/nexigen");
    NX_CHECK(recovered_options.log_level == core::LogLevel::Warning);
    NX_CHECK(recovered_options.help);

    app::CommandLineOptions defaulted_options{};
    defaulted_options.settings_dir = "/keep";
    defaulted_options.log_level = core::LogLevel::Warning;
    defaulted_options.help = true;
    app::from_json(nlohmann::json::object(), defaulted_options);
    NX_CHECK(defaulted_options.settings_dir.empty());
    NX_CHECK(defaulted_options.log_level == core::LogLevel::Info);
    NX_CHECK(!defaulted_options.help);

    app::CommandLineOptions partial_options{};
    app::from_json(nlohmann::json{{"settings_dir", "/only"}}, partial_options);
    NX_CHECK(partial_options.settings_dir == "/only");
    NX_CHECK(partial_options.log_level == core::LogLevel::Info);
    NX_CHECK(!partial_options.help);

    app::CommandLineOptions kept_options{};
    kept_options.settings_dir = "/keep";
    kept_options.log_level = core::LogLevel::Warning;
    app::from_json(nlohmann::json{{"help", "yes"}}, kept_options);
    NX_CHECK(kept_options.settings_dir == "/keep");
    NX_CHECK(kept_options.log_level == core::LogLevel::Warning);
    app::from_json(nlohmann::json{{"log_level", "chatty"}}, kept_options);
    NX_CHECK(kept_options.settings_dir == "/keep");
    NX_CHECK(kept_options.log_level == core::LogLevel::Warning);
    app::from_json(nlohmann::json{{"app_id", 7}}, kept_options);
    NX_CHECK(kept_options.settings_dir == "/keep");
    NX_CHECK(kept_options.app_id.empty());
    app::from_json(nlohmann::json{{"log_level", 7}}, kept_options);
    NX_CHECK(kept_options.log_level == core::LogLevel::Warning);

    app::CommandLineOptions non_object_options{};
    non_object_options.settings_dir = "/keep";
    non_object_options.log_level = core::LogLevel::Warning;
    // @scenario app/command-line#Non-object JSON is ignored
    app::from_json(nlohmann::json::array(), non_object_options);
    NX_CHECK(non_object_options.settings_dir == "/keep");
    NX_CHECK(non_object_options.log_level == core::LogLevel::Warning);

    options.log_level.reset();
    app::to_json(options_json, options);
    NX_CHECK(options_json["log_level"].is_null());
    app::from_json(options_json, recovered_options);
    NX_CHECK(!recovered_options.log_level.has_value());

    nlohmann::json error_json;
    app::to_json(error_json, error);
    NX_CHECK(error_json["code"] == "InvalidArgument");
    NX_CHECK(error_json["diagnostics"].size() == 1U);
    app::CommandLineError recovered_error{};
    app::from_json(error_json, recovered_error);
    NX_CHECK(recovered_error.code == core::ErrorCode::InvalidArgument);
    NX_CHECK(recovered_error.diagnostics.size() == 1U);
    NX_CHECK(recovered_error.diagnostics[0].option == "--log-level");
    NX_CHECK(recovered_error.diagnostics[0].message == "bad level");

    app::CommandLineError unchanged_error{core::ErrorCode::Conflict, {diagnostic}};
    app::from_json(nlohmann::json(7), unchanged_error);
    NX_CHECK(unchanged_error.code == core::ErrorCode::Conflict);
    NX_CHECK(unchanged_error.diagnostics.size() == 1U);
    app::from_json(nlohmann::json{{"code", 7}}, unchanged_error);
    NX_CHECK(unchanged_error.code == core::ErrorCode::Conflict);
    app::from_json(nlohmann::json{{"diagnostics", "nope"}}, unchanged_error);
    NX_CHECK(unchanged_error.diagnostics.size() == 1U);
    app::from_json(nlohmann::json{{"diagnostics", nlohmann::json::array({7})}}, unchanged_error);
    NX_CHECK(unchanged_error.diagnostics.size() == 1U);
    app::from_json(nlohmann::json{{"diagnostics", nlohmann::json::array({{{"option", 7}}})}},
                   unchanged_error);
    NX_CHECK(unchanged_error.diagnostics.size() == 1U);
    NX_CHECK(unchanged_error.diagnostics[0].option == "--log-level");

    // An unparsable error code leaves the whole error unchanged.
    app::from_json(nlohmann::json{{"code", "NotACode"}}, unchanged_error);
    NX_CHECK(unchanged_error.code == core::ErrorCode::Conflict);
    NX_CHECK(unchanged_error.diagnostics.size() == 1U);

    // A mistyped diagnostic message leaves the whole error unchanged.
    app::from_json(nlohmann::json{{"diagnostics", nlohmann::json::array({{{"message", 7}}})}},
                   unchanged_error);
    NX_CHECK(unchanged_error.diagnostics.size() == 1U);
    NX_CHECK(unchanged_error.diagnostics[0].message == "bad level");

    app::CommandLineError defaulted_error{core::ErrorCode::Conflict, {diagnostic}};
    app::from_json(nlohmann::json::object(), defaulted_error);
    NX_CHECK(defaulted_error.code == core::ErrorCode::InvalidArgument);
    NX_CHECK(defaulted_error.diagnostics.empty());

    app::CommandLineError partial_error{core::ErrorCode::Conflict, {diagnostic}};
    app::from_json(nlohmann::json{{"diagnostics", nlohmann::json::array({{{"message", "m"}}})}},
                   partial_error);
    NX_CHECK(partial_error.code == core::ErrorCode::InvalidArgument);
    NX_CHECK(partial_error.diagnostics.size() == 1U);
    NX_CHECK(partial_error.diagnostics[0].option.empty());
    NX_CHECK(partial_error.diagnostics[0].message == "m");
}

void test_command_line_loading() {
    EnvGuard log_level_env{"NEXIGEN_LOG_LEVEL"};
    EnvGuard interval_env{"NEXIGEN_METRICS_COLLECT_INTERVAL_NS"};
    log_level_env.clear();
    interval_env.clear();

    const std::string dir = unique_path("app_cli_settings");
    make_dir(dir);
    write_text(dir + "/logging.json", R"({"initial_log_level":"debug"})");

    app::CommandLineOptions options{};
    options.settings_dir = dir;
    options.log_level = core::LogLevel::Warning;
    app::Settings loaded{};
    core::Status status = app::load_app_settings(options, loaded);
    NX_CHECK(status.has_value());
    NX_CHECK(loaded.logging().loaded());
    NX_CHECK(loaded.logging().options().initial_log_level() == core::LogLevel::Warning);

    // Snapshot/file level debug, NEXIGEN_LOG_LEVEL debug, CLI warning -> warning.
    log_level_env.set("debug");
    {
        const auto env_cli = parse_args({"--settings", dir.c_str(), "--log-level", "warning"});
        NX_CHECK(env_cli.has_value());
        if (env_cli.has_value()) {
            app::Settings merged{};
            status = app::load_app_settings(*env_cli, merged);
            NX_CHECK(status.has_value());
            NX_CHECK(merged.logging().loaded());
            // @scenario app/settings#CLI log level overrides the environment
            NX_CHECK(merged.logging().options().initial_log_level() == core::LogLevel::Warning);
        }
    }
    log_level_env.clear();

    // A bad file is best-effort: the CLI level still wins and diagnostics stay.
    write_text(dir + "/logging.json", "{");
    app::Settings failed{};
    status = app::load_app_settings(options, failed);
    NX_CHECK(!status.has_value());
    if (!status.has_value()) {
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(!failed.logging().diagnostics().empty());
    // @scenario app/command-line#CLI level wins over files and environment
    NX_CHECK(failed.logging().options().initial_log_level() == core::LogLevel::Warning);

    // No directory is valid: defaults plus environment.
    app::CommandLineOptions empty{};
    app::Settings defaults{};
    status = app::load_app_settings(empty, defaults);
    // @scenario app/command-line#Documented flow runs without a directory
    NX_CHECK(status.has_value());
    NX_CHECK(!defaults.logging().loaded());
    NX_CHECK(defaults.logging().options().initial_log_level() == core::LogLevel::Info);

    // Without --settings the documented narrow environment overrides still
    // reach the merged settings.
    log_level_env.set("debug");
    interval_env.set("42");
    {
        app::Settings with_env{};
        status = app::load_app_settings(empty, with_env);
        NX_CHECK(status.has_value());
        NX_CHECK(!with_env.logging().loaded());
        NX_CHECK(with_env.logging().options().initial_log_level() == core::LogLevel::Debug);
        NX_CHECK(with_env.metrics().options().collect_interval() == std::chrono::nanoseconds{42});
    }
    interval_env.clear();
    log_level_env.set("chatty");
    {
        app::Settings bad_env{};
        status = app::load_app_settings(empty, bad_env);
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(!bad_env.logging().diagnostics().empty());
    }
    log_level_env.clear();

    static_cast<void>(std::remove((dir + "/logging.json").c_str()));
    static_cast<void>(::rmdir(dir.c_str()));
}

void test_command_line_infrastructure() {
    EnvGuard log_level_env{"NEXIGEN_LOG_LEVEL"};
    log_level_env.clear();

    const std::string dir = unique_path("app_cli_infra");
    make_dir(dir);
    write_text(dir + "/logging.json", R"({"initial_log_level":"debug"})");
    write_text(dir + "/chrono.json", std::string(R"({"segment_name":")") +
                                         std::string(DefaultTimeBaseFixture::name()) + R"("})");

    app::CommandLineOptions options{};
    options.settings_dir = dir;
    options.log_level = core::LogLevel::Warning;

    auto infra = make_test_infra<TestPolicy>();
    NX_CHECK(infra != nullptr);
    if (infra) {
        app::Settings loaded{};
        // @scenario app/application#Valid options initialize from loaded settings
        const core::Status status = infra->initialize(options, loaded);
        NX_CHECK(status.has_value());
        NX_CHECK(loaded.logging().loaded());
        NX_CHECK(loaded.logging().options().initial_log_level() == core::LogLevel::Warning);
        NX_CHECK(infra->meter("sim", "1.0").has_value());
        NX_CHECK(infra->shutdown().has_value());
    }

    // Fail fast on a loader error; loaded keeps best-effort data and a later
    // explicit initialize(loaded) opts into degraded startup.
    write_text(dir + "/logging.json", "{");
    write_text(dir + "/metrics.json", "{");
    write_text(dir + "/tracing.json", "{");
    write_text(dir + "/chrono.json", "{");
    auto failing = make_test_infra<TestPolicy>();
    NX_CHECK(failing != nullptr);
    if (failing) {
        app::Settings failed{};
        // @scenario app/application#Loader failure skips initialization
        const core::Status status = failing->initialize(options, failed);
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(!failing->meter("x", "1").has_value());
        // @scenario app/application#Best-effort settings remain available
        NX_CHECK(!failed.logging().diagnostics().empty());
        NX_CHECK(!failed.metrics().diagnostics().empty());
        NX_CHECK(!failed.tracing().diagnostics().empty());
        NX_CHECK(!failed.chrono().diagnostics().empty());
        NX_CHECK(failed.logging().options().initial_log_level() == core::LogLevel::Warning);
        failed = failed.with_chrono(
            failed.chrono().with_segment_name(std::string(DefaultTimeBaseFixture::name())));
        // @scenario app/application#Caller can opt into degraded startup
        NX_CHECK(failing->initialize(failed).has_value());
        NX_CHECK(failing->meter("x", "1").has_value());
        NX_CHECK(failing->shutdown().has_value());
    }

    // Help is a caller action, not an initialization request.
    auto help_infra = make_test_infra<TestPolicy>();
    NX_CHECK(help_infra != nullptr);
    if (help_infra) {
        app::CommandLineOptions help_options{};
        help_options.help = true;
        app::Settings help_loaded{};
        // @scenario app/application#Help options are not initialized
        const core::Status status = help_infra->initialize(help_options, help_loaded);
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(!help_infra->meter("x", "1").has_value());
        NX_CHECK(help_infra->shutdown().has_value());
    }

    // No directory is a valid environment-only run.
    auto empty_infra = make_test_infra<TestPolicy>();
    NX_CHECK(empty_infra != nullptr);
    if (empty_infra) {
        app::CommandLineOptions empty{};
        app::Settings empty_loaded{};
        const core::Status status = empty_infra->initialize(empty, empty_loaded);
        NX_CHECK(!empty_loaded.logging().loaded());
        if (!status.has_value()) {
            // No settings directory is no longer an argument error; the run may
            // still fail later for an unrelated reason (for example the missing
            // time-base daemon in this fixture).
            NX_CHECK(status.error() != core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(empty_infra->shutdown().has_value());
    }

    // The pre-existing settings overload remains unchanged.
    auto direct = make_test_infra<TestPolicy>();
    NX_CHECK(direct != nullptr);
    if (direct) {
        // @scenario app/application#Existing settings overload still works
        NX_CHECK(direct->initialize(test_settings()).has_value());
        NX_CHECK(direct->shutdown().has_value());
    }

    static_cast<void>(std::remove((dir + "/logging.json").c_str()));
    static_cast<void>(std::remove((dir + "/metrics.json").c_str()));
    static_cast<void>(std::remove((dir + "/tracing.json").c_str()));
    static_cast<void>(std::remove((dir + "/chrono.json").c_str()));
    static_cast<void>(::rmdir(dir.c_str()));
}

void test_command_line_app_id() {
    // @scenario app/command-line#App identifier accepts all value forms
    const auto separated = parse_args({"-s", "/etc/nexigen", "-ai", "CN_LOOP_1"});
    NX_CHECK(separated.has_value());
    if (separated) {
        // @scenario app/command-line#Identifier is parsed
        NX_CHECK(separated->app_id == "CN_LOOP_1");
        app::Settings settings{};
        app::apply_to(*separated, settings);
        // @scenario app/command-line#Identifier is applied to settings
        NX_CHECK(settings.app_id().text() == "CN_LOOP_1");
    }

    const auto adjacent = parse_args({"-s", "/etc/nexigen", "-aiCN_LOOP_1"});
    NX_CHECK(adjacent.has_value());
    if (adjacent) {
        NX_CHECK(adjacent->app_id == "CN_LOOP_1");
    }

    const auto equals = parse_args({"--settings=/etc/nexigen", "--app-id=CN_LOOP_1"});
    NX_CHECK(equals.has_value());
    if (equals) {
        NX_CHECK(equals->app_id == "CN_LOOP_1");
    }

    const auto omitted = parse_args({"-s", "/etc/nexigen"});
    NX_CHECK(omitted.has_value());
    if (omitted) {
        // @scenario app/command-line#Omitted identifier records nothing
        NX_CHECK(omitted->app_id.empty());
    }

    // @scenario app/command-line#Oversized identifier is rejected
    const auto oversized = parse_args({"-s", "/etc/nexigen", "-ai", "ABCDEFGHIJKLMNOPQ"});
    NX_CHECK(!oversized.has_value());
    if (!oversized.has_value()) {
        NX_CHECK(has_diagnostic(oversized.error(), "--app-id"));
        NX_CHECK(message_contains(oversized.error(), "ABCDEFGHIJKLMNOPQ"));
    }

    // @scenario app/command-line#Invalid characters are rejected
    for (const std::string_view invalid :
         {std::string_view("CN LOOP"), std::string_view("CN\"LOOP"), std::string_view("CN\\LOOP"),
          std::string_view("CN/LOOP"), std::string_view("CN.LOOP"),
          std::string_view("CN\xC3\xA9")}) {
        const auto result = parse_args({"-s", "/etc/nexigen", "-ai", invalid});
        NX_CHECK(!result.has_value());
        if (!result.has_value()) {
            NX_CHECK(has_diagnostic(result.error(), "--app-id"));
            NX_CHECK(message_contains(result.error(), invalid));
        }
    }
    NX_CHECK(!parse_args({"-s", "/etc/nexigen", "-ai", ""}).has_value());
    NX_CHECK(!parse_args({"-s", "/etc/nexigen", "-ai"}).has_value());

    app::CommandLineOptions options{};
    options.app_id = "CN_LOOP_1";
    const nlohmann::json json = options;
    NX_CHECK(json.at("app_id") == "CN_LOOP_1");
    app::CommandLineOptions parsed{};
    app::from_json(json, parsed);
    // @scenario app/command-line#Identifier survives a JSON round-trip
    NX_CHECK(parsed.app_id == "CN_LOOP_1");

    app::CommandLineOptions kept{};
    kept.app_id = "KEEP";
    // @scenario app/command-line#Invalid identifier JSON is ignored
    app::from_json(nlohmann::json{{"app_id", "BAD.ID"}}, kept);
    NX_CHECK(kept.app_id == "KEEP");
    app::from_json(nlohmann::json{{"app_id", 7}}, kept);
    NX_CHECK(kept.app_id == "KEEP");
    app::from_json(nlohmann::json{{"app_id", "ABCDEFGHIJKLMNOPQ"}}, kept);
    NX_CHECK(kept.app_id == "KEEP");
    // @scenario app/command-line#Formatter matches the diagnostic text
    NX_CHECK(kept.to_string().find("KEEP") != std::string::npos);
    NX_CHECK(std::format("{}", kept) == kept.to_string());
}

void test_command_line_app_name() {
    const auto separated = parse_args({"-s", "/etc/nexigen", "--app-name", "sim"});
    NX_CHECK(separated.has_value());
    if (separated) {
        // @scenario app/command-line#App name is parsed
        NX_CHECK(separated->app_name == "sim");
    }

    // @scenario app/command-line#App name accepts all value forms
    const auto short_form = parse_args({"-an", "sim"});
    NX_CHECK(short_form.has_value());
    if (short_form) {
        NX_CHECK(short_form->app_name == "sim");
    }
    const auto adjacent = parse_args({"-ansim-controller"});
    NX_CHECK(adjacent.has_value());
    if (adjacent) {
        NX_CHECK(adjacent->app_name == "sim-controller");
    }

    const auto equals = parse_args({"--app-name=sim"});
    NX_CHECK(equals.has_value());
    if (equals) {
        NX_CHECK(equals->app_name == "sim");
        app::Settings settings{};
        app::apply_to(*equals, settings);
        NX_CHECK(settings.app_name() == "sim");
    }

    const auto omitted = parse_args({"-s", "/etc/nexigen"});
    NX_CHECK(omitted.has_value());
    if (omitted) {
        // @scenario app/command-line#Omitted app name records nothing
        NX_CHECK(omitted->app_name.empty());
    }

    app::CommandLineOptions named{};
    named.app_name = "sim-controller";
    const nlohmann::json json = named;
    app::CommandLineOptions recovered{};
    app::from_json(json, recovered);
    // @scenario app/command-line#App name survives a JSON round-trip
    NX_CHECK(recovered.app_name == "sim-controller");
    NX_CHECK(named.to_string().find("sim-controller") != std::string::npos);
}

void test_command_line_readme_contract() {
    const std::string readme = read_app_repository_file("README.md");
    // @scenario app/command-line#README shows the complete flow
    NX_CHECK(readme.find("parse_command_line") != std::string::npos);
    NX_CHECK(readme.find("make_app_settings_paths") != std::string::npos);
    NX_CHECK(readme.find("load_app_settings(paths, settings)") != std::string::npos);
    NX_CHECK(readme.find("apply_to(*parsed, settings)") != std::string::npos);
    NX_CHECK(readme.find("logging.json") != std::string::npos);
    NX_CHECK(readme.find("logging.options.initial_log_level") != std::string::npos);
}

void run_app_command_line_suites() {
    run_suite("command_line", test_command_line_parser);
    run_suite("command_line_app_id", test_command_line_app_id);
    run_suite("command_line_app_name", test_command_line_app_name);
    run_suite("cli_mapping", test_command_line_mapping);
    run_suite("cli_serialization", test_command_line_serialization);
    run_suite("cli_loading", test_command_line_loading);
    run_suite("cli_infrastructure", test_command_line_infrastructure);
    run_suite("cli_readme", test_command_line_readme_contract);
}
