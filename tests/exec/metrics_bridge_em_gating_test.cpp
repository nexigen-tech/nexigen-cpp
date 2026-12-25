// nexigen::exec — recorder-gated, non-gating metrics bridge launch tests
// (change nexigen-metrics-bridge; spec exec/root-function-group).
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <unistd.h>

#include <nexigen/app/run_identity.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/exec/control/execution_manager.hpp>
#include <nexigen/exec/control/function_group_registry.hpp>
#include <nexigen/exec/process/exit_metadata.hpp>
#include <nexigen/exec/state/execution_state_tracker.hpp>
#include <nexigen/exec/state/state_client.hpp>
#include <nexigen/exec/suite/metrics_bridge_config.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/recorder/recorder_state.hpp>
#include <nexigen/recorder/recorder_status.hpp>

namespace com = nexigen::com;
namespace core = nexigen::core;
namespace exec = nexigen::exec;
namespace recorder = nexigen::recorder;

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(...)                                                                                 \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

exec::AppSpec make_app(const char* name, const char* group, bool reporting) {
    exec::AppSpec app{};
    app.app = name;
    app.instance = "1";
    app.command = "/bin/true";
    app.function_group = group;
    app.reporting = reporting;
    app.type = exec::ProcessType::Daemon;
    app.impact = exec::ImpactOnAppSuiteOperability::Not_impact;
    return app;
}

exec::SuiteManifest make_manifest() {
    exec::SuiteManifest manifest{};
    manifest.version = 1;
    manifest.suite_id = "suite";
    manifest.run_id = "metricsrun";
    manifest.run_dir = "/tmp/opencode/metrics_bridge_em";
    manifest.artifacts_path = "/tmp/opencode/metrics_bridge_em/artifacts";
    manifest.exec_manager = "exec_manager";
    exec::FunctionGroupConfig root{};
    root.name = "RootFG";
    root.states = {"Off", "Startup", "Run"};
    root.initial_state = "Startup";
    manifest.function_groups.push_back(std::move(root));

    exec::AppSpec keep = make_app("keep", "RootFG", false);
    exec::StateDependentStartupConfig keep_run{};
    keep_run.state = "Run";
    keep.startup_configs.push_back(keep_run);
    manifest.apps.push_back(std::move(keep));

    exec::AppSpec bridge = make_app("metrics_bridge", "RootFG", false);
    exec::StateDependentStartupConfig bridge_run{};
    bridge_run.state = "Run";
    bridge_run.restart_attempts = 2;
    bridge_run.restart_delay_s = 0;
    bridge.startup_configs.push_back(bridge_run);
    manifest.apps.push_back(std::move(bridge));

    exec::MetricsBridgeConfig config{};
    config.process = "metrics_bridge";
    config.probe_socket = "/run/nexigen-probe/probe.sock";
    config.probe_token_file = "/etc/nexigen/probe.token";
    manifest.metrics_bridge = std::move(config);
    return manifest;
}

recorder::RecorderStatus recording_status() {
    recorder::RecorderStatus status{};
    status.version = recorder::kRecorderStatusVersion;
    status.state = recorder::RecorderState::Recording;
    status.set_session_id("01234567-89ab-cdef-0123-456789abcdef");
    return status;
}

bool pump_until_recorder_fresh(exec::StateClient& client,
                               com::Publisher<recorder::RecorderStatus>& publisher,
                               const recorder::RecorderStatus& status) {
    for (int i = 0; i < 100 && client.awaiting_recorder(); ++i) {
        static_cast<void>(publisher.send_copy(status));
        static_cast<void>(client.serve_once());
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return !client.awaiting_recorder();
}

bool relaunch_bridge_after_exit(exec::StateClient& client,
                                com::Publisher<recorder::RecorderStatus>& publisher,
                                const recorder::RecorderStatus& status,
                                const std::string& bridge_instance_dir,
                                std::vector<std::string>& started) {
    std::error_code fs_error;
    std::filesystem::create_directories(bridge_instance_dir, fs_error);
    exec::ExitMetadata bridge_exit{};
    bridge_exit.exit_code = 1;
    bridge_exit.uptime_s = 1;
    if (!exec::write_exit_json(bridge_instance_dir, bridge_exit).has_value()) {
        return false;
    }
    for (int i = 0; i < 100 && started.size() < 3U; ++i) {
        static_cast<void>(publisher.send_copy(status));
        static_cast<void>(client.serve_once());
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    std::filesystem::remove(bridge_instance_dir + "/exit.json", fs_error);
    return started.size() == 3U && started.back() == "metrics_bridge";
}

} // namespace

int main() {
    auto node = com::Node::create();
    CHECK(node.has_value());
    if (!node.has_value()) {
        return 1;
    }
    const std::string suffix = std::to_string(static_cast<long>(::getpid()));
    const auto command_name =
        com::ServiceName::create(("Nexigen/Test/MetricsBridgeState" + suffix).c_str());
    CHECK(command_name.has_value());
    if (!command_name.has_value()) {
        return 1;
    }

    exec::SuiteManifest manifest = make_manifest();
    exec::FunctionGroupRegistry registry(manifest);
    CHECK(registry.metrics_bridge_process() == "metrics_bridge");
    exec::ExecutionManager manager;
    exec::ExecutionStateTracker tracker;
    nexigen::app::RunIdentity identity{};
    identity.run_id = manifest.run_id;
    identity.run_dir = manifest.run_dir;
    identity.instance_id = "1";
    auto state_client =
        exec::StateClient::create(*node, *command_name, registry, manager, identity, &tracker);
    CHECK(state_client.has_value());
    if (!state_client.has_value()) {
        return 1;
    }

    std::vector<std::string> started;
    std::vector<std::string> stopped;
    bool fail_bridge_start = false;
    state_client->set_process_handlers(
        [&](std::string_view app, std::string_view) -> core::Status {
            if (app == "metrics_bridge" && fail_bridge_start) {
                return std::unexpected(core::ErrorCode::SystemError);
            }
            started.emplace_back(app);
            return {};
        },
        [&](std::string_view app, std::string_view) -> core::Status {
            stopped.emplace_back(app);
            return {};
        });

    // No recorder heartbeat yet: mandatory `keep` starts, RootFG Run confirms
    // and the optional bridge stays unstarted with a visible awaiting state.
    // @scenario exec/root-function-group#Bridge does not gate RootFG readiness
    // @scenario tools/nexigen-metrics-bridge#Bridge waits for recorder readiness
    CHECK(state_client->request_state("RootFG", "Run") == nexigen::contracts::StateResult::Success);
    CHECK(registry.group_state(0) == "Run");
    CHECK(state_client->awaiting_recorder());
    CHECK(started.size() == 1U && started.front() == "keep");

    const auto status_name =
        com::ServiceName::create(("Nexigen/" + manifest.run_id + "/RecorderStatus").c_str());
    CHECK(status_name.has_value());
    auto status_node = com::Node::create();
    CHECK(status_node.has_value());
    if (!status_name.has_value() || !status_node.has_value()) {
        return 1;
    }
    com::PublishSubscribeOptions options{};
    options.max_subscribers = 16U;
    options.history_size = 1U;
    auto publisher =
        com::Publisher<recorder::RecorderStatus>::create(*status_node, *status_name, options);
    CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return 1;
    }
    const recorder::RecorderStatus status = recording_status();
    CHECK(pump_until_recorder_fresh(*state_client, *publisher, status));
    // Fresh RecorderStatus::Recording starts the optional bridge as
    // non-gating and clears the awaiting flag.
    // @scenario exec/root-function-group#Recorder readiness starts the optional bridge
    CHECK(!state_client->awaiting_recorder());
    CHECK(started.size() == 2U && started.back() == "metrics_bridge");
    CHECK(registry.group_state(0) == "Run");

    // A bridge exit while RootFG is active and the recorder is fresh schedules
    // the optional bridge retry and relaunches it without affecting RootFG.
    const std::string bridge_instance_dir = manifest.run_dir + "/metrics_bridge/1";
    CHECK(relaunch_bridge_after_exit(*state_client, *publisher, status, bridge_instance_dir,
                                     started));
    CHECK(registry.group_state(0) == "Run");
    CHECK(!state_client->awaiting_recorder());

    // Stop both through a state without configurations, then attempt to
    // relaunch with the bridge handler failing: RootFG still confirms Run and
    // remains operational while the optional bridge degradation is isolated.
    // @scenario exec/root-function-group#Bridge phase and PHM health reports do not gate RootFG
    // @scenario exec/app-suite#Missing phase or health reports do not alter EM lifecycle
    CHECK(state_client->request_state("RootFG", "Startup") ==
          nexigen::contracts::StateResult::Success);
    fail_bridge_start = true;
    static_cast<void>(publisher->send_copy(status));
    CHECK(state_client->request_state("RootFG", "Run") == nexigen::contracts::StateResult::Success);
    CHECK(registry.group_state(0) == "Run");
    CHECK(started.size() == 4U && started.back() == "keep");
    CHECK(!state_client->awaiting_recorder());

    state_client->stop_all();
    std::printf("metrics_bridge_em_gating_test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
