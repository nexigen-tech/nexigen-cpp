// nexigen::logging test fixture paths (change fix-logging-test-fixtures).
//
// PID-keyed scratch paths are shared by the logging test harness and the
// standalone nexigen-logd test. This header contains only path helpers so the
// latter can include it without pulling the NX_CHECK/run_suite harness.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

#include <unistd.h>

inline std::string unique_path(std::string_view prefix) {
    return "/tmp/opencode/" + std::string(prefix) + "_" +
           std::to_string(static_cast<long long>(::getpid()));
}

// A recycled PID must not seed this run with the previous run's files.
// Cleanup errors are intentionally ignored: a removal failure must never turn
// into a test failure for the wrong reason.
inline void reset_path(std::string_view path) {
    std::error_code error;
    std::filesystem::remove_all(std::string{path}, error);
}

inline std::string fresh_path(std::string_view prefix) {
    std::string path = unique_path(prefix);
    reset_path(path);
    return path;
}
