// Shared harness and fixtures for the split state_client test TUs.
#pragma once

// Function Groups + SafeState priority). Сборка только при NEXIGEN_ENABLE_COM=ON.
// Mock SM — com::Client, шлющий SetState; реальный ExecutionManager исполняет
// команды во временном run-dir.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/app/run_identity.hpp>
#include <nexigen/com/pubsub/client.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/sm/application_state_reporter.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/exec/control/execution_manager.hpp>
#include <nexigen/exec/control/execution_manager_logging.hpp>
#include <nexigen/exec/control/function_group_registry.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/contracts/state_ack.hpp>
#include <nexigen/exec/state/state_client.hpp>
#include <nexigen/chrono/time_base_access.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/contracts/state_command.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/logging/settings.hpp>

namespace com = nexigen::com;
namespace exec = nexigen::exec;
namespace app = nexigen::app;
namespace core = nexigen::core;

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

inline void remove_test_dir(const std::string& dir) noexcept {
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

[[nodiscard]] inline std::string make_unique_run_dir(std::string_view tag) {
    std::error_code error;
    std::filesystem::create_directories("/tmp/opencode", error);
    static std::atomic<std::uint64_t> sequence{0};
    for (int attempt = 0; attempt < 100; ++attempt) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        const std::string dir = std::format(
            "/tmp/opencode/state_client_{}_{}_{}_{}", tag, static_cast<long>(::getpid()),
            static_cast<long long>(stamp), sequence.fetch_add(1, std::memory_order_relaxed));
        if (std::filesystem::create_directories(dir, error) && !error) {
            return dir;
        }
        error.clear();
    }
    return {};
}

[[nodiscard]] inline bool has_env_entry(const std::string& env_text,
                                        std::string_view entry) noexcept {
    std::size_t offset = 0;
    while (offset <= env_text.size()) {
        const std::size_t entry_end = env_text.find('\0', offset);
        const std::size_t length =
            (entry_end == std::string::npos ? env_text.size() : entry_end) - offset;
        if (length == entry.size() && std::string_view(env_text).substr(offset, length) == entry) {
            return true;
        }
        if (entry_end == std::string::npos) {
            break;
        }
        offset = entry_end + 1;
    }
    return false;
}

/// Count live processes whose environment names ``run_dir`` via NEXIGEN_EXEC_DIR.
[[nodiscard]] inline int count_processes_for_run(const std::string& run_dir) noexcept {
    const std::string entry = "NEXIGEN_EXEC_DIR=" + run_dir;
    int count = 0;
    std::error_code error;
    std::filesystem::directory_iterator it("/proc", error);
    const std::filesystem::directory_iterator end;
    while (!error && it != end) {
        const std::string name = it->path().filename().string();
        if (!name.empty() && name.find_first_not_of("0123456789") == std::string::npos) {
            std::ifstream input(it->path() / "environ", std::ios::binary);
            if (input) {
                const std::string env_text((std::istreambuf_iterator<char>(input)),
                                           std::istreambuf_iterator<char>());
                if (has_env_entry(env_text, entry)) {
                    ++count;
                }
            }
        }
        it.increment(error);
    }
    return count;
}

/// Count live processes launched under any test run directory in `/tmp/opencode`.
[[nodiscard]] inline int count_processes_with_state_client_run() noexcept {
    int count = 0;
    std::error_code error;
    std::filesystem::directory_iterator it("/proc", error);
    const std::filesystem::directory_iterator end;
    while (!error && it != end) {
        const std::string name = it->path().filename().string();
        if (!name.empty() && name.find_first_not_of("0123456789") == std::string::npos) {
            std::ifstream input(it->path() / "environ", std::ios::binary);
            if (input) {
                const std::string env_text((std::istreambuf_iterator<char>(input)),
                                           std::istreambuf_iterator<char>());
                std::size_t offset = 0;
                while (offset < env_text.size()) {
                    const std::size_t entry_end = env_text.find('\0', offset);
                    const std::size_t length =
                        (entry_end == std::string::npos ? env_text.size() : entry_end) - offset;
                    const std::string_view view(env_text.data() + offset, length);
                    if (view.starts_with("NEXIGEN_EXEC_DIR=/tmp/opencode/state_client_")) {
                        ++count;
                        break;
                    }
                    if (entry_end == std::string::npos) {
                        break;
                    }
                    offset = entry_end + 1;
                }
            }
        }
        it.increment(error);
    }
    return count;
}

/// RAII per-test run directory: stops/reaps every launched application and
/// removes the unique directory only after no process still references it.
class StateClientTestRun {
public:
    explicit StateClientTestRun(std::string_view tag) : dir_(make_unique_run_dir(tag)) {
        NX_CHECK(!dir_.empty());
    }
    StateClientTestRun(const StateClientTestRun&) = delete;
    StateClientTestRun& operator=(const StateClientTestRun&) = delete;
    ~StateClientTestRun() { teardown(); }

    [[nodiscard]] const std::string& run_dir() const noexcept { return dir_; }

    void track_manifest(exec::ExecutionManager& manager, const exec::SuiteManifest& manifest,
                        std::string_view fallback_instance) {
        for (const exec::AppSpec& app : manifest.apps) {
            std::string_view instance = app.instance;
            if (instance.empty()) {
                instance = fallback_instance;
            }
            bindings_.push_back(
                Binding{&manager, dir_ + "/" + app.app + "/" + std::string(instance)});
        }
    }

    void teardown() noexcept {
        if (torn_down_) {
            return;
        }
        torn_down_ = true;
        for (Binding& binding : bindings_) {
            std::string state;
            static_cast<void>(binding.manager->status(binding.instance_dir, state));
            if (state == "running") {
                static_cast<void>(binding.manager->stop(binding.instance_dir, 1));
            }
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (std::chrono::steady_clock::now() < deadline) {
                state.clear();
                static_cast<void>(binding.manager->status(binding.instance_dir, state));
                if (state != "running") {
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            NX_CHECK(state != "running");
        }
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        int remaining = count_processes_for_run(dir_);
        while (remaining > 0 && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            remaining = count_processes_for_run(dir_);
        }
        NX_CHECK(remaining == 0);
        remove_test_dir(dir_);
    }

private:
    struct Binding {
        exec::ExecutionManager* manager{nullptr};
        std::string instance_dir{};
    };
    std::string dir_{};
    std::vector<Binding> bindings_{};
    bool torn_down_{false};
};

[[nodiscard]] inline std::string read_text_file(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

inline nexigen::contracts::StateCommand make_command(const char* group, const char* target) {
    nexigen::contracts::StateCommand command{};
    std::snprintf(command.function_group, sizeof(command.function_group), "%s", group);
    std::snprintf(command.target_state, sizeof(command.target_state), "%s", target);
    return command;
}

inline exec::SuiteManifest make_suite_manifest() {
    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "motion_control";
    group.states = {"Off", "Active", "SafeState"};
    group.initial_state = "Active";
    manifest.function_groups.push_back(group);
    exec::AppSpec app;
    app.app = "true_app";
    app.command = "/bin/true";
    app.function_group = "motion_control";
    app.reporting = false;
    exec::StateDependentStartupConfig config;
    config.state = "Active";
    app.startup_configs.push_back(config);
    manifest.apps.push_back(app);
    return manifest;
}

/// Serve StateClient commands on a helper thread until one request completes.
template <typename ClientT>
inline auto call_serving(exec::StateClient& state_client, ClientT& client,
                         const nexigen::contracts::StateCommand& command,
                         std::chrono::milliseconds timeout) {
    std::atomic<bool> done{false};
    std::thread loop([&] {
        const auto deadline = std::chrono::steady_clock::now() + timeout + std::chrono::seconds(1);
        while (!done.load(std::memory_order_acquire) &&
               std::chrono::steady_clock::now() < deadline) {
            auto served = state_client.serve_once();
            if (!served || !*served) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
    });
    auto response = client.call(command, timeout);
    done.store(true, std::memory_order_release);
    loop.join();
    return response;
}

inline bool app_running(exec::ExecutionManager& manager, const std::string& run_dir,
                        const char* app) {
    std::string state;
    static_cast<void>(manager.status(run_dir + "/" + app + "/1", state));
    return state == "running";
}

[[nodiscard]] inline int instance_pid(const std::string& instance_dir) {
    const auto document = exec::read_json_file(instance_dir + "/resource.json");
    if (!document || !document->is_object() || !document->contains("pid")) {
        return 0;
    }
    return (*document)["pid"].get<int>();
}

inline void publish_ready_time_base(nexigen::chrono::time_base_access::TimeBaseSegment& segment) {
    const auto now = nexigen::chrono::Timestamp::now();
    NX_CHECK(now.has_value());
    if (!now.has_value()) {
        return;
    }
    nexigen::chrono::TimeBaseBlock block{};
    block.status = nexigen::chrono::TimeBaseStatus::Ready;
    block.boot_token = 1U;
    block.domain_count = 1U;
    block.rows[0].domain_id = nexigen::chrono::k_monotonic_raw_domain_id;
    block.rows[0].domain_class = nexigen::chrono::TimeDomainClass::SystemClock;
    block.rows[0].lock = nexigen::chrono::LockState::Locked;
    block.rows[0].scale_fwd_q32 = 1ULL << 32U;
    block.rows[0].native_anchor = now->nanoseconds();
    block.rows[0].canonical_anchor_ns = static_cast<std::int64_t>(now->nanoseconds());
    block.rows[0].valid_from_native = now->nanoseconds();
    block.rows[0].valid_to_native = now->nanoseconds() + 60'000'000'000ULL;
    block.rows[0].valid_from_canonical = now->nanoseconds();
    block.rows[0].valid_to_canonical = now->nanoseconds() + 60'000'000'000ULL;
    nexigen::chrono::time_base_access::TimeBaseWriter{*segment.block()}.publish(block,
                                                                                now->nanoseconds());
}

void test_state_client();
void test_run_confirmation();
void test_state_transitions();
void test_transition_undefined();
void test_dependency_order();
void test_readiness_dependency();
void test_daemon_exit_detection();
void test_termination_timeout();
void test_transition_timeout();
void test_reverse_termination_order();
void test_transition_cancellation();
void test_process_handlers();
void test_instance_directory_uses_manifest_instance();
void test_root_function_group();
void test_access_control();
void test_request_ids();
void test_update_state();
void test_update_state_lifecycle();
void test_request_ids_independent_and_zero();
void test_group_switch_behavior();
void test_time_base_and_rootfg_gates();
void test_rootfg_foundation_launch_and_lifetime();
