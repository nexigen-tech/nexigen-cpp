// Тесты nexigen::exec::StateClient (change add-sm; add-em-orchestration adds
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

/// Remove a test run directory without aborting when a child process is still
/// unlinking its own files (the cleanup can race the exit reaper under load).
void remove_test_dir(const std::string& dir) noexcept {
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

[[nodiscard]] std::string make_unique_run_dir(std::string_view tag) {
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

[[nodiscard]] bool has_env_entry(const std::string& environ, std::string_view entry) noexcept {
    std::size_t offset = 0;
    while (offset <= environ.size()) {
        const std::size_t entry_end = environ.find('\0', offset);
        const std::size_t length =
            (entry_end == std::string::npos ? environ.size() : entry_end) - offset;
        if (length == entry.size() && std::string_view(environ).substr(offset, length) == entry) {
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
[[nodiscard]] int count_processes_for_run(const std::string& run_dir) noexcept {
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
                const std::string environ((std::istreambuf_iterator<char>(input)),
                                          std::istreambuf_iterator<char>());
                if (has_env_entry(environ, entry)) {
                    ++count;
                }
            }
        }
        it.increment(error);
    }
    return count;
}

/// Count live processes launched under any test run directory in `/tmp/opencode`.
[[nodiscard]] int count_processes_with_state_client_run() noexcept {
    int count = 0;
    std::error_code error;
    std::filesystem::directory_iterator it("/proc", error);
    const std::filesystem::directory_iterator end;
    while (!error && it != end) {
        const std::string name = it->path().filename().string();
        if (!name.empty() && name.find_first_not_of("0123456789") == std::string::npos) {
            std::ifstream input(it->path() / "environ", std::ios::binary);
            if (input) {
                const std::string environ((std::istreambuf_iterator<char>(input)),
                                          std::istreambuf_iterator<char>());
                std::size_t offset = 0;
                while (offset < environ.size()) {
                    const std::size_t entry_end = environ.find('\0', offset);
                    const std::size_t length =
                        (entry_end == std::string::npos ? environ.size() : entry_end) - offset;
                    const std::string_view view(environ.data() + offset, length);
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

[[nodiscard]] std::string read_text_file(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

nexigen::contracts::StateCommand make_command(const char* group, const char* target) {
    nexigen::contracts::StateCommand command{};
    std::snprintf(command.function_group, sizeof(command.function_group), "%s", group);
    std::snprintf(command.target_state, sizeof(command.target_state), "%s", target);
    return command;
}

exec::SuiteManifest make_suite_manifest() {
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
auto call_serving(exec::StateClient& state_client, ClientT& client,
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

void test_state_client() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateCommand");
    NX_CHECK(name.has_value());

    exec::SuiteManifest manifest = make_suite_manifest();
    exec::FunctionGroupRegistry registry(manifest);
    NX_CHECK(registry.group_count() == 1U);
    NX_CHECK(registry.bound_apps(0).size() == 1U);
    NX_CHECK(registry.bound_apps(0)[0] == "true_app");
    const std::string rtext = registry.to_string();
    NX_CHECK(rtext.find("motion_control=Off") != std::string::npos);
    NX_CHECK(std::format("{}", registry) == rtext);

    exec::ExecutionManager manager;
    StateClientTestRun run("run");
    const std::string run_dir = run.run_dir();
    app::RunIdentity identity;
    identity.run_id = "test";
    identity.run_dir = run_dir;
    identity.instance_id = "inst1";

    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client = exec::StateClient::create(*node, *name, registry, manager, identity);
    NX_CHECK(state_client.has_value());

    // Mock SM clients: ordinary + emergency channels.
    const auto emergency_name = com::ServiceName::create("Nexigen/Test/StateCommandEmergency");
    NX_CHECK(emergency_name.has_value());
    auto client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(*node,
                                                                                            *name);
    auto emergency_client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *emergency_name);
    NX_CHECK(client.has_value());
    NX_CHECK(emergency_client.has_value());

    // Unmapped group: rejection ack.
    {
        const auto response =
            call_serving(*state_client, *client, make_command("unknown_group", "Off"),
                         std::chrono::milliseconds(2000));
        NX_CHECK(response.has_value());
        NX_CHECK(response->accepted == 0U);
    }

    // Mapped group, active target: the EM launches /bin/true.
    {
        const auto response =
            call_serving(*state_client, *client, make_command("motion_control", "Active"),
                         std::chrono::milliseconds(2000));
        NX_CHECK(response.has_value());
        NX_CHECK(response->accepted == 1U);
        NX_CHECK(registry.group_state(0) == "Active");
    }

    // SafeState priority: an emergency command overtakes a queued ordinary one.
    {
        nexigen::contracts::StateAck ordinary_result{0};
        nexigen::contracts::StateAck emergency_result{0};
        std::atomic<bool> ordinary_done{false};
        std::atomic<bool> emergency_done{false};
        std::thread ordinary_sender([&] {
            auto response = client->call(make_command("motion_control", "Active"),
                                         std::chrono::milliseconds(3000));
            if (response.has_value()) {
                ordinary_result = *response;
                ordinary_done.store(true, std::memory_order_release);
            }
        });
        std::thread emergency_sender([&] {
            auto response = emergency_client->call(make_command("motion_control", "SafeState"),
                                                   std::chrono::milliseconds(3000));
            if (response.has_value()) {
                emergency_result = *response;
                emergency_done.store(true, std::memory_order_release);
            }
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(500));

        // One serve_once must drain the EMERGENCY channel first.
        const auto served = state_client->serve_once();
        NX_CHECK(served.has_value());
        NX_CHECK(*served);
        for (int i = 0; i < 50 && !emergency_done.load(std::memory_order_acquire); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        NX_CHECK(emergency_done.load(std::memory_order_acquire));
        NX_CHECK(emergency_result.accepted == 1U);
        NX_CHECK(!ordinary_done.load(std::memory_order_acquire));
        NX_CHECK(registry.group_state(0) == "SafeState");

        // The second serve_once handles the ordinary command.
        const auto served2 = state_client->serve_once();
        NX_CHECK(served2.has_value());
        NX_CHECK(*served2);
        for (int i = 0; i < 50 && !ordinary_done.load(std::memory_order_acquire); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        NX_CHECK(ordinary_done.load(std::memory_order_acquire));
        ordinary_sender.join();
        emergency_sender.join();
    }

    // Diagnostics name the service and the last command.
    const std::string text = state_client->to_string();
    NX_CHECK(text.find("Nexigen/Test/StateCommand") != std::string::npos);
    NX_CHECK(std::format("{}", *state_client) == text);
}

void test_run_confirmation() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateCommandRun");
    NX_CHECK(name.has_value());

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "run_group";
    group.states = {"Off", "Run"};
    manifest.function_groups.push_back(group);
    exec::AppSpec app;
    app.app = "daemon_app";
    app.command = "/bin/sh";
    app.function_group = "run_group";
    app.type = exec::ProcessType::Daemon;
    exec::StateDependentStartupConfig config;
    config.state = "Run";
    config.args = {"-c", "exec sleep 60"};
    app.startup_configs.push_back(config);
    manifest.apps.push_back(app);

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    exec::ExecutionManager manager;
    StateClientTestRun run("run_confirm");
    const std::string run_dir = run.run_dir();
    app::RunIdentity identity;
    identity.run_id = "test";
    identity.run_dir = run_dir;
    identity.instance_id = "inst1";

    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());
    auto client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(*node,
                                                                                            *name);
    NX_CHECK(client.has_value());

    // The application reports readiness over its real Nexigen/EM/State/<app>
    // event channel; the StateClient listener feeds the tracker.
    auto reporter = nexigen::sm::ApplicationStateReporter::create(*node, "daemon_app");
    NX_CHECK(reporter.has_value());

    auto request = [&](const char* target) {
        return call_serving(*state_client, *client, make_command("run_group", target),
                            std::chrono::milliseconds(2000));
    };

    // A daemon that never reports readiness blocks the Run confirmation.
    nexigen::contracts::StateAck blocked = request("Run").value_or(nexigen::contracts::StateAck{0});
    NX_CHECK(blocked.accepted == 1U);
    NX_CHECK(blocked.result == nexigen::contracts::StateResult::InProgress);
    NX_CHECK(registry.group_state(0) == "Off");
    NX_CHECK(tracker.state("daemon_app") != nexigen::contracts::AppState::Running);

    // Once every bound daemon has reported, the switch is confirmed.
    NX_CHECK(reporter->report(nexigen::contracts::AppState::Running).has_value());
    for (int i = 0; i < 50 && tracker.state("daemon_app") != nexigen::contracts::AppState::Running;
         ++i) {
        const auto served = state_client->serve_once();
        NX_CHECK(served.has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    NX_CHECK(tracker.state("daemon_app") == nexigen::contracts::AppState::Running);
    nexigen::contracts::StateAck confirmed =
        request("Run").value_or(nexigen::contracts::StateAck{0});
    NX_CHECK(confirmed.accepted == 1U);
    NX_CHECK(confirmed.result == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Run");
}

bool app_running(exec::ExecutionManager& manager, const std::string& run_dir, const char* app) {
    std::string state;
    static_cast<void>(manager.status(run_dir + "/" + app + "/1", state));
    return state == "running";
}

[[nodiscard]] int instance_pid(const std::string& instance_dir) {
    const auto document = exec::read_json_file(instance_dir + "/resource.json");
    if (!document || !document->is_object() || !document->contains("pid")) {
        return 0;
    }
    return (*document)["pid"].get<int>();
}

void test_state_transitions() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateTransitions");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("transitions");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "vehicle";
    group.states = {"Off", "Active", "Fallback", "Parking"};
    manifest.function_groups.push_back(group);

    auto add_app = [&](const char* app_name, std::vector<std::string> states) {
        exec::AppSpec app;
        app.app = app_name;
        app.instance = "1";
        app.command = "/bin/sh";
        app.function_group = "vehicle";
        app.reporting = false;
        for (const std::string& state : states) {
            exec::StateDependentStartupConfig config;
            config.state = state;
            config.args = {"-c", "exec sleep 60"};
            app.startup_configs.push_back(std::move(config));
        }
        manifest.apps.push_back(std::move(app));
    };
    add_app("both_app", {"Active", "Fallback"});
    add_app("active_app", {"Active"});
    add_app("fallback_app", {"Fallback"});

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "inst1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());
    auto client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(*node,
                                                                                            *name);
    NX_CHECK(client.has_value());

    auto request = [&](const char* target) {
        return call_serving(*state_client, *client, make_command("vehicle", target),
                            std::chrono::milliseconds(2000));
    };

    const auto active = request("Active");
    NX_CHECK(active.has_value() && active->result == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Active");
    NX_CHECK(app_running(manager, run_dir, "both_app"));
    NX_CHECK(app_running(manager, run_dir, "active_app"));

    const auto active_again = request("Active");
    NX_CHECK(active_again.has_value() &&
             active_again->result == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Active");

    const auto fallback = request("Fallback");
    NX_CHECK(fallback.has_value() && fallback->result == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Fallback");
    NX_CHECK(app_running(manager, run_dir, "both_app"));
    NX_CHECK(!app_running(manager, run_dir, "active_app"));
    NX_CHECK(app_running(manager, run_dir, "fallback_app"));

    const auto parking = request("Parking");
    NX_CHECK(parking.has_value() && parking->result == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Parking");
    NX_CHECK(!app_running(manager, run_dir, "both_app"));
    NX_CHECK(!app_running(manager, run_dir, "fallback_app"));
}

void test_transition_undefined() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateUndefined");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("undefined");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "failure_group";
    group.states = {"Off", "Run"};
    manifest.function_groups.push_back(group);
    exec::AppSpec app;
    app.app = "failing_app";
    app.instance = "1";
    app.command = "/bin/sh";
    app.function_group = "failure_group";
    app.reporting = false;
    app.type = exec::ProcessType::Oneshot;
    exec::StateDependentStartupConfig config;
    config.state = "Run";
    config.args = {"-c", "exit 1"};
    app.startup_configs.push_back(config);
    manifest.apps.push_back(app);

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "inst1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());
    auto client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(*node,
                                                                                            *name);
    NX_CHECK(client.has_value());

    auto request = [&](const char* target) {
        return call_serving(*state_client, *client, make_command("failure_group", target),
                            std::chrono::milliseconds(2000));
    };

    const auto started = request("Run");
    NX_CHECK(started.has_value() && started->result == nexigen::contracts::StateResult::InProgress);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < deadline) {
        std::string state;
        static_cast<void>(manager.status(run_dir + "/failing_app/1", state));
        if (state != "running") {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    const auto failed = request("Run");
    NX_CHECK(failed.has_value() &&
             failed->result == nexigen::contracts::StateResult::UnexpectedTermination);
    NX_CHECK(registry.group_state(0) == "Undefined");
}

void test_dependency_order() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateDependencies");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("dependencies");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "dep_group";
    group.states = {"Off", "Run"};
    manifest.function_groups.push_back(group);
    exec::AppSpec initializer;
    initializer.app = "initializer";
    initializer.instance = "1";
    initializer.command = "/bin/sh";
    initializer.function_group = "dep_group";
    initializer.reporting = false;
    initializer.type = exec::ProcessType::Oneshot;
    exec::StateDependentStartupConfig init_config;
    init_config.state = "Run";
    init_config.args = {"-c", "exit 0"};
    initializer.startup_configs.push_back(init_config);
    manifest.apps.push_back(initializer);

    exec::AppSpec service;
    service.app = "service";
    service.instance = "1";
    service.command = "/bin/sh";
    service.function_group = "dep_group";
    service.reporting = false;
    exec::StateDependentStartupConfig service_config;
    service_config.state = "Run";
    service_config.args = {"-c", "exec sleep 60"};
    service_config.dependencies.push_back(
        exec::ExecutionDependency{"initializer", exec::ProcessState::Terminated});
    service.startup_configs.push_back(service_config);
    manifest.apps.push_back(service);

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "inst1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());
    auto client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(*node,
                                                                                            *name);
    NX_CHECK(client.has_value());

    auto request = [&](const char* target) {
        return call_serving(*state_client, *client, make_command("dep_group", target),
                            std::chrono::milliseconds(2000));
    };

    const auto started = request("Run");
    NX_CHECK(started.has_value() && started->result == nexigen::contracts::StateResult::InProgress);
    // @scenario exec/process-supervision#Dependent waits for Terminated
    NX_CHECK(!app_running(manager, run_dir, "service"));
    for (int i = 0; i < 50; ++i) {
        const auto served = state_client->serve_once();
        NX_CHECK(served.has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    const auto confirmed = request("Run");
    // @scenario exec/state-client#Non-time-base dependency is unchanged
    NX_CHECK(confirmed.has_value() &&
             confirmed->result == nexigen::contracts::StateResult::Success);
    NX_CHECK(app_running(manager, run_dir, "service"));
}

void test_readiness_dependency() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateReadinessDependency");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("readiness_dependency");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "ready_group";
    group.states = {"Off", "Run"};
    manifest.function_groups.push_back(group);
    exec::AppSpec service;
    service.app = "service";
    service.instance = "1";
    service.command = "/bin/sh";
    service.function_group = "ready_group";
    service.reporting = true;
    exec::StateDependentStartupConfig service_config;
    service_config.state = "Run";
    service_config.args = {"-c", "exec sleep 60"};
    service.startup_configs.push_back(service_config);
    manifest.apps.push_back(service);
    exec::AppSpec client_app;
    client_app.app = "client";
    client_app.instance = "1";
    client_app.command = "/bin/sh";
    client_app.function_group = "ready_group";
    client_app.reporting = false;
    exec::StateDependentStartupConfig client_config;
    client_config.state = "Run";
    client_config.args = {"-c", "exec sleep 60"};
    client_config.dependencies.push_back(
        exec::ExecutionDependency{"service", exec::ProcessState::Running});
    client_app.startup_configs.push_back(client_config);
    manifest.apps.push_back(client_app);

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "inst1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());
    auto reporter = nexigen::sm::ApplicationStateReporter::create(*node, "service");
    NX_CHECK(reporter.has_value());
    auto client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(*node,
                                                                                            *name);
    NX_CHECK(client.has_value());

    auto request = [&](const char* target) {
        return call_serving(*state_client, *client, make_command("ready_group", target),
                            std::chrono::milliseconds(2000));
    };

    const auto started = request("Run");
    NX_CHECK(started.has_value() && started->result == nexigen::contracts::StateResult::InProgress);
    // @scenario exec/process-supervision#Dependent waits for its dependency
    NX_CHECK(!app_running(manager, run_dir, "client"));
    NX_CHECK(reporter->report(nexigen::contracts::AppState::Running).has_value());
    for (int i = 0; i < 50 && tracker.state("service") != nexigen::contracts::AppState::Running;
         ++i) {
        const auto served = state_client->serve_once();
        NX_CHECK(served.has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    const auto confirmed = request("Run");
    NX_CHECK(confirmed.has_value() &&
             confirmed->result == nexigen::contracts::StateResult::Success);
    NX_CHECK(app_running(manager, run_dir, "client"));
}

void test_daemon_exit_detection() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateDaemonExit");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("daemon_exit");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "daemon_group";
    group.states = {"Off", "Run"};
    manifest.function_groups.push_back(group);
    exec::AppSpec app;
    app.app = "quick_daemon";
    app.instance = "1";
    app.command = "/bin/true";
    app.function_group = "daemon_group";
    app.reporting = false;
    exec::StateDependentStartupConfig config;
    config.state = "Run";
    app.startup_configs.push_back(config);
    manifest.apps.push_back(app);

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "inst1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());
    auto client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(*node,
                                                                                            *name);
    NX_CHECK(client.has_value());

    auto request = [&](const char* target) {
        return call_serving(*state_client, *client, make_command("daemon_group", target),
                            std::chrono::milliseconds(2000));
    };

    const auto started = request("Run");
    NX_CHECK(started.has_value() && started->result == nexigen::contracts::StateResult::Success);
    for (int i = 0; i < 50 && tracker.state("quick_daemon") != nexigen::contracts::AppState::Failed;
         ++i) {
        const auto served = state_client->serve_once();
        NX_CHECK(served.has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    NX_CHECK(tracker.state("quick_daemon") == nexigen::contracts::AppState::Failed);
    NX_CHECK(tracker.process_state("quick_daemon") == exec::ProcessState::Terminated);
}

void test_termination_timeout() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateTerminationTimeout");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("termination_timeout");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "stubborn_group";
    group.states = {"Off", "Run"};
    manifest.function_groups.push_back(group);
    exec::AppSpec app;
    app.app = "stubborn";
    app.instance = "1";
    app.command = "/bin/sh";
    app.function_group = "stubborn_group";
    app.reporting = false;
    exec::StateDependentStartupConfig config;
    config.state = "Run";
    config.args = {"-c", "trap '' TERM; exec sleep 60"};
    config.termination_timeout_ms = 1000;
    app.startup_configs.push_back(config);
    manifest.apps.push_back(app);

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "inst1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());
    auto client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(*node,
                                                                                            *name);
    NX_CHECK(client.has_value());

    auto request = [&](const char* target) {
        return call_serving(*state_client, *client, make_command("stubborn_group", target),
                            std::chrono::milliseconds(5000));
    };

    const auto started = request("Run");
    NX_CHECK(started.has_value() && started->result == nexigen::contracts::StateResult::Success);
    const auto stopped = request("Off");
    // @scenario exec/process-supervision#Termination timeout continues
    NX_CHECK(stopped.has_value() && stopped->result == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Off");
    NX_CHECK(!app_running(manager, run_dir, "stubborn"));
}

void test_transition_timeout() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateTimeout");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("timeout");
    const std::string run_dir = run.run_dir();
    const std::string log_dir = run_dir + "/logs";
    std::error_code log_error;
    std::filesystem::create_directories(log_dir, log_error);
    exec::shutdown_execution_manager_logging();
    NX_CHECK(exec::init_execution_manager_logging(log_dir, nexigen::logging::Settings{},
                                                  core::LogLevel::Info)
                 .has_value());

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "timeout_group";
    group.states = {"Off", "Run"};
    manifest.function_groups.push_back(group);
    exec::AppSpec app;
    app.app = "never_ready";
    app.instance = "1";
    app.command = "/bin/sh";
    app.function_group = "timeout_group";
    app.reporting = true;
    exec::StateDependentStartupConfig config;
    config.state = "Run";
    config.args = {"-c", "exec sleep 60"};
    config.startup_timeout_ms = 10;
    config.restart_attempts = 1;
    app.startup_configs.push_back(config);
    manifest.apps.push_back(app);

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "inst1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());
    auto client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(*node,
                                                                                            *name);
    NX_CHECK(client.has_value());

    auto request = [&](const char* target) {
        return call_serving(*state_client, *client, make_command("timeout_group", target),
                            std::chrono::milliseconds(2000));
    };

    const auto started = request("Run");
    NX_CHECK(started.has_value() && started->result == nexigen::contracts::StateResult::InProgress);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    // @scenario exec/process-supervision#Timed-out process is logged and recovered
    const auto retried = request("Run");
    NX_CHECK(retried.has_value() && retried->result == nexigen::contracts::StateResult::InProgress);
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    const std::string first_log = read_text_file(log_dir + "/execution_manager.jsonl");
    NX_CHECK(first_log.find("event=transition_timeout") != std::string::npos);
    NX_CHECK(first_log.find("group=timeout_group") != std::string::npos);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    const auto failed = request("Run");
    // @scenario exec/app-suite#Initial-state transition failure is visible
    // @scenario exec/process-supervision#Exhausted startup budget fails the transition
    NX_CHECK(failed.has_value() &&
             failed->result == nexigen::contracts::StateResult::OperationFailed);
    NX_CHECK(registry.group_state(0) == "Undefined");
    NX_CHECK(exec::flush_execution_manager_logging().has_value());
    const std::string final_log = read_text_file(log_dir + "/execution_manager.jsonl");
    NX_CHECK(final_log.find("event=transition_failed") != std::string::npos);
    NX_CHECK(final_log.find("reason=startup_exhausted") != std::string::npos);
    exec::shutdown_execution_manager_logging();
}

void test_reverse_termination_order() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateReverseOrder");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("reverse_order");
    const std::string run_dir = run.run_dir();
    const std::string marker = run_dir + "/order.log";

    auto trap_script = [&](const char* role) {
        return std::string("trap 'echo ") + role + " >> " + marker +
               "; exit 0' TERM; while :; do sleep 0.05; done";
    };

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "order_group";
    group.states = {"Off", "Run"};
    manifest.function_groups.push_back(group);
    exec::AppSpec provider;
    provider.app = "provider";
    provider.instance = "1";
    provider.command = "/bin/sh";
    provider.function_group = "order_group";
    provider.reporting = false;
    exec::StateDependentStartupConfig provider_config;
    provider_config.state = "Run";
    provider_config.args = {"-c", trap_script("provider")};
    provider.startup_configs.push_back(provider_config);
    manifest.apps.push_back(provider);

    exec::AppSpec consumer;
    consumer.app = "consumer";
    consumer.instance = "1";
    consumer.command = "/bin/sh";
    consumer.function_group = "order_group";
    consumer.reporting = false;
    exec::StateDependentStartupConfig consumer_config;
    consumer_config.state = "Run";
    consumer_config.args = {"-c", trap_script("consumer")};
    consumer_config.dependencies.push_back(
        exec::ExecutionDependency{"provider", exec::ProcessState::Running});
    consumer.startup_configs.push_back(consumer_config);
    manifest.apps.push_back(consumer);

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "inst1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());
    auto client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(*node,
                                                                                            *name);
    NX_CHECK(client.has_value());

    auto request = [&](const char* target) {
        return call_serving(*state_client, *client, make_command("order_group", target),
                            std::chrono::milliseconds(2000));
    };

    const auto started = request("Run");
    NX_CHECK(started.has_value() && started->result == nexigen::contracts::StateResult::Success);
    NX_CHECK(app_running(manager, run_dir, "provider"));
    NX_CHECK(app_running(manager, run_dir, "consumer"));
    const auto stopped = request("Off");
    NX_CHECK(stopped.has_value() && stopped->result == nexigen::contracts::StateResult::Success);

    const std::string order = read_text_file(marker);
    NX_CHECK(order.find("consumer") < order.find("provider"));
}

void test_transition_cancellation() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateCancel");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("cancel");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "cancel_group";
    group.states = {"Off", "Run", "Parking"};
    manifest.function_groups.push_back(group);
    exec::AppSpec app;
    app.app = "blocking_app";
    app.instance = "1";
    app.command = "/bin/sh";
    app.function_group = "cancel_group";
    exec::StateDependentStartupConfig config;
    config.state = "Run";
    config.args = {"-c", "exec sleep 60"};
    app.startup_configs.push_back(config);
    manifest.apps.push_back(app);

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "inst1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());
    auto client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(*node,
                                                                                            *name);
    NX_CHECK(client.has_value());

    auto request = [&](const char* target) {
        return call_serving(*state_client, *client, make_command("cancel_group", target),
                            std::chrono::milliseconds(2000));
    };

    const auto running = request("Run");
    NX_CHECK(running.has_value() && running->result == nexigen::contracts::StateResult::InProgress);
    const auto parking = request("Parking");
    NX_CHECK(parking.has_value() && parking->result == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Parking");
    NX_CHECK(!app_running(manager, run_dir, "blocking_app"));
}

void test_process_handlers() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateHandlers");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("handlers");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "handler_group";
    group.states = {"Off", "Run"};
    manifest.function_groups.push_back(group);
    exec::AppSpec app;
    app.app = "handler_app";
    app.instance = "node7";
    app.command = "/bin/true";
    app.function_group = "handler_group";
    app.reporting = false;
    exec::StateDependentStartupConfig config;
    config.state = "Run";
    app.startup_configs.push_back(config);
    manifest.apps.push_back(app);

    exec::FunctionGroupRegistry registry(manifest);
    NX_CHECK(registry.instance_of("handler_app") == "node7");
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "generic", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());

    std::vector<std::string> started;
    std::vector<std::string> stopped;
    state_client->set_process_handlers(
        [&started](std::string_view app_name, std::string_view) -> core::Status {
            started.emplace_back(app_name);
            return {};
        },
        [&stopped](std::string_view app_name, std::string_view) -> core::Status {
            stopped.emplace_back(app_name);
            return {};
        });

    NX_CHECK(state_client->request_state("handler_group", "Run") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(started.size() == 1U && started.front() == "handler_app");
    NX_CHECK(registry.group_state(0) == "Run");

    NX_CHECK(state_client->request_state("handler_group", "Off") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(stopped.size() == 1U && stopped.front() == "handler_app");
    NX_CHECK(registry.group_state(0) == "Off");
}

void test_instance_directory_uses_manifest_instance() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateInstanceDir");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("instance_dir");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "instance_group";
    group.states = {"Off", "Run"};
    manifest.function_groups.push_back(group);
    exec::AppSpec app;
    app.app = "instance_app";
    app.instance = "node7";
    app.command = "/bin/true";
    app.function_group = "instance_group";
    app.reporting = false;
    exec::StateDependentStartupConfig config;
    config.state = "Run";
    app.startup_configs.push_back(config);
    manifest.apps.push_back(app);

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    // The run identity's own instance id must not override the manifest one.
    app::RunIdentity identity{"test", run_dir, "generic", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());

    NX_CHECK(state_client->request_state("instance_group", "Run") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(std::filesystem::exists(run_dir + "/instance_app/node7/resource.json"));
    NX_CHECK(!std::filesystem::exists(run_dir + "/instance_app/generic/resource.json"));

    // `/bin/true` exits on its own; wait until the manager stops reporting it
    // as running so the exit reaper has finished writing under the directory.
    for (int i = 0; i < 1000; ++i) {
        std::string state;
        static_cast<void>(manager.status(run_dir + "/instance_app/node7", state));
        if (state != "running") {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

void test_root_function_group() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateMachineFg");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("machinefg");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig machine;
    machine.name = "RootFG";
    machine.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
    machine.initial_state = "Startup";
    manifest.function_groups.push_back(machine);
    exec::AppSpec app;
    app.app = "platform_app";
    app.instance = "1";
    app.command = "/bin/true";
    app.function_group = "RootFG";
    app.reporting = false;
    exec::StateDependentStartupConfig config;
    config.state = "Startup";
    app.startup_configs.push_back(config);
    manifest.apps.push_back(app);

    exec::FunctionGroupRegistry registry(manifest);
    NX_CHECK(registry.is_machine_group(0));
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());

    // @scenario exec/state-client#RootFG Off remains rejected externally
    NX_CHECK(state_client->request_state("RootFG", "Off") ==
             nexigen::contracts::StateResult::InvalidTransition);
    NX_CHECK(registry.group_state(0) == "Off");
    NX_CHECK(state_client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Startup");

    state_client->shutdown_machine();
    NX_CHECK(registry.group_state(0) == "Off");
}

void test_access_control() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateAccess");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("access");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "auth_group";
    group.states = {"Off", "Run"};
    manifest.function_groups.push_back(group);
    manifest.function_group_port_mapping.push_back({"sm", "auth_group"});
    exec::AppSpec app;
    app.app = "auth_app";
    app.instance = "1";
    app.command = "/bin/true";
    app.function_group = "auth_group";
    app.reporting = false;
    exec::StateDependentStartupConfig config;
    config.state = "Run";
    app.startup_configs.push_back(config);
    manifest.apps.push_back(app);

    exec::FunctionGroupRegistry registry(manifest);
    NX_CHECK(registry.is_authorized("sm", "auth_group"));
    NX_CHECK(!registry.is_authorized("other", "auth_group"));
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());

    nexigen::contracts::StateCommand command{};
    std::snprintf(command.function_group, sizeof(command.function_group), "%s", "auth_group");
    std::snprintf(command.target_state, sizeof(command.target_state), "%s", "Run");
    NX_CHECK(state_client->execute(command) == nexigen::contracts::StateResult::AccessDenied);
    NX_CHECK(registry.group_state(0) == "Off");

    std::snprintf(command.requester_id, sizeof(command.requester_id), "%s", "other");
    NX_CHECK(state_client->execute(command) == nexigen::contracts::StateResult::AccessDenied);

    std::snprintf(command.requester_id, sizeof(command.requester_id), "%s", "sm");
    NX_CHECK(state_client->execute(command) == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Run");
}

void test_request_ids() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateRequestIds");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("request_ids");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "req_group";
    group.states = {"Off", "Run", "Parking"};
    manifest.function_groups.push_back(group);

    auto add_app = [&](const char* app_name, const char* state, bool reporting) {
        exec::AppSpec app;
        app.app = app_name;
        app.instance = "1";
        app.command = "/bin/sh";
        app.function_group = "req_group";
        app.reporting = reporting;
        exec::StateDependentStartupConfig config;
        config.state = state;
        config.args = {"-c", "exec sleep 60"};
        app.startup_configs.push_back(config);
        manifest.apps.push_back(std::move(app));
    };
    add_app("run_app", "Run", true);
    add_app("park_app", "Parking", false);

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());

    auto command = [](const char* target, std::uint64_t request_id) {
        nexigen::contracts::StateCommand cmd{};
        std::snprintf(cmd.function_group, sizeof(cmd.function_group), "%s", "req_group");
        std::snprintf(cmd.target_state, sizeof(cmd.target_state), "%s", target);
        std::snprintf(cmd.requester_id, sizeof(cmd.requester_id), "%s", "sm");
        cmd.request_id = request_id;
        return cmd;
    };

    NX_CHECK(state_client->execute(command("Run", 1)) ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(state_client->execute(command("Run", 1)) ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(state_client->execute(command("Run", 2)) ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(state_client->execute(command("Run", 1)) ==
             nexigen::contracts::StateResult::OperationCanceled);
    NX_CHECK(state_client->execute(command("Parking", 3)) ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Parking");
    NX_CHECK(state_client->execute(command("Parking", 2)) ==
             nexigen::contracts::StateResult::OperationCanceled);
    NX_CHECK(state_client->execute(command("Parking", 4)) ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(state_client->execute(command("Parking", 0)) ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(state_client->execute(command("Run", 5)) ==
             nexigen::contracts::StateResult::InProgress);
}

void test_update_state() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateUpdate");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("update");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig group;
    group.name = "update_group";
    group.states = {"Off", "Run", "Update"};
    manifest.function_groups.push_back(group);
    exec::AppSpec app;
    app.app = "update_app";
    app.instance = "1";
    app.command = "/bin/sh";
    app.function_group = "update_group";
    app.reporting = false;
    exec::StateDependentStartupConfig config;
    config.state = "Run";
    config.args = {"-c", "exec sleep 60"};
    app.startup_configs.push_back(config);
    manifest.apps.push_back(app);

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());

    auto command = [](const char* target) {
        nexigen::contracts::StateCommand cmd{};
        std::snprintf(cmd.function_group, sizeof(cmd.function_group), "%s", "update_group");
        std::snprintf(cmd.target_state, sizeof(cmd.target_state), "%s", target);
        return cmd;
    };
    const auto first = state_client->execute(command("Run"));
    NX_CHECK(first == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Run");
    NX_CHECK(state_client->execute(command("Update")) == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Update");
    NX_CHECK(state_client->execute(command("Run")) == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Run");
}

void test_group_switch_behavior() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/StateGroupSwitch");
    NX_CHECK(name.has_value());
    exec::ExecutionManager manager;
    StateClientTestRun run("group_switch");
    const std::string run_dir = run.run_dir();

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig adas{};
    adas.name = "ADAS";
    adas.states = {"Off", "Running", "Fallback"};
    manifest.function_groups.push_back(adas);
    exec::FunctionGroupConfig vehicle{};
    vehicle.name = "Vehicle";
    vehicle.states = {"Off", "Driving"};
    manifest.function_groups.push_back(vehicle);

    auto add_app = [&](const char* app_name, const char* group, std::vector<std::string> states) {
        exec::AppSpec app;
        app.app = app_name;
        app.instance = "1";
        app.command = "/bin/sh";
        app.function_group = group;
        app.reporting = false;
        for (const std::string& state : states) {
            exec::StateDependentStartupConfig config;
            config.state = state;
            config.args = {"-c", "exec sleep 60"};
            app.startup_configs.push_back(std::move(config));
        }
        manifest.apps.push_back(std::move(app));
    };
    add_app("adas_run", "ADAS", {"Running"});
    add_app("adas_fallback", "ADAS", {"Fallback"});
    add_app("adas_both", "ADAS", {"Running", "Fallback"});
    add_app("vehicle_app", "Vehicle", {"Driving"});

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    app::RunIdentity identity{"test", run_dir, "1", {}};
    run.track_manifest(manager, manifest, identity.instance_id);
    auto state_client =
        exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(state_client.has_value());
    if (!state_client) {
        return;
    }
    NX_CHECK(state_client->request_state("Vehicle", "Driving") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(app_running(manager, run_dir, "vehicle_app"));

    // @scenario exec/app-suite#Group switch starts its processes
    NX_CHECK(state_client->request_state("ADAS", "Running") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(app_running(manager, run_dir, "adas_run"));
    NX_CHECK(app_running(manager, run_dir, "adas_both"));
    NX_CHECK(!app_running(manager, run_dir, "adas_fallback"));
    const int both_pid = instance_pid(run_dir + "/adas_both/1");
    NX_CHECK(both_pid > 0);

    // @scenario exec/app-suite#Process unchanged between states keeps running
    NX_CHECK(state_client->request_state("ADAS", "Fallback") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(instance_pid(run_dir + "/adas_both/1") == both_pid);
    NX_CHECK(app_running(manager, run_dir, "adas_fallback"));
    NX_CHECK(!app_running(manager, run_dir, "adas_run"));

    // @scenario exec/app-suite#Group switch stops its processes
    NX_CHECK(state_client->request_state("ADAS", "Off") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(!app_running(manager, run_dir, "adas_both"));
    NX_CHECK(!app_running(manager, run_dir, "adas_fallback"));
    NX_CHECK(app_running(manager, run_dir, "vehicle_app"));
}

void publish_ready_time_base(nexigen::chrono::time_base_access::TimeBaseSegment& segment) {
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

void test_time_base_and_rootfg_gates() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }

    // --- Control-host time-base dependency gate.
    {
        const auto name = com::ServiceName::create("Nexigen/Test/StateTimeBaseGate");
        NX_CHECK(name.has_value());
        exec::SuiteManifest manifest;
        exec::FunctionGroupConfig group;
        group.name = "tb_group";
        group.states = {"Off", "Run"};
        manifest.function_groups.push_back(group);
        manifest.time_base_process = "chronod";
        manifest.time_base_segment =
            "/nexigen-state-client-tb-" + std::to_string(static_cast<long>(::getpid()));
        auto segment = nexigen::chrono::time_base_access::TimeBaseSegment::create(
            manifest.time_base_segment, 1U);
        NX_CHECK(segment.has_value());
        if (!segment.has_value()) {
            return;
        }

        exec::AppSpec chronod;
        chronod.app = "chronod";
        chronod.instance = "1";
        chronod.command = "/bin/true";
        chronod.function_group = "tb_group";
        chronod.reporting = true;
        exec::StateDependentStartupConfig chronod_config;
        chronod_config.state = "Run";
        chronod.startup_configs.push_back(chronod_config);
        manifest.apps.push_back(chronod);

        exec::AppSpec recd;
        recd.app = "recd";
        recd.instance = "1";
        recd.command = "/bin/true";
        recd.function_group = "tb_group";
        recd.reporting = false;
        exec::StateDependentStartupConfig recd_config;
        recd_config.state = "Run";
        recd_config.dependencies.push_back({"chronod", exec::ProcessState::Running});
        recd.startup_configs.push_back(recd_config);
        manifest.apps.push_back(recd);

        exec::FunctionGroupRegistry registry(manifest);
        exec::ExecutionStateTracker tracker;
        exec::ExecutionManager manager;
        const std::string root =
            "/tmp/opencode/state_tb_gate_" + std::to_string(static_cast<long>(::getpid()));
        std::error_code error;
        std::filesystem::create_directories(root, error);
        app::RunIdentity identity{"test", root, "1", {}};
        auto client =
            exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
        NX_CHECK(client.has_value());
        if (!client.has_value()) {
            return;
        }
        std::vector<std::string> started;
        client->set_process_handlers(
            [&](std::string_view app, std::string_view) -> core::Status {
                started.emplace_back(app);
                if (app == "chronod") {
                    static_cast<void>(
                        tracker.report_execution_state(app, nexigen::contracts::AppState::Running));
                }
                return {};
            },
            [](std::string_view, std::string_view) { return core::Status{}; });

        // chronod becomes Running, but recd waits for the time-base segment.
        // @scenario exec/state-client#Dependent waits for published time base
        NX_CHECK(client->request_state("tb_group", "Run") ==
                 nexigen::contracts::StateResult::InProgress);
        NX_CHECK(tracker.process_state("chronod") == exec::ProcessState::Running);
        NX_CHECK(started.size() == 1U && started.front() == "chronod");
        NX_CHECK(client->request_state("tb_group", "Run") ==
                 nexigen::contracts::StateResult::InProgress);
        NX_CHECK(started.size() == 1U);

        publish_ready_time_base(*segment);
        // @scenario exec/state-client#Dependent launches after time base is ready
        NX_CHECK(client->request_state("tb_group", "Run") ==
                 nexigen::contracts::StateResult::Success);
        NX_CHECK(started.size() == 2U && started[1] == "recd");
        NX_CHECK(registry.group_state(0) == "Run");
        std::filesystem::remove_all(root, error);
    }

    // --- RootFG Run gate for non-RootFG groups.
    {
        const auto name = com::ServiceName::create("Nexigen/Test/StateRootRunGate");
        NX_CHECK(name.has_value());
        exec::SuiteManifest manifest;
        exec::FunctionGroupConfig root;
        root.name = "RootFG";
        root.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
        root.initial_state = "Off";
        manifest.function_groups.push_back(root);
        exec::FunctionGroupConfig group;
        group.name = "app_group";
        group.states = {"Off", "Active"};
        group.initial_state = "Off";
        manifest.function_groups.push_back(group);
        exec::AppSpec app;
        app.app = "app";
        app.instance = "1";
        app.command = "/bin/true";
        app.function_group = "app_group";
        app.reporting = false;
        exec::StateDependentStartupConfig config;
        config.state = "Active";
        app.startup_configs.push_back(config);
        manifest.apps.push_back(app);

        exec::FunctionGroupRegistry registry(manifest);
        exec::ExecutionManager manager;
        app::RunIdentity identity{"test", "/tmp/opencode", "1", {}};
        auto client = exec::StateClient::create(*node, *name, registry, manager, identity);
        NX_CHECK(client.has_value());
        if (!client.has_value()) {
            return;
        }
        client->set_process_handlers(
            [](std::string_view, std::string_view) { return core::Status{}; },
            [](std::string_view, std::string_view) { return core::Status{}; });

        // @scenario exec/state-client#Application group transition before RootFG Run is rejected
        // @scenario exec/root-function-group#Application group waits for RootFG Run
        NX_CHECK(client->request_state("app_group", "Active") ==
                 nexigen::contracts::StateResult::InvalidTransition);
        NX_CHECK(registry.group_state(1) == "Off");
        NX_CHECK(client->request_state("RootFG", "Run") ==
                 nexigen::contracts::StateResult::Success);
        NX_CHECK(registry.group_state(0) == "Run");
        // @scenario exec/state-client#Application group transition after RootFG Run is accepted
        // @scenario exec/root-function-group#RootFG Run permits application start
        NX_CHECK(client->request_state("app_group", "Active") ==
                 nexigen::contracts::StateResult::Success);
        NX_CHECK(registry.group_state(1) == "Active");
    }
}

/// RootFG foundation processes are ordinary apps: dependencies order their
/// launch, the time-base gate delays the dependent, Startup confirms only
/// after all report ready, and identical configs survive consecutive RootFG
/// states until a state without a configuration stops them.
void test_rootfg_foundation_launch_and_lifetime() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string suffix = std::to_string(static_cast<long>(::getpid()));
    const auto name = com::ServiceName::create(("Nexigen/Test/RootFgFoundation" + suffix).c_str());
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }

    exec::SuiteManifest manifest;
    exec::FunctionGroupConfig root;
    root.name = "RootFG";
    root.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
    root.initial_state = "Startup";
    manifest.function_groups.push_back(root);
    manifest.time_base_process = "chronod";
    manifest.time_base_segment = "/nexigen-rootfg-foundation-" + suffix;
    auto segment =
        nexigen::chrono::time_base_access::TimeBaseSegment::create(manifest.time_base_segment, 1U);
    NX_CHECK(segment.has_value());
    if (!segment.has_value()) {
        return;
    }

    const auto add_foundation = [&](const char* app_name,
                                    std::vector<exec::ExecutionDependency> dependencies) {
        exec::AppSpec app;
        app.app = app_name;
        app.instance = "1";
        app.command = "/bin/true";
        app.function_group = "RootFG";
        app.reporting = true;
        app.type = exec::ProcessType::Daemon;
        app.impact = exec::ImpactOnAppSuiteOperability::Not_impact;
        for (const char* state : {"Startup", "Verify", "Run", "Shutdown"}) {
            exec::StateDependentStartupConfig config;
            config.state = state;
            config.dependencies = dependencies;
            config.startup_timeout_ms = 500;
            app.startup_configs.push_back(std::move(config));
        }
        manifest.apps.push_back(std::move(app));
    };
    add_foundation("chronod", {});
    add_foundation("recd", {{"chronod", exec::ProcessState::Running}});
    add_foundation("sm", {{"recd", exec::ProcessState::Running}});
    add_foundation("phmd", {{"recd", exec::ProcessState::Running}});

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    exec::ExecutionManager manager;
    const std::string run_dir = make_unique_run_dir("rootfg_foundation");
    app::RunIdentity identity{"test", run_dir, "1", {}};
    auto client = exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(client.has_value());
    if (!client.has_value()) {
        remove_test_dir(run_dir);
        return;
    }
    std::vector<std::string> started;
    std::vector<std::string> stopped;
    client->set_process_handlers(
        [&](std::string_view app, std::string_view) -> core::Status {
            started.emplace_back(app);
            return {};
        },
        [&](std::string_view app, std::string_view) -> core::Status {
            stopped.emplace_back(app);
            return {};
        });

    // Startup launches only the dependency-free chronod first.
    NX_CHECK(client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::InProgress);
    // @scenario exec/root-function-group#Dependencies order the foundation
    NX_CHECK(started.size() == 1U && started.front() == "chronod");

    // chronod Running is not enough: recd also waits for the published base.
    NX_CHECK(tracker.report_execution_state("chronod", nexigen::contracts::AppState::Running));
    NX_CHECK(client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::InProgress);
    // @scenario exec/root-function-group#Time-base readiness gates dependents
    NX_CHECK(started.size() == 1U && started.front() == "chronod");

    publish_ready_time_base(*segment);
    NX_CHECK(client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(started.size() == 2U && started[1] == "recd");

    NX_CHECK(tracker.report_execution_state("recd", nexigen::contracts::AppState::Running));
    NX_CHECK(client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(started.size() == 4U && started[2] == "sm" && started[3] == "phmd");

    NX_CHECK(tracker.report_execution_state("sm", nexigen::contracts::AppState::Running));
    NX_CHECK(client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(tracker.report_execution_state("phmd", nexigen::contracts::AppState::Running));
    // @scenario exec/root-function-group#All foundation processes ready confirms Startup
    NX_CHECK(client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Startup");

    // Identical startup configs keep the foundation alive across RootFG states.
    for (const char* state : {"Verify", "Run", "Shutdown"}) {
        NX_CHECK(client->request_state("RootFG", state) ==
                 nexigen::contracts::StateResult::Success);
        NX_CHECK(registry.group_state(0) == state);
    }
    // @scenario exec/root-function-group#Foundation survives consecutive RootFG states
    NX_CHECK(stopped.empty());
    NX_CHECK(started.size() == 4U);

    // A state where the foundation has no configuration stops them.
    NX_CHECK(client->request_state("RootFG", "Restart") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0) == "Restart");
    NX_CHECK(stopped.size() == 4U);
    remove_test_dir(run_dir);
}

} // namespace

int main() {
    test_state_client();
    test_run_confirmation();
    test_state_transitions();
    test_transition_undefined();
    test_transition_timeout();
    test_transition_cancellation();
    test_dependency_order();
    test_readiness_dependency();
    test_reverse_termination_order();
    test_daemon_exit_detection();
    test_termination_timeout();
    test_process_handlers();
    test_instance_directory_uses_manifest_instance();
    test_root_function_group();
    test_access_control();
    test_request_ids();
    test_update_state();
    test_group_switch_behavior();
    test_time_base_and_rootfg_gates();
    test_rootfg_foundation_launch_and_lifetime();
    NX_CHECK(count_processes_with_state_client_run() == 0);
    std::printf("TOTAL %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
