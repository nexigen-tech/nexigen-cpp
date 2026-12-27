// nexigen::exec tests — instance lifecycle and process supervision.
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

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void run_suite(const char* name, void (*body)()) {
    const int before_checks = g_checks;
    const int before_failures = g_failures;
    body();
    std::printf("[%-22s] %d checks, %d failed\n", name, g_checks - before_checks,
                g_failures - before_failures);
}

std::string unique_dir(std::string_view tag) {
    static int counter = 0;
    ++counter;
    return "/tmp/opencode/nexigen_exec_" + std::string(tag) + "_" +
           std::to_string(static_cast<long long>(::getpid())) + "_" + std::to_string(counter);
}

void remove_tree(const std::string& path) {
    std::error_code error;
    static_cast<void>(std::filesystem::remove_all(path, error));
}

std::string read_text(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input.is_open()) {
        return {};
    }
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

bool contains(std::string_view text, std::string_view needle) {
    return text.find(needle) != std::string_view::npos;
}

/// True when an atomic-write scratch file (`*.tmp.<pid>`) was left behind.
bool has_temporary_files(const std::string& path) {
    std::error_code error;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(path, error)) {
        if (entry.path().filename().string().find(".tmp.") != std::string::npos) {
            return true;
        }
    }
    return false;
}

template <class T> bool failed_with(const core::Result<T>& result, core::ErrorCode expected) {
    return !result.has_value() && result.error() == expected;
}

bool failed_with(const core::Status& result, core::ErrorCode expected) {
    return !result.has_value() && result.error() == expected;
}

template <class Predicate> bool wait_until(Predicate predicate, int timeout_ms) {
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
[[nodiscard]] bool sigterm_ignored(std::uint32_t pid) {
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

void reap_supervisors() {
    int status = 0;
    while (::waitpid(-1, &status, WNOHANG) > 0) {}
}

exec::ResourceMetadata read_resource(const std::string& directory) {
    exec::ResourceMetadata metadata{};
    const auto document = exec::read_json_file(directory + "/resource.json");
    if (document) {
        exec::from_json(*document, metadata);
    }
    return metadata;
}

exec::ExitMetadata read_exit(const std::string& directory) {
    exec::ExitMetadata metadata{};
    const auto document = exec::read_json_file(directory + "/exit.json");
    if (document) {
        exec::from_json(*document, metadata);
    }
    return metadata;
}

constexpr std::string_view k_test_app = "test_app";

app::RunIdentity identity_for(const std::string& root) {
    return app::RunIdentity{"run-1", root, "instance-1", root + "/test_app/instance-1"};
}

std::optional<std::uint32_t> first_allowed_cpu() {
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
std::size_t open_fd_count() {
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
core::fault_injection::FaultPoint g_fault_point =
    core::fault_injection::FaultPoint::ExecutionManager_pipe2;
bool g_fault_enabled = false;

bool test_fault_hook(core::fault_injection::FaultPoint point) noexcept {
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

// --- TerminatedBy ---
void test_terminated_by() {
    for (const auto value : {exec::TerminatedBy::Self, exec::TerminatedBy::ExecutionManager,
                             exec::TerminatedBy::Unknown}) {
        const std::string_view text = exec::to_string(value);
        exec::TerminatedBy parsed = std::bit_cast<exec::TerminatedBy>(
            static_cast<std::underlying_type_t<exec::TerminatedBy>>(0xff));
        NX_CHECK(exec::from_string(text, parsed));
        NX_CHECK(parsed == value);
    }
    NX_CHECK(exec::to_string(std::bit_cast<exec::TerminatedBy>(
                 static_cast<std::underlying_type_t<exec::TerminatedBy>>(0x7f))) == "Unknown");

    nlohmann::json json;
    exec::to_json(json, exec::TerminatedBy::ExecutionManager);
    exec::TerminatedBy parsed = exec::TerminatedBy::Unknown;
    exec::from_json(json, parsed);
    NX_CHECK(parsed == exec::TerminatedBy::ExecutionManager);

    exec::from_json(nlohmann::json::array(), parsed);
    NX_CHECK(parsed == exec::TerminatedBy::ExecutionManager);

    NX_CHECK(std::format("{}", exec::TerminatedBy::Self) == "self");
}

// --- ResourceMetadata ---
void test_resource_metadata() {
    const app::RunIdentity identity{"run-1", "/runs/run-1", "instance-1",
                                    "/runs/run-1/app/instance-1"};
    exec::ResourceMetadata metadata =
        exec::ResourceMetadata::from_identity(identity, "app", 12345, 67890);
    metadata.proc_start_ticks = 123456ULL;

    NX_CHECK(metadata.run_id == "run-1");
    NX_CHECK(metadata.app_name == "app");
    NX_CHECK(metadata.instance_id == "instance-1");
    NX_CHECK(metadata.instance_dir == "/runs/run-1/app/instance-1");
    NX_CHECK(metadata.pid == 12345);
    NX_CHECK(metadata.ppid == 67890);
    NX_CHECK(metadata.version == "nexigen-cpp");
    NX_CHECK(metadata.start_time_rfc3339.size() == 30);
    NX_CHECK(metadata.start_time_rfc3339.back() == 'Z');
    NX_CHECK(metadata.start_time_mono_ns > 0ULL);

    nlohmann::json json;
    exec::to_json(json, metadata);
    NX_CHECK(json["ppid"] == 67890);

    // clang-format off
    // @scenario exec/instance-lifecycle#resource.json uses the same names as the telemetry-layout contract
    // clang-format on
    NX_CHECK(json["run_id"] == metadata.run_id);
    NX_CHECK(json["app_name"] == metadata.app_name);
    NX_CHECK(json["instance_id"] == metadata.instance_id);
    NX_CHECK(json["instance_dir"] == metadata.instance_dir);

    // @scenario exec/instance-lifecycle#proc_start_ticks is serializable round-trip
    NX_CHECK(json["proc_start_ticks"] == metadata.proc_start_ticks);
    NX_CHECK(json.dump().find('\0') == std::string::npos);

    exec::ResourceMetadata parsed{};
    exec::from_json(json, parsed);
    // @scenario exec/instance-lifecycle#Start metadata round-trips through JSON
    NX_CHECK(parsed.run_id == metadata.run_id);
    NX_CHECK(parsed.app_name == metadata.app_name);
    NX_CHECK(parsed.instance_id == metadata.instance_id);
    NX_CHECK(parsed.instance_dir == metadata.instance_dir);
    NX_CHECK(parsed.pid == metadata.pid);
    NX_CHECK(parsed.ppid == metadata.ppid);
    NX_CHECK(parsed.start_time_rfc3339 == metadata.start_time_rfc3339);
    NX_CHECK(parsed.start_time_mono_ns == metadata.start_time_mono_ns);
    NX_CHECK(parsed.proc_start_ticks == metadata.proc_start_ticks);
    NX_CHECK(parsed.version == metadata.version);

    NX_CHECK(std::format("{}", metadata) == metadata.to_string());

    // Hostile JSON: arrays, wrong types, and extra fields change nothing.
    // @scenario exec/instance-lifecycle#Hostile JSON leaves metadata unchanged
    exec::from_json(nlohmann::json::array(), parsed);
    NX_CHECK(parsed.run_id == metadata.run_id);
    exec::from_json(nlohmann::json{{"pid", "bad"}, {"ppid", nullptr}, {"extra", true}}, parsed);
    NX_CHECK(parsed.pid == metadata.pid);
    NX_CHECK(parsed.ppid == metadata.ppid);
    exec::from_json(nlohmann::json{{"pid", std::int64_t{1} << 40}}, parsed);
    NX_CHECK(parsed.pid == metadata.pid);
}

// --- ExitMetadata ---
void test_exit_metadata() {
    const exec::ExitMetadata normal =
        exec::ExitMetadata::from_child_status(100, 0, 42, exec::TerminatedBy::Self);
    NX_CHECK(normal.exit_code.has_value());
    NX_CHECK(*normal.exit_code == 0);
    NX_CHECK(!normal.signal.has_value());
    NX_CHECK(normal.uptime_s == 42ULL);
    NX_CHECK(normal.terminated_by == exec::TerminatedBy::Self);

    nlohmann::json json;
    exec::to_json(json, normal);
    NX_CHECK(json["exit_code"] == 0);
    NX_CHECK(json["signal"].is_null());

    exec::ExitMetadata parsed{};
    exec::from_json(json, parsed);
    NX_CHECK(parsed.exit_code.has_value());
    NX_CHECK(*parsed.exit_code == 0);
    NX_CHECK(!parsed.signal.has_value());
    NX_CHECK(parsed.uptime_s == 42ULL);
    NX_CHECK(parsed.terminated_by == exec::TerminatedBy::Self);

    const exec::ExitMetadata killed = exec::ExitMetadata::from_child_status(
        100, SIGKILL, 3, exec::TerminatedBy::ExecutionManager);
    NX_CHECK(!killed.exit_code.has_value());
    NX_CHECK(killed.signal.has_value());
    NX_CHECK(*killed.signal == SIGKILL);
    NX_CHECK(killed.terminated_by == exec::TerminatedBy::ExecutionManager);

    nlohmann::json killed_json;
    exec::to_json(killed_json, killed);
    NX_CHECK(killed_json["exit_code"].is_null());
    NX_CHECK(killed_json["signal"] == SIGKILL);
    NX_CHECK(killed_json["terminated_by"] == "execution_manager");

    NX_CHECK(std::format("{}", killed) == killed.to_string());

    // Hostile input leaves the target untouched.
    const exec::ExitMetadata before = parsed;
    exec::from_json(nlohmann::json::array(), parsed);
    NX_CHECK(parsed.uptime_s == before.uptime_s);
    exec::from_json(nlohmann::json{{"exit_code", "bad"}, {"signal", false}, {"uptime_s", "bad"}},
                    parsed);
    NX_CHECK(parsed.exit_code == before.exit_code);
    NX_CHECK(parsed.signal == before.signal);
    NX_CHECK(parsed.uptime_s == before.uptime_s);
    exec::from_json(
        nlohmann::json{{"exit_code", std::int64_t{1} << 40}, {"signal", std::int64_t{1} << 40}},
        parsed);
    NX_CHECK(parsed.exit_code == before.exit_code);
    NX_CHECK(parsed.signal == before.signal);
    exec::from_json(nlohmann::json{{"signal", 15}}, parsed);
    NX_CHECK(parsed.signal.has_value());
    NX_CHECK(*parsed.signal == 15);
}

// --- Directory creation ---
void test_instance_dir_creation() {
    const std::string root = unique_dir("dir");
    const std::string nested = root + "/a/b/c";
    NX_CHECK(exec::create_instance_dir(nested).has_value());

    struct stat status{};
    NX_CHECK(::stat((nested + "/settings").c_str(), &status) == 0);
    NX_CHECK(S_ISDIR(status.st_mode));

    // Second creation is idempotent.
    NX_CHECK(exec::create_instance_dir(nested).has_value());

    // Relative paths and over-long paths are rejected before any syscall.
    NX_CHECK(
        failed_with(exec::create_instance_dir("relative/path"), core::ErrorCode::InvalidArgument));
    const std::string too_long = "/tmp/" + std::string(600, 'x');
    NX_CHECK(failed_with(exec::create_instance_dir(too_long), core::ErrorCode::InvalidArgument));

    // A permission failure surfaces as SystemError.
    const std::string denied =
        "/proc/nexigen_exec_denied_" + std::to_string(static_cast<long long>(::getpid()));
    NX_CHECK(failed_with(exec::create_instance_dir(denied), core::ErrorCode::SystemError));

    // An existing non-directory component is rejected by the mkdir walk.
    const std::string component = root + "/component-file";
    {
        std::ofstream output(component, std::ios::binary | std::ios::trunc);
        output << "x";
    }
    NX_CHECK(
        failed_with(exec::create_instance_dir(component + "/child"), core::ErrorCode::SystemError));

    remove_tree(root);
}

// --- Settings generation ---
void test_generate_settings() {
    const std::string directory = unique_dir("settings");
    NX_CHECK(exec::create_instance_dir(directory).has_value());

    app::TelemetryPaths resolved{
        directory + "/custom-metrics.jsonl",
        "/etc/traces.jsonl",
    };
    NX_CHECK(exec::generate_settings(directory, resolved).has_value());

    for (const auto* name : {"logging.json", "metrics.json", "tracing.json"}) {
        const std::string path = directory + "/settings/" + std::string(name);
        struct stat status{};
        NX_CHECK(::stat(path.c_str(), &status) == 0);
        NX_CHECK(status.st_size > 0);
        const auto document = exec::read_json_file(path);
        NX_CHECK(document.has_value());
        if (document) {
            NX_CHECK(document->is_object());
        }
    }

    const auto logging = exec::read_json_file(directory + "/settings/logging.json");
    NX_CHECK(logging.has_value());
    if (logging) {
        // @scenario exec/instance-lifecycle#Logging settings use the correct root
        NX_CHECK((*logging)["sinks"]["iceoryx2"].contains("service_name"));
        NX_CHECK((*logging)["sinks"]["file"]["log_root_directory"] == directory);
        NX_CHECK((*logging)["sinks"]["file"]["max_file_size_bytes"] == 104857600ULL);
        NX_CHECK(!logging->contains("log_root_directory"));
        NX_CHECK(!logging->contains("sink"));
    }

    // Inside the instance directory: resolved path is kept verbatim.
    const auto metrics = exec::read_json_file(directory + "/settings/metrics.json");
    NX_CHECK(metrics.has_value());
    if (metrics) {
        NX_CHECK((*metrics)["sinks"]["iceoryx2"].contains("service_name"));
        NX_CHECK((*metrics)["sinks"]["file"]["path"] == directory + "/custom-metrics.jsonl");
        NX_CHECK(!metrics->contains("sink"));
    }

    // Outside the instance directory: deterministic fallback is used.
    const auto tracing = exec::read_json_file(directory + "/settings/tracing.json");
    NX_CHECK(tracing.has_value());
    if (tracing) {
        NX_CHECK((*tracing)["sinks"]["iceoryx2"].contains("service_name"));
        NX_CHECK((*tracing)["sinks"]["file"]["path"] == directory + "/traces.jsonl");
        NX_CHECK(!tracing->contains("sink"));
    }

    // @scenario exec/instance-lifecycle#Every sink.path points under the instance directory
    if (logging) {
        NX_CHECK((*logging)["sinks"]["file"]["log_root_directory"] == directory);
    }
    for (const auto& document : {*metrics, *tracing}) {
        const std::string sink = document["sinks"]["file"]["path"].get<std::string>();
        NX_CHECK(sink.rfind(directory + "/", 0) == 0);
    }

    // The time-base history is suite-level (nexigen-chronod), not per instance.
    NX_CHECK(!exec::read_json_file(directory + "/settings/chrono.json").has_value());

    remove_tree(directory);
}

// --- JSON file I/O ---
void test_json_file_io() {
    const std::string directory = unique_dir("json");
    NX_CHECK(exec::create_instance_dir(directory).has_value());
    const std::string path = directory + "/sample.json";

    nlohmann::json document{{"a", 1}, {"b", "hello"}};
    NX_CHECK(exec::write_json_file(path, document).has_value());

    const auto parsed = exec::read_json_file(path);
    NX_CHECK(parsed.has_value());
    if (parsed) {
        NX_CHECK((*parsed)["a"] == 1);
        NX_CHECK((*parsed)["b"] == "hello");
    }

    const std::string invalid_path = directory + "/invalid.json";
    {
        std::ofstream output(invalid_path, std::ios::binary | std::ios::trunc);
        output << "{not json";
    }
    NX_CHECK(failed_with(exec::read_json_file(invalid_path), core::ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(exec::read_json_file(directory + "/missing.json"),
                         core::ErrorCode::SystemError));
    NX_CHECK(failed_with(exec::read_json_file(directory), core::ErrorCode::SystemError));

    // Write failures are reported and keep the error contract.
    NX_CHECK(failed_with(exec::write_json_file(directory + "/missing/state.json", document),
                         core::ErrorCode::SystemError));

    const std::string missing = unique_dir("json_missing");
    NX_CHECK(failed_with(exec::write_resource_json(missing, {}), core::ErrorCode::SystemError));
    NX_CHECK(failed_with(exec::write_exit_json(missing, {}), core::ErrorCode::SystemError));

    NX_CHECK(failed_with(exec::create_instance_dir(""), core::ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(exec::create_instance_dir("relative"), core::ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(exec::create_artifact_dir(""), core::ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(exec::create_artifact_dir("/proc/nexigen_artifact_denied"),
                         core::ErrorCode::SystemError));
    NX_CHECK(failed_with(exec::create_instance_dir("/proc/self"), core::ErrorCode::SystemError));
    NX_CHECK(
        failed_with(exec::generate_settings("relative", {}), core::ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(exec::generate_settings("/proc/nexigen_settings_denied", {}),
                         core::ErrorCode::SystemError));

    for (const char* blocked : {"metrics.json", "tracing.json"}) {
        const std::string settings_root = unique_dir(std::string("settings_") + blocked);
        std::error_code mkdir_error;
        std::filesystem::create_directories(settings_root + "/settings/" + blocked, mkdir_error);
        NX_CHECK(
            failed_with(exec::generate_settings(settings_root, {}), core::ErrorCode::SystemError));
        remove_tree(settings_root);
    }

    const app::RunIdentity identity{"run-1", directory, "instance-1", directory};
    const exec::ResourceMetadata resource =
        exec::ResourceMetadata::from_identity(identity, "app", 4242, 4343);
    NX_CHECK(exec::write_resource_json(directory, resource).has_value());
    const auto resource_document = exec::read_json_file(directory + "/resource.json");
    NX_CHECK(resource_document.has_value());
    if (resource_document) {
        exec::ResourceMetadata parsed_resource{};
        exec::from_json(*resource_document, parsed_resource);
        NX_CHECK(parsed_resource.pid == 4242);
        NX_CHECK(parsed_resource.ppid == 4343);
        NX_CHECK(parsed_resource.instance_dir == directory);
    }

    exec::ExitMetadata exit_metadata;
    exit_metadata.exit_code = 0;
    exit_metadata.uptime_s = 9;
    exit_metadata.terminated_by = exec::TerminatedBy::Self;
    NX_CHECK(exec::write_exit_json(directory, exit_metadata).has_value());
    const auto exit_document = exec::read_json_file(directory + "/exit.json");
    NX_CHECK(exit_document.has_value());
    if (exit_document) {
        exec::ExitMetadata parsed_exit{};
        exec::from_json(*exit_document, parsed_exit);
        NX_CHECK(parsed_exit.exit_code.has_value());
        NX_CHECK(*parsed_exit.exit_code == 0);
        NX_CHECK(parsed_exit.uptime_s == 9ULL);
        NX_CHECK(parsed_exit.terminated_by == exec::TerminatedBy::Self);
    }

    remove_tree(directory);
}

// --- Start / status / stop ---
void test_start_status_stop() {
    const std::string root = unique_dir("lifecycle");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c",
                                           "echo hello-out; echo hello-err >&2; exec sleep 60"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 0);
    // @scenario exec/process-supervision#Successful exec observes EOF, not a pre-exec magic write
    NX_CHECK(started.has_value());
    if (!started) {
        remove_tree(root);
        reap_supervisors();
        return;
    }

    std::string state;
    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    // @scenario exec/process-supervision#Status after start is running
    NX_CHECK(state == "running");

    // A second start on a live instance is rejected without touching it.
    NX_CHECK(failed_with(execution_manager.start(identity, k_test_app, command, 0),
                         core::ErrorCode::Conflict));

    const exec::ResourceMetadata metadata = read_resource(identity.instance_dir);
    // @scenario exec/instance-lifecycle#resource.json is present after start
    struct stat resource_status{};
    NX_CHECK(::stat((identity.instance_dir + "/resource.json").c_str(), &resource_status) == 0);
    NX_CHECK(metadata.pid > 0);
    NX_CHECK(metadata.ppid > 0);
    // Identity anchor present on real starts (spec execution_manager/instance-lifecycle
    // "resource.json captures start-time metadata"; analysis #5).
    NX_CHECK(metadata.proc_start_ticks > 0);
    NX_CHECK(metadata.app_name == "test_app");
    NX_CHECK(metadata.instance_dir == identity.instance_dir);
    // @scenario exec/process-supervision#Child starts in a separate session
    NX_CHECK(::getsid(static_cast<pid_t>(metadata.pid)) != ::getsid(::getpid()));

    // @scenario exec/instance-lifecycle#Directory layout is created on start
    for (const auto* name : {"logging.json", "metrics.json", "tracing.json"}) {
        struct stat status_info{};
        NX_CHECK(::stat((identity.instance_dir + "/settings/" + name).c_str(), &status_info) == 0);
    }
    for (const auto* name : {"app.jsonl", "metrics.jsonl", "traces.jsonl"}) {
        struct stat status_info{};
        NX_CHECK(::stat((identity.instance_dir + "/" + name).c_str(), &status_info) == 0);
    }

    // @scenario exec/process-supervision#Child stdout goes to the instance log
    NX_CHECK(wait_until(
        [&] { return contains(read_text(identity.instance_dir + "/stdout.log"), "hello-out"); },
        3000));
    // @scenario exec/process-supervision#Child stderr goes to the instance log
    NX_CHECK(wait_until(
        [&] { return contains(read_text(identity.instance_dir + "/stderr.log"), "hello-err"); },
        3000));

    const core::Status stopped = execution_manager.stop(identity.instance_dir, 2);
    NX_CHECK(stopped.has_value());

    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    // @scenario exec/process-supervision#Status after stop is stopped
    NX_CHECK(state == "stopped");

    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    struct stat exit_file_status{};
    NX_CHECK(::stat((identity.instance_dir + "/exit.json").c_str(), &exit_file_status) == 0);
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::ExecutionManager);
    NX_CHECK(exit_metadata.signal.has_value());
    NX_CHECK(*exit_metadata.signal == SIGTERM);
    NX_CHECK(!exit_metadata.exit_code.has_value());

    // Idempotent double stop: no second signal, still successful.
    // @scenario exec/process-supervision#Already-stopped instance is idempotent
    NX_CHECK(execution_manager.stop(identity.instance_dir, 0).has_value());
    NX_CHECK(::kill(static_cast<pid_t>(metadata.pid), 0) != 0);

    // Atomic writes must not leave scratch files behind.
    // @scenario exec/instance-lifecycle#Creating the layout before launch leaves no residual
    NX_CHECK(!has_temporary_files(identity.instance_dir));
    for (const auto& entry : std::filesystem::directory_iterator(identity.instance_dir)) {
        const std::string name = entry.path().filename().string();
        static const std::set<std::string> expected{
            "resource.json", "exit.json",    "settings",   "app.jsonl",
            "metrics.jsonl", "traces.jsonl", "stdout.log", "stderr.log"};
        NX_CHECK(expected.contains(name));
    }

    reap_supervisors();
    remove_tree(root);
}

// --- Failed exec fails the start visibly (change fix-p0-critical-defects):
// a nonexistent or unexecutable argv[0] reports SystemError immediately, and
// the execution_manager publishes neither resource.json nor exit.json (the redirect of
// stdout/stderr into files must not make the failure invisible).
void test_failed_exec_visible() {
    const std::string root = unique_dir("execfail");
    exec::ExecutionManager execution_manager;

    // (a) nonexistent file: every setup step succeeds, `execvp` fails (ENOENT).
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/nonexistent/nexigen/test-binary", "--flag"};
    NX_CHECK(failed_with(execution_manager.start(identity, "execfail", command, 0),
                         core::ErrorCode::SystemError));
    struct stat resource_status{};
    NX_CHECK(::stat((identity.instance_dir + "/resource.json").c_str(), &resource_status) != 0);
    struct stat exit_status{};
    NX_CHECK(::stat((identity.instance_dir + "/exit.json").c_str(), &exit_status) != 0);

    // No zombie supervisor remains behind the failed start (spec
    // process-supervision "A failed start reaps the supervisor child";
    // analysis #14): the launcher drained it, so a fresh non-blocking probe
    // finds no pending child — 0 = none, positive = un-reaped zombie.
    {
        int orphan_status = 0;
        errno = 0;
        const pid_t orphan = ::waitpid(-1, &orphan_status, WNOHANG);
        // @scenario exec/process-supervision#Failed handshake leaves no zombie
        NX_CHECK(orphan <= 0);
    }

    // (b) existing but not executable file: `execvp` fails (EACCES).
    const std::string blocked = root + "/blocked.sh";
    {
        std::ofstream file(blocked, std::ios::binary);
        NX_CHECK(file.is_open());
        file << "#!/bin/sh\necho never\n";
    }
    NX_CHECK(::chmod(blocked.c_str(), 0444) == 0);
    app::RunIdentity identity2 = identity_for(root);
    identity2.instance_dir = root + "/test_app/instance-2";
    const std::vector<std::string> blocked_command{blocked};
    NX_CHECK(failed_with(execution_manager.start(identity2, "execacc", blocked_command, 0),
                         core::ErrorCode::SystemError));
    struct stat blocked_resource{};
    NX_CHECK(::stat((identity2.instance_dir + "/resource.json").c_str(), &blocked_resource) != 0);
    struct stat blocked_exit{};
    NX_CHECK(::stat((identity2.instance_dir + "/exit.json").c_str(), &blocked_exit) != 0);
    {
        int orphan_status = 0;
        errno = 0;
        const pid_t orphan = ::waitpid(-1, &orphan_status, WNOHANG);
        NX_CHECK(orphan <= 0);
    }

    reap_supervisors();
    remove_tree(root);
}

// --- PID-recycling identity gate (change fix-p1-races-process-correctness):
// a resource.json whose proc_start_ticks differs from the live process's
// /proc starttime is, by the identity contract, a different occupant of that
// PID slot — stop must signal nobody and finalize the instance as unknown,
// and status must not report running (spec execution_manager/process-supervision
// "Identity is verified before signals are sent").
void test_recycled_pid_identity() {
    const std::string root = unique_dir("recycle");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "echo started; exec sleep 120"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 0);
    NX_CHECK(started.has_value());
    if (!started) {
        reap_supervisors();
        remove_tree(root);
        return;
    }

    const exec::ResourceMetadata genuine = read_resource(identity.instance_dir);
    // Real starts record a positive /proc anchor (analysis #5).
    NX_CHECK(genuine.proc_start_ticks > 0);

    // Doctor the anchor: positive and differing = foreign occupant.
    exec::ResourceMetadata recycled{genuine};
    recycled.proc_start_ticks = genuine.proc_start_ticks + 999999;
    {
        nlohmann::json doctored;
        exec::to_json(doctored, recycled);
        NX_CHECK(
            exec::write_json_file(identity.instance_dir + "/resource.json", doctored).has_value());
    }
    NX_CHECK(wait_until(
        [&] { return contains(read_text(identity.instance_dir + "/stdout.log"), "started"); },
        3000));

    // Status: running only for the verified process.
    std::string state;
    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    NX_CHECK(state != "running");

    // Stop: mismatch finalizes the instance (unknown), never signals.
    // @scenario exec/process-supervision#Recycled PID is not signaled
    NX_CHECK(execution_manager.stop(identity.instance_dir, 2).has_value());
    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    // @scenario exec/process-supervision#Recycled PID is not signalled
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::Unknown);
    NX_CHECK(!exit_metadata.exit_code.has_value());
    NX_CHECK(!exit_metadata.signal.has_value());

    // The unverified live process was NOT signaled — the real child still
    // runs. Rewind the fallback record (it belongs to the synthetic
    // mismatch-stop, not to the live instance), restore the genuine anchor
    // and observe the normal stop contract ("Verified identity is still
    // signalled").
    ::unlink((identity.instance_dir + "/exit.json").c_str());
    {
        nlohmann::json genuine_json;
        exec::to_json(genuine_json, genuine);
        NX_CHECK(exec::write_json_file(identity.instance_dir + "/resource.json", genuine_json)
                     .has_value());
    }
    // @scenario exec/process-supervision#Verified identity is still signalled
    NX_CHECK(execution_manager.stop(identity.instance_dir, 2).has_value());
    const exec::ExitMetadata real_stop = read_exit(identity.instance_dir);
    NX_CHECK(real_stop.terminated_by == exec::TerminatedBy::ExecutionManager);
    NX_CHECK(real_stop.signal.has_value() || real_stop.exit_code.has_value());

    reap_supervisors();
    remove_tree(root);
}

// --- Self exit ---
void test_self_exit_status() {
    const std::string root = unique_dir("selfexit");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "sleep 1; exit 7"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 0);
    NX_CHECK(started.has_value());
    if (!started) {
        remove_tree(root);
        reap_supervisors();
        return;
    }

    NX_CHECK(wait_until(
        [&] {
            struct stat status{};
            return ::stat((identity.instance_dir + "/exit.json").c_str(), &status) == 0;
        },
        5000));

    std::string state;
    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    // @scenario exec/process-supervision#Status after child self-exits is exited
    NX_CHECK(state == "exited");

    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    // @scenario exec/process-supervision#Normal reaping is unchanged
    NX_CHECK(exit_metadata.exit_code.has_value());
    NX_CHECK(*exit_metadata.exit_code == 7);
    NX_CHECK(!exit_metadata.signal.has_value());
    NX_CHECK(exit_metadata.uptime_s >= 1);
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::Self);

    reap_supervisors();
    remove_tree(root);
}

// --- Normal self exit with code 0 ---
void test_normal_exit_zero() {
    const std::string root = unique_dir("normalexit");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "sleep 1; exit 0"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 0);
    NX_CHECK(started.has_value());
    if (!started) {
        remove_tree(root);
        reap_supervisors();
        return;
    }

    NX_CHECK(wait_until(
        [&] {
            struct stat status{};
            return ::stat((identity.instance_dir + "/exit.json").c_str(), &status) == 0;
        },
        5000));

    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    // @scenario exec/instance-lifecycle#exit.json records a normal exit
    NX_CHECK(exit_metadata.exit_code.has_value());
    NX_CHECK(*exit_metadata.exit_code == 0);
    NX_CHECK(!exit_metadata.signal.has_value());
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::Self);
    NX_CHECK(exit_metadata.uptime_s >= 1);

    reap_supervisors();
    remove_tree(root);
}

// --- Identity supplied through the environment contract ---
void test_env_identity_layout() {
    const std::string root = unique_dir("env");
    NX_CHECK(::setenv("NEXIGEN_RUN_ID", "run-env", 1) == 0);
    NX_CHECK(::setenv("NEXIGEN_EXEC_DIR", root.c_str(), 1) == 0);
    NX_CHECK(::setenv("NEXIGEN_INSTANCE_ID", "env_instance", 1) == 0);
    NX_CHECK(::unsetenv("NEXIGEN_INSTANCE_DIR") == 0);

    const app::RunIdentity identity = app::load_run_identity();
    NX_CHECK(identity.run_id == "run-env");
    NX_CHECK(identity.run_dir == root);
    NX_CHECK(identity.instance_id == "env_instance");
    NX_CHECK(identity.instance_dir.empty());

    const std::vector<std::string> command{"/bin/true"};
    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, "env_app", command, 0);
    NX_CHECK(started.has_value());

    const std::string instance_dir = root + "/env_app/env_instance";
    // @scenario exec/instance-lifecycle#Non-null identity fields produce the same layout
    if (started) {
        for (const auto* name : {"logging.json", "metrics.json", "tracing.json"}) {
            struct stat status_info{};
            NX_CHECK(::stat((instance_dir + "/settings/" + name).c_str(), &status_info) == 0);
        }
        struct stat resource_status{};
        NX_CHECK(::stat((instance_dir + "/resource.json").c_str(), &resource_status) == 0);
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((instance_dir + "/exit.json").c_str(), &status) == 0;
            },
            5000));
        NX_CHECK(read_resource(instance_dir).pid > 0);
    }

    static_cast<void>(::unsetenv("NEXIGEN_RUN_ID"));
    static_cast<void>(::unsetenv("NEXIGEN_EXEC_DIR"));
    static_cast<void>(::unsetenv("NEXIGEN_INSTANCE_ID"));

    reap_supervisors();
    remove_tree(root);
}

// --- Restarting an instance truncates the captured logs ---
void test_log_truncation_on_restart() {
    const std::string root = unique_dir("restart");
    const app::RunIdentity identity = identity_for(root);
    exec::ExecutionManager execution_manager;

    const std::vector<std::string> first{"/bin/sh", "-c",
                                         "echo first-run; echo first-err >&2; exec sleep 60"};
    NX_CHECK(execution_manager.start(identity, k_test_app, first, 0).has_value());
    NX_CHECK(wait_until(
        [&] {
            return contains(read_text(identity.instance_dir + "/stdout.log"), "first-run") &&
                   contains(read_text(identity.instance_dir + "/stderr.log"), "first-err");
        },
        3000));
    NX_CHECK(execution_manager.stop(identity.instance_dir, 2).has_value());

    const std::vector<std::string> second{"/bin/sh", "-c",
                                          "echo second-run; echo second-err >&2; exec sleep 60"};
    NX_CHECK(execution_manager.start(identity, k_test_app, second, 0).has_value());
    NX_CHECK(wait_until(
        [&] {
            return contains(read_text(identity.instance_dir + "/stdout.log"), "second-run") &&
                   contains(read_text(identity.instance_dir + "/stderr.log"), "second-err");
        },
        3000));

    const std::string stdout_text = read_text(identity.instance_dir + "/stdout.log");
    const std::string stderr_text = read_text(identity.instance_dir + "/stderr.log");
    // @scenario exec/process-supervision#Log files are truncated on each start
    NX_CHECK(contains(stdout_text, "second-run"));
    NX_CHECK(!contains(stdout_text, "first-run"));
    NX_CHECK(contains(stderr_text, "second-err"));
    NX_CHECK(!contains(stderr_text, "first-err"));

    NX_CHECK(execution_manager.stop(identity.instance_dir, 2).has_value());

    reap_supervisors();
    remove_tree(root);
}

// --- Graceful SIGTERM keeps the child's exit code ---
void test_graceful_sigterm() {
    const std::string root = unique_dir("graceful");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{
        "/bin/sh", "-c", "trap 'exit 0' TERM; echo trap-ready; while :; do sleep 1; done"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 0);
    NX_CHECK(started.has_value());
    if (!started) {
        remove_tree(root);
        reap_supervisors();
        return;
    }

    // Wait for the trap to be installed before signalling.
    NX_CHECK(wait_until(
        [&] { return contains(read_text(identity.instance_dir + "/stdout.log"), "trap-ready"); },
        3000));

    // @scenario exec/process-supervision#SIGTERM stops the process gracefully
    NX_CHECK(execution_manager.stop(identity.instance_dir, 5).has_value());

    std::string state;
    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    NX_CHECK(state == "stopped");

    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    NX_CHECK(exit_metadata.exit_code.has_value());
    NX_CHECK(*exit_metadata.exit_code == 0);
    NX_CHECK(!exit_metadata.signal.has_value());
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::ExecutionManager);

    reap_supervisors();
    remove_tree(root);
}

// --- A killed execution_manager session leaves the supervised child running ---
void test_execution_manager_session_isolation() {
    const std::string root = unique_dir("session");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "exec sleep 60"};

    exec::ExecutionManager execution_manager;
    int report_pipe[2]{-1, -1};
    NX_CHECK(::pipe(report_pipe) == 0);

    const pid_t launcher = ::fork();
    NX_CHECK(launcher >= 0);
    if (launcher == 0) {
        // Run `start` from a disposable session, then wait to be killed.
        static_cast<void>(::close(report_pipe[0]));
        static_cast<void>(::setsid());
        exec::ExecutionManager launcher_runner;
        const bool ok = launcher_runner.start(identity, k_test_app, command, 0).has_value();
        const char report = ok ? 1 : 0;
        const ssize_t written = ::write(report_pipe[1], &report, sizeof(report));
        static_cast<void>(written);
        static_cast<void>(::close(report_pipe[1]));
        if (!ok) {
            _exit(1);
        }
        for (;;) {
            ::pause();
        }
    }

    static_cast<void>(::close(report_pipe[1]));
    char report = 0;
    const ssize_t received = ::read(report_pipe[0], &report, sizeof(report));
    static_cast<void>(received);
    static_cast<void>(::close(report_pipe[0]));

    NX_CHECK(report == 1);
    if (report == 1) {
        // Kill the whole session that performed the start.
        NX_CHECK(::kill(-launcher, SIGKILL) == 0);
        int launcher_status = 0;
        while (::waitpid(launcher, &launcher_status, 0) < 0 && errno == EINTR) {}

        std::string state;
        NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
        // clang-format off
        // @scenario exec/process-supervision#Killing the execution_manager session does not reach the child
        // clang-format on
        NX_CHECK(state == "running");

        const exec::ResourceMetadata metadata = read_resource(identity.instance_dir);
        NX_CHECK(metadata.pid > 0);
        NX_CHECK(::kill(static_cast<pid_t>(metadata.pid), 0) == 0);

        NX_CHECK(execution_manager.stop(identity.instance_dir, 0).has_value());
    } else {
        int launcher_status = 0;
        while (::waitpid(launcher, &launcher_status, 0) < 0 && errno == EINTR) {}
    }

    reap_supervisors();
    remove_tree(root);
}

// --- Idle timeout ---
void test_idle_timeout() {
    const std::string root = unique_dir("timeout");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "exec sleep 60"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 2);
    NX_CHECK(started.has_value());
    if (!started) {
        remove_tree(root);
        reap_supervisors();
        return;
    }

    // @scenario exec/process-supervision#Timeout stops the child
    NX_CHECK(wait_until(
        [&] {
            struct stat status{};
            return ::stat((identity.instance_dir + "/exit.json").c_str(), &status) == 0;
        },
        10000));

    std::string state;
    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    NX_CHECK(state == "stopped");

    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::ExecutionManager);
    NX_CHECK(exit_metadata.signal.has_value());
    NX_CHECK(*exit_metadata.signal == SIGTERM);

    reap_supervisors();
    remove_tree(root);
}

// --- SIGKILL after an unresponsive grace period ---
void test_sigkill_after_grace() {
    const std::string root = unique_dir("sigkill");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "trap '' TERM; exec sleep 60"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 0);
    NX_CHECK(started.has_value());
    if (!started) {
        remove_tree(root);
        reap_supervisors();
        return;
    }

    const exec::ResourceMetadata metadata = read_resource(identity.instance_dir);
    NX_CHECK(metadata.pid > 0);

    // Wait for the shell to install the ignored-SIGTERM disposition.
    NX_CHECK(wait_until([&] { return sigterm_ignored(static_cast<std::uint32_t>(metadata.pid)); },
                        5000));

    // @scenario exec/process-supervision#SIGKILL terminates an unresponsive child
    const core::Status stopped = execution_manager.stop(identity.instance_dir, 0);
    NX_CHECK(stopped.has_value());

    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    // @scenario exec/instance-lifecycle#exit.json records a signal kill
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::ExecutionManager);
    NX_CHECK(exit_metadata.signal.has_value());
    NX_CHECK(*exit_metadata.signal == SIGKILL);
    NX_CHECK(!exit_metadata.exit_code.has_value());

    std::string state;
    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    NX_CHECK(state == "stopped");

    reap_supervisors();
    remove_tree(root);
}

// --- Idle timeout escalates to SIGKILL for a TERM-ignoring child ---
void test_idle_timeout_sigkill() {
    const std::string root = unique_dir("timeout-kill");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "trap '' TERM; exec sleep 60"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 1);
    NX_CHECK(started.has_value());
    if (!started) {
        remove_tree(root);
        reap_supervisors();
        return;
    }

    NX_CHECK(wait_until(
        [&] {
            struct stat status{};
            return ::stat((identity.instance_dir + "/exit.json").c_str(), &status) == 0;
        },
        15000));

    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    // @scenario exec/process-supervision#Deadline expires and forces termination
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::ExecutionManager);
    NX_CHECK(exit_metadata.signal.has_value());
    NX_CHECK(*exit_metadata.signal == SIGKILL);
    NX_CHECK(!exit_metadata.exit_code.has_value());

    reap_supervisors();
    remove_tree(root);
}

// --- Error and unknown paths ---
// --- Start options validation and the suite-style settings path ---
void test_start_options() {
    const std::string root = unique_dir("options");
    const std::string artifacts = unique_dir("options_artifacts");
    const std::string settings = unique_dir("options_settings");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    std::filesystem::create_directories(settings, error);
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/true"};
    exec::ExecutionManager execution_manager;

    auto invalid = [&](const exec::StartOptions& options) {
        return failed_with(execution_manager.start(identity, k_test_app, command, 0, options),
                           core::ErrorCode::InvalidArgument);
    };

    exec::StartOptions bad;
    bad.artifact_dir = "relative/artifacts";
    NX_CHECK(invalid(bad));
    bad = {};
    bad.artifact_dir = "/" + std::string(600, 'a');
    NX_CHECK(invalid(bad));
    bad = {};
    bad.settings_dir = "relative";
    NX_CHECK(invalid(bad));
    bad = {};
    bad.settings_dir = "relative";
    NX_CHECK(invalid(bad));
    bad = {};
    bad.env = {{"", "value"}};
    NX_CHECK(invalid(bad));
    bad = {};
    bad.env = {{"A=B", "value"}};
    NX_CHECK(invalid(bad));
    bad = {};
    bad.env = {{std::string("A\0B", 3), "value"}};
    NX_CHECK(invalid(bad));
    bad = {};
    bad.env = {{"KEY", std::string("value\0split", 12)}};
    // NUL inside an env VALUE is rejected like keys/suite manifests
    // (spec process-supervision "Supervisor environment rejects NUL in
    // values"; analysis #14 CLI-path parity).
    // @scenario exec/process-supervision#NUL byte in an environment value is rejected before fork
    NX_CHECK(invalid(bad));
    bad = {};
    static_cast<void>(bad.cpus.add(1023));
    // @scenario exec/process-supervision#Invalid CPU index is rejected before fork
    NX_CHECK(invalid(bad));
    if (const auto cpu = first_allowed_cpu(); cpu.has_value()) {
        bad = {};
        static_cast<void>(bad.cpus.add(1023));
        NX_CHECK(invalid(bad));
    }

    // Privilege-drop validation: uid/gid zero and gid without uid are refused.
    bad = {};
    bad.uid = 0U;
    NX_CHECK(invalid(bad));
    bad = {};
    bad.gid = 0U;
    NX_CHECK(invalid(bad));
    bad = {};
    bad.gid = 12345U;
    NX_CHECK(invalid(bad));

    // An executable digest mismatch is a security failure, not InvalidArgument.
    bad = {};
    bad.expected_executable_digest = std::string(64, '0');
    // @scenario exec/process-supervision#Trust gate runs before the fork
    NX_CHECK(failed_with(execution_manager.start(identity, k_test_app, command, 0, bad),
                         core::ErrorCode::SecurityError));
    NX_CHECK(!std::filesystem::exists(identity.instance_dir));
    {
        int orphan_status = 0;
        errno = 0;
        NX_CHECK(::waitpid(-1, &orphan_status, WNOHANG) <= 0);
    }
    // A missing cgroup and an impossible working directory fail the start.
    bad = {};
    bad.cgroup_path = "/nonexistent/nexigen-cgroup";
    bad.cgroup_required = true;
    // @scenario exec/process-supervision#Setup failures still fail the start before exec
    NX_CHECK(failed_with(execution_manager.start(identity, k_test_app, command, 0, bad),
                         core::ErrorCode::SystemError));
    NX_CHECK(!std::filesystem::exists(identity.instance_dir + "/resource.json"));
    bad = {};
    bad.working_dir = "/proc/nexigen-no-working-dir";
    NX_CHECK(failed_with(execution_manager.start(identity, k_test_app, command, 0, bad),
                         core::ErrorCode::SystemError));

    // A read-only artifact directory passes layout creation but fails when the
    // child log files are opened.
    const std::string read_only = unique_dir("options_read_only");
    std::filesystem::create_directories(read_only, error);
    std::filesystem::permissions(
        read_only, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec,
        std::filesystem::perm_options::replace, error);
    bad = {};
    bad.artifact_dir = read_only;
    NX_CHECK(failed_with(execution_manager.start(identity, k_test_app, command, 0, bad),
                         core::ErrorCode::SystemError));
    std::filesystem::permissions(read_only, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace, error);

    // An over-long instance directory is rejected before the layout is built.
    app::RunIdentity long_identity = identity;
    long_identity.instance_dir = "/" + std::string(600, 'b');
    NX_CHECK(failed_with(execution_manager.start(long_identity, k_test_app, command, 0),
                         core::ErrorCode::InvalidArgument));

    exec::StartOptions options;
    options.artifact_dir = artifacts;
    options.settings_dir = settings;
    options.settings_dir = settings;
    options.log_level = core::LogLevel::Warning;
    options.env = {{"NEXIGEN_TEST_OPTION", "yes"}};
    if (const auto cpu = first_allowed_cpu(); cpu.has_value()) {
        options.cpus = nexigen::runtime::CpuSet::from_core_mask(1ULL << *cpu);
    }
    NX_CHECK(!options.to_string().empty());
    const std::vector<std::string> child_command{
        "/bin/sh", "-c", "echo \"option=$NEXIGEN_TEST_OPTION\"; exec sleep 60"};
    NX_CHECK(execution_manager.start(identity, k_test_app, child_command, 0, options).has_value());
    // @scenario exec/process-supervision#Environment entries are visible to the child
    NX_CHECK(wait_until(
        [&] { return contains(read_text(artifacts + "/stdout.log"), "option=yes"); }, 3000));
    NX_CHECK(execution_manager.stop(identity.instance_dir, 2).has_value());
    for (const auto* name : {"logging.json", "metrics.json", "tracing.json"}) {
        struct stat status_info{};
        NX_CHECK(::stat((identity.instance_dir + "/settings/" + name).c_str(), &status_info) == 0);
    }

    reap_supervisors();
    remove_tree(root);
    remove_tree(artifacts);
    remove_tree(settings);
}

void test_start_argv_without_snapshot_fields() {
    const std::string root = unique_dir("argv_default");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    const app::RunIdentity identity = identity_for(root);
    exec::ExecutionManager manager;
    const std::vector<std::string> command{"/bin/sh", "-c", "printf 'ARG=%s\\n' \"$@\"", "sh"};
    NX_CHECK(manager.start(identity, k_test_app, command, 0).has_value());
    NX_CHECK(wait_until(
        [&] {
            struct stat status_info{};
            return ::stat((identity.instance_dir + "/exit.json").c_str(), &status_info) == 0;
        },
        3000));
    const std::string output = read_text(identity.instance_dir + "/stdout.log");
    NX_CHECK(contains(output, "ARG=--app-name"));
    NX_CHECK(contains(output, "ARG=test_app"));
    NX_CHECK(!contains(output, "--settings"));
    reap_supervisors();
    remove_tree(root);
}

// --- P2 platform controls: digest, working folder, memory limit ---
void test_platform_controls_start() {
    NX_CHECK(core::integrity::sha256_hex("") ==
             "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    NX_CHECK(core::integrity::sha256_hex("abc") ==
             "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    NX_CHECK(
        core::integrity::sha256_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");

    const std::string root = unique_dir("p2_controls");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    const app::RunIdentity identity = identity_for(root);
    const std::string working = root + "/work";
    exec::ExecutionManager execution_manager;

    exec::StartOptions options;
    options.working_dir = working;
    options.memory_limit_bytes = 128ULL * 1024ULL * 1024ULL;
    const std::vector<std::string> command{"/bin/sh", "-c",
                                           "pwd > cwd.txt; ulimit -v > limit.txt; exec sleep 60"};
    NX_CHECK(execution_manager.start(identity, k_test_app, command, 0, options).has_value());
    NX_CHECK(wait_until([&] { return std::filesystem::exists(working + "/cwd.txt"); }, 3000));
    // @scenario exec/process-supervision#Working folder is applied before exec
    NX_CHECK(read_text(working + "/cwd.txt") == working + "\n");
    NX_CHECK(!read_text(working + "/limit.txt").empty());
    NX_CHECK(execution_manager.stop(identity.instance_dir, 2).has_value());

    const auto digest = core::integrity::sha256_file("/bin/true");
    NX_CHECK(digest.has_value());
    const std::string trusted_root = unique_dir("p2_trusted_ok");
    std::filesystem::create_directories(trusted_root, error);
    const app::RunIdentity trusted_identity = identity_for(trusted_root);
    exec::StartOptions trusted;
    if (digest) {
        trusted.expected_executable_digest = *digest;
    }
    NX_CHECK(execution_manager.start(trusted_identity, k_test_app, {"/bin/true"}, 0, trusted)
                 .has_value());
    static_cast<void>(execution_manager.stop(trusted_identity.instance_dir, 2));

    const std::string refused_root = unique_dir("p2_trusted_refused");
    std::filesystem::create_directories(refused_root, error);
    const app::RunIdentity refused_identity = identity_for(refused_root);
    exec::StartOptions refused;
    refused.expected_executable_digest = std::string(64, '0');
    // @scenario exec/process-supervision#Failed trust gate creates no layout
    NX_CHECK(failed_with(
        execution_manager.start(refused_identity, k_test_app, {"/bin/true"}, 0, refused),
        core::ErrorCode::SecurityError));
    NX_CHECK(!std::filesystem::exists(refused_identity.instance_dir));
    NX_CHECK(!std::filesystem::exists(refused_identity.instance_dir + "/resource.json"));
    NX_CHECK(!std::filesystem::exists(refused_identity.instance_dir + "/exit.json"));

    reap_supervisors();
    remove_tree(root);
    remove_tree(trusted_root);
    remove_tree(refused_root);
}

// --- Stop and status edge conditions ---
void test_lifecycle_edges() {
    exec::ExecutionManager execution_manager;
    std::string state;

    NX_CHECK(failed_with(execution_manager.stop("", 0), core::ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(execution_manager.status("", state), core::ErrorCode::InvalidArgument));

    const std::string root = unique_dir("edges");
    NX_CHECK(exec::create_instance_dir(root).has_value());

    // resource.json with a non-positive PID is rejected by stop and reported
    // as unknown by status.
    exec::ResourceMetadata invalid_resource{};
    invalid_resource.pid = 0;
    NX_CHECK(exec::write_resource_json(root, invalid_resource).has_value());
    NX_CHECK(failed_with(execution_manager.stop(root, 0), core::ErrorCode::InvalidArgument));
    NX_CHECK(execution_manager.status(root, state).has_value());
    NX_CHECK(state == "unknown");

    // A dead PID without exit.json becomes exited, and stop writes the
    // fallback completion record.
    exec::ResourceMetadata dead_resource{};
    dead_resource.pid = 999999;
    dead_resource.start_time_mono_ns = 1;
    NX_CHECK(exec::write_resource_json(root, dead_resource).has_value());
    NX_CHECK(execution_manager.status(root, state).has_value());
    NX_CHECK(state == "exited");
    NX_CHECK(execution_manager.stop(root, 0).has_value());
    const exec::ExitMetadata fallback = read_exit(root);
    NX_CHECK(fallback.terminated_by == exec::TerminatedBy::Unknown);

    // An exit record with a missing resource directory is a successful no-op.
    const std::string completed = unique_dir("edges_completed");
    NX_CHECK(exec::create_instance_dir(completed).has_value());
    exec::ExitMetadata exit_metadata{};
    exit_metadata.exit_code = 0;
    exit_metadata.terminated_by = exec::TerminatedBy::Self;
    NX_CHECK(exec::write_exit_json(completed, exit_metadata).has_value());
    NX_CHECK(execution_manager.stop(completed, 0).has_value());

    // A completed record whose process group is still alive is a conflict.
    const pid_t live_group = ::fork();
    if (live_group == 0) {
        static_cast<void>(::setpgid(0, 0));
        ::execl("/bin/sleep", "sleep", "60", nullptr);
        _exit(127);
    }
    NX_CHECK(live_group > 0);
    if (live_group > 0) {
        static_cast<void>(::setpgid(live_group, live_group));
        exec::ResourceMetadata alive{};
        alive.pid = static_cast<std::int32_t>(live_group);
        NX_CHECK(exec::write_resource_json(root, alive).has_value());
        NX_CHECK(exec::write_exit_json(root, exit_metadata).has_value());
        NX_CHECK(failed_with(execution_manager.stop(root, 0), core::ErrorCode::SystemError));
        static_cast<void>(::kill(-live_group, SIGKILL));
        int status = 0;
        static_cast<void>(::waitpid(live_group, &status, 0));
    }

    reap_supervisors();
    remove_tree(root);
    remove_tree(completed);
}

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
void test_fault_injection() {
    const std::string root = unique_dir("faults");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/true"};

    core::fault_injection::set_fault_hook(test_fault_hook);
    exec::ExecutionManager launcher;
    auto run_fault = [&](core::fault_injection::FaultPoint point) {
        g_fault_point = point;
        g_fault_enabled = true;
        const core::Status status = launcher.start(identity, k_test_app, command, 0);
        g_fault_enabled = false;
        return status;
    };

    NX_CHECK(failed_with(run_fault(core::fault_injection::FaultPoint::ExecutionManager_pipe2),
                         core::ErrorCode::SystemError));
    const std::size_t fds_before_fork = open_fd_count();
    NX_CHECK(failed_with(run_fault(core::fault_injection::FaultPoint::ExecutionManager_fork),
                         core::ErrorCode::SystemError));
    // @scenario exec/process-supervision#Failed fork closes all opened fds
    NX_CHECK(open_fd_count() == fds_before_fork);
    NX_CHECK(failed_with(run_fault(core::fault_injection::FaultPoint::ExecutionManager_open_null),
                         core::ErrorCode::SystemError));
    core::fault_injection::set_fault_hook(nullptr);

    reap_supervisors();
    remove_tree(root);
}
#endif

void test_error_paths() {
    exec::ExecutionManager execution_manager;

    std::string state;
    NX_CHECK(execution_manager.status("/tmp/opencode/nexigen_exec_missing", state).has_value());
    NX_CHECK(state == "unknown");

    const core::Status stop_missing =
        execution_manager.stop("/tmp/opencode/nexigen_exec_missing", 0);
    NX_CHECK(failed_with(stop_missing, core::ErrorCode::SystemError));

    // Empty command.
    const std::string root = unique_dir("errors");
    app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> empty_command;
    // @scenario exec/process-supervision#Empty command returns early
    NX_CHECK(failed_with(execution_manager.start(identity, k_test_app, empty_command, 0),
                         core::ErrorCode::InvalidArgument));
    NX_CHECK(!std::filesystem::exists(root));

    // Empty identity cannot derive an instance directory.
    const app::RunIdentity empty_identity{};
    const std::vector<std::string> command{"/bin/true"};
    NX_CHECK(failed_with(execution_manager.start(empty_identity, "", command, 0),
                         core::ErrorCode::InvalidArgument));

    // Relative instance directory.
    app::RunIdentity relative = identity_for(root);
    relative.instance_dir = "relative/path";
    NX_CHECK(failed_with(execution_manager.start(relative, k_test_app, command, 0),
                         core::ErrorCode::InvalidArgument));

    // Unwritable parent.
    app::RunIdentity denied = identity_for(root);
    denied.instance_dir = "/proc/nexigen_exec_denied_" +
                          std::to_string(static_cast<long long>(::getpid())) + "/instance";
    NX_CHECK(failed_with(execution_manager.start(denied, k_test_app, command, 0),
                         core::ErrorCode::SystemError));

    // Identity derived from the three components when instance_dir is empty.
    app::RunIdentity derived{"run-2", root, "derived", ""};
    const core::Status derived_start = execution_manager.start(derived, k_test_app, command, 0);
    NX_CHECK(derived_start.has_value());
    if (derived_start) {
        const std::string target = root + "/test_app/derived";
        NX_CHECK(execution_manager.status(target, state).has_value());
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((target + "/exit.json").c_str(), &status) == 0;
            },
            5000));
        NX_CHECK(execution_manager.status(target, state).has_value());
        NX_CHECK(state == "exited");
    }

    // Trailing slashes are normalized before the layout is created.
    app::RunIdentity padded = identity_for(root);
    padded.instance_dir = root + "/test_app/instance-padded///";
    NX_CHECK(execution_manager.start(padded, k_test_app, command, 0).has_value());

    // An instance directory beyond the path budget is rejected.
    app::RunIdentity too_long = identity_for(root);
    too_long.instance_dir = "/" + std::string(600, 'x');
    NX_CHECK(failed_with(execution_manager.start(too_long, k_test_app, command, 0),
                         core::ErrorCode::InvalidArgument));

    const std::string task_root = unique_dir("errors_io");
    NX_CHECK(exec::create_instance_dir(task_root + "/test_app/instance-1").has_value());
    std::error_code io_error;
    std::filesystem::create_directories(task_root + "/test_app/instance-1/stdout.log", io_error);
    app::RunIdentity stdout_blocked{"run-1", task_root, "instance-1",
                                    task_root + "/test_app/instance-1"};
    NX_CHECK(failed_with(execution_manager.start(stdout_blocked, k_test_app, command, 0),
                         core::ErrorCode::SystemError));

    const std::string stderr_root = unique_dir("errors_io2");
    NX_CHECK(exec::create_instance_dir(stderr_root + "/test_app/instance-1").has_value());
    std::filesystem::create_directories(stderr_root + "/test_app/instance-1/stderr.log", io_error);
    app::RunIdentity stderr_blocked{"run-1", stderr_root, "instance-1",
                                    stderr_root + "/test_app/instance-1"};
    NX_CHECK(failed_with(execution_manager.start(stderr_blocked, k_test_app, command, 0),
                         core::ErrorCode::SystemError));

    // Each generated settings file is written in turn; blocking any one with a
    // directory fails the preparation phase.
    for (const char* name : {"logging.json", "metrics.json", "tracing.json"}) {
        const std::string settings_root = unique_dir(std::string("errors_settings_") + name);
        NX_CHECK(exec::create_instance_dir(settings_root + "/test_app/instance-1").has_value());
        std::filesystem::create_directories(settings_root + "/test_app/instance-1/settings/" + name,
                                            io_error);
        app::RunIdentity blocked{"run-1", settings_root, "instance-1",
                                 settings_root + "/test_app/instance-1"};
        NX_CHECK(failed_with(execution_manager.start(blocked, k_test_app, command, 0),
                             core::ErrorCode::SystemError));
        remove_tree(settings_root);
    }

    // A stream file that cannot be created fails the preparation phase.
    const std::string stream_root = unique_dir("errors_stream");
    NX_CHECK(exec::create_instance_dir(stream_root + "/test_app/instance-1").has_value());
    std::filesystem::create_directories(stream_root + "/test_app/instance-1/app.jsonl", io_error);
    app::RunIdentity stream_blocked{"run-1", stream_root, "instance-1",
                                    stream_root + "/test_app/instance-1"};
    NX_CHECK(failed_with(execution_manager.start(stream_blocked, k_test_app, command, 0),
                         core::ErrorCode::SystemError));

    reap_supervisors();
    remove_tree(root);
    remove_tree(task_root);
    remove_tree(stderr_root);
    remove_tree(stream_root);
}

// --- Legacy resource.json without a proc_start_ticks anchor ---
void test_legacy_resource_anchor() {
    const std::string root = unique_dir("legacy_anchor");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "echo legacy; exec sleep 60"};

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 0);
    NX_CHECK(started.has_value());
    if (!started) {
        remove_tree(root);
        reap_supervisors();
        return;
    }

    const auto document = exec::read_json_file(identity.instance_dir + "/resource.json");
    NX_CHECK(document.has_value());
    if (document) {
        nlohmann::json legacy = *document;
        legacy.erase("proc_start_ticks");
        NX_CHECK(
            exec::write_json_file(identity.instance_dir + "/resource.json", legacy).has_value());
    }
    NX_CHECK(wait_until(
        [&] { return contains(read_text(identity.instance_dir + "/stdout.log"), "legacy"); },
        3000));

    std::string state;
    NX_CHECK(execution_manager.status(identity.instance_dir, state).has_value());
    // @scenario exec/process-supervision#Legacy resource.json without the anchor
    NX_CHECK(state == "running");
    NX_CHECK(execution_manager.stop(identity.instance_dir, 2).has_value());
    const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
    NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::ExecutionManager);

    reap_supervisors();
    remove_tree(root);
}

// --- ECHILD during the SIGKILL leg records an unknown outcome ---
void test_echild_sigkill_unknown() {
    const std::string root = unique_dir("echild");
    const app::RunIdentity identity = identity_for(root);
    const std::vector<std::string> command{"/bin/sh", "-c", "trap '' TERM; exec sleep 60"};

    using SignalHandler = void (*)(int);
    const SignalHandler previous = ::signal(SIGCHLD, SIG_IGN);
    NX_CHECK(previous != SIG_ERR);

    exec::ExecutionManager execution_manager;
    const core::Status started = execution_manager.start(identity, k_test_app, command, 1);
    NX_CHECK(started.has_value());
    if (started) {
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((identity.instance_dir + "/exit.json").c_str(), &status) == 0;
            },
            9000));
        const exec::ExitMetadata exit_metadata = read_exit(identity.instance_dir);
        // @scenario exec/process-supervision#ECHILD during the SIGKILL leg reports unknown
        NX_CHECK(exit_metadata.terminated_by == exec::TerminatedBy::Unknown);
        NX_CHECK(!exit_metadata.exit_code.has_value());
        NX_CHECK(!exit_metadata.signal.has_value());
    }

    ::signal(SIGCHLD, previous);
    reap_supervisors();
    remove_tree(root);
}

// --- A setrlimit(RLIMIT_AS) failure in the child fails the start ---
std::uint64_t read_vm_size_bytes() {
    std::ifstream status("/proc/self/status");
    std::string line;
    while (std::getline(status, line)) {
        if (line.rfind("VmSize:", 0) == 0) {
            const unsigned long long kilobytes = std::strtoull(line.c_str() + 7, nullptr, 10);
            return static_cast<std::uint64_t>(kilobytes) * 1024ULL;
        }
    }
    return 0;
}

bool lower_memory_hard_limit(std::uint64_t& hard) {
    const std::uint64_t vm_bytes = read_vm_size_bytes();
    struct rlimit current{};
    if (vm_bytes == 0 || ::getrlimit(RLIMIT_AS, &current) != 0) {
        return false;
    }
    hard = current.rlim_max == RLIM_INFINITY ? vm_bytes + 256ULL * 1024ULL * 1024ULL
                                             : static_cast<std::uint64_t>(current.rlim_max);
    if (hard < vm_bytes + 16ULL * 1024ULL * 1024ULL ||
        hard > std::numeric_limits<std::uint64_t>::max() - (1ULL << 20)) {
        return false;
    }
    const rlimit limited{static_cast<rlim_t>(hard), static_cast<rlim_t>(hard)};
    return ::setrlimit(RLIMIT_AS, &limited) == 0;
}

bool run_memory_limit_trial(const std::string& root, std::uint64_t hard) {
    const std::string instance_root = root + "/mem";
    const app::RunIdentity identity{"run-mem", instance_root, "1", instance_root + "/mem_app/1"};
    exec::StartOptions options{};
    options.memory_limit_bytes = hard + (1ULL << 20);
    exec::ExecutionManager manager;
    const core::Status result = manager.start(identity, "mem_app", {"/bin/true"}, 0, options);
    return failed_with(result, core::ErrorCode::SystemError) &&
           !std::filesystem::exists(identity.instance_dir + "/resource.json");
}

void test_memory_limit_failure() {
    const std::string root = unique_dir("memory_fail");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    NX_CHECK(::chmod(root.c_str(), 0777) == 0);

    int report_pipe[2]{-1, -1};
    NX_CHECK(::pipe(report_pipe) == 0);
    const pid_t trial = ::fork();
    NX_CHECK(trial >= 0);
    if (trial == 0) {
        static_cast<void>(::close(report_pipe[0]));
        if (::geteuid() == 0 && (::setgid(65534U) != 0 || ::setuid(65534U) != 0)) {
            _exit(2);
        }
        std::uint64_t hard = 0;
        const bool ok = lower_memory_hard_limit(hard) && run_memory_limit_trial(root, hard);
        const char byte = ok ? 1 : 0;
        if (::write(report_pipe[1], &byte, sizeof(byte)) != 1) {
            _exit(3);
        }
        static_cast<void>(::close(report_pipe[1]));
        _exit(ok ? 0 : 1);
    }

    static_cast<void>(::close(report_pipe[1]));
    char byte = 0;
    const ssize_t received = ::read(report_pipe[0], &byte, sizeof(byte));
    static_cast<void>(::close(report_pipe[0]));
    int trial_status = 0;
    static_cast<void>(::waitpid(trial, &trial_status, 0));
    // @scenario exec/process-supervision#Memory limit failure fails the start
    NX_CHECK(received == 1 && byte == 1);
    NX_CHECK(WIFEXITED(trial_status) && WEXITSTATUS(trial_status) == 0);
    reap_supervisors();
    remove_tree(root);
}

// --- Non-root launch policy (exercised when the test runs as root) ---
void test_non_root_policy() {
    if (::geteuid() != 0) {
        std::printf("[non_root_policy] skipped (requires root)\n");
        return;
    }
    const std::string root = unique_dir("nonroot_policy");
    std::error_code error;
    std::filesystem::create_directories(root, error);
    exec::ExecutionManager execution_manager;

    const std::string drop_root = root + "/drop";
    const app::RunIdentity drop_identity{"run-nr", drop_root, "1", drop_root + "/drop_app/1"};
    exec::StartOptions policy{};
    policy.require_non_root = true;
    policy.uid = 65534U;
    policy.gid = 65534U;
    const core::Status started =
        execution_manager.start(drop_identity, "drop_app", {"/bin/sh", "-c", "id -u"}, 0, policy);
    // @scenario exec/process-supervision#An explicit uid satisfies the policy
    NX_CHECK(started.has_value());
    if (started) {
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((drop_identity.instance_dir + "/exit.json").c_str(), &status) == 0;
            },
            5000));
        NX_CHECK(contains(read_text(drop_identity.instance_dir + "/stdout.log"), "65534"));
    }

    const std::string refuse_root = root + "/refuse";
    const app::RunIdentity refuse_identity{"run-nr2", refuse_root, "1", refuse_root + "/refused/1"};
    exec::StartOptions refuse{};
    refuse.require_non_root = true;
    // @scenario exec/process-supervision#Root is refused under the policy
    NX_CHECK(
        failed_with(execution_manager.start(refuse_identity, "refused", {"/bin/true"}, 0, refuse),
                    core::ErrorCode::SecurityError));
    NX_CHECK(!std::filesystem::exists(refuse_identity.instance_dir + "/resource.json"));

    const std::string allow_root = root + "/allow";
    const app::RunIdentity allow_identity{"run-nr3", allow_root, "1", allow_root + "/allow_app/1"};
    exec::StartOptions allow{};
    const core::Status default_started =
        execution_manager.start(allow_identity, "allow_app", {"/bin/sh", "-c", "id -u"}, 0, allow);
    // @scenario exec/process-supervision#The policy is off by default
    NX_CHECK(!allow.require_non_root);
    NX_CHECK(default_started.has_value());
    if (default_started) {
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((allow_identity.instance_dir + "/exit.json").c_str(), &status) == 0;
            },
            5000));
        NX_CHECK(contains(read_text(allow_identity.instance_dir + "/stdout.log"), "0"));
    }

    reap_supervisors();
    remove_tree(root);
}

} // namespace

// --- Least privilege: the child drops to the configured user ---
void test_child_credentials() {
    const std::string root = unique_dir("credentials");
    const app::RunIdentity identity{"run-cr", root, "1", {}};
    const std::string marker = root + "/uid.txt";
    const std::vector<std::string> command{"/bin/sh", "-c", "id -u > " + marker};

    exec::ExecutionManager execution_manager;
    exec::StartOptions options{};
    options.uid = ::getuid();
    options.gid = ::getgid();

    // A setuid failure in the child fails the setup handshake and starts nothing.
    exec::StartOptions failed_drop{};
    failed_drop.uid = std::numeric_limits<std::uint32_t>::max();
    failed_drop.gid = ::getgid() != 0 ? ::getgid() : 65534U;
    const app::RunIdentity fail_identity{"run-cr-fail", root + "/faildrop", "1",
                                         root + "/faildrop/instance"};
    // @scenario exec/process-supervision#A failed drop starts nothing
    NX_CHECK(
        failed_with(execution_manager.start(fail_identity, "drop_app", command, 0, failed_drop),
                    core::ErrorCode::SystemError));
    NX_CHECK(!std::filesystem::exists(fail_identity.instance_dir + "/resource.json"));

    if (::getuid() == 0) {
        // UID 0 is rejected by validation; the drop path cannot be exercised.
        NX_CHECK(!execution_manager.start(identity, "cred_app", command, 0, options).has_value());
        reap_supervisors();
        remove_tree(root);
        return;
    }

    const core::Status started = execution_manager.start(identity, "cred_app", command, 0, options);
    NX_CHECK(started.has_value());
    if (started) {
        const std::string instance_dir = root + "/cred_app/1";
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((instance_dir + "/exit.json").c_str(), &status) == 0;
            },
            5000));
        std::ifstream marker_in(marker);
        std::uint32_t observed = 0;
        marker_in >> observed;
        // @scenario exec/process-supervision#The child runs as the configured user
        NX_CHECK(observed == ::getuid());
    }

    // Explicit UID 0 is invalid before any process is created.
    options.uid = 0U;
    NX_CHECK(!execution_manager.start(identity, "cred_zero", command, 0, options).has_value());

    reap_supervisors();
    remove_tree(root);
}

// --- Resource budgets: the child joins its prepared cgroup ---
void test_cgroup_join() {
    const std::string root = unique_dir("cgroup_join");
    const std::string cgroup = root + "/cg";
    std::error_code error;
    std::filesystem::create_directories(cgroup, error);
    { std::ofstream procs(cgroup + "/cgroup.procs", std::ios::binary | std::ios::trunc); }

    const app::RunIdentity identity{"run-cg", root, "1", {}};
    const std::vector<std::string> command{"/bin/true"};
    exec::ExecutionManager execution_manager;
    exec::StartOptions options{};
    options.cgroup_path = cgroup;
    const core::Status started = execution_manager.start(identity, "cg_app", command, 0, options);
    NX_CHECK(started.has_value());
    if (started) {
        const std::string instance_dir = root + "/cg_app/1";
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((instance_dir + "/exit.json").c_str(), &status) == 0;
            },
            5000));
        std::ifstream procs(cgroup + "/cgroup.procs");
        std::string value;
        std::getline(procs, value);
        NX_CHECK(value == "0");
    }

    reap_supervisors();
    remove_tree(root);
}

/// @brief Whether a `/proc/<pid>/status` text has a capability bit set.
[[nodiscard]] bool status_has_capability(const std::string& status_text, std::string_view field,
                                         unsigned bit) {
    const auto pos = status_text.find(field);
    if (pos == std::string::npos) {
        return false;
    }
    const auto start = status_text.find_first_not_of(" \t", pos + field.size());
    if (start == std::string::npos) {
        return false;
    }
    const auto end = status_text.find('\n', start);
    const std::string hex = status_text.substr(start, end - start);
    const unsigned long long value = std::strtoull(hex.c_str(), nullptr, 16);
    return ((value >> bit) & 1ULL) != 0ULL;
}

/// @brief Whether a `/proc/<pid>/status` text has CAP_SYS_NICE in CapBnd.
[[nodiscard]] bool cap_bnd_has_sys_nice(const std::string& status_text) {
    return status_has_capability(status_text, "CapBnd:", static_cast<unsigned>(CAP_SYS_NICE));
}

/// @brief RT priority capability is opt-in; requires a privileged supervisor.
void test_rt_capability() {
    // Parser contract first: this runs in every environment.
    NX_CHECK(status_has_capability("CapBnd:\t000001ffffffffff\n",
                                   "CapBnd:", static_cast<unsigned>(CAP_SYS_NICE)));
    NX_CHECK(!status_has_capability("CapBnd:\t0000000000000000\n",
                                    "CapBnd:", static_cast<unsigned>(CAP_SYS_NICE)));
    NX_CHECK(
        !status_has_capability("Uid:\t1000\n", "CapBnd:", static_cast<unsigned>(CAP_SYS_NICE)));

    if (::geteuid() != 0) {
        std::printf("[rt_capability] skipped (requires root)\n");
        return;
    }
    std::ifstream self("/proc/self/status");
    const std::string text((std::istreambuf_iterator<char>(self)),
                           std::istreambuf_iterator<char>());
    if (!cap_bnd_has_sys_nice(text) ||
        !status_has_capability(text, "CapEff:", static_cast<unsigned>(CAP_SETPCAP))) {
        // A privileged supervisor still needs CAP_SETPCAP for PR_CAPBSET_DROP;
        // without it the drop fails by design, so the scenario is not testable.
        std::printf("[rt_capability] skipped (needs CAP_SYS_NICE in CapBnd and "
                    "CAP_SETPCAP in CapEff)\n");
        return;
    }

    const std::string root = unique_dir("rt_cap");
    exec::ExecutionManager execution_manager;

    const auto bounding_after = [&](bool allow) {
        const std::string marker = root + (allow ? "/bnd_allow.txt" : "/bnd_drop.txt");
        const std::vector<std::string> command{"/bin/sh", "-c",
                                               "grep CapBnd /proc/self/status > " + marker};
        const app::RunIdentity identity{"run-rt", root, "1", {}};
        exec::StartOptions options{};
        options.allow_rt_priority = allow;
        NX_CHECK(execution_manager.start(identity, "rt_app", command, 0, options).has_value());
        const std::string instance_dir = root + "/rt_app/1";
        NX_CHECK(wait_until(
            [&] {
                struct stat status{};
                return ::stat((instance_dir + "/exit.json").c_str(), &status) == 0;
            },
            5000));
        std::ifstream in(marker);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    };
    // @scenario exec/process-supervision#The default drops CAP_SYS_NICE
    NX_CHECK(!cap_bnd_has_sys_nice(bounding_after(false)));
    // @scenario exec/process-supervision#Opt-in keeps the capability
    NX_CHECK(cap_bnd_has_sys_nice(bounding_after(true)));
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    {
        // Force PR_CAPBSET_DROP to fail and prove the setup handshake reports a
        // failed start instead of launching the application unconfined.
        core::fault_injection::set_fault_hook(test_fault_hook);
        g_fault_point = core::fault_injection::FaultPoint::ExecutionManager_capability;
        g_fault_enabled = true;
        const std::string fail_root = unique_dir("rt_cap_fail");
        const app::RunIdentity fail_identity{"run-rt-fail", fail_root, "1", {}};
        exec::StartOptions fail_options{};
        const std::vector<std::string> fail_command{"/bin/true"};
        const core::Status failed =
            execution_manager.start(fail_identity, "rt_fail", fail_command, 0, fail_options);
        g_fault_enabled = false;
        core::fault_injection::set_fault_hook(nullptr);
        // @scenario exec/process-supervision#A failed capability drop starts nothing
        NX_CHECK(failed_with(failed, core::ErrorCode::SystemError));
        NX_CHECK(!std::filesystem::exists(fail_root + "/rt_fail/1/resource.json"));
        remove_tree(fail_root);
    }
#endif
    reap_supervisors();
    remove_tree(root);
}
int main() {
    run_suite("terminated_by", test_terminated_by);
    run_suite("resource_metadata", test_resource_metadata);
    run_suite("exit_metadata", test_exit_metadata);
    run_suite("instance_dir", test_instance_dir_creation);
    run_suite("generate_settings", test_generate_settings);
    run_suite("json_file_io", test_json_file_io);
    run_suite("start_status_stop", test_start_status_stop);
    run_suite("failed_exec_visible", test_failed_exec_visible);
    run_suite("recycled_pid_identity", test_recycled_pid_identity);
    run_suite("self_exit_status", test_self_exit_status);
    run_suite("normal_exit_zero", test_normal_exit_zero);
    run_suite("env_identity_layout", test_env_identity_layout);
    run_suite("child_credentials", test_child_credentials);
    run_suite("cgroup_join", test_cgroup_join);
    run_suite("rt_capability", test_rt_capability);
    run_suite("log_truncation", test_log_truncation_on_restart);
    run_suite("graceful_sigterm", test_graceful_sigterm);
    run_suite("session_isolation", test_execution_manager_session_isolation);
    run_suite("idle_timeout", test_idle_timeout);
    run_suite("idle_timeout_sigkill", test_idle_timeout_sigkill);
    run_suite("sigkill_after_grace", test_sigkill_after_grace);
    run_suite("start_options", test_start_options);
    run_suite("start_argv_default", test_start_argv_without_snapshot_fields);
    run_suite("platform_controls_start", test_platform_controls_start);
    run_suite("lifecycle_edges", test_lifecycle_edges);
    run_suite("error_paths", test_error_paths);
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    run_suite("fault_injection", test_fault_injection);
#endif
    run_suite("legacy_resource_anchor", test_legacy_resource_anchor);
    run_suite("echild_sigkill_unknown", test_echild_sigkill_unknown);
    run_suite("memory_limit_failure", test_memory_limit_failure);
    run_suite("non_root_policy", test_non_root_policy);
    // clang-format off
    // @scenario exec/process-supervision#Existing execution_manager supervision tests pass unchanged
    // clang-format on
    NX_CHECK(g_failures == 0);
    std::printf("total: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
