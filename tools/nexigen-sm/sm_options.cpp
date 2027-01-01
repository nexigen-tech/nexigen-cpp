// nexigen::tools::sm — nexigen-sm option parsing and usage.
#include "sm_options.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
#include <string_view>

namespace nexigen::tools::sm {

void print_usage() {
    std::printf("nexigen-sm - State Manager\n"
                "Usage: nexigen-sm --config <path> [--config-sha256 <hex>]\n"
                "                  [--rt-core <mask>] [--priority <n>]\n"
                "                  [--audit-log <path>] [--app-id <id>]\n"
                "                  [--telemetry-settings <suite-profile>] [--help]\n");
}

[[nodiscard]] bool take_value(int argc, char* argv[], int& index, std::string& target) {
    if (index + 1 >= argc) {
        return false;
    }
    target = argv[++index];
    return true;
}

/// @brief Handle the repeated `--flag <value>` string options.
[[nodiscard]] bool take_string_option(std::string_view argument, int argc, char* argv[], int& index,
                                      Options& options) {
    std::string* target = nullptr;
    if (argument == "--config") {
        target = &options.config_path;
    } else if (argument == "--config-sha256") {
        target = &options.config_sha256;
    } else if (argument == "--audit-log") {
        target = &options.audit_log;
    } else if (argument == "--app-id") {
        target = &options.app_id;
    } else if (argument == "--telemetry-settings") {
        target = &options.telemetry_settings;
    } else if (argument == "--app-name") {
        target = &options.app_name;
    }
    return target != nullptr && take_value(argc, argv, index, *target);
}

enum class OptionScan { Handled, MissingValue, Unknown };

[[nodiscard]] bool parse_u64(std::string_view text, std::uint64_t& out) noexcept {
    if (text.empty()) {
        return false;
    }
    const std::string owned(text);
    errno = 0;
    char* end = nullptr;
    const unsigned long long value = std::strtoull(owned.c_str(), &end, 0);
    if (errno != 0 || end == owned.c_str() || *end != '\0') {
        return false;
    }
    out = static_cast<std::uint64_t>(value);
    return true;
}

[[nodiscard]] bool parse_i32(std::string_view text, std::int32_t& out) noexcept {
    if (text.empty()) {
        return false;
    }
    const std::string owned(text);
    errno = 0;
    char* end = nullptr;
    const long value = std::strtol(owned.c_str(), &end, 10);
    if (errno != 0 || end == owned.c_str() || *end != '\0' ||
        value < std::numeric_limits<std::int32_t>::min() ||
        value > std::numeric_limits<std::int32_t>::max()) {
        return false;
    }
    out = static_cast<std::int32_t>(value);
    return true;
}

/// @brief Consume the numeric options; leaves `index` on the value.
[[nodiscard]] OptionScan scan_numeric_option(Options& options, std::string_view argument, int argc,
                                             char* argv[], int& index) {
    std::string text;
    if (argument == "--rt-core") {
        if (!take_value(argc, argv, index, text)) {
            return OptionScan::MissingValue;
        }
        std::uint64_t mask = 0U;
        if (parse_u64(text, mask)) {
            options.rt_core_mask = mask;
        } else {
            options.numeric_invalid = true;
        }
        return OptionScan::Handled;
    }
    if (argument == "--priority") {
        if (!take_value(argc, argv, index, text)) {
            return OptionScan::MissingValue;
        }
        std::int32_t priority = 0;
        if (parse_i32(text, priority)) {
            options.priority = priority;
        } else {
            options.numeric_invalid = true;
        }
        return OptionScan::Handled;
    }
    return OptionScan::Unknown;
}

/// @brief Whether `argument` is one of the string options.
[[nodiscard]] bool is_string_option(std::string_view argument) noexcept {
    return argument == "--config" || argument == "--config-sha256" || argument == "--audit-log" ||
           argument == "--app-id" || argument == "--telemetry-settings" || argument == "--app-name";
}

[[nodiscard]] std::optional<int> parse_args(int argc, char* argv[], Options& options) {
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "--help" || argument == "-h") {
            print_usage();
            return 0;
        }
        const OptionScan numeric = scan_numeric_option(options, argument, argc, argv, index);
        if (numeric == OptionScan::Handled) {
            continue;
        }
        if (numeric == OptionScan::MissingValue) {
            return 2;
        }
        if (is_string_option(argument)) {
            if (!take_string_option(argument, argc, argv, index, options)) {
                return 2;
            }
            continue;
        }
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: unknown argument '%s'\n", argument.c_str());
        return 2;
    }
    if (options.config_path.empty()) {
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: --config <path> is required\n");
        return 2;
    }
    if (options.app_name.empty()) {
        if (const char* env = std::getenv("NEXIGEN_APP_NAME"); env != nullptr) {
            options.app_name = env;
        }
    }
    return std::nullopt;
}

} // namespace nexigen::tools::sm
