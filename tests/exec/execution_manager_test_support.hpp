// Shared harness and helpers for the split execution_manager test TUs.
#pragma once

// Same zero-dependency NX_CHECK harness as the other modules.
#include <bit>
#include <nexigen/app/telemetry_layout.hpp>
#include <chrono>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <linux/capability.h>
#include <sched.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include "../support/test_temp.hpp"

#include <nexigen/core/result.hpp>
#include <nexigen/core/fault_injection.hpp>
#include <nexigen/exec/process/exit_metadata.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/instance/instance_settings.hpp>
#include <nexigen/exec/resource/resource_metadata.hpp>
#include <nexigen/exec/control/execution_manager.hpp>
#include <nexigen/core/integrity/sha256.hpp>
#include <nexigen/exec/control/platform_controls.hpp>

namespace core = nexigen::core;
namespace exec = nexigen::exec;
namespace app = nexigen::app;

inline int g_checks = 0;
inline int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

inline void run_suite(const char* name, void (*body)()) {
    const int before_checks = g_checks;
    const int before_failures = g_failures;
    body();
    std::printf("[%-22s] %d checks, %d failed\n", name, g_checks - before_checks,
                g_failures - before_failures);
}

inline std::string unique_dir(std::string_view tag) {
    static int counter = 0;
    ++counter;
    return "/tmp/opencode/nexigen_exec_" + std::string(tag) + "_" +
           std::to_string(static_cast<long long>(::getpid())) + "_" + std::to_string(counter);
}

inline void remove_tree(const std::string& path) {
    std::error_code error;
    static_cast<void>(std::filesystem::remove_all(path, error));
}

inline std::string read_text(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input.is_open()) {
        return {};
    }
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

inline bool contains(std::string_view text, std::string_view needle) {
    return text.find(needle) != std::string_view::npos;
}

/// True when an atomic-write scratch file (`*.tmp.<pid>`) was left behind.
inline bool has_temporary_files(const std::string& path) {
    std::error_code error;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(path, error)) {
        if (entry.path().filename().string().find(".tmp.") != std::string::npos) {
            return true;
        }
    }
    return false;
}

template <class T>
inline bool failed_with(const core::Result<T>& result, core::ErrorCode expected) {
    return !result.has_value() && result.error() == expected;
}

inline bool failed_with(const core::Status& result, core::ErrorCode expected) {
    return !result.has_value() && result.error() == expected;
}

template <class Predicate> inline bool wait_until(Predicate predicate, int timeout_ms) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    while (std::chrono::steady_clock::now() < deadline) {
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return predicate();
}

/// @brief Whether the process has SIGTERM (signal 15) ignored.
[[nodiscard]] inline bool sigterm_ignored(std::uint32_t pid) {
    std::ifstream status("/proc/" + std::to_string(pid) + "/status");
    std::string line;
    while (std::getline(status, line)) {
        if (line.rfind("SigIgn:", 0) != 0) {
            continue;
        }
        const std::string hex = line.substr(7);
        const unsigned long long mask = std::strtoull(hex.c_str(), nullptr, 16);
        return ((mask >> (SIGTERM - 1)) & 1ULL) != 0ULL;
    }
    return false;
}

inline void reap_supervisors() {
    int status = 0;
    while (::waitpid(-1, &status, WNOHANG) > 0) {}
}

inline exec::ResourceMetadata read_resource(const std::string& directory) {
    exec::ResourceMetadata metadata{};
    const auto document = exec::read_json_file(directory + "/resource.json");
    if (document) {
        exec::from_json(*document, metadata);
    }
    return metadata;
}

inline exec::ExitMetadata read_exit(const std::string& directory) {
    exec::ExitMetadata metadata{};
    const auto document = exec::read_json_file(directory + "/exit.json");
    if (document) {
        exec::from_json(*document, metadata);
    }
    return metadata;
}

constexpr std::string_view k_test_app = "test_app";

inline app::RunIdentity identity_for(const std::string& root) {
    return app::RunIdentity{"run-1", root, "instance-1", root + "/test_app/instance-1"};
}

inline std::optional<std::uint32_t> first_allowed_cpu() {
    cpu_set_t mask;
    CPU_ZERO(&mask);
    if (::sched_getaffinity(0, sizeof(mask), &mask) != 0) {
        return std::nullopt;
    }
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-conversion"
    for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
        if (CPU_ISSET(cpu, &mask) != 0) {
            return static_cast<std::uint32_t>(cpu);
        }
    }
#pragma GCC diagnostic pop
    return std::nullopt;
}

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
inline std::size_t open_fd_count() {
    std::error_code error;
    std::size_t count = 0;
    for (const auto& entry : std::filesystem::directory_iterator("/proc/self/fd", error)) {
        if (!entry.path().filename().empty()) {
            ++count;
        }
    }
    return count;
}
#endif

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
inline core::fault_injection::FaultPoint g_fault_point =
    core::fault_injection::FaultPoint::ExecutionManager_pipe2;
inline bool g_fault_enabled = false;

inline bool test_fault_hook(core::fault_injection::FaultPoint point) noexcept {
    return g_fault_enabled && point == g_fault_point;
}
#endif

// --- Compile-time contracts ---
template <class T, class = void> struct has_from_json : std::false_type {};
template <class T>
struct has_from_json<
    T, std::void_t<decltype(from_json(std::declval<const nlohmann::json&>(), std::declval<T&>()))>>
    : std::true_type {};

template <class T>
constexpr bool is_plain_value_type =
    std::is_copy_constructible_v<T> && std::is_move_constructible_v<T> &&
    std::is_copy_assignable_v<T> && std::is_move_assignable_v<T> &&
    std::is_nothrow_destructible_v<T> && !std::is_polymorphic_v<T>;

static_assert(has_from_json<exec::ResourceMetadata>::value);
static_assert(has_from_json<exec::ExitMetadata>::value);
static_assert(has_from_json<exec::TerminatedBy>::value);
static_assert(is_plain_value_type<exec::ResourceMetadata>);
static_assert(is_plain_value_type<exec::ExitMetadata>);
static_assert(std::is_trivially_copyable_v<exec::TerminatedBy>);

void test_terminated_by();
void test_resource_metadata();
void test_exit_metadata();
void test_instance_dir_creation();
void test_generate_settings();
void test_json_file_io();
void test_start_status_stop();
void test_failed_exec_visible();
void test_recycled_pid_identity();
void test_self_exit_status();
void test_normal_exit_zero();
void test_env_identity_layout();
void test_child_credentials();
void test_cgroup_join();
void test_rt_capability();
void test_log_truncation_on_restart();
void test_graceful_sigterm();
void test_execution_manager_session_isolation();
void test_idle_timeout();
void test_sigkill_after_grace();
void test_idle_timeout_sigkill();
void test_start_options();
void test_start_argv_without_snapshot_fields();
void test_platform_controls_start();
void test_lifecycle_edges();
void test_fault_injection();
void test_error_paths();
void test_legacy_resource_anchor();
void test_echild_sigkill_unknown();
void test_memory_limit_failure();
void test_non_root_policy();
