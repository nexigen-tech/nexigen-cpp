// nexigen::logging — minimal single-file settings example.
//
// The shortest loader-to-logger flow: write one settings JSON
// file, load them through explicit paths, initialize a FileLogger from the
// merged settings, log a couple of records, flush, and exit 0. No environment
// overrides and no output verification — see ex_logging_settings.cpp for the
// fuller demonstration.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

#include <unistd.h>

#include <nexigen/logging/file_logger.hpp>
#include <nexigen/logging/settings.hpp>

namespace {

using nexigen::logging::FileLogger;
using nexigen::logging::Settings;
using nexigen::core::SettingsPath;
using nexigen::logging::load_logging_settings;

// Per-process suffix keeps the scratch tree unique under parallel ctest.
const std::string k_root = "/tmp/nexigen-examples-logging-settings-simple-" +
                           std::to_string(static_cast<long>(::getpid()));

/// Static storage: FileLogger owns non-movable shard rings and a worker.
FileLogger<> logger{};

int fail(std::string_view message) {
    std::fprintf(stderr, "ex_logging_settings_simple: %s\n", std::string(message).c_str());
    return 1;
}

void write_file(const std::string& path, std::string_view text) {
    std::ofstream out{path, std::ios::binary | std::ios::trunc};
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
}

} // namespace

int main() {
    std::error_code ec;
    std::filesystem::remove_all(k_root, ec);
    std::filesystem::create_directories(k_root, ec);
    if (ec) {
        return fail("cannot create the temporary settings directory");
    }

    const std::string settings_path = std::string(k_root) + "/logging.json";

    write_file(settings_path, std::string(R"({"sinks":{"file":{"log_root_directory":")") +
                                  std::string(k_root) +
                                  R"(","max_file_size_bytes":4096}},"initial_log_level":"debug"})");

    Settings settings{};
    const auto loaded = load_logging_settings(SettingsPath{settings_path}, settings);
    for (const auto& diagnostic : settings.diagnostics()) {
        std::fprintf(stderr, "%s\n", diagnostic.to_string().c_str());
    }
    if (!loaded.has_value()) {
        return fail("failed to load the settings file");
    }

    if (!logger.initialize(settings).has_value()) {
        return fail("failed to initialize the logger from settings");
    }

    logger.debug("initialized from logging.json");
    logger.info("settings merged successfully");
    if (!logger.flush().has_value()) {
        return fail("flush failed");
    }

    std::printf("ex_logging_settings_simple: OK (level=%s)\n",
                std::string(nexigen::core::to_string(logger.level())).c_str());
    return 0;
}
