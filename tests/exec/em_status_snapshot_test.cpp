// COM-gated tests for the EM suite status Field, heartbeat, and phase
// ingestion (spec exec/suite-status-snapshot).
#include <chrono>
#include <array>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <functional>
#include <string>
#include <thread>

#include <unistd.h>

#include <nexigen/app/run_identity.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/contracts/application_lifecycle_event.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/exec/control/control_host.hpp>
#include <nexigen/exec/suite/metrics_bridge_config.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/suite/suite_status_snapshot.hpp>

namespace app = nexigen::app;
namespace exec = nexigen::exec;
namespace com = nexigen::com;
namespace core = nexigen::core;
namespace contracts = nexigen::contracts;

namespace {

int checks = 0;
int failures = 0;

#define CHECK(...)                                                                                 \
    do {                                                                                           \
        ++checks;                                                                                  \
        if (!(__VA_ARGS__)) {                                                                      \
            ++failures;                                                                            \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

std::uint64_t raw_now() {
    ::timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
        return 0U;
    }
    return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

exec::SuiteManifest make_manifest() {
    exec::SuiteManifest manifest{};
    manifest.version = 1;
    manifest.suite_id = "status_suite";
    manifest.run_id = "test";
    manifest.run_dir = "/tmp/opencode/em_status_run";
    manifest.artifacts_path = "/tmp/opencode/em_status_artifacts";
    manifest.exec_manager = "EM";
    exec::FunctionGroupConfig group{};
    group.name = "ready_group";
    group.states = {"Off", "Run"};
    manifest.function_groups.push_back(group);
    exec::AppSpec app{};
    app.app = "service";
    app.instance = "1";
    app.app_id = "SERVICE";
    app.command = "/bin/true";
    app.function_group = "ready_group";
    exec::StateDependentStartupConfig startup{};
    startup.state = "Run";
    app.startup_configs.push_back(startup);
    manifest.apps.push_back(app);
    return manifest;
}

bool wait_for(const std::function<bool()>& predicate) {
    for (int i = 0; i < 200; ++i) {
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

void test_status_publication_and_phase_ingestion() {
    exec::install_control_host_factory();
    auto manifest = make_manifest();
    app::RunIdentity identity{manifest.run_id, manifest.run_dir, "1", {}};
    auto host = exec::control_host_factory()(manifest, identity);
    CHECK(host != nullptr);
    if (host == nullptr) {
        exec::set_control_host_factory(nullptr);
        return;
    }
    host->set_start_handler([](std::string_view, std::string_view) -> core::Status { return {}; });
    host->set_stop_handler([](std::string_view, std::string_view) -> core::Status { return {}; });

    auto observer = com::Node::create();
    CHECK(observer.has_value());
    const auto status_name = com::ServiceName::create("Nexigen/test/EM/Status");
    CHECK(status_name.has_value());
    auto listener = com::FieldListener<exec::SuiteStatusSnapshot>::open(*observer, *status_name);
    CHECK(listener.has_value());
    if (!listener.has_value()) {
        exec::set_control_host_factory(nullptr);
        return;
    }
    // @scenario exec/suite-status-snapshot#Late subscriber reads the current snapshot
    const auto initial = listener->get();
    CHECK(initial.version == exec::kSuiteStatusVersion);
    CHECK(initial.run_id_text() == "test");
    CHECK(initial.app_count == 1U);
    CHECK(initial.apps[0].app_text() == "service");
    CHECK(initial.apps[0].app_id == core::AppId::from_literal("SERVICE"));
    CHECK(initial.heartbeat_seq >= 1U);

    // @scenario exec/suite-status-snapshot#Transition is published immediately
    const std::uint64_t seq_before = initial.heartbeat_seq;
    host->on_launched("service");
    host->update_application("service", static_cast<std::uint32_t>(::getpid()), 2U, 1U, raw_now());
    const auto after_launch = listener->get();
    CHECK(after_launch.heartbeat_seq > seq_before);
    CHECK(after_launch.apps[0].pid == static_cast<std::uint32_t>(::getpid()));
    CHECK(after_launch.apps[0].attempt == 2U);
    CHECK(after_launch.apps[0].restarts_used == 1U);
    CHECK(after_launch.apps[0].start_ticks != 0U);
    CHECK(exec::is_fresh(after_launch, raw_now()));
    CHECK(!exec::is_fresh(after_launch, after_launch.mono_ns + exec::kSuiteStatusTtlNs + 1U));

    // @scenario exec/suite-status-snapshot#Heartbeat publishes freshness without transitions
    const auto heartbeat_before = listener->get();
    bool heartbeat_advanced = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1400);
    while (std::chrono::steady_clock::now() < deadline) {
        host->poll();
        const auto now_snapshot = listener->get();
        if (now_snapshot.heartbeat_seq > heartbeat_before.heartbeat_seq &&
            now_snapshot.mono_ns > heartbeat_before.mono_ns) {
            heartbeat_advanced = now_snapshot.apps[0].phase == heartbeat_before.apps[0].phase &&
                                 now_snapshot.apps[0].pid == heartbeat_before.apps[0].pid;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    CHECK(heartbeat_advanced);

    // @scenario exec/suite-status-snapshot#Accepted phase update is reflected and logged
    const auto phases_name = com::ServiceName::create("Nexigen/test/EM/State/service");
    CHECK(phases_name.has_value());
    auto phases =
        com::Publisher<contracts::ApplicationLifecycleEvent>::create(*observer, *phases_name);
    CHECK(phases.has_value());
    if (phases.has_value()) {
        auto send_phase = [&](nexigen::contracts::ApplicationPhase phase, std::uint64_t seq,
                              std::string_view app_id, std::uint32_t pid) {
            contracts::ApplicationLifecycleEvent event{};
            event.set_app("service");
            auto id = core::AppId::create(app_id);
            if (id) {
                event.app_id = *id;
            }
            event.pid = pid;
            event.phase = phase;
            event.sequence = seq;
            event.mono_ns = raw_now();
            event.set_detail("detail");
            CHECK(phases->send_copy(event).has_value());
        };
        send_phase(contracts::ApplicationPhase::Initializing, 1U, "SERVICE",
                   static_cast<std::uint32_t>(::getpid()));
        CHECK(wait_for([&] {
            host->poll();
            return listener->get().apps[0].phase == contracts::ApplicationPhase::Initializing &&
                   listener->get().apps[0].phase_reported();
        }));
        CHECK(listener->get().apps[0].last_phase_mono_ns != 0U);

        // @scenario exec/suite-status-snapshot#Stale or unmatched phase report is ignored
        send_phase(contracts::ApplicationPhase::Failed, 1U, "SERVICE",
                   static_cast<std::uint32_t>(::getpid()));
        send_phase(contracts::ApplicationPhase::Failed, 2U, "OTHER",
                   static_cast<std::uint32_t>(::getpid()));
        host->poll();
        host->poll();
        CHECK(listener->get().apps[0].phase == contracts::ApplicationPhase::Initializing);

        // @scenario exec/suite-status-snapshot#Reported failure does not override EM lifecycle
        const auto state_before = host->app_state("service");
        send_phase(contracts::ApplicationPhase::Failed, 2U, "SERVICE",
                   static_cast<std::uint32_t>(::getpid()));
        CHECK(wait_for([&] {
            host->poll();
            return listener->get().apps[0].phase == contracts::ApplicationPhase::Failed;
        }));
        CHECK(host->app_state("service") == state_before);
    }

    // clang-format off
    // @scenario exec/suite-status-snapshot#Consumer combines snapshot freshness and process identity
    // clang-format on
    const auto fresh = listener->get();
    CHECK(exec::is_fresh(fresh, raw_now()));
    CHECK(fresh.apps[0].pid != 0U || fresh.apps[0].start_ticks != 0U);
    // @scenario exec/suite-status-snapshot#Stale snapshot is not current liveness
    CHECK(!exec::is_fresh(fresh, fresh.mono_ns + exec::kSuiteStatusTtlNs + 1U));

    exec::set_control_host_factory(nullptr);
}

void test_publication_failure_does_not_block_control() {
    exec::install_control_host_factory();
    auto manifest = make_manifest();
    manifest.run_id = "failing";
    app::RunIdentity identity{manifest.run_id, manifest.run_dir, "1", {}};
    // Pre-create an incompatible service on the status name so Field creation
    // fails; control host construction and control transitions must still work.
    auto blocker_node = com::Node::create();
    CHECK(blocker_node.has_value());
    const auto name = com::ServiceName::create("Nexigen/failing/EM/Status");
    CHECK(name.has_value());
    auto blocker = com::Field<int>::create(*blocker_node, *name, 1);
    CHECK(blocker.has_value());
    static_cast<void>(exec::take_suite_status_failures());
    const std::uint64_t failures_before = exec::suite_status_failures_total();

    auto host = exec::control_host_factory()(manifest, identity);
    CHECK(host != nullptr);
    if (host != nullptr) {
        int started = 0;
        host->set_start_handler([&](std::string_view, std::string_view) -> core::Status {
            ++started;
            return {};
        });
        host->set_stop_handler(
            [](std::string_view, std::string_view) -> core::Status { return {}; });
        host->on_launched("service");
        CHECK(host->request_state("ready_group", "Run") ==
              nexigen::contracts::StateResult::InProgress);
        CHECK(started == 1);
        host->poll();
        CHECK(exec::suite_status_failures_total() > failures_before);
        CHECK(exec::take_suite_status_failures() > 0U);
        host->on_exited("service", 1);
    }
    exec::set_control_host_factory(nullptr);
}

void test_status_snapshot_clamps_to_256() {
    exec::install_control_host_factory();
    auto manifest = make_manifest();
    manifest.run_id = "overflow" + std::to_string(static_cast<long long>(::getpid()));
    const exec::AppSpec prototype = manifest.apps.front();
    manifest.apps.clear();
    for (int i = 0; i < 257; ++i) {
        exec::AppSpec app = prototype;
        app.app = "app_" + std::to_string(i);
        app.app_id = "APPID" + std::to_string(i);
        manifest.apps.push_back(std::move(app));
    }
    app::RunIdentity identity{manifest.run_id, manifest.run_dir, "1", {}};
    auto host = exec::control_host_factory()(manifest, identity);
    CHECK(host != nullptr);
    if (host != nullptr) {
        auto observer = com::Node::create();
        CHECK(observer.has_value());
        const std::string service = "Nexigen/" + manifest.run_id + "/EM/Status";
        const auto name = com::ServiceName::create(service.c_str());
        CHECK(name.has_value());
        if (name.has_value()) {
            auto listener = com::FieldListener<exec::SuiteStatusSnapshot>::open(*observer, *name);
            CHECK(listener.has_value());
            if (listener.has_value()) {
                const auto snapshot = listener->get();
                CHECK(snapshot.app_count == 256U);
                CHECK(snapshot.apps[0].app_text() == "app_0");
                CHECK(snapshot.apps[255].app_text() == "app_255");
                // @scenario exec/suite-status-snapshot#Snapshot never exceeds 256 entries
            }
        }
    }
    exec::set_control_host_factory(nullptr);
}

exec::SuiteManifest make_bridge_manifest() {
    exec::SuiteManifest manifest{};
    manifest.version = 1;
    manifest.suite_id = "bridge_status_suite";
    manifest.run_id = "bridge_status";
    manifest.run_dir = "/tmp/opencode/bridge_status_run";
    manifest.artifacts_path = "/tmp/opencode/bridge_status_artifacts";
    manifest.exec_manager = "EM";
    exec::FunctionGroupConfig root{};
    root.name = "RootFG";
    root.states = {"Off", "Startup", "Run"};
    root.initial_state = "Startup";
    manifest.function_groups.push_back(std::move(root));
    exec::AppSpec bridge{};
    bridge.app = "metrics_bridge";
    bridge.instance = "1";
    bridge.app_id = "BRIDGE";
    bridge.command = "/bin/true";
    bridge.function_group = "RootFG";
    exec::StateDependentStartupConfig startup{};
    startup.state = "Run";
    bridge.startup_configs.push_back(std::move(startup));
    manifest.apps.push_back(std::move(bridge));
    exec::MetricsBridgeConfig config{};
    config.process = "metrics_bridge";
    manifest.metrics_bridge = std::move(config);
    return manifest;
}

void test_metrics_bridge_phase_updates_snapshot() {
    exec::install_control_host_factory();
    auto manifest = make_bridge_manifest();
    app::RunIdentity identity{manifest.run_id, manifest.run_dir, "1", {}};
    auto host = exec::control_host_factory()(manifest, identity);
    CHECK(host != nullptr);
    if (host == nullptr) {
        exec::set_control_host_factory(nullptr);
        return;
    }
    host->set_start_handler([](std::string_view, std::string_view) -> core::Status { return {}; });
    host->set_stop_handler([](std::string_view, std::string_view) -> core::Status { return {}; });
    auto observer = com::Node::create();
    CHECK(observer.has_value());
    if (!observer.has_value()) {
        exec::set_control_host_factory(nullptr);
        return;
    }
    const auto status_name = com::ServiceName::create("Nexigen/bridge_status/EM/Status");
    const auto phases_name =
        com::ServiceName::create("Nexigen/bridge_status/EM/State/metrics_bridge");
    CHECK(status_name.has_value() && phases_name.has_value());
    if (!status_name.has_value() || !phases_name.has_value()) {
        exec::set_control_host_factory(nullptr);
        return;
    }
    auto listener = com::FieldListener<exec::SuiteStatusSnapshot>::open(*observer, *status_name);
    auto phases =
        com::Publisher<contracts::ApplicationLifecycleEvent>::create(*observer, *phases_name);
    CHECK(listener.has_value() && phases.has_value());
    if (!listener.has_value() || !phases.has_value()) {
        exec::set_control_host_factory(nullptr);
        return;
    }
    const std::uint32_t pid = static_cast<std::uint32_t>(::getpid());
    host->on_launched("metrics_bridge");
    host->update_application("metrics_bridge", pid, 1U, 0U, raw_now());
    host->poll();
    const std::string_view group_before = host->group_state("RootFG");
    auto send_phase = [&](contracts::ApplicationPhase phase, std::uint64_t sequence) {
        contracts::ApplicationLifecycleEvent event{};
        event.set_app("metrics_bridge");
        const auto id = core::AppId::create("BRIDGE");
        if (id.has_value()) {
            event.app_id = *id;
        }
        event.pid = pid;
        event.phase = phase;
        event.sequence = sequence;
        event.mono_ns = raw_now();
        static_cast<void>(phases->send_copy(event));
    };
    const std::array<contracts::ApplicationPhase, 4> sequence{
        contracts::ApplicationPhase::Created, contracts::ApplicationPhase::Initializing,
        contracts::ApplicationPhase::Initialized, contracts::ApplicationPhase::Running};
    for (std::size_t i = 0; i < sequence.size(); ++i) {
        send_phase(sequence[i], i + 1U);
        CHECK(wait_for([&] {
            host->poll();
            const auto snapshot = listener->get();
            for (std::uint16_t row = 0; row < snapshot.app_count; ++row) {
                if (snapshot.apps[row].app_text() == "metrics_bridge") {
                    return snapshot.apps[row].phase == sequence[i] &&
                           snapshot.apps[row].phase_reported();
                }
            }
            return false;
        }));
    }
    // @scenario exec/app-suite#Bridge phase reports update EM snapshot and log
    CHECK(host->group_state("RootFG") == group_before);
    exec::set_control_host_factory(nullptr);
}

} // namespace

int main() {
    test_status_publication_and_phase_ingestion();
    test_publication_failure_does_not_block_control();
    test_status_snapshot_clamps_to_256();
    test_metrics_bridge_phase_updates_snapshot();
    std::printf("em_status_snapshot: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}

// @scenario exec/suite-status-snapshot#Best-effort publish does not block the control thread
// @scenario exec/suite-status-snapshot#Publication failure leaves control unaffected
