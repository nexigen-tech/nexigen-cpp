// nexigen-phmd — private CLI options and argument parsing.
#include "phmd_options.hpp"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace nexigen::tools::phmd {

void print_usage() {
    std::printf("nexigen-phmd - Platform Health Management daemon\n"
                "Usage: nexigen-phmd --manifest <path> [--manifest-sha256 <hex>]\n"
                "                    [--core <mask>] [--priority <n>] [--fault-log <path>]\n"
                "                    [--app-id <id>] [--telemetry-settings <suite-profile>]\n"
                "                    [--app-name <name>]\n"
                "       nexigen-phmd --verify-fault-log <path>\n"
                "                    [--help]\n");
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
    if (argument == "--manifest") {
        target = &options.manifest_path;
    } else if (argument == "--manifest-sha256") {
        target = &options.manifest_sha256;
    } else if (argument == "--verify-fault-log") {
        target = &options.verify_fault_log;
    } else if (argument == "--fault-log") {
        target = &options.fault_log;
    } else if (argument == "--app-name") {
        target = &options.app_name;
    } else if (argument == "--app-id") {
        target = &options.app_id;
    } else if (argument == "--telemetry-settings") {
        target = &options.telemetry_settings;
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
    if (argument == "--core") {
        if (!take_value(argc, argv, index, text)) {
            return OptionScan::MissingValue;
        }
        std::uint64_t mask = 0U;
        if (parse_u64(text, mask)) {
            options.core_mask = mask;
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
    return argument == "--manifest" || argument == "--manifest-sha256" ||
           argument == "--verify-fault-log" || argument == "--fault-log" ||
           argument == "--app-name" || argument == "--app-id" || argument == "--telemetry-settings";
}

[[nodiscard]] bool apply_option_defaults(Options& options) {
    if (options.app_name.empty()) {
        if (const char* env = std::getenv("NEXIGEN_APP_NAME"); env != nullptr) {
            options.app_name = env;
        }
    }
    if (options.fault_log.empty()) {
        const char* instance_dir = std::getenv("NEXIGEN_INSTANCE_DIR");
        if (instance_dir != nullptr && *instance_dir != '\0') {
            options.fault_log = std::string(instance_dir) + "/phmd-faults.log";
        } else {
            options.fault_log = "/tmp/nexigen-phmd-faults.log";
        }
    }
    const auto parsed_id = core::AppId::create(options.app_id);
    if (!parsed_id) {
        std::fprintf(stderr, "OBS-BOOT nexigen-phmd: invalid --app-id '%s'\n",
                     options.app_id.c_str());
        return false;
    }
    options.app_id_value = *parsed_id;
    return true;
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
        std::fprintf(stderr, "OBS-BOOT nexigen-phmd: unknown argument '%s'\n", argument.c_str());
        return 2;
    }
    if (options.manifest_path.empty() && options.verify_fault_log.empty()) {
        std::fprintf(stderr, "OBS-BOOT nexigen-phmd: --manifest <path> or --verify-fault-log "
                             "<path> is required\n");
        return 2;
    }
    if (!apply_option_defaults(options)) {
        return 2;
    }
    return std::nullopt;
}

} // namespace nexigen::tools::phmd
