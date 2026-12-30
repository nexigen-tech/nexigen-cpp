// nexigen::exec suite control host tests (change
// unify-exec-suite-control-path). Built only when NEXIGEN_ENABLE_COM=ON.
//
// Exercises the COM control host directly: the shared StateClient/transition
// engine, readiness gating through the per-application event channels, the
// suite-owned start/stop handlers, and the reset used by a whole-suite restart.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <nexigen/app/run_identity.hpp>
#include <nexigen/com/pubsub/client.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/contracts/application_lifecycle_event.hpp>
#include <nexigen/sm/application_state_reporter.hpp>
#include <nexigen/exec/control/control_host.hpp>
#include <nexigen/exec/control/execution_dependency.hpp>
#include <nexigen/exec/control/execution_manager.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/contracts/root_state_query.hpp>
#include <nexigen/exec/process/process_lifecycle.hpp>
#include <nexigen/exec/process/process_state.hpp>
#include <nexigen/exec/process/process_type.hpp>
#include <nexigen/exec/control/recovery_handler.hpp>
#include <nexigen/contracts/state_ack.hpp>
#include <nexigen/contracts/state_command.hpp>
#include <nexigen/contracts/state_result.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/suite/suite_state.hpp>
#include <nexigen/exec/suite/suite_status.hpp>
#include <nexigen/contracts/recovery_request.hpp>
#include <nexigen/contracts/recovery_response.hpp>
#include <nexigen/phm/supervisor.hpp>
#include <nexigen/phm/watchdog.hpp>
#include "../support/com_raw_test_support.hpp"

namespace app = nexigen::app;
namespace com = nexigen::com;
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

[[nodiscard]] exec::SuiteManifest make_manifest(const std::string& run_dir) {
    exec::SuiteManifest manifest;
    manifest.version = 1;
    manifest.suite_id = "control_host";
    manifest.run_id = "test";
    manifest.run_dir = run_dir;
    manifest.artifacts_path = run_dir + "/artifacts";
    exec::FunctionGroupConfig group;
    group.name = "ready_group";
    group.states = {"Off", "Run"};
    manifest.function_groups.push_back(group);

    exec::AppSpec service;
    service.app = "service";
    service.instance = "1";
    service.command = "/bin/true";
    service.function_group = "ready_group";
    service.reporting = true;
    service.type = exec::ProcessType::Daemon;
    exec::StateDependentStartupConfig service_config;
    service_config.state = "Run";
    service.startup_configs.push_back(service_config);
    manifest.apps.push_back(service);

    exec::AppSpec client;
    client.app = "client";
    client.instance = "1";
    client.command = "/bin/true";
    client.function_group = "ready_group";
    client.reporting = false;
    client.type = exec::ProcessType::Daemon;
    exec::StateDependentStartupConfig client_config;
    client_config.state = "Run";
    client_config.dependencies.push_back(
        exec::ExecutionDependency{"service", exec::ProcessState::Running});
    client.startup_configs.push_back(client_config);
    manifest.apps.push_back(client);
    return manifest;
}

template <class Req, class Resp>
[[nodiscard]] bool request_service_exists(com::Node& node, const char* name) {
    static_cast<void>(node);
    const auto service = com::ServiceName::create(name);
    if (!service.has_value()) {
        return false;
    }
    auto opened = com::raw_test_support::raw_node()
                      .service_builder(com::raw_test_support::raw_service_name(*service))
                      .request_response<Req, Resp>()
                      .open();
    return opened.has_value();
}

template <class T> [[nodiscard]] bool publish_service_exists(com::Node& node, const char* name) {
    static_cast<void>(node);
    const auto service = com::ServiceName::create(name);
    if (!service.has_value()) {
        return false;
    }
    auto opened = com::raw_test_support::raw_node()
                      .service_builder(com::raw_test_support::raw_service_name(*service))
                      .publish_subscribe<T>()
                      .open();
    return opened.has_value();
}

[[nodiscard]] bool event_service_exists(com::Node& node, const char* name) {
    static_cast<void>(node);
    const auto service = com::ServiceName::create(name);
    if (!service.has_value()) {
        return false;
    }
    auto opened = com::raw_test_support::raw_node()
                      .service_builder(com::raw_test_support::raw_service_name(*service))
                      .event()
                      .open();
    return opened.has_value();
}

void test_run_scoped_suite_services() {
    exec::install_control_host_factory();
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        exec::set_control_host_factory(nullptr);
        return;
    }
    exec::SuiteManifest manifest_a = make_manifest("/tmp/opencode/suite_control_run_scope_a");
    manifest_a.suite_id = "run_scope_a";
    manifest_a.run_id = "run-42";
    exec::SuiteManifest manifest_b = make_manifest("/tmp/opencode/suite_control_run_scope_b");
    manifest_b.suite_id = "run_scope_b";
    manifest_b.run_id = "run-b";
    app::RunIdentity identity_a{manifest_a.run_id, manifest_a.run_dir, "1", {}};
    app::RunIdentity identity_b{manifest_b.run_id, manifest_b.run_dir, "1", {}};
    auto host_a = exec::control_host_factory()(manifest_a, identity_a);
    auto host_b = exec::control_host_factory()(manifest_b, identity_b);
    NX_CHECK(host_a != nullptr && host_b != nullptr);
    if (host_a == nullptr || host_b == nullptr) {
        exec::set_control_host_factory(nullptr);
        return;
    }

    using StateCommand = nexigen::contracts::StateCommand;
    using StateAck = nexigen::contracts::StateAck;
    using RootResult = nexigen::contracts::InitialRootStateTransitionResultResponse;
    using RecoveryRequest = nexigen::contracts::RecoveryRequest;
    using RecoveryResponse = nexigen::contracts::RecoveryResponse;

    // @scenario exec/app-suite#No unscoped EM health fallback exists
    NX_CHECK(event_service_exists(*node, "Nexigen/run-42/EM/Health"));
    NX_CHECK(!event_service_exists(*node, "Nexigen/EM/Health"));

    // @scenario exec/root-function-group#Legacy query service is not opened
    NX_CHECK(request_service_exists<std::monostate, RootResult>(
        *node, "Nexigen/run-42/EM/InitialRootStateTransitionResult"));
    NX_CHECK(!request_service_exists<std::monostate, RootResult>(
        *node, "Nexigen/EM/InitialRootStateTransitionResult"));

    // @scenario exec/state-client#Legacy control names are not opened
    NX_CHECK(
        request_service_exists<StateCommand, StateAck>(*node, "Nexigen/run-42/EM/StateCommand"));
    NX_CHECK(request_service_exists<StateCommand, StateAck>(
        *node, "Nexigen/run-42/EM/StateCommandEmergency"));
    NX_CHECK(!request_service_exists<StateCommand, StateAck>(*node, "Nexigen/EM/StateCommand"));
    NX_CHECK(
        !request_service_exists<StateCommand, StateAck>(*node, "Nexigen/EM/StateCommandEmergency"));
    // @scenario exec/application-state#Legacy readiness channel is not opened in suite mode
    NX_CHECK(publish_service_exists<nexigen::contracts::ApplicationLifecycleEvent>(
        *node, "Nexigen/run-42/EM/State/service"));
    NX_CHECK(!publish_service_exists<nexigen::contracts::ApplicationLifecycleEvent>(
        *node, "Nexigen/EM/State/service"));

    // @scenario exec/app-suite#Recovery service is run-scoped
    NX_CHECK(request_service_exists<RecoveryRequest, RecoveryResponse>(
        *node, "Nexigen/run-42/PHM/Recovery"));
    NX_CHECK(request_service_exists<RecoveryRequest, RecoveryResponse>(
        *node, "Nexigen/run-b/PHM/Recovery"));
    NX_CHECK(
        !request_service_exists<RecoveryRequest, RecoveryResponse>(*node, "Nexigen/PHM/Recovery"));

    // @scenario com/run-scoped-channels#Suite emits nothing on legacy names
    // @scenario exec/process-lifecycle-events#Lifecycle channels are run-scoped
    NX_CHECK(publish_service_exists<exec::ProcessLifecycleEvent>(
        *node, "Nexigen/run-42/PHM/ExecutionState"));
    NX_CHECK(
        !publish_service_exists<exec::ProcessLifecycleEvent>(*node, "Nexigen/PHM/ExecutionState"));
    NX_CHECK(event_service_exists(*node, "Nexigen/run-42/PHM/ExecutionStateEvent"));
    NX_CHECK(!event_service_exists(*node, "Nexigen/PHM/ExecutionStateEvent"));

    exec::set_control_host_factory(nullptr);
}

void test_control_host() {
    exec::install_control_host_factory();
    NX_CHECK(exec::control_host_factory() != nullptr);

    const exec::SuiteManifest manifest = make_manifest("/tmp/opencode/suite_control_host");
    app::RunIdentity identity{manifest.run_id, manifest.run_dir, "1", {}};
    auto host = exec::control_host_factory()(manifest, identity);
    NX_CHECK(host != nullptr);
    if (host == nullptr) {
        return;
    }

    std::vector<std::string> started;
    std::vector<std::string> stopped;
    std::vector<exec::ProcessState> stop_states;
    host->set_start_handler([&started](std::string_view name, std::string_view) -> core::Status {
        started.emplace_back(name);
        return {};
    });
    host->set_stop_handler(
        [&host, &stopped, &stop_states](std::string_view name, std::string_view) -> core::Status {
            stop_states.push_back(host->process_state(name));
            stopped.emplace_back(name);
            return {};
        });

    // EM health heartbeat: a PHM listener sees checkpoint id 1 after one poll.
    {
        auto health_node = com::Node::create();
        NX_CHECK(health_node.has_value());
        const auto health_name = com::ServiceName::create("Nexigen/test/EM/Health");
        NX_CHECK(health_name.has_value());
        auto health_listener = com::EventListener::create(*health_node, *health_name);
        NX_CHECK(health_listener.has_value());
        // @scenario exec/app-suite#The EM heartbeat reaches PHM
        bool saw_heartbeat = false;
        for (int i = 0; i < 100 && !saw_heartbeat; ++i) {
            host->poll();
            const auto collected = health_listener->try_wait(
                [&saw_heartbeat](com::EventId id) { saw_heartbeat = id.as_value() == 1U; });
            NX_CHECK(collected.has_value());
            if (!saw_heartbeat) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        NX_CHECK(saw_heartbeat);
    }

    // Unknown group is rejected.
    NX_CHECK(host->request_state("missing", "Run") ==
             nexigen::contracts::StateResult::InvalidArgument);

    // The reporting service starts; the dependent client waits for readiness.
    // @scenario exec/state-client#Suite readiness gates confirmation
    NX_CHECK(host->request_state("ready_group", "Run") ==
             nexigen::contracts::StateResult::InProgress);
    // @scenario exec/state-client#Start handler launches the supervised process
    NX_CHECK(started.size() == 1U && started.front() == "service");
    NX_CHECK(host->transition_active("ready_group"));
    NX_CHECK(host->group_state("ready_group") == "Off");
    NX_CHECK(!host->ready("service"));

    // Recovery restart: rejected while the application is starting, allowed
    // once it is running, and never budgeted as an abnormal-termination retry.
    int restarts = 0;
    host->set_restart_handler([&restarts](std::string_view) -> core::Status {
        ++restarts;
        return {};
    });
    host->on_launched("service");
    NX_CHECK(!host->restart_process("service").has_value());
    NX_CHECK(restarts == 0);

    auto reporter_node = com::Node::create();
    NX_CHECK(reporter_node.has_value());
    auto reporter =
        nexigen::sm::ApplicationStateReporter::create_for_run(*reporter_node, "test", "service");
    NX_CHECK(reporter.has_value());
    if (reporter) {
        NX_CHECK(reporter->report(nexigen::contracts::AppState::Running).has_value());
    }
    for (int i = 0; i < 100 && !host->ready("service"); ++i) {
        host->poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(host->ready("service"));
    NX_CHECK(host->app_state("service") == nexigen::contracts::AppState::Running);

    // A running application accepts the recovery restart and the callback runs
    // exactly once.
    NX_CHECK(host->restart_process("service").has_value());
    NX_CHECK(restarts == 1);

    // Readiness releases the dependent and confirms the target state.
    NX_CHECK(host->request_state("ready_group", "Run") == nexigen::contracts::StateResult::Success);
    NX_CHECK(host->group_state("ready_group") == "Run");
    NX_CHECK(!host->transition_active("ready_group"));
    NX_CHECK(started.size() == 2U && started[1] == "client");

    // Off stops in reverse dependency order: client before service.
    NX_CHECK(host->request_state("ready_group", "Off") == nexigen::contracts::StateResult::Success);
    NX_CHECK(host->group_state("ready_group") == "Off");
    NX_CHECK(stopped.size() == 2U);
    // @scenario exec/process-supervision#Termination follows reverse order
    // @scenario exec/state-client#Stop handler uses the suite stop path
    NX_CHECK(stopped.size() == 2U && stopped[0] == "client" && stopped[1] == "service");
    NX_CHECK(stop_states.size() == 2U && stop_states[0] == exec::ProcessState::Terminating &&
             stop_states[1] == exec::ProcessState::Terminating);
    NX_CHECK(host->process_state("service") == exec::ProcessState::Terminated);
    NX_CHECK(host->process_state("client") == exec::ProcessState::Terminated);

    // Reset re-arms the transition, proving a whole-suite restart can re-enter
    // the configured initial state without a stale current state.
    host->reset_groups();
    NX_CHECK(!host->transition_active("ready_group"));
    NX_CHECK(host->group_state("ready_group") == "Off");
    NX_CHECK(host->request_state("ready_group", "Run") ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(started.size() == 3U && started[2] == "service");

    exec::set_control_host_factory(nullptr);
}

/// Drain every buffered lifecycle sample into a readable list.
void drain_lifecycle(com::Subscriber<exec::ProcessLifecycleEvent>& subscriber,
                     std::vector<std::string>& out, std::vector<std::string>* groups = nullptr) {
    for (;;) {
        auto received = subscriber.receive();
        if (!received || !received->has_value()) {
            return;
        }
        const exec::ProcessLifecycleEvent& event = (*received)->payload();
        out.push_back(std::string(event.app) + ":" + std::string(exec::to_string(event.state)));
        if (groups != nullptr) {
            groups->push_back(std::string(event.function_group));
        }
    }
}

/// Whether one application's sample with the given state is present.
[[nodiscard]] bool lifecycle_seen(const std::vector<std::string>& events, std::string_view app,
                                  std::string_view state) {
    for (const std::string& event : events) {
        if (event == std::string(app) + ":" + std::string(state)) {
            return true;
        }
    }
    return false;
}

/// Whether one application's samples are ordered Running -> Terminating -> Terminated.
[[nodiscard]] bool lifecycle_order_ok(const std::vector<std::string>& events,
                                      std::string_view app) {
    std::optional<std::size_t> running;
    std::optional<std::size_t> terminating;
    std::optional<std::size_t> terminated;
    for (std::size_t i = 0; i < events.size(); ++i) {
        if (events[i] == std::string(app) + ":Running") {
            running = i;
        } else if (events[i] == std::string(app) + ":Terminating") {
            terminating = i;
        } else if (events[i] == std::string(app) + ":Terminated") {
            terminated = i;
        }
    }
    return running && terminating && terminated && *running < *terminating &&
           *terminating < *terminated;
}

/// Whether the named states for one application appear in the given order.
[[nodiscard]] bool lifecycle_sequence_ok(const std::vector<std::string>& events,
                                         std::string_view app,
                                         std::initializer_list<std::string_view> states) {
    std::size_t search_from = 0;
    for (const std::string_view state : states) {
        bool found = false;
        for (std::size_t i = search_from; i < events.size(); ++i) {
            if (events[i] == std::string(app) + ":" + std::string(state)) {
                search_from = i + 1;
                found = true;
                break;
            }
        }
        if (!found) {
            return false;
        }
    }
    return true;
}

/// Report the service ready and poll until the host observes it.
[[nodiscard]] bool report_service_running(exec::ControlHost& host,
                                          nexigen::sm::ApplicationStateReporter& reporter) {
    if (!reporter.report(nexigen::contracts::AppState::Running).has_value()) {
        return false;
    }
    for (int i = 0; i < 100 && !host.ready("service"); ++i) {
        host.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    host.poll();
    return host.ready("service");
}

/// Observe the EM→PHM lifecycle samples across one Run/Off cycle.
void test_lifecycle_publication() {
    exec::install_control_host_factory();
    const exec::SuiteManifest manifest = make_manifest("/tmp/opencode/suite_control_lifecycle");
    app::RunIdentity identity{manifest.run_id, manifest.run_dir, "1", {}};
    auto host = exec::control_host_factory()(manifest, identity);
    NX_CHECK(host != nullptr);
    if (host == nullptr) {
        return;
    }
    int start_attempts = 0;
    host->set_start_handler([&start_attempts](std::string_view, std::string_view) -> core::Status {
        ++start_attempts;
        return {};
    });
    host->set_stop_handler([](std::string_view, std::string_view) -> core::Status { return {}; });

    auto observer_node = com::Node::create();
    NX_CHECK(observer_node.has_value());
    const auto lifecycle_name = com::ServiceName::create("Nexigen/test/PHM/ExecutionState");
    const auto lifecycle_event_name =
        com::ServiceName::create("Nexigen/test/PHM/ExecutionStateEvent");
    NX_CHECK(lifecycle_name.has_value() && lifecycle_event_name.has_value());
    auto subscriber = com::Subscriber<exec::ProcessLifecycleEvent>::create(*observer_node,
                                                                           *lifecycle_name, 64, 64);
    auto listener = com::EventListener::create(*observer_node, *lifecycle_event_name);
    NX_CHECK(subscriber.has_value() && listener.has_value());
    std::vector<std::string> lifecycle;
    std::vector<std::string> lifecycle_groups;

    NX_CHECK(host->request_state("ready_group", "Run") ==
             nexigen::contracts::StateResult::InProgress);
    auto reporter_node = com::Node::create();
    NX_CHECK(reporter_node.has_value());
    auto reporter =
        nexigen::sm::ApplicationStateReporter::create_for_run(*reporter_node, "test", "service");
    NX_CHECK(reporter.has_value());
    if (reporter) {
        NX_CHECK(reporter->report(nexigen::contracts::AppState::Running).has_value());
    }
    for (int i = 0; i < 100 && !host->ready("service"); ++i) {
        host->poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    host->poll();
    drain_lifecycle(*subscriber, lifecycle, &lifecycle_groups);
    // @scenario exec/process-lifecycle-events#Readiness publishes Running
    NX_CHECK(lifecycle_seen(lifecycle, "service", "Running"));
    // The lifecycle sample names the Function Group PHM must escalate to.
    bool group_carried = false;
    for (const std::string& group : lifecycle_groups) {
        if (group == "ready_group") {
            group_carried = true;
        }
    }
    NX_CHECK(group_carried);

    // Steady state: repeated polls with no process transitions stay silent.
    host->poll();
    std::vector<std::string> steady_state;
    drain_lifecycle(*subscriber, steady_state);
    for (int i = 0; i < 10; ++i) {
        host->poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    drain_lifecycle(*subscriber, steady_state);
    // @scenario exec/process-lifecycle-events#Steady state stays quiet
    NX_CHECK(steady_state.empty());

    // A spent restart budget publishes the terminal lifecycle state.
    const int attempts_before_failure = start_attempts;
    host->on_failed("service");
    drain_lifecycle(*subscriber, lifecycle);
    // @scenario exec/process-supervision#Exhausted budget reports Failed
    NX_CHECK(lifecycle_seen(lifecycle, "service", "Failed"));
    // @scenario exec/process-lifecycle-events#Exhausted budget publishes Failed once
    const auto failed_count = [&lifecycle] {
        int count = 0;
        for (const std::string& event : lifecycle) {
            if (event == "service:Failed") {
                ++count;
            }
        }
        return count;
    };
    NX_CHECK(failed_count() == 1);
    for (int i = 0; i < 5; ++i) {
        host->poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    drain_lifecycle(*subscriber, lifecycle);
    NX_CHECK(failed_count() == 1);
    NX_CHECK(start_attempts == attempts_before_failure);

    NX_CHECK(host->request_state("ready_group", "Run") == nexigen::contracts::StateResult::Success);
    host->poll();
    drain_lifecycle(*subscriber, lifecycle);
    NX_CHECK(lifecycle_seen(lifecycle, "client", "Running"));

    NX_CHECK(host->request_state("ready_group", "Off") == nexigen::contracts::StateResult::Success);
    host->poll();
    drain_lifecycle(*subscriber, lifecycle);
    // @scenario exec/process-lifecycle-events#Stop publishes Terminating then Terminated
    NX_CHECK(lifecycle_order_ok(lifecycle, "service"));
    NX_CHECK(lifecycle_order_ok(lifecycle, "client"));
    exec::set_control_host_factory(nullptr);
}

/// Publishing lifecycle samples without any PHM subscriber is harmless.
void test_lifecycle_without_phm_subscriber() {
    exec::install_control_host_factory();
    exec::SuiteManifest manifest = make_manifest("/tmp/opencode/suite_control_lifecycle_no_phm");
    manifest.run_id = "no-phm-" + std::to_string(static_cast<long long>(::getpid()));
    app::RunIdentity identity{manifest.run_id, manifest.run_dir, "1", {}};
    auto host = exec::control_host_factory()(manifest, identity);
    NX_CHECK(host != nullptr);
    if (host == nullptr) {
        return;
    }
    int starts = 0;
    int stops = 0;
    host->set_start_handler([&starts](std::string_view, std::string_view) -> core::Status {
        ++starts;
        return {};
    });
    host->set_stop_handler([&stops](std::string_view, std::string_view) -> core::Status {
        ++stops;
        return {};
    });

    NX_CHECK(host->request_state("ready_group", "Run") ==
             nexigen::contracts::StateResult::InProgress);
    auto reporter_node = com::Node::create();
    NX_CHECK(reporter_node.has_value());
    auto reporter = nexigen::sm::ApplicationStateReporter::create_for_run(
        *reporter_node, manifest.run_id, "service");
    NX_CHECK(reporter.has_value());
    if (!reporter) {
        exec::set_control_host_factory(nullptr);
        return;
    }
    NX_CHECK(report_service_running(*host, *reporter));
    // @scenario exec/process-lifecycle-events#No PHM subscriber is harmless
    NX_CHECK(host->ready("service"));
    NX_CHECK(starts >= 1);
    NX_CHECK(host->request_state("ready_group", "Off") == nexigen::contracts::StateResult::Success);
    NX_CHECK(stops >= 1);
    host->poll();
    NX_CHECK(host->process_state("service") == exec::ProcessState::Terminated ||
             host->process_state("service") == exec::ProcessState::Idle);
    exec::set_control_host_factory(nullptr);
}

/// An accepted recovery restart and its following stop/relaunch publish the
/// Terminating, Terminated and Running lifecycle samples in order.
void test_recovery_restart_lifecycle() {
    exec::install_control_host_factory();
    const exec::SuiteManifest manifest =
        make_manifest("/tmp/opencode/suite_control_recovery_lifecycle");
    app::RunIdentity identity{manifest.run_id, manifest.run_dir, "1", {}};
    auto host = exec::control_host_factory()(manifest, identity);
    NX_CHECK(host != nullptr);
    if (host == nullptr) {
        return;
    }
    host->set_start_handler([](std::string_view, std::string_view) -> core::Status { return {}; });
    host->set_stop_handler([](std::string_view, std::string_view) -> core::Status { return {}; });
    int restarts = 0;
    host->set_restart_handler([&restarts](std::string_view) -> core::Status {
        ++restarts;
        return {};
    });

    auto observer_node = com::Node::create();
    NX_CHECK(observer_node.has_value());
    const auto lifecycle_name = com::ServiceName::create("Nexigen/test/PHM/ExecutionState");
    const auto lifecycle_event_name =
        com::ServiceName::create("Nexigen/test/PHM/ExecutionStateEvent");
    NX_CHECK(lifecycle_name.has_value() && lifecycle_event_name.has_value());
    if (!observer_node.has_value() || !lifecycle_name.has_value() ||
        !lifecycle_event_name.has_value()) {
        return;
    }
    auto subscriber = com::Subscriber<exec::ProcessLifecycleEvent>::create(*observer_node,
                                                                           *lifecycle_name, 64, 64);
    auto listener = com::EventListener::create(*observer_node, *lifecycle_event_name);
    NX_CHECK(subscriber.has_value() && listener.has_value());
    if (!subscriber.has_value() || !listener.has_value()) {
        return;
    }
    std::vector<std::string> lifecycle;

    auto reporter_node = com::Node::create();
    NX_CHECK(reporter_node.has_value());
    auto reporter =
        nexigen::sm::ApplicationStateReporter::create_for_run(*reporter_node, "test", "service");
    NX_CHECK(reporter.has_value());
    if (!reporter_node.has_value() || !reporter.has_value()) {
        return;
    }

    NX_CHECK(host->request_state("ready_group", "Run") ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(report_service_running(*host, *reporter));
    drain_lifecycle(*subscriber, lifecycle);
    NX_CHECK(lifecycle_seen(lifecycle, "service", "Running"));
    lifecycle.clear();

    NX_CHECK(host->restart_process("service").has_value());
    NX_CHECK(restarts == 1);
    NX_CHECK(host->request_state("ready_group", "Off") == nexigen::contracts::StateResult::Success);
    host->poll();
    NX_CHECK(host->request_state("ready_group", "Run") ==
             nexigen::contracts::StateResult::InProgress);
    NX_CHECK(report_service_running(*host, *reporter));
    drain_lifecycle(*subscriber, lifecycle);
    // @scenario exec/process-supervision#Accepted restart still publishes lifecycle
    NX_CHECK(lifecycle_sequence_ok(lifecycle, "service", {"Terminating", "Terminated", "Running"}));
    exec::set_control_host_factory(nullptr);
}

/// Wait until a path exists, polling at a fixed interval.
[[nodiscard]] bool wait_for_path(const std::string& path, int attempts, int interval_ms) {
    for (int i = 0; i < attempts; ++i) {
        if (std::filesystem::exists(path)) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(interval_ms));
    }
    return std::filesystem::exists(path);
}

/// Build the end-to-end suite: a reporting provider and a dependent consumer.
[[nodiscard]] exec::SuiteManifest make_e2e_manifest(const std::string& run_dir,
                                                    const std::string& artifacts,
                                                    const std::string& marker) {
    exec::SuiteManifest manifest;
    manifest.version = 1;
    manifest.suite_id = "e2e_control";
    manifest.run_id = "test";
    manifest.run_dir = run_dir;
    manifest.artifacts_path = artifacts;
    manifest.suite_restart_attempts = 0;
    manifest.suite_restart_delay_s = 0;
    exec::FunctionGroupConfig group;
    group.name = "e2e_group";
    group.states = {"Off", "Run"};
    group.initial_state = "Run";
    manifest.function_groups.push_back(group);

    exec::FunctionGroupConfig machine;
    machine.name = "RootFG";
    machine.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
    machine.initial_state = "Startup";
    manifest.function_groups.push_back(machine);

    exec::AppSpec platform_init;
    platform_init.app = "platform_init";
    platform_init.instance = "1";
    platform_init.command = "/bin/sh";
    platform_init.function_group = "RootFG";
    platform_init.reporting = false;
    platform_init.type = exec::ProcessType::Oneshot;
    platform_init.impact = exec::ImpactOnAppSuiteOperability::Not_impact;
    exec::StateDependentStartupConfig platform_config;
    platform_config.state = "Startup";
    platform_config.args = {"-c", "exit 0"};
    platform_init.startup_configs.push_back(platform_config);
    manifest.apps.push_back(platform_init);

    exec::AppSpec provider;
    provider.app = "provider";
    provider.instance = "1";
    provider.command = "/bin/sh";
    provider.function_group = "e2e_group";
    provider.reporting = true;
    provider.type = exec::ProcessType::Daemon;
    exec::StateDependentStartupConfig provider_config;
    provider_config.state = "Run";
    provider_config.args = {"-c", "exec sleep 60"};
    provider.startup_configs.push_back(provider_config);
    manifest.apps.push_back(provider);

    exec::AppSpec consumer;
    consumer.app = "consumer";
    consumer.instance = "1";
    consumer.command = "/bin/sh";
    consumer.function_group = "e2e_group";
    consumer.reporting = false;
    consumer.type = exec::ProcessType::Daemon;
    exec::StateDependentStartupConfig consumer_config;
    consumer_config.state = "Run";
    consumer_config.args = {"-c", "echo consumed >> " + marker + "; exec sleep 60"};
    consumer_config.dependencies.push_back(
        exec::ExecutionDependency{"provider", exec::ProcessState::Running});
    consumer.startup_configs.push_back(consumer_config);
    manifest.apps.push_back(consumer);

    exec::AppSpec recorder;
    recorder.app = "recorder";
    recorder.instance = "1";
    recorder.command = "/bin/true";
    recorder.function_group = "RootFG";
    recorder.reporting = false;
    recorder.type = exec::ProcessType::Oneshot;
    recorder.impact = exec::ImpactOnAppSuiteOperability::Not_impact;
    exec::StateDependentStartupConfig recorder_config;
    recorder_config.state = "Startup";
    recorder.startup_configs.push_back(recorder_config);
    manifest.apps.push_back(recorder);
    manifest.recorder.process = "recorder";
    return manifest;
}

/// Send SetState until the transition confirms or the attempts run out.
[[nodiscard]] std::optional<nexigen::contracts::StateAck>
request_state(com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>& client,
              const char* group_name, const char* target) {
    std::optional<nexigen::contracts::StateAck> ack;
    for (int i = 0; i < 200; ++i) {
        nexigen::contracts::StateCommand command{};
        std::snprintf(command.function_group, sizeof(command.function_group), "%s", group_name);
        std::snprintf(command.target_state, sizeof(command.target_state), "%s", target);
        const auto response = client.call(command, std::chrono::milliseconds(500));
        if (response) {
            ack = *response;
            if (ack->result == nexigen::contracts::StateResult::Success) {
                break;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return ack;
}

/// A RootFG that starts Off is recorded as a successful EM-owned result.
void test_machinefg_off_initial() {
    exec::install_control_host_factory();
    exec::SuiteManifest manifest = make_manifest("/tmp/opencode/suite_control_machine_off");
    exec::FunctionGroupConfig machine;
    machine.name = "RootFG";
    machine.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
    machine.initial_state = "Off";
    manifest.function_groups.push_back(machine);
    app::RunIdentity identity{manifest.run_id, manifest.run_dir, "1", {}};
    auto host = exec::control_host_factory()(manifest, identity);
    NX_CHECK(host != nullptr);
    if (host == nullptr) {
        return;
    }
    NX_CHECK(host->request_state("RootFG", "Off") == nexigen::contracts::StateResult::Success);
    NX_CHECK(host->group_state("RootFG") == "Off");

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto query_name =
        com::ServiceName::create("Nexigen/test/EM/InitialRootStateTransitionResult");
    NX_CHECK(query_name.has_value());
    auto query =
        com::Client<std::monostate, nexigen::contracts::InitialRootStateTransitionResultResponse>::
            create(*node, *query_name);
    NX_CHECK(query.has_value());
    nexigen::contracts::StateResult result = nexigen::contracts::StateResult::InProgress;
    std::atomic<bool> query_done{false};
    std::thread poller([&host, &query_done] {
        while (!query_done.load(std::memory_order_acquire)) {
            host->poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    const auto response = query->call(std::monostate{}, std::chrono::milliseconds(500));
    if (response) {
        result = response->result;
    }
    query_done.store(true, std::memory_order_release);
    poller.join();
    NX_CHECK(result == nexigen::contracts::StateResult::Success);
    exec::set_control_host_factory(nullptr);
}

/// Wait until the EM reports a terminal initial RootFG result.
[[nodiscard]] nexigen::contracts::StateResult wait_for_initial_machine_result(
    com::Client<std::monostate, nexigen::contracts::InitialRootStateTransitionResultResponse>&
        query) {
    nexigen::contracts::StateResult result = nexigen::contracts::StateResult::InProgress;
    for (int i = 0; i < 100 && result == nexigen::contracts::StateResult::InProgress; ++i) {
        const auto response = query.call(std::monostate{}, std::chrono::milliseconds(200));
        if (response) {
            result = response->result;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return result;
}

/// Poll the control host while one initial RootFG result query completes.
[[nodiscard]] nexigen::contracts::StateResult query_initial_result(exec::ControlHost& host,
                                                                   std::string_view run_id) {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return nexigen::contracts::StateResult::InvalidArgument;
    }
    const std::string service =
        "Nexigen/" + std::string(run_id) + "/EM/InitialRootStateTransitionResult";
    const auto query_name = com::ServiceName::create(service.c_str());
    NX_CHECK(query_name.has_value());
    if (!query_name.has_value()) {
        return nexigen::contracts::StateResult::InvalidArgument;
    }
    auto query =
        com::Client<std::monostate, nexigen::contracts::InitialRootStateTransitionResultResponse>::
            create(*node, *query_name);
    NX_CHECK(query.has_value());
    if (!query.has_value()) {
        return nexigen::contracts::StateResult::InvalidArgument;
    }
    nexigen::contracts::StateResult result = nexigen::contracts::StateResult::InProgress;
    std::atomic<bool> query_done{false};
    std::thread poller([&host, &query_done] {
        while (!query_done.load(std::memory_order_acquire)) {
            host.poll();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    const auto response = query->call(std::monostate{}, std::chrono::milliseconds(500));
    if (response) {
        result = response->result;
    }
    query_done.store(true, std::memory_order_release);
    poller.join();
    return result;
}

/// Switch the application group Off and wait until both apps are Stopped.
[[nodiscard]] bool stop_group_and_wait(
    const std::string& suite_dir,
    com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>& client) {
    const auto stopped = request_state(client, "e2e_group", "Off");
    if (!stopped || stopped->result != nexigen::contracts::StateResult::Success) {
        return false;
    }
    for (int i = 0; i < 100; ++i) {
        exec::SuiteStatus status{};
        if (!exec::suite_status(suite_dir, status).has_value()) {
            return false;
        }
        bool all_stopped = true;
        bool saw_group_app = false;
        for (const exec::SuiteAppStatus& app : status.apps) {
            if (app.app != "provider" && app.app != "consumer") {
                continue;
            }
            saw_group_app = true;
            all_stopped = all_stopped && app.state == nexigen::contracts::AppState::Stopped;
        }
        if (all_stopped && saw_group_app) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

/// End-to-end through the real detached suite supervisor: a reporting daemon
/// gates its dependent, the initial state enters through the transition engine,
/// and a SetState command switches the group.
void test_suite_control_path() {
    exec::install_control_host_factory();
    NX_CHECK(exec::control_host_factory() != nullptr);

    const std::string root = "/tmp/opencode/suite_control_e2e";
    const std::string run_dir = root + "/run";
    const std::string artifacts = root + "/artifacts";
    const std::string marker = root + "/consumed";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(run_dir, error);
    std::filesystem::create_directories(artifacts, error);

    const exec::SuiteManifest manifest = make_e2e_manifest(run_dir, artifacts, marker);
    std::string suite_dir;
    // @scenario exec/app-suite#A deployment without the channel is unaffected
    NX_CHECK(exec::start_suite(manifest, suite_dir).has_value());
    NX_CHECK(!suite_dir.empty());
    if (suite_dir.empty()) {
        std::filesystem::remove_all(root, error);
        return;
    }

    // The provider is launched by the transition engine; the dependent must not
    // start until the provider reports readiness.
    static_cast<void>(wait_for_path(suite_dir + "/suite-state.json", 100, 20));
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    NX_CHECK(!std::filesystem::exists(marker));

    auto node = com::Node::create();
    NX_CHECK(node.has_value());

    // The EM owns the initial RootFG transition and exposes its result.
    const auto query_name =
        com::ServiceName::create("Nexigen/test/EM/InitialRootStateTransitionResult");
    NX_CHECK(query_name.has_value());
    auto query =
        com::Client<std::monostate, nexigen::contracts::InitialRootStateTransitionResultResponse>::
            create(*node, *query_name);
    NX_CHECK(query.has_value());
    // @scenario exec/root-function-group#Startup is entered by the EM
    // @scenario exec/root-function-group#Initial result is recorded
    // @scenario exec/root-function-group#State Manager reads a successful startup
    NX_CHECK(wait_for_initial_machine_result(*query) == nexigen::contracts::StateResult::Success);

    const auto service = com::ServiceName::create("Nexigen/test/EM/StateCommand");
    NX_CHECK(service.has_value());
    auto client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *service);
    NX_CHECK(client.has_value());
    if (!client.has_value()) {
        NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
        std::filesystem::remove_all(root, error);
        return;
    }

    // RootFG Off is EM-owned and rejected over the public channel.
    {
        nexigen::contracts::StateCommand off{};
        std::snprintf(off.function_group, sizeof(off.function_group), "%s", "RootFG");
        std::snprintf(off.target_state, sizeof(off.target_state), "%s", "Off");
        const auto ack = client->call(off, std::chrono::milliseconds(500));
        NX_CHECK(ack.has_value() &&
                 ack->result == nexigen::contracts::StateResult::InvalidTransition);
    }

    // Application groups do not leave Off before RootFG reaches Run.
    {
        const auto early = request_state(*client, "e2e_group", "Run");
        NX_CHECK(early.has_value() &&
                 (early->result == nexigen::contracts::StateResult::InvalidTransition ||
                  early->result == nexigen::contracts::StateResult::InvalidArgument));
        NX_CHECK(!std::filesystem::exists(marker));
    }

    // The State Manager promotes RootFG to Run; then the application group
    // starts through the same transition engine.
    // @scenario exec/state-client#Suite supervisor receives SetState
    const auto root_run = request_state(*client, "RootFG", "Run");
    NX_CHECK(root_run.has_value() && root_run->result == nexigen::contracts::StateResult::Success);
    // @scenario exec/app-suite#Application group starts after RootFG Run
    const auto started = request_state(*client, "e2e_group", "Run");
    NX_CHECK(started.has_value() && started->result == nexigen::contracts::StateResult::InProgress);

    auto reporter =
        nexigen::sm::ApplicationStateReporter::create_for_run(*node, "test", "provider");
    NX_CHECK(reporter.has_value());
    NX_CHECK(reporter->report(nexigen::contracts::AppState::Running).has_value());

    // The application-group Run confirms once the provider is ready; the
    // dependent consumer launches and records its marker.
    const auto confirmed = request_state(*client, "e2e_group", "Run");
    NX_CHECK(confirmed.has_value() &&
             confirmed->result == nexigen::contracts::StateResult::Success);
    for (int i = 0; i < 200; ++i) {
        if (reporter) {
            NX_CHECK(reporter->report(nexigen::contracts::AppState::Running).has_value());
        }
        if (std::filesystem::exists(marker)) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    // @scenario exec/app-suite#Suite start enters the configured state
    NX_CHECK(std::filesystem::exists(marker));

    // A state command switches the group off and stops both processes.
    NX_CHECK(stop_group_and_wait(suite_dir, *client));

    NX_CHECK(exec::stop_suite(suite_dir, 2).has_value());
    std::filesystem::remove_all(root, error);
    exec::set_control_host_factory(nullptr);
}

void test_recovery_handler() {
    const auto name = com::ServiceName::create("Nexigen/Test/ExecRecovery");
    NX_CHECK(name.has_value());
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const exec::SuiteManifest manifest = make_manifest("/tmp/opencode/recovery_handler");
    auto handler = exec::RecoveryHandler::create(*node, *name, manifest);
    NX_CHECK(handler.has_value());
    if (!handler) {
        return;
    }

    nexigen::contracts::RecoveryRequest request{};
    request.request_id = 4711U;
    request.action = nexigen::contracts::RecoveryAction::RestartProcess;
    std::snprintf(request.name, sizeof(request.name), "%s", "service");

    // No callback installed: rejected with a reason.
    NX_CHECK(handler->to_string().find("restart=unset") != std::string::npos);
    const auto no_callback = handler->handle(request);
    NX_CHECK(no_callback.outcome == nexigen::contracts::RecoveryOutcome::Rejected);
    NX_CHECK(no_callback.reason == nexigen::contracts::RecoveryReason::SystemError);

    std::string restarted;
    handler->set_restart([&restarted](std::string_view app) -> core::Status {
        restarted = std::string(app);
        return {};
    });
    // Admission answers before the restart runs: the callback has not fired yet.
    // @scenario exec/process-supervision#Answer arrives before the process stops
    const auto admitted = handler->handle(request);
    NX_CHECK(admitted.outcome == nexigen::contracts::RecoveryOutcome::Accepted);
    NX_CHECK(admitted.reason == nexigen::contracts::RecoveryReason::None);
    // @scenario exec/process-supervision#Accepted answer echoes the request id
    NX_CHECK(admitted.request_id == request.request_id);
    NX_CHECK(restarted.empty());
    NX_CHECK(handler->pending() == 1U);
    NX_CHECK(handler->run_pending() == 1U);
    NX_CHECK(restarted == "service");
    NX_CHECK(handler->pending() == 0U);
    NX_CHECK(handler->to_string().find("restart=set") != std::string::npos);

    // An application outside the suite is rejected.
    nexigen::contracts::RecoveryRequest unknown = request;
    std::snprintf(unknown.name, sizeof(unknown.name), "%s", "ghost");
    const auto ghost = handler->handle(unknown);
    // @scenario exec/app-suite#Unknown application is rejected
    // @scenario exec/process-supervision#Rejection is answered immediately
    NX_CHECK(ghost.outcome == nexigen::contracts::RecoveryOutcome::Rejected);
    NX_CHECK(ghost.reason == nexigen::contracts::RecoveryReason::UnknownProcess);
    NX_CHECK(restarted == "service");

    // The watchdog belongs to PHM, so the EM rejects the action.
    nexigen::contracts::RecoveryRequest watchdog = request;
    watchdog.action = nexigen::contracts::RecoveryAction::TriggerWatchdogReset;
    const auto rejected_action = handler->handle(watchdog);
    // @scenario exec/app-suite#Watchdog action is rejected by the EM
    // @scenario exec/process-supervision#Unsupported action rejects
    NX_CHECK(rejected_action.outcome == nexigen::contracts::RecoveryOutcome::Rejected);
    NX_CHECK(rejected_action.reason == nexigen::contracts::RecoveryReason::InvalidAction);

    // A failed restart no longer surfaces in the answer: admission succeeded,
    // and the outcome arrives through lifecycle events.
    handler->set_restart([](std::string_view) -> core::Status {
        return std::unexpected(core::ErrorCode::SystemError);
    });
    NX_CHECK(handler->handle(request).outcome == nexigen::contracts::RecoveryOutcome::Accepted);
    NX_CHECK(handler->run_pending() == 1U);

    // The installed admission check moves the refusal before the answer.
    handler->set_validate(
        [](std::string_view) { return nexigen::contracts::RecoveryReason::NotOperational; });
    const auto blocked = handler->handle(request);
    // @scenario exec/process-supervision#Not-operational suite rejects
    NX_CHECK(blocked.outcome == nexigen::contracts::RecoveryOutcome::Rejected);
    NX_CHECK(blocked.reason == nexigen::contracts::RecoveryReason::NotOperational);
    handler->set_validate({});

    // A suite that is not operational rejects recovery (teardown race).
    NX_CHECK(exec::accepts_recovery_restart(exec::SuiteState::Running));
    NX_CHECK(exec::accepts_recovery_restart(exec::SuiteState::Degraded));
    NX_CHECK(!exec::accepts_recovery_restart(exec::SuiteState::Stopped));
    NX_CHECK(!exec::accepts_recovery_restart(exec::SuiteState::Failed));
    NX_CHECK(!exec::accepts_recovery_restart(exec::SuiteState::Unknown));

    // The real channel answers instead of timing out.
    handler->set_restart([&restarted](std::string_view app) -> core::Status {
        restarted = std::string(app);
        return {};
    });
    auto client = com::Client<nexigen::contracts::RecoveryRequest,
                              nexigen::contracts::RecoveryResponse>::create(*node, *name);
    NX_CHECK(client.has_value());
    if (!client) {
        return;
    }
    std::atomic<bool> done{false};
    nexigen::contracts::RecoveryResponse answer{};
    std::thread caller([&] {
        const auto response = client->call(request, std::chrono::milliseconds(2000));
        if (response.has_value()) {
            answer = *response;
        }
        done.store(true, std::memory_order_release);
    });
    for (int i = 0; i < 1000 && !done.load(std::memory_order_acquire); ++i) {
        static_cast<void>(handler->serve_once());
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    caller.join();
    NX_CHECK(done.load(std::memory_order_acquire));
    NX_CHECK(answer.outcome == nexigen::contracts::RecoveryOutcome::Accepted);
    NX_CHECK(answer.request_id == request.request_id);
}

class TestWatchdogDevice final : public nexigen::phm::WatchdogDevice {
public:
    [[nodiscard]] core::Status open(std::string_view path) noexcept override {
        opened_path = std::string(path);
        opened_ = true;
        return {};
    }
    [[nodiscard]] core::Result<std::uint32_t>
    set_timeout(std::uint32_t requested_ms) noexcept override {
        if (!opened_) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        return requested_ms;
    }
    [[nodiscard]] core::Status feed() noexcept override {
        if (!opened_) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        ++feeds;
        return {};
    }
    [[nodiscard]] core::Status disarm() noexcept override {
        ++disarms;
        opened_ = false;
        return {};
    }

    std::string opened_path{};
    int feeds{0};
    int disarms{0};

private:
    bool opened_{false};
};

void test_missing_heartbeat_expires_em() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto health_name = com::ServiceName::create("Nexigen/test/EM/Health");
    NX_CHECK(health_name.has_value());
    auto listener = com::EventListener::create(*node, *health_name);
    NX_CHECK(listener.has_value());

    nexigen::phm::PhmManifest manifest;
    nexigen::phm::SupervisedProcess process;
    process.name = "em";
    process.service_name = "Nexigen/test/EM/Health";
    process.alive_reference_cycle_ms = 100;
    process.alive_min_margin_ms = 0;
    process.alive_max_margin_ms = 100;
    process.failed_supervision_cycles_tolerance = 1;
    process.checkpoints = {1};
    manifest.processes.push_back(process);
    nexigen::phm::Supervisor supervisor(manifest);

    exec::install_control_host_factory();
    const exec::SuiteManifest suite_manifest =
        make_manifest("/tmp/opencode/suite_control_heartbeat_expiry");
    app::RunIdentity identity{suite_manifest.run_id, suite_manifest.run_dir, "1", {}};
    auto host = exec::control_host_factory()(suite_manifest, identity);
    NX_CHECK(host != nullptr);
    if (!host || !listener) {
        exec::set_control_host_factory(nullptr);
        return;
    }

    bool saw_heartbeat = false;
    for (int i = 0; i < 100 && !saw_heartbeat; ++i) {
        host->poll();
        const auto collected = listener->try_wait(
            [&saw_heartbeat](com::EventId id) { saw_heartbeat = id.as_value() == 1U; });
        NX_CHECK(collected.has_value());
        if (!saw_heartbeat) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    NX_CHECK(saw_heartbeat);
    const auto t0 = nexigen::phm::Supervisor::Clock::now();
    supervisor.on_checkpoint(0, 1, t0);
    supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(100));
    NX_CHECK(supervisor.status(0) == nexigen::phm::SupervisionStatus::Ok);

    // The suite stops polling: two missed alive windows exceed the tolerance.
    supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(200));
    NX_CHECK(supervisor.status(0) == nexigen::phm::SupervisionStatus::Failed);
    supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(300));
    // @scenario exec/app-suite#A missing heartbeat expires the EM
    NX_CHECK(supervisor.status(0) == nexigen::phm::SupervisionStatus::Expired);

    TestWatchdogDevice device;
    nexigen::phm::WatchdogConfig config;
    config.enabled = true;
    config.device = "/dev/watchdog";
    config.timeout_ms = 1000;
    config.feed_period_ms = 100;
    auto watchdog = nexigen::phm::Watchdog::create(device, config);
    NX_CHECK(watchdog.has_value());
    if (watchdog) {
        NX_CHECK(device.opened_path == "/dev/watchdog");
        watchdog->tick(t0, false);
        const int feeds_before = device.feeds;
        watchdog->tick(t0 + std::chrono::milliseconds(200), true);
        NX_CHECK(!watchdog->feeding());
        NX_CHECK(watchdog->state() == nexigen::phm::WatchdogState::Stopped);
        NX_CHECK(device.feeds == feeds_before);
        watchdog->disarm();
        NX_CHECK(device.disarms == 1);
    }
    exec::set_control_host_factory(nullptr);
}

/// A failed initial RootFG Startup is recorded as a terminal query result.
void test_machinefg_failed_initial_result() {
    exec::install_control_host_factory();
    exec::SuiteManifest manifest = make_manifest("/tmp/opencode/suite_control_machine_failed");
    exec::FunctionGroupConfig machine;
    machine.name = "RootFG";
    machine.states = {"Off", "Startup", "Verify", "Run", "Shutdown", "Restart"};
    machine.initial_state = "Startup";
    manifest.function_groups.push_back(machine);
    exec::AppSpec failing;
    failing.app = "failing_root";
    failing.instance = "1";
    failing.command = "/bin/true";
    failing.function_group = "RootFG";
    failing.reporting = true;
    failing.type = exec::ProcessType::Daemon;
    exec::StateDependentStartupConfig config;
    config.state = "Startup";
    config.startup_timeout_ms = 10U;
    config.restart_attempts = 0U;
    failing.startup_configs.push_back(config);
    manifest.apps.push_back(failing);
    app::RunIdentity identity{manifest.run_id, manifest.run_dir, "1", {}};
    auto host = exec::control_host_factory()(manifest, identity);
    NX_CHECK(host != nullptr);
    if (host == nullptr) {
        exec::set_control_host_factory(nullptr);
        return;
    }
    host->set_start_handler([](std::string_view, std::string_view) -> core::Status { return {}; });
    host->set_stop_handler([](std::string_view, std::string_view) -> core::Status { return {}; });
    NX_CHECK(host->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::InProgress);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    NX_CHECK(host->request_state("RootFG", "Startup") ==
             nexigen::contracts::StateResult::OperationFailed);
    const auto result = query_initial_result(*host, manifest.run_id);
    // @scenario exec/root-function-group#State Manager reads a failed startup
    NX_CHECK(result == nexigen::contracts::StateResult::OperationFailed ||
             result == nexigen::contracts::StateResult::UnexpectedTermination);
    exec::set_control_host_factory(nullptr);
}

/// A suite without RootFG answers the initial-result query with InvalidArgument.
void test_machinefg_missing_result() {
    exec::install_control_host_factory();
    exec::SuiteManifest manifest = make_manifest("/tmp/opencode/suite_control_no_root");
    app::RunIdentity identity{manifest.run_id, manifest.run_dir, "1", {}};
    auto host = exec::control_host_factory()(manifest, identity);
    NX_CHECK(host != nullptr);
    if (host == nullptr) {
        exec::set_control_host_factory(nullptr);
        return;
    }
    const auto result = query_initial_result(*host, manifest.run_id);
    // @scenario exec/root-function-group#No RootFG is declared
    NX_CHECK(result == nexigen::contracts::StateResult::InvalidArgument);
    exec::set_control_host_factory(nullptr);
}

} // namespace

int main() {
    test_run_scoped_suite_services();
    test_machinefg_off_initial();
    test_machinefg_failed_initial_result();
    test_machinefg_missing_result();
    test_control_host();
    test_lifecycle_publication();
    test_lifecycle_without_phm_subscriber();
    test_recovery_handler();
    test_suite_control_path();
    test_recovery_restart_lifecycle();
    test_missing_heartbeat_expires_em();
    std::printf("TOTAL %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

// @scenario exec/root-function-group#Recorder failure does not move RootFG to Undefined
// @scenario exec/root-function-group#Unready recorder does not block Startup
