// nexigen-recd — private CLI options, config/env resolution and usage.
#include "recd_options.hpp"

#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/core/result.hpp>

namespace nexigen::tools::recd {

int g_parse_error_exit = 2;

/// @brief Whether a run id is a safe iceoryx2 service-name segment.
[[nodiscard]] bool safe_run_id(std::string_view id) noexcept {
    if (id.empty()) {
        return true; // no scope: defaults apply
    }
    for (const char c : id) {
        const bool ok =
            std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '.' || c == '-' || c == '_';
        if (!ok) {
            return false;
        }
    }
    return true;
}

/// @brief Effective service name: `Nexigen/<run_id>/<stream>` when run-scoped,
///        otherwise the standalone no-run_id fallback.
[[nodiscard]] std::string scoped_service(const Options& options, std::string_view stream,
                                         const std::string& fallback) {
    if (options.run_id.empty()) {
        return fallback;
    }
    std::string name = "Nexigen/";
    name += options.run_id;
    name += '/';
    name += stream;
    return name;
}

[[nodiscard]] bool take_value(int argc, char** argv, int& index, std::string& out) {
    if (index + 1 >= argc) {
        return false;
    }
    out = argv[++index];
    return true;
}

template <std::size_t N>
std::string*
find_value_option(const std::array<std::pair<std::string_view, std::string*>, N>& options,
                  std::string_view arg) {
    for (const auto& [name, target] : options) {
        if (arg == name) {
            return target;
        }
    }
    return nullptr;
}

struct FlagOption {
    std::string_view name;
    bool* target;
    bool value;
};

template <std::size_t N>
bool apply_flag(const std::array<FlagOption, N>& options, std::string_view arg) {
    for (const auto& option : options) {
        if (arg == option.name) {
            *option.target = option.value;
            return true;
        }
    }
    return false;
}

enum class OptionMatch { NotHandled, Handled, Failed };

/// @brief Apply a repeated string option (`--event-service`, video topics).
[[nodiscard]] OptionMatch handle_repeated_option(std::string_view arg, int argc, char** argv,
                                                 int& index, Options& out) {
    if (arg != "--event-service" && arg != "--video-service" && arg != "--video-raw-service") {
        return OptionMatch::NotHandled;
    }
    std::string value;
    if (!take_value(argc, argv, index, value)) {
        return OptionMatch::Failed;
    }
    if (arg == "--event-service") {
        out.event_services.push_back(std::move(value));
        out.events = true;
    } else if (arg == "--video-service") {
        out.video_services.push_back(std::move(value));
    } else {
        out.video_raw_services.push_back(std::move(value));
    }
    return OptionMatch::Handled;
}

/// @brief Apply a numeric option (`--max-bytes`, retention, video bound).
[[nodiscard]] OptionMatch handle_u64_option(std::string_view arg, int argc, char** argv, int& index,
                                            Options& out) {
    if (arg != "--max-bytes" && arg != "--retention-bytes" && arg != "--video-max-bytes") {
        return OptionMatch::NotHandled;
    }
    std::string value;
    if (!take_value(argc, argv, index, value)) {
        return OptionMatch::Failed;
    }
    const auto parsed = std::strtoull(value.c_str(), nullptr, 10);
    if (arg == "--max-bytes") {
        out.max_segment_bytes = parsed;
    } else if (arg == "--retention-bytes") {
        out.retention_bytes = parsed;
    } else {
        out.video_frame_buffer_bytes = parsed;
    }
    return OptionMatch::Handled;
}

/// @brief Apply a single value option (`--session-root`, services, run id).
[[nodiscard]] bool handle_value_option(std::string_view arg, int argc, char** argv, int& index,
                                       Options& out) {
    const std::array<std::pair<std::string_view, std::string*>, 8> value_options{{
        {"--session-root", &out.session_root},
        {"--service-log", &out.service_log},
        {"--service-metrics", &out.service_metrics},
        {"--service-traces", &out.service_traces},
        {"--run-id", &out.run_id},
        {"--app-name", &out.app_name},
        {"--app-id", &out.app_id},
        {"--time-base-segment", &out.time_base_segment},
    }};
    std::string* target = find_value_option(value_options, arg);
    if (target == nullptr) {
        return false;
    }
    return take_value(argc, argv, index, *target);
}

using FlagOptions = std::array<FlagOption, 10>;

/// @brief Apply one CLI token through the repeated/numeric/value/flag families.
[[nodiscard]] OptionMatch handle_option(std::string_view arg, int argc, char** argv, int& index,
                                        Options& out, const FlagOptions& flags) {
    const OptionMatch repeated = handle_repeated_option(arg, argc, argv, index, out);
    if (repeated != OptionMatch::NotHandled) {
        return repeated;
    }
    const OptionMatch numeric = handle_u64_option(arg, argc, argv, index, out);
    if (numeric != OptionMatch::NotHandled) {
        return numeric;
    }
    if (handle_value_option(arg, argc, argv, index, out) || apply_flag(flags, arg)) {
        return OptionMatch::Handled;
    }
    return OptionMatch::NotHandled;
}

[[nodiscard]] bool load_config_argument(int argc, char** argv, Options& out, bool& config_used) {
    // Load --config first so CLI flags parsed below override it field by field.
    config_used = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--config") != 0) {
            continue;
        }
        if (i + 1 >= argc) {
            return false;
        }
        config_used = true;
        const auto loaded = recorder::load_recorder_daemon_config(argv[++i], out);
        if (!loaded.has_value()) {
            std::fprintf(stderr, "OBS-BOOT nexigen-recd: config '%s': %s\n", argv[i],
                         std::string(core::to_string(loaded.error())).c_str());
            g_parse_error_exit = loaded.error() == core::ErrorCode::InvalidArgument ? 1 : 2;
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool merge_environment_run_id(Options& out) {
    if (out.app_name.empty()) {
        if (const char* env = std::getenv("NEXIGEN_APP_NAME"); env != nullptr) {
            out.app_name = env;
        }
    }
    const char* env_run_id = std::getenv("NEXIGEN_RUN_ID");
    if (env_run_id == nullptr) {
        return true;
    }
    if (!com::RunScope::create(env_run_id).has_value()) {
        return false;
    }
    if (!out.run_id.empty() && out.run_id != env_run_id) {
        return false;
    }
    out.run_id = env_run_id;
    return true;
}

[[nodiscard]] bool services_in_scope(const com::RunScope& scope,
                                     const std::vector<std::string>& services) {
    for (const std::string& service : services) {
        if (!service.empty() && !scope.resolve_explicit(service).has_value()) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool validate_configured_service_lists(const Options& out) {
    if (out.run_id.empty()) {
        return true;
    }
    const auto scope = com::RunScope::create(out.run_id);
    if (!scope.has_value()) {
        return false;
    }
    return services_in_scope(*scope, out.event_services) &&
           services_in_scope(*scope, out.video_services) &&
           services_in_scope(*scope, out.video_raw_services);
}

[[nodiscard]] bool validate_parsed_options(Options& out) {
    if (!merge_environment_run_id(out) || !validate_configured_service_lists(out)) {
        return false;
    }
    const bool any_stream = out.logs || out.metrics || out.traces || out.events || out.video ||
                            !out.video_services.empty() || !out.video_raw_services.empty();
    return any_stream && safe_run_id(out.run_id) && out.validate().has_value();
}

[[nodiscard]] bool parse_options(int argc, char** argv, Options& out) {
    g_parse_error_exit = 2;
    bool config_used = false;
    if (!load_config_argument(argc, argv, out, config_used)) {
        return false;
    }
    const FlagOptions flag_options{{
        {"--logs", &out.logs, true},
        {"--metrics", &out.metrics, true},
        {"--traces", &out.traces, true},
        {"--events", &out.events, true},
        {"--video", &out.video, true},
        {"--no-logs", &out.logs, false},
        {"--no-metrics", &out.metrics, false},
        {"--no-traces", &out.traces, false},
        {"--no-events", &out.events, false},
        {"--no-video", &out.video, false},
    }};

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--config") == 0) {
            ++i;
            continue;
        }
        if (handle_option(argv[i], argc, argv, i, out, flag_options) != OptionMatch::Handled) {
            return false;
        }
    }
    return validate_parsed_options(out);
}

void usage(std::FILE* out) {
    std::fprintf(out,
                 "usage: nexigen-recd [--config PATH] [--session-root DIR] [--service-log NAME] "
                 "[--service-metrics NAME] [--service-traces NAME] [--app-name NAME] "
                 "[--app-id ID] [--time-base-segment NAME] [--event-service NAME]... "
                 "[--video-service NAME]... "
                 "[--video-raw-service NAME]... [--video] [--run-id ID] [--logs] "
                 "[--metrics] [--traces] [--events] [--no-logs] [--no-metrics] [--no-traces] "
                 "[--no-events] [--no-video] [--max-bytes N] "
                 "[--retention-bytes N] [--video-max-bytes N]\n");
}

} // namespace nexigen::tools::recd
