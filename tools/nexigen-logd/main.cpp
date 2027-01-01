// nexigen-logd — thin daemon entry point.
#include "logd_internal.hpp"

namespace nexigen::tools::logd_daemon {

std::atomic<bool> g_stop{false};

void signal_handler(int) {
    g_stop.store(true, std::memory_order_relaxed);
}

/// Load the configuration, install the stop handlers, then run one session.
///
/// A malformed known field prints `nexigen-logd: <field>: <message>` and
/// returns 1 before any node, subscriber, or thread is created; syntactically
/// invalid JSON reports `nexigen-logd: malformed JSON at <path>`; a non-object
/// root reports `nexigen-logd: config root must be a JSON object`. Semantic
/// checks (service name, absolute log directory) run only after a successful
/// parse.
int run_daemon(const Options& options) {
    const ConfigLoad loaded = load_config(options.config_path);
    if (!loaded.status) {
        if (!loaded.diagnostic.field.empty()) {
            std::fprintf(stderr, "nexigen-logd: %s: %s\n", loaded.diagnostic.field.c_str(),
                         loaded.diagnostic.message.c_str());
        } else if (loaded.malformed_json) {
            std::fprintf(stderr, "nexigen-logd: malformed JSON at %s\n", options.config_path);
        } else if (loaded.non_object) {
            std::fprintf(stderr, "nexigen-logd: config root must be a JSON object\n");
        } else {
            std::fprintf(stderr, "nexigen-logd: failed to load config from %s\n",
                         options.config_path);
        }
        return 1;
    }
    if (!loaded.config) {
        std::fprintf(stderr, "nexigen-logd: invalid config\n");
        return 1;
    }

    std::signal(SIGTERM, signal_handler);
    std::signal(SIGINT, signal_handler);
    return run_session(*loaded.config);
}

} // namespace nexigen::tools::logd_daemon

int main(int argc, char* argv[]) {
    using namespace nexigen::tools::logd_daemon;
    Options options;
    const std::optional<int> early_exit = parse_args(argc, argv, options);
    if (early_exit.has_value()) {
        return *early_exit;
    }
    return run_daemon(options);
}
