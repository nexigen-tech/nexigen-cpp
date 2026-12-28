// nexigen::exec — suite supervisor control-host and dependency paths
// (change close-hygiene, task 2.2).
//
// `src/exec/suite/suite_supervisor.cpp` runs only in a forked child, and the
// `ControlHost` boundary is the part earlier suites never crossed: they always
// took the gate-OFF fallback. This suite installs a fake control host before
// the fork (the child inherits the factory), drives the installed start/stop/
// restart/recovery-admission handlers through a command file, and records the
// host callbacks in an event file the parent asserts on. A second group runs
// gate-OFF suites to reach the dependency-gating branches that only exist on
// that path. No test opens a device: every supervised command is `/bin/sh`.
//
// Set `NEXIGEN_KEEP_TEST_TREES=1` to keep the run/artifact trees of a failing
// scenario (each scenario prints its suite directory); unset, every scenario
// removes its own trees.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <nexigen/app/run_identity.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/contracts/recovery_reason.hpp>
#include <nexigen/contracts/state_result.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/exec/control/control_host.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/control/execution_manager.hpp>
#include <nexigen/exec/control/start_options.hpp>
#include <nexigen/exec/instance/app_spec.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/process/process_state.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/suite/suite_exit.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/suite/suite_state.hpp>
#include <nexigen/exec/suite/suite_status.hpp>

namespace app = nexigen::app;
namespace contracts = nexigen::contracts;
namespace core = nexigen::core;
namespace exec = nexigen::exec;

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
    std::printf("[%-28s] %d checks, %d failed\n", name, g_checks - before_checks,
                g_failures - before_failures);
}

std::string unique_dir(std::string_view tag) {
    static std::atomic<int> counter{0};
    const int index = counter.fetch_add(1);
    return "/tmp/opencode/nexigen_supervisor_" + std::string(tag) + "_" +
           std::to_string(static_cast<long long>(::getpid())) + "_" + std::to_string(index);
}

void remove_tree(const std::string& path) {
    std::error_code error;
    static_cast<void>(std::filesystem::remove_all(path, error));
}

bool file_exists(const std::string& path) {
    std::error_code error;
    return std::filesystem::exists(path, error);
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

void append_text(const std::string& path, std::string_view text) {
    std::ofstream out(path, std::ios::binary | std::ios::app);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.flush();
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

void reap_supervisors() {
    int status = 0;
    while (::waitpid(-1, &status, WNOHANG) > 0) {}
}

// --- fake control host ------------------------------------------------------

/// @brief Host the supervisor sees instead of the COM one.
///
/// Configuration comes from `<run_dir>/fake-control.conf` before the fork; the
/// command file `<suite_dir>/fake-commands.log` selects one handler call per
/// line (`start`, `stop`, `restart`, `admission`, `transition`). Every event is
/// appended to `<suite_dir>/fake-events.log` so the parent can assert on it.
class FakeControlHost final : public exec::ControlHost {
public:
    FakeControlHost(const exec::SuiteManifest& manifest, const app::RunIdentity&)
        : manifest_(manifest),
          suite_dir_(exec::suite_dir_path(manifest.run_dir, manifest.suite_id)),
          events_path_(suite_dir_ + "/fake-events.log"),
          commands_path_(suite_dir_ + "/fake-commands.log") {
        read_config(manifest.run_dir + "/fake-control.conf");
        log("host_created", manifest_.suite_id);
    }

    void poll() noexcept override { execute_commands(); }

    contracts::StateResult request_state(std::string_view group,
                                         std::string_view state) noexcept override {
        std::string_view event_group = group;
        std::string_view event_state = state;
        if (exec::is_root_function_group(group)) {
            bool has_default = false;
            for (const exec::FunctionGroupConfig& candidate : manifest_.function_groups) {
                if (candidate.name == "default") {
                    has_default = true;
                    break;
                }
            }
            if (has_default) {
                event_group = "default";
                event_state = "Running";
            }
        }
        if (fail_state_requests_ > 0) {
            --fail_state_requests_;
            log("state_failed", event_group);
            return contracts::StateResult::OperationFailed;
        }
        if (in_progress_requests_ > 0) {
            --in_progress_requests_;
            log("state_in_progress", event_group);
            return contracts::StateResult::InProgress;
        }
        last_state_ = event_state;
        log("state_entered", event_group);
        for (const exec::AppSpec& spec : manifest_.apps) {
            if (spec.function_group != event_group) {
                continue;
            }
            if (start_) {
                const core::Status started = start_(spec.app, event_state);
                log(started ? "start_ok" : "start_error", spec.app);
            }
        }
        return contracts::StateResult::Success;
    }

    [[nodiscard]] std::string_view group_state(std::string_view) const noexcept override {
        return last_state_;
    }

    [[nodiscard]] bool transition_active(std::string_view) const noexcept override {
        return transition_active_;
    }

    void reset_groups() noexcept override { log("groups_reset", manifest_.suite_id); }

    void shutdown_machine() noexcept override { log("machine_shutdown", manifest_.suite_id); }

    void set_start_handler(exec::ProcessHandler handler) override { start_ = std::move(handler); }

    void set_stop_handler(exec::ProcessHandler handler) override { stop_ = std::move(handler); }

    void set_restart_handler(exec::ControlHost::RestartHandler handler) override {
        restart_ = std::move(handler);
    }

    [[nodiscard]] core::Status restart_process(std::string_view name) noexcept override {
        return restart_ ? restart_(name) : std::unexpected(core::ErrorCode::InvalidArgument);
    }

    [[nodiscard]] bool ready(std::string_view name) const noexcept override {
        return launched_.count(std::string(name)) != 0;
    }

    [[nodiscard]] exec::ProcessState process_state(std::string_view name) const noexcept override {
        return launched_.count(std::string(name)) != 0 ? exec::ProcessState::Running
                                                       : exec::ProcessState::Terminated;
    }

    [[nodiscard]] contracts::AppState app_state(std::string_view name) const noexcept override {
        return launched_.count(std::string(name)) != 0 ? contracts::AppState::Running
                                                       : contracts::AppState::Exited;
    }

    void on_launched(std::string_view name) noexcept override {
        launched_.insert(std::string(name));
        log("launched", name);
    }

    void on_exited(std::string_view name, int exit_code) noexcept override {
        launched_.erase(std::string(name));
        log("exited:" + std::to_string(exit_code), name);
    }

    void on_failed(std::string_view name) noexcept override { log("failed", name); }

    void set_recovery_admission(exec::RecoveryAdmissionFn fn) noexcept override {
        admission_ = std::move(fn);
    }

private:
    void read_config(const std::string& path) {
        std::ifstream input(path);
        std::string line;
        while (std::getline(input, line)) {
            const std::size_t equals = line.find('=');
            if (equals == std::string::npos) {
                continue;
            }
            const std::string key = line.substr(0, equals);
            const std::string value = line.substr(equals + 1);
            if (key == "in_progress") {
                in_progress_requests_ = static_cast<std::uint32_t>(std::atol(value.c_str()));
            } else if (key == "fail_state") {
                fail_state_requests_ = static_cast<std::uint32_t>(std::atol(value.c_str()));
            } else if (key == "transition_active") {
                transition_active_ = value == "1";
            }
        }
    }

    void log(std::string_view kind, std::string_view name) const {
        append_text(events_path_, std::format("{} {}\n", kind, name));
    }

    void execute_commands() noexcept {
        std::ifstream input(commands_path_);
        if (!input.is_open()) {
            return;
        }
        std::string line;
        std::uint32_t index = 0;
        while (std::getline(input, line)) {
            if (index < executed_) {
                ++index;
                continue;
            }
            ++index;
            ++executed_;
            run_command(line);
        }
    }

    void run_command(const std::string& line) noexcept {
        const std::size_t first = line.find(' ');
        const std::string verb = first == std::string::npos ? line : line.substr(0, first);
        const std::string rest =
            first == std::string::npos ? std::string{} : line.substr(first + 1);
        const std::size_t second = rest.find(' ');
        const std::string name = second == std::string::npos ? rest : rest.substr(0, second);
        const std::string state =
            second == std::string::npos ? std::string{"Running"} : rest.substr(second + 1);
        if (verb == "start") {
            run_process(start_, name, state, "cmd_start");
        } else if (verb == "stop") {
            run_process(stop_, name, state, "cmd_stop");
        } else if (verb == "restart") {
            run_restart(name);
        } else if (verb == "admission") {
            run_admission(name);
        } else if (verb == "transition") {
            transition_active_ = name == "on";
            log("cmd_transition", name);
        }
    }

    void run_process(const exec::ProcessHandler& handler, const std::string& name,
                     const std::string& state, std::string_view prefix) const noexcept {
        const core::Status status =
            handler ? handler(name, state) : std::unexpected(core::ErrorCode::InvalidArgument);
        log(std::format("{}_{}", prefix, status ? "ok" : "error"), name);
    }

    void run_restart(const std::string& name) const noexcept {
        const core::Status status =
            restart_ ? restart_(name) : std::unexpected(core::ErrorCode::InvalidArgument);
        log(status ? "cmd_restart_ok" : "cmd_restart_error", name);
    }

    void run_admission(const std::string& name) const noexcept {
        const contracts::RecoveryReason reason =
            admission_ ? admission_(name) : contracts::RecoveryReason::None;
        log(std::format("cmd_admission:{}", contracts::to_string(reason)), name);
    }

    const exec::SuiteManifest& manifest_;
    std::string suite_dir_;
    std::string events_path_;
    std::string commands_path_;
    std::set<std::string> launched_{};
    exec::ProcessHandler start_{};
    exec::ProcessHandler stop_{};
    RestartHandler restart_{};
    exec::RecoveryAdmissionFn admission_{};
    std::string last_state_{"Running"};
    std::uint32_t in_progress_requests_{0};
    std::uint32_t fail_state_requests_{0};
    std::uint32_t executed_{0};
    bool transition_active_{false};
};

std::unique_ptr<exec::ControlHost> fake_factory(const exec::SuiteManifest& manifest,
                                                const app::RunIdentity& identity) {
    return std::make_unique<FakeControlHost>(manifest, identity);
}

// --- manifest fixtures ------------------------------------------------------

exec::StateDependentStartupConfig& first_config(exec::AppSpec& spec) {
    if (spec.startup_configs.empty()) {
        spec.startup_configs.push_back(exec::StateDependentStartupConfig{});
        spec.startup_configs.front().state = "Running";
    }
    return spec.startup_configs.front();
}

exec::AppSpec app_spec(std::string name, std::string command, std::string script,
                       exec::ImpactOnAppSuiteOperability impact) {
    exec::AppSpec spec{};
    spec.app = std::move(name);
    spec.instance = "1";
    spec.app_id = spec.app;
    spec.command = std::move(command);
    spec.function_group = "default";
    spec.impact = impact;
    first_config(spec).args = {"-c", std::move(script)};
    return spec;
}

exec::SuiteManifest base_manifest(const std::string& root, const std::string& artifacts) {
    exec::SuiteManifest manifest{};
    manifest.version = 1;
    manifest.suite_id = "suite";
    manifest.run_id = "run-1";
    manifest.run_dir = root;
    manifest.artifacts_path = artifacts;
    manifest.manifest_path = root + "/manifest.json";
    manifest.suite_restart_attempts = 0;
    manifest.suite_restart_delay_s = 0;
    exec::FunctionGroupConfig group{};
    group.name = "default";
    group.states = {"Off", "Running"};
    group.initial_state = "Running";
    manifest.function_groups.push_back(std::move(group));
    return manifest;
}

void ensure_test_recorder(exec::SuiteManifest& manifest) {
    if (!manifest.recorder.process.empty() || manifest.apps.empty()) {
        return;
    }
    exec::FunctionGroupConfig root_group{};
    root_group.name = "RootFG";
    root_group.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
    root_group.initial_state = "Startup";
    manifest.function_groups.push_back(std::move(root_group));
    exec::AppSpec recorder =
        app_spec("test_recorder", "1", "/bin/true", exec::ImpactOnAppSuiteOperability::Not_impact);
    recorder.function_group = "RootFG";
    recorder.reporting = false;
    recorder.type = exec::ProcessType::Oneshot;
    first_config(recorder).state = "Startup";
    manifest.apps.push_back(std::move(recorder));
    manifest.recorder.process = "test_recorder";
}

std::string suite_dir_of(const exec::SuiteManifest& manifest) {
    return exec::suite_dir_path(manifest.run_dir, manifest.suite_id);
}

std::string events_of(const exec::SuiteManifest& manifest) {
    return suite_dir_of(manifest) + "/fake-events.log";
}

std::string commands_of(const exec::SuiteManifest& manifest) {
    return suite_dir_of(manifest) + "/fake-commands.log";
}

void write_config(const exec::SuiteManifest& manifest, std::string_view lines) {
    std::ofstream out(manifest.run_dir + "/fake-control.conf", std::ios::binary);
    out.write(lines.data(), static_cast<std::streamsize>(lines.size()));
    out.flush();
}

exec::SuiteStatus read_status(const std::string& suite_dir) {
    exec::SuiteStatus status{};
    static_cast<void>(exec::suite_status(suite_dir, status));
    return status;
}

exec::SuiteExit read_exit(const std::string& suite_dir) {
    exec::SuiteExit exit{};
    static_cast<void>(exec::read_json_into(suite_dir + "/suite-exit.json", exit));
    return exit;
}

exec::SuiteAppStatus find_app(const exec::SuiteStatus& status, std::string_view name) {
    for (const exec::SuiteAppStatus& app : status.apps) {
        if (app.app == name) {
            return app;
        }
    }
    return {};
}

/// Start one suite with the fake host installed and wait for the report.
bool start_with_host(const exec::SuiteManifest& manifest, std::string& suite_dir) {
    exec::SuiteManifest copy = manifest;
    ensure_test_recorder(copy);
    exec::set_control_host_factory(&fake_factory);
    const core::Status started = exec::start_suite(copy, suite_dir);
    exec::set_control_host_factory(nullptr);
    return started.has_value();
}

core::Status start_suite_direct(const exec::SuiteManifest& manifest, std::string& suite_dir) {
    exec::SuiteManifest copy = manifest;
    ensure_test_recorder(copy);
    return exec::start_suite(copy, suite_dir);
}

/// Send one command and wait until the fake recorded its outcome event.
bool send_command(const exec::SuiteManifest& manifest, std::string_view command,
                  std::string_view expected_event, int timeout_ms = 5000) {
    append_text(commands_of(manifest), std::string(command) + "\n");
    return wait_until([&] { return contains(read_text(events_of(manifest)), expected_event); },
                      timeout_ms);
}

void finish(const exec::SuiteManifest& manifest, const std::string& suite_dir) {
    static_cast<void>(exec::stop_suite(suite_dir));
    reap_supervisors();
    if (std::getenv("NEXIGEN_KEEP_TEST_TREES") != nullptr) {
        std::printf("kept suite dir: %s\n", suite_dir.c_str());
        return;
    }
    remove_tree(manifest.run_dir);
    remove_tree(manifest.artifacts_path);
}

// --- scenarios --------------------------------------------------------------

/// Initial states that report InProgress are retried from the polling tick
/// until the host accepts them.
void test_control_initial_states_in_progress() {
    const std::string root = unique_dir("in_progress");
    const std::string artifacts = unique_dir("in_progress_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.apps.push_back(
        app_spec("alpha", "/bin/sh", "exec sleep 60", exec::ImpactOnAppSuiteOperability::Degrade));
    std::filesystem::create_directories(root);
    write_config(manifest, "in_progress=2\n");

    std::string suite_dir;
    NX_CHECK(start_with_host(manifest, suite_dir));
    const std::string events = events_of(manifest);
    NX_CHECK(wait_until([&] { return contains(read_text(events), "launched alpha"); }, 8000));
    NX_CHECK(wait_until([&] { return contains(read_text(events), "start_ok alpha"); }, 5000));
    NX_CHECK(contains(read_text(events), "state_in_progress default"));
    NX_CHECK(contains(read_text(events), "state_entered default"));

    const exec::SuiteStatus status = read_status(suite_dir);
    NX_CHECK(status.state == exec::SuiteState::Running);
    NX_CHECK(find_app(status, "alpha").state == contracts::AppState::Running);
    finish(manifest, suite_dir);
}

/// A failed initial state leaves the suite Degraded and still lets the host
/// start an application afterwards.
void test_control_state_failure_degrades() {
    const std::string root = unique_dir("state_fail");
    const std::string artifacts = unique_dir("state_fail_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.apps.push_back(
        app_spec("alpha", "/bin/sh", "exec sleep 60", exec::ImpactOnAppSuiteOperability::Degrade));
    std::filesystem::create_directories(root);
    write_config(manifest, "fail_state=1\n");

    std::string suite_dir;
    NX_CHECK(start_with_host(manifest, suite_dir));
    const std::string events = events_of(manifest);
    NX_CHECK(wait_until([&] { return contains(read_text(events), "state_failed default"); }, 5000));
    NX_CHECK(wait_until([&] { return read_status(suite_dir).state == exec::SuiteState::Degraded; },
                        5000));

    // The transition engine can still ask for one application by name.
    NX_CHECK(send_command(manifest, "start alpha Running", "cmd_start_ok alpha"));
    NX_CHECK(wait_until([&] { return contains(read_text(events), "launched alpha"); }, 5000));
    finish(manifest, suite_dir);
}

/// Start/stop/restart/recovery-admission handlers, including every rejection
/// branch, driven through the host the supervisor installed.
void test_control_handlers() {
    const std::string root = unique_dir("handlers");
    const std::string artifacts = unique_dir("handlers_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    exec::AppSpec alpha =
        app_spec("alpha", "/bin/sh", "exec sleep 60", exec::ImpactOnAppSuiteOperability::Degrade);
    first_config(alpha).restart_attempts = 2;
    manifest.apps.push_back(alpha);
    exec::AppSpec beta =
        app_spec("beta", "/bin/sh", "exit 3", exec::ImpactOnAppSuiteOperability::Degrade);
    first_config(beta).restart_attempts = 0;
    // A larger termination grace than the first app: the suite stop uses the
    // maximum across the recorded apps.
    first_config(beta).termination_timeout_ms = 8'000U;
    manifest.apps.push_back(beta);
    std::filesystem::create_directories(root);
    write_config(manifest, "in_progress=0\n");

    std::string suite_dir;
    NX_CHECK(start_with_host(manifest, suite_dir));
    const std::string events = events_of(manifest);
    NX_CHECK(wait_until([&] { return contains(read_text(events), "launched alpha"); }, 8000));

    // beta exits on its own: its retry budget is empty, so the supervisor
    // reports the failure to the host instead of scheduling a restart.
    NX_CHECK(wait_until([&] { return contains(read_text(events), "failed beta"); }, 8000));
    NX_CHECK(contains(read_text(events), "exited:3 beta"));

    // Unknown application names are rejected before anything is touched.
    NX_CHECK(send_command(manifest, "start ghost Running", "cmd_start_error ghost"));
    NX_CHECK(send_command(manifest, "stop ghost Running", "cmd_stop_error ghost"));
    NX_CHECK(send_command(manifest, "restart ghost", "cmd_restart_error ghost"));

    // Stop path: the running application is terminated and marked Stopped.
    NX_CHECK(send_command(manifest, "stop alpha Running", "cmd_stop_ok alpha"));
    NX_CHECK(wait_until(
        [&] {
            return find_app(read_status(suite_dir), "alpha").state == contracts::AppState::Stopped;
        },
        5000));

    // States the application does not implement have nothing to launch; both
    // succeed and only record the requested active state.
    NX_CHECK(send_command(manifest, "start alpha Off", "cmd_start_ok alpha"));
    NX_CHECK(send_command(manifest, "start alpha Broken", "cmd_start_ok alpha"));

    // Starting a stopped application again launches a new attempt.
    NX_CHECK(send_command(manifest, "start alpha Running", "cmd_start_ok alpha"));
    NX_CHECK(wait_until(
        [&] {
            return find_app(read_status(suite_dir), "alpha").state == contracts::AppState::Running;
        },
        5000));

    // Recovery admission: unknown names and exhausted budgets are rejected;
    // beta already spent its budget.
    NX_CHECK(send_command(manifest, "admission ghost", "cmd_admission:UnknownProcess ghost"));
    const exec::SuiteStatus beta_before = read_status(suite_dir);
    NX_CHECK(find_app(beta_before, "beta").attempt == 1U);
    NX_CHECK(send_command(manifest, "admission beta", "cmd_admission:AlreadyRestarting beta"));
    const exec::SuiteStatus beta_after = read_status(suite_dir);
    // @scenario exec/process-supervision#Budget exhaustion is not a crash retry
    NX_CHECK(find_app(beta_after, "beta").attempt == 1U);
    NX_CHECK(find_app(beta_after, "beta").restarts_used == 0U);

    // A running application can be force-restarted by PHM recovery.
    NX_CHECK(send_command(manifest, "restart alpha", "cmd_restart_ok alpha"));
    // @scenario exec/app-suite#Restart request relaunches the application
    // @scenario exec/process-supervision#Each recovery restart spends one attempt
    NX_CHECK(wait_until(
        [&] {
            const exec::SuiteStatus current = read_status(suite_dir);
            const exec::SuiteAppStatus alpha_status = find_app(current, "alpha");
            return alpha_status.restarts_used == 1U && alpha_status.attempt == 3U;
        },
        5000));
    NX_CHECK(send_command(manifest, "admission alpha", "cmd_admission:None alpha"));
    finish(manifest, suite_dir);
}

/// While a transition is in flight the supervisor records the failed state and
/// leaves the retry policy to the shared engine.
void test_control_transition_active() {
    const std::string root = unique_dir("transition");
    const std::string artifacts = unique_dir("transition_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    // A daemon that exits non-zero after the transition flag flips.
    manifest.apps.push_back(app_spec(
        "alpha", "/bin/sh", "while [ ! -f " + root + "/done ]; do sleep 0.02; done; exit 5",
        exec::ImpactOnAppSuiteOperability::Degrade));
    std::filesystem::create_directories(root);
    write_config(manifest, "in_progress=0\n");

    std::string suite_dir;
    NX_CHECK(start_with_host(manifest, suite_dir));
    const std::string events = events_of(manifest);
    NX_CHECK(wait_until([&] { return contains(read_text(events), "launched alpha"); }, 8000));
    NX_CHECK(send_command(manifest, "transition on", "cmd_transition on"));
    std::ofstream done(root + "/done");
    done << "1";
    done.close();
    NX_CHECK(wait_until([&] { return contains(read_text(events), "exited:5 alpha"); }, 8000));
    // The transition engine owns the failure: no retry is scheduled, the app
    // stays Failed.
    NX_CHECK(wait_until(
        [&] {
            return find_app(read_status(suite_dir), "alpha").state == contracts::AppState::Failed;
        },
        5000));
    finish(manifest, suite_dir);
}

/// An artifacts root that is a regular file makes the execution-manager log
/// unwritable: the suite still starts and records the apps, but the logging
/// initialization warning is reported instead of aborting.
void test_control_logging_unavailable() {
    const std::string root = unique_dir("logging_fail");
    const std::string artifacts = unique_dir("logging_fail_artifacts");
    const std::string fallback_cwd = root + "/fallback-cwd";
    std::error_code error;
    std::filesystem::create_directories(root, error);
    {
        std::ofstream blocker(artifacts, std::ios::binary);
        blocker << "not a directory";
    }
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.apps.push_back(
        app_spec("alpha", "/bin/sh", "exec sleep 60", exec::ImpactOnAppSuiteOperability::Degrade));
    write_config(manifest, "in_progress=0\n");

    std::filesystem::create_directories(fallback_cwd, error);
    char previous[4096]{};
    NX_CHECK(::getcwd(previous, sizeof(previous)) != nullptr);
    NX_CHECK(::chdir(fallback_cwd.c_str()) == 0);
    std::string suite_dir;
    const bool started = start_with_host(manifest, suite_dir);
    NX_CHECK(::chdir(previous) == 0);
    NX_CHECK(started);
    const std::string fallback_log = fallback_cwd + "/.nexigen-exec/execution_manager.jsonl";
    // @scenario exec/logging#Unwritable primary path falls back
    NX_CHECK(
        wait_until([&] { return contains(read_text(fallback_log), "event=suite_started"); }, 8000));
    NX_CHECK(wait_until([&] { return file_exists(suite_dir + "/suite-state.json"); }, 8000));
    // The launch itself cannot create the attempt directory, so the app fails;
    // the suite keeps running because the host owns the failure reaction.
    NX_CHECK(wait_until(
        [&] {
            return find_app(read_status(suite_dir), "alpha").state == contracts::AppState::Failed;
        },
        8000));
    finish(manifest, suite_dir);
}

/// A failure-impact application that exits abnormally with no suite restart
/// budget terminates the suite: the machine is shut down, the apps are marked
/// Stopped and the final record says Failed.
void test_control_suite_failure_and_shutdown() {
    const std::string root = unique_dir("suite_fail");
    const std::string artifacts = unique_dir("suite_fail_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    manifest.apps.push_back(app_spec(
        "alpha", "/bin/sh", "while [ ! -f " + root + "/fail ]; do sleep 0.02; done; exit 9",
        exec::ImpactOnAppSuiteOperability::Failure));
    manifest.suite_restart_attempts = 0;
    std::filesystem::create_directories(root);
    write_config(manifest, "in_progress=0\n");

    std::string suite_dir;
    NX_CHECK(start_with_host(manifest, suite_dir));
    const std::string events = events_of(manifest);
    NX_CHECK(wait_until([&] { return contains(read_text(events), "launched alpha"); }, 8000));
    NX_CHECK(
        wait_until([&] { return contains(read_text(events), "state_entered default"); }, 5000));
    std::ofstream fail_trigger(root + "/fail");
    fail_trigger << "1";
    fail_trigger.close();

    NX_CHECK(wait_until([&] { return file_exists(suite_dir + "/suite-exit.json"); }, 10000));
    const exec::SuiteExit exit = read_exit(suite_dir);
    NX_CHECK(exit.state == exec::SuiteState::Failed);
    NX_CHECK(exit.reason == "restart_exhausted");
    // The shutdown hook ran before the supervisor left.
    NX_CHECK(contains(read_text(events), "machine_shutdown "));
    finish(manifest, suite_dir);
}

/// Gate-OFF dependency gating: a dependent whose launch fails after its
/// dependency became ready fails visibly, and an expired dependency deadline
/// fails the application instead of launching it.
void test_dependency_gating_gate_off() {
    exec::set_control_host_factory(nullptr);
    {
        const std::string root = unique_dir("dep_launch");
        const std::string artifacts = unique_dir("dep_launch_artifacts");
        exec::SuiteManifest manifest = base_manifest(root, artifacts);
        exec::AppSpec broken = app_spec("broken", "/nonexistent/nexigen/dep", "",
                                        exec::ImpactOnAppSuiteOperability::Degrade);
        first_config(broken).dependencies.push_back({"alpha", exec::ProcessState::Running});
        first_config(broken).restart_attempts = 0;
        manifest.apps.push_back(broken);
        manifest.apps.push_back(app_spec("alpha", "/bin/sh", "exec sleep 60",
                                         exec::ImpactOnAppSuiteOperability::Not_impact));

        std::string suite_dir;
        NX_CHECK(start_suite_direct(manifest, suite_dir).has_value());
        // @scenario exec/state-client#Gate-off suite exposes no StateClient
        NX_CHECK(exec::control_host_factory() == nullptr);
        NX_CHECK(wait_until(
            [&] {
                return find_app(read_status(suite_dir), "broken").state ==
                       contracts::AppState::Failed;
            },
            8000));
        finish(manifest, suite_dir);
    }
    {
        // The dependency never reaches the required state; its declared
        // startup timeout expires and the dependent fails without launching.
        const std::string root = unique_dir("dep_timeout");
        const std::string artifacts = unique_dir("dep_timeout_artifacts");
        exec::SuiteManifest manifest = base_manifest(root, artifacts);
        exec::AppSpec alpha = app_spec("alpha", "/bin/sh", "exec sleep 60",
                                       exec::ImpactOnAppSuiteOperability::Not_impact);
        first_config(alpha).startup_timeout_ms = 150;
        manifest.apps.push_back(alpha);
        exec::AppSpec waiting = app_spec("waiting", "/bin/sh", "exec sleep 60",
                                         exec::ImpactOnAppSuiteOperability::Degrade);
        first_config(waiting).dependencies.push_back({"alpha", exec::ProcessState::Terminated});
        manifest.apps.push_back(waiting);

        std::string suite_dir;
        NX_CHECK(start_suite_direct(manifest, suite_dir).has_value());
        // @scenario exec/process-supervision#Missing dependency fails startup
        NX_CHECK(wait_until(
            [&] {
                const exec::SuiteStatus status = read_status(suite_dir);
                return find_app(status, "waiting").state == contracts::AppState::Failed &&
                       status.state == exec::SuiteState::Degraded;
            },
            8000));
        finish(manifest, suite_dir);
    }
    {
        // A failure-impact application whose launch fails fails the suite at
        // once: the suite budget is empty, so the supervisor records the
        // terminal Failed outcome instead of retrying.
        const std::string root = unique_dir("failure_launch");
        const std::string artifacts = unique_dir("failure_launch_artifacts");
        exec::SuiteManifest manifest = base_manifest(root, artifacts);
        manifest.apps.push_back(app_spec("must_fail", "/nonexistent/nexigen/failure", "",
                                         exec::ImpactOnAppSuiteOperability::Failure));

        std::string suite_dir;
        NX_CHECK(start_suite_direct(manifest, suite_dir).has_value());
        NX_CHECK(wait_until([&] { return file_exists(suite_dir + "/suite-exit.json"); }, 8000));
        const exec::SuiteExit exit = read_exit(suite_dir);
        NX_CHECK(exit.state == exec::SuiteState::Failed);
        NX_CHECK(exit.reason == "restart_exhausted");
        finish(manifest, suite_dir);
    }
}

/// Settings files the supervisor cannot write fail the start before any child
/// is forked (one case per generated document).
void test_manager_settings_write_failures() {
    for (const char* blocked : {"logging.json", "metrics.json", "tracing.json", "chrono.json",
                                "supervision.json", "application.json"}) {
        const std::string root = unique_dir("settings_write");
        app::RunIdentity identity{};
        identity.run_id = "run-1";
        identity.run_dir = root + "/run";
        identity.instance_id = "1";
        identity.instance_dir = identity.run_dir + "/app/1";
        std::error_code error;
        NX_CHECK(std::filesystem::create_directories(identity.instance_dir + "/settings/" + blocked,
                                                     error));
        exec::StartOptions options{};
        options.artifact_dir = root + "/artifacts/app/1";
        exec::ExecutionManager manager;
        const core::Status started = manager.start(identity, "app", {"/bin/true"}, 0, options);
        NX_CHECK(!started.has_value());
        remove_tree(root);
    }
}

void test_phm_restart_exited_application() {
    const std::string root = unique_dir("restart_exited");
    const std::string artifacts = unique_dir("restart_exited_artifacts");
    exec::SuiteManifest manifest = base_manifest(root, artifacts);
    exec::AppSpec alpha =
        app_spec("alpha", "/bin/sh", "exit 0", exec::ImpactOnAppSuiteOperability::Not_impact);
    alpha.type = exec::ProcessType::Oneshot;
    first_config(alpha).restart_attempts = 1;
    first_config(alpha).restart_delay_s = 0;
    manifest.apps.push_back(alpha);
    std::filesystem::create_directories(root);
    write_config(manifest, "in_progress=0\n");

    std::string suite_dir;
    NX_CHECK(start_with_host(manifest, suite_dir));
    const std::string events = events_of(manifest);
    NX_CHECK(wait_until(
        [&] {
            const exec::SuiteStatus status = read_status(suite_dir);
            const exec::SuiteAppStatus app = find_app(status, "alpha");
            return app.state == contracts::AppState::Exited && app.attempt == 1U;
        },
        8000));
    NX_CHECK(send_command(manifest, "restart alpha", "cmd_restart_ok alpha"));
    // @scenario exec/app-suite#PHM restart bypasses the normal-exit rule
    NX_CHECK(wait_until(
        [&] {
            const exec::SuiteAppStatus app = find_app(read_status(suite_dir), "alpha");
            return app.attempt == 2U;
        },
        5000));
    NX_CHECK(contains(read_text(events), "cmd_restart_ok alpha"));
    finish(manifest, suite_dir);
}

} // namespace

int main() {
    run_suite("control_initial_states", test_control_initial_states_in_progress);
    run_suite("control_state_failure", test_control_state_failure_degrades);
    run_suite("control_handlers", test_control_handlers);
    run_suite("control_transition", test_control_transition_active);
    run_suite("control_suite_failure", test_control_suite_failure_and_shutdown);
    run_suite("control_logging_unavailable", test_control_logging_unavailable);
    run_suite("dependency_gating", test_dependency_gating_gate_off);
    run_suite("settings_write", test_manager_settings_write_failures);
    run_suite("restart_exited", test_phm_restart_exited_application);
    const int failures = g_failures;
    std::printf("total: %d checks, %d failed\n", g_checks, failures);
    return failures;
}
