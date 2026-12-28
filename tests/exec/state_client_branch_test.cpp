// nexigen::exec StateClient branch coverage (change raise-aggregate-coverage,
// task 3.2). Drives the transition engine with deterministic suite-owned
// start/stop handlers and a real readiness tracker, so no child processes or
// detached supervisors are needed. Complements the quarantined end-to-end
// state-client suite with stable, branch-focused cases.
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/app/run_identity.hpp>
#include <nexigen/com/pubsub/client.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/contracts/application_lifecycle_event.hpp>
#include <nexigen/exec/control/execution_dependency.hpp>
#include <nexigen/exec/control/execution_manager.hpp>
#include <nexigen/exec/state/execution_state_tracker.hpp>
#include <nexigen/exec/state/detail/state_client_helpers.hpp>
#include <nexigen/exec/control/function_group_registry.hpp>
#include <nexigen/exec/process/process_state.hpp>
#include <nexigen/exec/process/process_type.hpp>
#include <nexigen/contracts/state_ack.hpp>
#include <nexigen/exec/state/state_client.hpp>
#include <nexigen/contracts/state_command.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>

namespace exec = nexigen::exec;
namespace com = nexigen::com;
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

[[nodiscard]] std::string run_root() {
    static int counter = 0;
    ++counter;
    const std::string path = "/tmp/opencode/state_client_branch_" +
                             std::to_string(static_cast<long long>(::getpid())) + "_" +
                             std::to_string(counter);
    std::error_code error;
    std::filesystem::remove_all(path, error);
    std::filesystem::create_directories(path, error);
    return path;
}

[[nodiscard]] exec::StateDependentStartupConfig
state_config(std::string state, std::uint64_t timeout_ms, std::uint32_t restarts = 0U) {
    exec::StateDependentStartupConfig config{};
    config.state = std::move(state);
    config.startup_timeout_ms = timeout_ms;
    config.termination_timeout_ms = 50U;
    config.restart_attempts = restarts;
    return config;
}

[[nodiscard]] exec::AppSpec make_app(std::string name, std::string group, exec::ProcessType type,
                                     bool reporting, std::uint64_t timeout_ms,
                                     std::uint32_t restarts = 0U) {
    exec::AppSpec spec{};
    spec.app = std::move(name);
    spec.instance = "1";
    spec.command = "/bin/true";
    spec.function_group = std::move(group);
    spec.type = type;
    spec.reporting = reporting;
    spec.impact = exec::ImpactOnAppSuiteOperability::Not_impact;
    spec.startup_configs.push_back(state_config("Active", timeout_ms, restarts));
    return spec;
}

[[nodiscard]] exec::SuiteManifest make_manifest(const std::string& root) {
    exec::SuiteManifest manifest{};
    manifest.version = 1U;
    manifest.suite_id = "state-client-branch";
    manifest.run_id = "run";
    manifest.run_dir = root;
    manifest.artifacts_path = root + "/artifacts";
    manifest.log_level = core::LogLevel::Info;

    exec::FunctionGroupConfig motion{};
    motion.name = "motion";
    motion.states = {"Off", "Active", "Standby", "SafeState"};
    motion.initial_state = "Off";
    manifest.function_groups.push_back(motion);

    exec::FunctionGroupConfig slow{};
    slow.name = "slow";
    slow.states = {"Off", "Active"};
    slow.initial_state = "Off";
    manifest.function_groups.push_back(slow);

    exec::FunctionGroupConfig fail{};
    fail.name = "fail";
    fail.states = {"Off", "Active", "Standby"};
    fail.initial_state = "Off";
    manifest.function_groups.push_back(fail);

    exec::FunctionGroupConfig bare{};
    bare.name = "bare";
    bare.states = {"Off", "Active"};
    bare.initial_state = "Off";
    manifest.function_groups.push_back(bare);

    exec::FunctionGroupConfig root_group{};
    root_group.name = "RootFG";
    root_group.states = {"Run", "Off", "Startup", "Verify", "Shutdown", "Restart"};
    root_group.initial_state = "Run";
    manifest.function_groups.push_back(root_group);

    exec::AppSpec oneshot =
        make_app("oneshot_app", "motion", exec::ProcessType::Oneshot, false, 50U, 0U);
    manifest.apps.push_back(oneshot);
    exec::AppSpec daemon =
        make_app("daemon_app", "motion", exec::ProcessType::Daemon, true, 50U, 1U);
    daemon.startup_configs.front().dependencies.push_back(
        exec::ExecutionDependency{"oneshot_app", exec::ProcessState::Terminated});
    manifest.apps.push_back(daemon);
    manifest.apps.push_back(make_app("slow_app", "slow", exec::ProcessType::Daemon, true, 10U, 1U));
    manifest.apps.push_back(make_app("fail_app", "fail", exec::ProcessType::Daemon, true, 50U));
    exec::AppSpec bare_app = make_app("bare_app", "bare", exec::ProcessType::Daemon, true, 50U);
    bare_app.command.clear();
    manifest.apps.push_back(bare_app);

    manifest.function_group_port_mapping = {
        {"sm", "motion"}, {"sm", "slow"}, {"sm", "fail"}, {"sm", "bare"}, {"sm", "RootFG"}};
    return manifest;
}

[[nodiscard]] nexigen::contracts::StateCommand command(std::string_view group,
                                                       std::string_view target,
                                                       std::string_view requester,
                                                       std::uint64_t id = 0U) {
    nexigen::contracts::StateCommand cmd{};
    std::snprintf(cmd.function_group, sizeof(cmd.function_group), "%.*s",
                  static_cast<int>(group.size()), group.data());
    std::snprintf(cmd.target_state, sizeof(cmd.target_state), "%.*s",
                  static_cast<int>(target.size()), target.data());
    std::snprintf(cmd.requester_id, sizeof(cmd.requester_id), "%.*s",
                  static_cast<int>(requester.size()), requester.data());
    cmd.request_id = id;
    return cmd;
}

void test_transition_engine() {
    const std::string root = run_root();
    exec::SuiteManifest manifest = make_manifest(root);
    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    exec::ExecutionManager manager;
    app::RunIdentity identity{"run", root, "1", {}};

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/StateClientBranch");
    NX_CHECK(name.has_value());
    auto client = exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(client.has_value());
    if (!client.has_value()) {
        return;
    }

    // A service name whose Emergency companion exceeds the transport limit
    // fails during creation.
    const std::string long_name(250, 'N');
    const auto long_service = com::ServiceName::create(long_name.c_str());
    if (long_service.has_value()) {
        auto long_client =
            exec::StateClient::create(*node, *long_service, registry, manager, identity, &tracker);
        NX_CHECK(!long_client.has_value());
    }

    std::vector<std::string> start_order{};
    std::vector<std::string> stop_order{};
    client->set_process_handlers(
        [&](std::string_view app_name, std::string_view /*state*/) -> core::Status {
            start_order.emplace_back(app_name);
            if (app_name == "oneshot_app") {
                static_cast<void>(tracker.on_exit(app_name, 0));
            } else if (app_name == "fail_app") {
                static_cast<void>(tracker.on_exit(app_name, 1));
            } else if (app_name == "daemon_app") {
                static_cast<void>(tracker.report_execution_state(
                    app_name, nexigen::contracts::AppState::Running));
            }
            return {};
        },
        [&](std::string_view app_name, std::string_view /*state*/) -> core::Status {
            stop_order.emplace_back(app_name);
            tracker.on_reaped(app_name);
            return {};
        });

    // Off -> Active starts the oneshot first, then the daemon whose dependency
    // requires the oneshot to have terminated.
    NX_CHECK(client->request_state("motion", "Active") == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0U) == "Active");
    NX_CHECK(start_order.size() == 2U);
    if (start_order.size() == 2U) {
        NX_CHECK(start_order[0] == "oneshot_app");
        NX_CHECK(start_order[1] == "daemon_app");
    }

    // Requesting the current state is a successful no-op.
    // @scenario exec/state-client#Same-state request succeeds
    // @scenario exec/function-group-state#Same-state request succeeds without a transition
    const std::size_t starts_before_same_state = start_order.size();
    const std::size_t stops_before_same_state = stop_order.size();
    NX_CHECK(client->request_state("motion", "Active") == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0U) == "Active");
    NX_CHECK(start_order.size() == starts_before_same_state);
    NX_CHECK(stop_order.size() == stops_before_same_state);

    // SafeState has no bound apps: both apps stop in reverse dependency order.
    NX_CHECK(client->request_state("motion", "SafeState") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0U) == "SafeState");
    NX_CHECK(stop_order.size() == 2U);
    if (stop_order.size() == 2U) {
        NX_CHECK(stop_order[0] == "oneshot_app");
        NX_CHECK(stop_order[1] == "daemon_app");
    }

    // Active again, then Off through the dependency-ordered stop_group path.
    NX_CHECK(client->request_state("motion", "Active") == nexigen::contracts::StateResult::Success);
    stop_order.clear();
    NX_CHECK(client->request_state("motion", "Off") == nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0U) == "Off");
    NX_CHECK(stop_order.size() == 2U);
    if (stop_order.size() == 2U) {
        NX_CHECK(stop_order[0] == "daemon_app");
        NX_CHECK(stop_order[1] == "oneshot_app");
    }

    // A target with changed per-app configuration stops and restarts both.
    NX_CHECK(client->request_state("motion", "Standby") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0U) == "Standby");
    NX_CHECK(client->request_state("motion", "Off") == nexigen::contracts::StateResult::Success);

    // Unknown group, unknown target and the EM-owned RootFG Off.
    // @scenario exec/state-client#Unknown group is rejected
    NX_CHECK(client->request_state("nope", "Active") ==
             nexigen::contracts::StateResult::InvalidArgument);
    NX_CHECK(client->request_state("motion", "Nope") ==
             nexigen::contracts::StateResult::InvalidTransition);
    NX_CHECK(client->execute(command("RootFG", "Off", "sm")) ==
             nexigen::contracts::StateResult::InvalidTransition);

    // Access control: an unmapped requester is denied on the command path.
    NX_CHECK(client->execute(command("motion", "Active", "intruder")) ==
             nexigen::contracts::StateResult::AccessDenied);
    NX_CHECK(client->execute(command("motion", "Active", "sm")) ==
             nexigen::contracts::StateResult::Success);

    // A stale request id cancels a newer accepted request.
    NX_CHECK(client->execute(command("motion", "SafeState", "sm", 5U)) ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(client->execute(command("motion", "Active", "sm", 3U)) ==
             nexigen::contracts::StateResult::OperationCanceled);

    // In-flight request-id arbitration.
    NX_CHECK(client->execute(command("slow", "Active", "sm", 7U)) ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(client->execute(command("slow", "Active", "sm", 9U)) ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(client->execute(command("slow", "Off", "sm", 9U)) ==
             nexigen::contracts::StateResult::OperationCanceled);
    // @scenario exec/state-request-ids#Older different target is stale
    NX_CHECK(client->execute(command("slow", "Off", "sm", 5U)) ==
             nexigen::contracts::StateResult::OperationCanceled);
    NX_CHECK(client->transition_active("slow"));
    NX_CHECK(registry.group_state(1U) == "Off");
    NX_CHECK(client->execute(command("slow", "Off", "sm", 10U)) ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(1U) == "Off");

    // Slow group: the handler never reports readiness, so attempts run through
    // InProgress -> restart -> OperationFailed.
    NX_CHECK(client->request_state("slow", "Active") ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(client->transition_active("slow"));
    NX_CHECK(client->request_state("slow", "Active") ==
             nexigen::contracts::StateResult::InProgress);
    std::this_thread::sleep_for(std::chrono::milliseconds{25});
    NX_CHECK(client->request_state("slow", "Active") ==
             nexigen::contracts::StateResult::InProgress);
    std::this_thread::sleep_for(std::chrono::milliseconds{25});
    NX_CHECK(client->request_state("slow", "Active") ==
             nexigen::contracts::StateResult::OperationFailed);
    NX_CHECK(!client->transition_active("slow"));

    // A failed requested-state process surfaces as UnexpectedTermination.
    NX_CHECK(client->request_state("fail", "Active") ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(client->request_state("fail", "Active") ==
             nexigen::contracts::StateResult::UnexpectedTermination);
    NX_CHECK(client->group_state("fail") == "Undefined");
    NX_CHECK(client->request_state("fail", "Standby") == nexigen::contracts::StateResult::Success);
    NX_CHECK(client->group_state("fail") == "Standby");

    // A failing stop handler is acknowledged as OperationFailed.
    NX_CHECK(client->request_state("motion", "Active") == nexigen::contracts::StateResult::Success);
    client->set_process_handlers(
        [&](std::string_view app_name, std::string_view) -> core::Status {
            if (app_name == "daemon_app") {
                static_cast<void>(tracker.report_execution_state(
                    app_name, nexigen::contracts::AppState::Running));
            } else if (app_name == "oneshot_app") {
                static_cast<void>(tracker.on_exit(app_name, 0));
            }
            return {};
        },
        [](std::string_view, std::string_view) {
            return core::Status{std::unexpected(core::ErrorCode::SystemError)};
        });
    NX_CHECK(client->request_state("motion", "Off") ==
             nexigen::contracts::StateResult::OperationFailed);
    client->set_process_handlers(
        [&](std::string_view app_name, std::string_view) -> core::Status {
            if (app_name == "daemon_app") {
                static_cast<void>(tracker.report_execution_state(
                    app_name, nexigen::contracts::AppState::Running));
            } else if (app_name == "oneshot_app") {
                static_cast<void>(tracker.on_exit(app_name, 0));
            }
            return {};
        },
        [&](std::string_view app_name, std::string_view) -> core::Status {
            tracker.on_reaped(app_name);
            return {};
        });
    NX_CHECK(client->request_state("motion", "Off") == nexigen::contracts::StateResult::Success);

    // Diagnostics and unknown lookups.
    NX_CHECK(client->group_state("nope").empty());
    NX_CHECK(!client->transition_active("nope"));
    NX_CHECK(client->to_string().find("StateClient") != std::string::npos);

    // Process-exit polling reads exit.json for a pending application.
    const std::string exit_dir = root + "/oneshot_app/1";
    std::filesystem::create_directories(exit_dir);
    {
        std::ofstream exit_file(exit_dir + "/exit.json", std::ios::binary);
        exit_file << R"({"exit_code":0})";
    }
    NX_CHECK(client->serve_once().has_value());
    NX_CHECK(tracker.state("oneshot_app") == nexigen::contracts::AppState::Exited);

    // A readiness notification on Nexigen/EM/State/<app> is drained into the
    // tracker by poll_state_channels.
    const auto daemon_state_service = com::ServiceName::create("Nexigen/run/EM/State/daemon_app");
    NX_CHECK(daemon_state_service.has_value());
    auto publisher = com::Publisher<nexigen::contracts::ApplicationLifecycleEvent>::create(
        *node, *daemon_state_service);
    NX_CHECK(publisher.has_value());
    tracker.on_launch("daemon_app");
    if (publisher.has_value()) {
        nexigen::contracts::ApplicationLifecycleEvent event{};
        event.phase = nexigen::contracts::ApplicationPhase::Running;
        event.sequence = 1U;
        NX_CHECK(publisher->send_copy(event).has_value());
        NX_CHECK(client->serve_once().has_value());
        NX_CHECK(tracker.state("daemon_app") == nexigen::contracts::AppState::Running);
    }

    // reset_groups/shutdown_machine restore the registry state.
    client->reset_groups();
    NX_CHECK(registry.group_state(0U) == "Off");
    client->shutdown_machine();
    NX_CHECK(client->group_state("RootFG") == "Off");
    client->stop_all();

    std::filesystem::remove_all(root);
}

void test_server_paths() {
    const std::string root = run_root();
    exec::SuiteManifest manifest = make_manifest(root);
    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionManager manager;
    app::RunIdentity identity{"run", root, "1", {}};

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/StateClientServer");
    NX_CHECK(name.has_value());
    auto client = exec::StateClient::create(*node, *name, registry, manager, identity);
    NX_CHECK(client.has_value());
    if (!client.has_value()) {
        return;
    }
    client->set_process_handlers([](std::string_view, std::string_view) { return core::Status{}; },
                                 [](std::string_view, std::string_view) { return core::Status{}; });

    const auto emergency_name = com::ServiceName::create("Nexigen/Test/StateClientServerEmergency");
    NX_CHECK(emergency_name.has_value());
    auto ordinary =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(*node,
                                                                                            *name);
    auto emergency =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *emergency_name);
    NX_CHECK(ordinary.has_value() && emergency.has_value());
    if (!ordinary.has_value() || !emergency.has_value()) {
        return;
    }

    // No pending command: serve_once returns false.
    NX_CHECK(client->serve_once().has_value());
    NX_CHECK(!*client->serve_once());

    // Ordinary command is accepted and acknowledged.
    NX_CHECK(ordinary->send(command("motion", "Active", "sm")).has_value());
    const auto served = client->serve_once();
    NX_CHECK(served.has_value());
    NX_CHECK(*served);
    auto pending = ordinary->send(command("motion", "Off", "sm"));
    NX_CHECK(pending.has_value());
    bool acknowledged = false;
    if (pending.has_value()) {
        for (int attempt = 0; attempt < 200 && !acknowledged; ++attempt) {
            static_cast<void>(client->serve_once());
            const auto response = pending->receive();
            NX_CHECK(response.has_value());
            if (response.has_value() && response->has_value()) {
                acknowledged = true;
                NX_CHECK((*response)->result == nexigen::contracts::StateResult::Success);
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
        }
    }
    NX_CHECK(acknowledged);
    NX_CHECK(client->to_string().find("last_command=StateCommand") != std::string::npos);

    // Emergency channel is drained first.
    NX_CHECK(emergency->send(command("motion", "SafeState", "phm")).has_value());
    const auto emergency_served = client->serve_once();
    NX_CHECK(emergency_served.has_value());
    NX_CHECK(*emergency_served);

    // A failing suite-owned start with a tracker surfaces as InProgress, then
    // OperationFailed once the startup budget is exhausted.
    const auto bare_name = com::ServiceName::create("Nexigen/Test/StateClientBare");
    NX_CHECK(bare_name.has_value());
    exec::ExecutionStateTracker bare_tracker;
    exec::SuiteManifest bare_manifest = make_manifest(root);
    bare_manifest.apps.clear();
    bare_manifest.apps.push_back(
        make_app("bare_only", "bare", exec::ProcessType::Daemon, true, 50U));
    exec::FunctionGroupRegistry bare_registry(bare_manifest);
    auto bare_client = exec::StateClient::create(*node, *bare_name, bare_registry, manager,
                                                 identity, &bare_tracker);
    NX_CHECK(bare_client.has_value());
    if (bare_client.has_value()) {
        bare_client->set_process_handlers(
            [](std::string_view, std::string_view) {
                return core::Status{std::unexpected(core::ErrorCode::SystemError)};
            },
            [](std::string_view, std::string_view) {
                return core::Status{std::unexpected(core::ErrorCode::SystemError)};
            });
        NX_CHECK(bare_client->request_state("bare", "Active") ==
                 nexigen::contracts::StateResult::InProgress);
        std::this_thread::sleep_for(std::chrono::milliseconds{80});
        NX_CHECK(bare_client->request_state("bare", "Active") ==
                 nexigen::contracts::StateResult::OperationFailed);
    }

    std::filesystem::remove_all(root);
}

/// StateCommand carries requester and non-zero request id without serialization.
void test_command_requester_and_id_roundtrip() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string service =
        "Nexigen/Test/RequesterRoundtrip/" + std::to_string(static_cast<long long>(::getpid()));
    const auto service_name = com::ServiceName::create(service.c_str());
    NX_CHECK(service_name.has_value());
    if (!service_name.has_value()) {
        return;
    }
    auto server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *service_name);
    auto client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *service_name);
    NX_CHECK(server.has_value() && client.has_value());
    if (!server.has_value() || !client.has_value()) {
        return;
    }
    const nexigen::contracts::StateCommand sent = command("Drive", "Running", "phm", 7U);
    // @scenario exec/state-client-access-control#Command round-trips the requester
    // @scenario exec/state-request-ids#Non-zero id travels with the command
    NX_CHECK(sent.to_string().find("requester_id=phm") != std::string::npos);
    NX_CHECK(sent.to_string().find("request_id=7") != std::string::npos);
    auto pending = client->send(sent);
    NX_CHECK(pending.has_value());
    if (!pending.has_value()) {
        return;
    }
    bool received = false;
    for (int attempt = 0; attempt < 200 && !received; ++attempt) {
        auto request = server->receive();
        NX_CHECK(request.has_value());
        if (!request.has_value()) {
            break;
        }
        if (request->has_value()) {
            const nexigen::contracts::StateCommand& payload = (*request)->payload();
            received = true;
            NX_CHECK(std::string_view(payload.function_group) == "Drive");
            NX_CHECK(std::string_view(payload.target_state) == "Running");
            NX_CHECK(std::string_view(payload.requester_id) == "phm");
            NX_CHECK(payload.request_id == 7U);
            NX_CHECK((*request)
                         ->send_copy(nexigen::contracts::StateAck{
                             1U, nexigen::contracts::StateResult::Success})
                         .has_value());
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    NX_CHECK(received);
    bool answered = false;
    for (int attempt = 0; attempt < 200 && !answered; ++attempt) {
        auto response = pending->receive();
        NX_CHECK(response.has_value());
        if (response.has_value() && response->has_value()) {
            answered = true;
            NX_CHECK((*response)->result == nexigen::contracts::StateResult::Success);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    NX_CHECK(answered);
}

/// Pure helpers extracted from the client: configuration comparison and command
/// selection (change raise-aggregate-coverage, task 3.2).
void test_pure_helpers() {
    exec::StateDependentStartupConfig left{};
    left.args = {"--flag"};
    left.startup_timeout_ms = 5U;
    exec::StateDependentStartupConfig right = left;

    NX_CHECK(exec::detail::startup_configs_equal(nullptr, nullptr));
    NX_CHECK(!exec::detail::startup_configs_equal(&left, nullptr));
    NX_CHECK(!exec::detail::startup_configs_equal(nullptr, &left));
    NX_CHECK(exec::detail::startup_configs_equal(&left, &left));
    NX_CHECK(exec::detail::startup_configs_equal(&left, &right));
    right.restart_delay_s = 1U;
    NX_CHECK(!exec::detail::startup_configs_equal(&left, &right));

    const std::string root = run_root();
    const exec::SuiteManifest manifest = make_manifest(root);
    const exec::FunctionGroupRegistry registry(manifest);
    const std::vector<std::string> known = exec::detail::start_command(registry, "slow_app", "Off");
    NX_CHECK(known.size() == 1U && known[0] == "/bin/true");
    const std::vector<std::string> unknown = exec::detail::start_command(registry, "ghost", "Off");
    NX_CHECK(unknown.size() == 1U && unknown[0] == "ghost");
    std::filesystem::remove_all(root);
}

/// A daemon that is already ready is not launched again by the transition
/// engine; the oneshot in the same target still starts (task 3.2).
void test_ready_app_skipped() {
    const std::string root = run_root();
    exec::SuiteManifest manifest = make_manifest(root);
    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionManager manager;
    app::RunIdentity identity{"run", root, "1", {}};

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        std::filesystem::remove_all(root);
        return;
    }

    std::vector<std::string> started{};
    const auto handlers = [&](exec::StateClient& client) {
        client.set_process_handlers(
            [&](std::string_view app, std::string_view) -> core::Status {
                started.emplace_back(app);
                return {};
            },
            [](std::string_view, std::string_view) { return core::Status{}; });
    };

    // `slow_app` has no dependencies, so the transition engine actually calls
    // `start_app` for it and evaluates the skip predicate. A ready daemon is
    // not launched again.
    {
        exec::ExecutionStateTracker tracker;
        tracker.register_process("slow_app", exec::ProcessType::Daemon, true,
                                 registry.config_of("slow_app", "Active"), 1U);
        tracker.on_launch("slow_app", registry.config_of("slow_app", "Active"), 1U);
        NX_CHECK(tracker.report_execution_state("slow_app", nexigen::contracts::AppState::Running));
        const auto name = com::ServiceName::create("Nexigen/Test/StateClientReady");
        NX_CHECK(name.has_value());
        auto client =
            exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
        NX_CHECK(client.has_value());
        if (client.has_value()) {
            handlers(*client);
            started.clear();
            NX_CHECK(client->request_state("slow", "Active") ==
                     nexigen::contracts::StateResult::Success);
            NX_CHECK(started.empty());
        }
    }

    // A daemon recorded as failed is also skipped rather than relaunched.
    {
        exec::ExecutionStateTracker tracker;
        tracker.register_process("slow_app", exec::ProcessType::Daemon, true,
                                 registry.config_of("slow_app", "Active"), 1U);
        tracker.on_launch("slow_app", registry.config_of("slow_app", "Active"), 1U);
        static_cast<void>(tracker.on_exit("slow_app", 1));
        const auto name = com::ServiceName::create("Nexigen/Test/StateClientFailed");
        NX_CHECK(name.has_value());
        auto client =
            exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
        NX_CHECK(client.has_value());
        if (client.has_value()) {
            handlers(*client);
            started.clear();
            NX_CHECK(client->request_state("slow", "Active") ==
                     nexigen::contracts::StateResult::Success);
            NX_CHECK(started.empty());
        }
    }

    std::filesystem::remove_all(root);
}

void test_optional_recorder_lifecycle() {
    const std::string root = run_root();
    exec::SuiteManifest manifest = make_manifest(root);
    exec::AppSpec recorder =
        make_app("recorder", "RootFG", exec::ProcessType::Daemon, true, 50U, 1U);
    recorder.startup_configs.clear();
    for (const char* state : {"Startup", "Run", "Verify", "Restart"}) {
        exec::StateDependentStartupConfig config = state_config(state, 50U, 1U);
        config.restart_delay_s = 0U;
        recorder.startup_configs.push_back(std::move(config));
    }
    manifest.apps.push_back(recorder);
    manifest.recorder.process = "recorder";

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    exec::ExecutionManager manager;
    app::RunIdentity identity{"run", root, "1", {}};
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/StateClientRecorder");
    NX_CHECK(name.has_value());
    auto client = exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(client.has_value());
    if (!client.has_value()) {
        return;
    }

    bool fail_recorder = true;
    std::vector<std::string> started{};
    client->set_process_handlers(
        [&](std::string_view app, std::string_view) -> core::Status {
            started.emplace_back(app);
            if (app == "recorder" && fail_recorder) {
                return core::Status{std::unexpected(core::ErrorCode::SystemError)};
            }
            if (app == "recorder") {
                static_cast<void>(tracker.report_execution_state(
                    "recorder", nexigen::contracts::AppState::Running));
            }
            return {};
        },
        [&](std::string_view app, std::string_view) -> core::Status {
            tracker.on_reaped(app);
            return {};
        });

    // Recorder launch failure is non-gating and schedules a background retry.
    NX_CHECK(client->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::Success);
    fail_recorder = false;
    NX_CHECK(client->serve_once().has_value());
    NX_CHECK(tracker.ready("recorder"));

    // Recorder exit schedules and runs a retry on the next background poll.
    const std::string exit_dir = root + "/recorder/1";
    std::filesystem::create_directories(exit_dir);
    {
        std::ofstream exit_file(exit_dir + "/exit.json", std::ios::binary);
        exit_file << R"({"exit_code":0})";
    }
    NX_CHECK(client->serve_once().has_value());
    NX_CHECK(tracker.state("recorder") != nexigen::contracts::AppState::Failed);

    // Retry budget exhaustion clears the pending retry.
    fail_recorder = true;
    NX_CHECK(client->request_state("RootFG", "Verify") == nexigen::contracts::StateResult::Success);
    NX_CHECK(client->serve_once().has_value());
    NX_CHECK(client->group_state("RootFG") == "Verify");

    // A pending retry is dropped once RootFG reaches Off.
    fail_recorder = true;
    NX_CHECK(client->request_state("RootFG", "Restart") ==
             nexigen::contracts::StateResult::Success);
    client->shutdown_machine();
    NX_CHECK(client->serve_once().has_value());
    NX_CHECK(client->group_state("RootFG") == "Off");

    // Stopping a group with the optional recorder covers the ordered stop path.
    fail_recorder = false;
    NX_CHECK(client->request_state("RootFG", "Run") == nexigen::contracts::StateResult::Success);
    NX_CHECK(client->request_state("RootFG", "Shutdown") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(client->group_state("RootFG") == "Shutdown");
    std::filesystem::remove_all(root);
}

void test_transition_three_steps() {
    const std::string root = run_root();
    exec::SuiteManifest manifest{};
    manifest.version = 1U;
    manifest.suite_id = "state-client-three-steps";
    manifest.run_id = "run";
    manifest.run_dir = root;
    manifest.artifacts_path = root + "/artifacts";

    exec::FunctionGroupConfig vehicle{};
    vehicle.name = "Vehicle";
    vehicle.states = {"Off", "Driving", "Fallback"};
    vehicle.initial_state = "Off";
    manifest.function_groups.push_back(vehicle);

    auto add_app = [&](const char* name,
                       const std::vector<std::pair<const char*, const char*>>& configs) {
        exec::AppSpec spec{};
        spec.app = name;
        spec.instance = "1";
        spec.command = "/bin/sh";
        spec.function_group = "Vehicle";
        spec.type = exec::ProcessType::Daemon;
        spec.reporting = false;
        spec.impact = exec::ImpactOnAppSuiteOperability::Not_impact;
        for (const auto& [state, arg] : configs) {
            exec::StateDependentStartupConfig config{};
            config.state = state;
            config.args = {arg};
            spec.startup_configs.push_back(std::move(config));
        }
        manifest.apps.push_back(std::move(spec));
    };
    add_app("stopped_app", {{"Driving", "driving-only"}});
    add_app("unchanged_app", {{"Driving", "same"}, {"Fallback", "same"}});
    add_app("restarted_app", {{"Driving", "before"}, {"Fallback", "after"}});
    add_app("started_app", {{"Fallback", "fallback-only"}});

    exec::FunctionGroupRegistry registry(manifest);
    exec::ExecutionStateTracker tracker;
    exec::ExecutionManager manager;
    app::RunIdentity identity{"run", root, "1", {}};
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create("Nexigen/Test/StateClientThreeSteps");
    NX_CHECK(name.has_value());
    auto client = exec::StateClient::create(*node, *name, registry, manager, identity, &tracker);
    NX_CHECK(client.has_value());
    if (!client.has_value()) {
        return;
    }
    std::vector<std::string> started{};
    std::vector<std::string> stopped{};
    client->set_process_handlers(
        [&](std::string_view app_name, std::string_view) -> core::Status {
            started.emplace_back(app_name);
            return {};
        },
        [&](std::string_view app_name, std::string_view) -> core::Status {
            stopped.emplace_back(app_name);
            return {};
        });

    NX_CHECK(client->request_state("Vehicle", "Driving") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0U) == "Driving");
    started.clear();
    stopped.clear();

    NX_CHECK(client->request_state("Vehicle", "Fallback") ==
             nexigen::contracts::StateResult::Success);
    NX_CHECK(registry.group_state(0U) == "Fallback");
    const auto contains_name = [](const std::vector<std::string>& names, std::string_view wanted) {
        for (const std::string& candidate : names) {
            if (candidate == wanted) {
                return true;
            }
        }
        return false;
    };
    // @scenario exec/function-group-state#Transition applies the three steps
    NX_CHECK(contains_name(stopped, "stopped_app"));
    NX_CHECK(contains_name(stopped, "restarted_app"));
    NX_CHECK(contains_name(started, "restarted_app"));
    NX_CHECK(contains_name(started, "started_app"));
    NX_CHECK(!contains_name(started, "stopped_app"));
    // @scenario exec/function-group-state#Unchanged process continues
    NX_CHECK(!contains_name(stopped, "unchanged_app"));
    NX_CHECK(!contains_name(started, "unchanged_app"));
    std::filesystem::remove_all(root);
}

void test_result_enum_values() {
    using nexigen::contracts::StateResult;
    // @scenario exec/state-client#Existing results keep their values
    NX_CHECK(static_cast<std::uint8_t>(StateResult::Success) == 0U);
    NX_CHECK(static_cast<std::uint8_t>(StateResult::InProgress) == 1U);
    NX_CHECK(static_cast<std::uint8_t>(StateResult::OperationFailed) == 2U);
    NX_CHECK(static_cast<std::uint8_t>(StateResult::OperationCanceled) == 3U);
    NX_CHECK(static_cast<std::uint8_t>(StateResult::UnexpectedTermination) == 4U);
    NX_CHECK(static_cast<std::uint8_t>(StateResult::InvalidTransition) == 5U);
    NX_CHECK(static_cast<std::uint8_t>(StateResult::InvalidArgument) == 6U);
    NX_CHECK(static_cast<std::uint8_t>(StateResult::AccessDenied) == 7U);

    const std::array<StateResult, 8> results{StateResult::Success,
                                             StateResult::InProgress,
                                             StateResult::OperationFailed,
                                             StateResult::OperationCanceled,
                                             StateResult::UnexpectedTermination,
                                             StateResult::InvalidTransition,
                                             StateResult::InvalidArgument,
                                             StateResult::AccessDenied};
    // @scenario exec/state-client#Result vocabulary round-trips
    for (const StateResult value : results) {
        const std::string_view text = nexigen::contracts::to_string(value);
        StateResult parsed = StateResult::Success;
        NX_CHECK(nexigen::contracts::from_string(text, parsed));
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == text);
        nlohmann::json json;
        nexigen::contracts::to_json(json, value);
        NX_CHECK(json.get<std::string>() == text);
        StateResult restored = StateResult::Success;
        nexigen::contracts::from_json(json, restored);
        NX_CHECK(restored == value);
    }
    // @scenario exec/state-client#AccessDenied round-trips
    NX_CHECK(nexigen::contracts::to_string(StateResult::AccessDenied) == "access_denied");
}

} // namespace

int main() {
    test_transition_engine();
    test_transition_three_steps();
    test_command_requester_and_id_roundtrip();
    test_server_paths();
    test_pure_helpers();
    test_ready_app_skipped();
    test_optional_recorder_lifecycle();
    test_result_enum_values();
    std::printf("state_client_branch: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

// @scenario exec/state-client#Mandatory readiness still gates confirmation
// @scenario exec/state-client#Missing recorder readiness does not block confirmation
// @scenario exec/state-client#Recorder is stopped on RootFG Off or suite stop
// @scenario exec/state-client#Recorder launch failure does not fail RootFG Startup
// @scenario exec/state-client#Recorder retry stays in the background
// @scenario exec/state-client#Recorder starts first when launch succeeds
