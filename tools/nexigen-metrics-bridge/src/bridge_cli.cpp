// nexigen::tools::bridge — command-line option parsing.
#include "nexigen/tools/bridge/bridge_cli.hpp"

#include <cstdio>
#include <string>
#include <string_view>

#include <nexigen/tools/bridge/bridge_config.hpp>
#include <nexigen/tools/bridge/bridge_runtime.hpp>

namespace nexigen::tools::bridge {

namespace {

void print_usage() {
    std::printf("Usage: nexigen-metrics-bridge --config <metrics_bridge.json> "
                "[--app-id <id>] [--telemetry-settings <dir>]\n\n"
                "Suite-managed unprivileged host metrics bridge converting L1 /proc//sys and\n"
                "optional probe L2 batches into typed nexigen::metrics frames on the run-scoped\n"
                "Metrics/Log services.\n");
}

} // namespace

int run_bridge_cli(int argc, char** argv) {
    std::string config_path;
    std::string app_id;
    std::string telemetry_settings;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--help" || arg == "-h") {
            print_usage();
            return 0;
        }
        auto take_value = [&](std::string& target) -> bool {
            if (i + 1 >= argc) {
                return false;
            }
            target = argv[++i];
            return true;
        };
        if (arg == "--config") {
            if (!take_value(config_path)) {
                std::fprintf(stderr, "nexigen-metrics-bridge: event=startup_failed "
                                     "detail=missing_config_value\n");
                return 2;
            }
        } else if (arg == "--app-id") {
            if (!take_value(app_id)) {
                std::fprintf(stderr, "nexigen-metrics-bridge: event=startup_failed "
                                     "detail=missing_app_id_value\n");
                return 2;
            }
        } else if (arg == "--telemetry-settings") {
            if (!take_value(telemetry_settings)) {
                std::fprintf(stderr, "nexigen-metrics-bridge: event=startup_failed "
                                     "detail=missing_telemetry_settings_value\n");
                return 2;
            }
        } else {
            std::fprintf(stderr,
                         "nexigen-metrics-bridge: event=startup_failed detail=unknown_option\n");
            return 2;
        }
    }
    if (config_path.empty()) {
        std::fprintf(stderr,
                     "nexigen-metrics-bridge: event=startup_failed detail=missing_config\n");
        return 2;
    }
    BridgeConfig config{};
    if (const core::Status loaded = load_bridge_config(config_path, config); !loaded) {
        std::fprintf(stderr,
                     "nexigen-metrics-bridge: event=startup_failed detail=config_load code=%s\n",
                     std::string(core::to_string(loaded.error())).c_str());
        return 1;
    }
    if (!app_id.empty() && app_id != config.app_id_text) {
        std::fprintf(stderr,
                     "nexigen-metrics-bridge: event=startup_failed detail=app_id_mismatch\n");
        return 1;
    }
    return run_bridge_process(config, telemetry_settings);
}

} // namespace nexigen::tools::bridge
