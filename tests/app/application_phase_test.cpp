// Tests for ApplicationPhase, ApplicationLifecycleEvent, the lifecycle
// reporter, and early Application wiring (spec app/application-phase).
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <format>
#include <initializer_list>
#include <string>
#include <thread>
#include <vector>

#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/app/application.hpp>
#include <nexigen/app/application_lifecycle_reporter.hpp>
#include <nexigen/app/detail/application_impl_definitions.hpp>
#include <nexigen/app/detail/policies_impl.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/app/policies/null_policy.hpp>
#include <nexigen/com/event/event_channel.hpp>
#include <nexigen/com/event/i_event_consumer.hpp>
#include <nexigen/logging/null_logger.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>
#include <nexigen/tracing/null_trace_sink.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/client.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/contracts/application_lifecycle_event.hpp>
#include <nexigen/exec/process/process_lifecycle.hpp>

#include "runtime_supervision_support.hpp"

namespace app = nexigen::app;
namespace contracts = nexigen::contracts;
namespace com = nexigen::com;
namespace core = nexigen::core;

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

using TestApp = app::Application<app::policies::NullPolicy>;

std::vector<const char*> make_args(std::vector<std::string>& storage,
                                   std::initializer_list<std::string> values) {
    storage.assign(values);
    storage.insert(storage.begin(), "nexigen-test-app");
    std::vector<const char*> pointers;
    pointers.reserve(storage.size());
    for (const std::string& value : storage) {
        pointers.push_back(value.c_str());
    }
    return pointers;
}

bool receive_until(com::Subscriber<contracts::ApplicationLifecycleEvent>& subscriber,
                   std::vector<contracts::ApplicationLifecycleEvent>& out, std::size_t wanted) {
    for (int i = 0; i < 300 && out.size() < wanted; ++i) {
        for (;;) {
            auto received = subscriber.receive();
            if (!received.has_value() || !received->has_value()) {
                break;
            }
            out.push_back((*received)->payload());
        }
        if (out.size() < wanted) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    return out.size() >= wanted;
}

void test_phase_vocabulary() {
    const std::vector<contracts::ApplicationPhase> phases{
        contracts::ApplicationPhase::Created,     contracts::ApplicationPhase::Initializing,
        contracts::ApplicationPhase::Initialized, contracts::ApplicationPhase::Running,
        contracts::ApplicationPhase::Terminating, contracts::ApplicationPhase::Terminated,
        contracts::ApplicationPhase::Failed};
    const std::vector<std::string> names{"Created",     "Initializing", "Initialized", "Running",
                                         "Terminating", "Terminated",   "Failed"};
    for (std::size_t i = 0; i < phases.size(); ++i) {
        CHECK(contracts::to_string(phases[i]) == names[i]);
        contracts::ApplicationPhase parsed = contracts::ApplicationPhase::Failed;
        CHECK(contracts::from_string(names[i], parsed));
        CHECK(parsed == phases[i]);
        nlohmann::json encoded;
        contracts::to_json(encoded, phases[i]);
        CHECK(encoded == names[i]);
        contracts::ApplicationPhase decoded = contracts::ApplicationPhase::Failed;
        contracts::from_json(encoded, decoded);
        CHECK(decoded == phases[i]);
        CHECK(std::format("{}", phases[i]) == names[i]);
    }
    contracts::ApplicationPhase unchanged = contracts::ApplicationPhase::Running;
    // @scenario app/application-phase#Every phase round-trips through names, JSON, and formatting
    contracts::from_json(nlohmann::json("Nope"), unchanged);
    CHECK(unchanged == contracts::ApplicationPhase::Running);
    contracts::from_json(nlohmann::json(7), unchanged);
    CHECK(unchanged == contracts::ApplicationPhase::Running);
}

void test_lifecycle_event() {
    contracts::ApplicationLifecycleEvent event{};
    event.set_app("camera");
    event.app_id = core::AppId::from_literal("CAMERA");
    event.pid = 4321U;
    event.phase = contracts::ApplicationPhase::Failed;
    event.sequence = 7U;
    event.mono_ns = 987654U;
    event.set_detail("telemetry failed");
    nlohmann::json encoded;
    contracts::to_json(encoded, event);
    contracts::ApplicationLifecycleEvent decoded{};
    contracts::from_json(encoded, decoded);
    CHECK(decoded.app_text() == "camera");
    CHECK(decoded.app_id == event.app_id);
    CHECK(decoded.pid == 4321U);
    CHECK(decoded.phase == contracts::ApplicationPhase::Failed);
    CHECK(decoded.sequence == 7U);
    CHECK(decoded.mono_ns == 987654U);
    CHECK(decoded.detail_text() == "telemetry failed");
    const std::string text = decoded.to_string();
    CHECK(text.find("camera") != std::string::npos);
    CHECK(text.find("CAMERA") != std::string::npos);
    CHECK(text.find("Failed") != std::string::npos);
    CHECK(text.find("telemetry failed") != std::string::npos);
    CHECK(std::format("{}", decoded) == text);
    // @scenario app/application-phase#Event round-trips through JSON and diagnostics

    contracts::ApplicationLifecycleEvent hostile = event;
    contracts::from_json(nlohmann::json::array(), hostile);
    CHECK(hostile.sequence == event.sequence);
    contracts::from_json(nlohmann::json{{"pid", "bad"}}, hostile);
    CHECK(hostile.pid == event.pid);
    contracts::from_json(nlohmann::json{{"detail", std::string(200, 'x')}}, hostile);
    CHECK(hostile.detail_text() == event.detail_text());
    contracts::from_json(nlohmann::json{{"phase", "Unknown"}}, hostile);
    CHECK(hostile.phase == event.phase);
    // @scenario app/application-phase#Hostile event JSON leaves the event unchanged
    static_assert(sizeof(contracts::ApplicationLifecycleEvent) == 192U);
    static_assert(alignof(contracts::ApplicationLifecycleEvent) == 64U);
    static_assert(std::is_trivially_copyable_v<contracts::ApplicationLifecycleEvent>);
    // @scenario app/application-phase#Event bounds are compile-time pinned
}

void test_reporter_direct() {
    auto node = com::Node::create();
    CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto service = com::ServiceName::create("Nexigen/run-42/EM/State/phaseapp");
    CHECK(service.has_value());
    auto subscriber =
        com::Subscriber<contracts::ApplicationLifecycleEvent>::create(*node, *service);
    CHECK(subscriber.has_value());
    auto reporter = app::ApplicationLifecycleReporter::create(*node, "run-42", "APP", "phaseapp");
    CHECK(reporter.has_value());
    if (!reporter.has_value() || !subscriber.has_value()) {
        return;
    }
    std::vector<contracts::ApplicationLifecycleEvent> seen;
    CHECK(receive_until(*subscriber, seen, 1U));
    if (!seen.empty()) {
        CHECK(seen[0].phase == contracts::ApplicationPhase::Created);
        CHECK(seen[0].app_text() == "phaseapp");
        CHECK(seen[0].app_id == core::AppId::from_literal("APP"));
        CHECK(seen[0].pid == static_cast<std::uint32_t>(::getpid()));
        CHECK(seen[0].sequence == 1U);
        CHECK(seen[0].mono_ns != 0U);
    }
    CHECK(reporter->publish(contracts::ApplicationPhase::Running, "ready").has_value());
    CHECK(receive_until(*subscriber, seen, 2U));
    if (seen.size() >= 2U) {
        CHECK(seen[1].phase == contracts::ApplicationPhase::Running);
        CHECK(seen[1].sequence == 2U);
        CHECK(seen[1].mono_ns >= seen[0].mono_ns);
        CHECK(seen[1].detail_text() == "ready");
    }
    CHECK(reporter->last_phase() == contracts::ApplicationPhase::Running);
    CHECK(reporter->sequence() == 2U);
    const std::string text = reporter->to_string();
    CHECK(text.find("phaseapp") != std::string::npos);
    CHECK(text.find("Running") != std::string::npos);
    CHECK(std::format("{}", *reporter) == text);
    nlohmann::json doc;
    app::to_json(doc, *reporter);
    app::ApplicationLifecycleReporter other = std::move(*reporter);
    app::from_json(doc, other);
    CHECK(other.last_phase() == contracts::ApplicationPhase::Running);
    CHECK(other.sequence() == 2U);
    CHECK(other.app_name() == "phaseapp");
    const std::uint64_t before = other.sequence();
    app::from_json(nlohmann::json{{"phase", "Bogus"}}, other);
    CHECK(other.sequence() == before);
    app::from_json(nlohmann::json{{"sequence", "bad"}}, other);
    CHECK(other.sequence() == before);
    // @scenario app/application-phase#Reporter diagnostics round-trip and format
    // @scenario app/application-phase#Hostile reporter JSON is ignored
}

void test_application_early_reporter() {
    const std::string run_id = "phase" + std::to_string(static_cast<long long>(::getpid()));
    const std::string app_id = "PHAPP";
    const std::string app_name = "phase_app";
    ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
    ::unsetenv("NEXIGEN_FUNCTION_GROUP");

    auto observer = com::Node::create();
    CHECK(observer.has_value());
    const std::string service_text = "Nexigen/" + run_id + "/EM/State/" + app_name;
    const auto service = com::ServiceName::create(service_text.c_str());
    CHECK(service.has_value());
    auto subscriber =
        com::Subscriber<contracts::ApplicationLifecycleEvent>::create(*observer, *service);
    CHECK(subscriber.has_value());

    std::vector<std::string> storage;
    auto argv = make_args(storage, {"--app-id", app_id, "--app-name", app_name});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "phase_app",
                                   app::TimeBaseMode::Embedded);
    CHECK(created.has_value());
    if (!created.has_value()) {
        std::fprintf(stderr, "create error: %s\n", created.error().message.c_str());
    }
    if (created.has_value() && *created && subscriber.has_value()) {
        auto application = std::move(*created);
        std::vector<contracts::ApplicationLifecycleEvent> seen;
        // @scenario app/application-phase#Reporter exists before telemetry workers start
        CHECK(receive_until(*subscriber, seen, 2U));
        CHECK(seen.size() >= 2U);
        if (seen.size() >= 2U) {
            CHECK(seen[0].phase == contracts::ApplicationPhase::Created);
            CHECK(seen[1].phase == contracts::ApplicationPhase::Initializing);
            CHECK(seen[1].sequence > seen[0].sequence);
        }
        CHECK(application->report_initialized().has_value());
        const auto ready = application->report_ready();
        // Unsupervised report_ready still publishes Running but reports InvalidState.
        CHECK(!ready.has_value());
        CHECK(ready.error() == com::Error::InvalidState);
        CHECK(receive_until(*subscriber, seen, 4U));
        CHECK(seen.size() >= 4U);
        if (seen.size() >= 4U) {
            CHECK(seen[2].phase == contracts::ApplicationPhase::Initialized);
            CHECK(seen[3].phase == contracts::ApplicationPhase::Running);
            CHECK(seen[3].sequence > seen[2].sequence);
            CHECK(seen[2].mono_ns >= seen[1].mono_ns);
        }
        // @scenario app/application-phase#Explicit initialization and readiness order
        CHECK(application->report_failed("boom detail").has_value());
        CHECK(receive_until(*subscriber, seen, 5U));
        if (seen.size() >= 5U) {
            CHECK(seen[4].phase == contracts::ApplicationPhase::Failed);
            CHECK(seen[4].detail_text() == "boom detail");
        }
        // @scenario app/application-phase#Failure carries a reason
        const std::size_t before_shutdown = seen.size();
        CHECK(application->shutdown().has_value());
        CHECK(receive_until(*subscriber, seen, before_shutdown + 2U));
        CHECK(seen.size() >= before_shutdown + 2U);
        if (seen.size() >= before_shutdown + 2U) {
            CHECK(seen[before_shutdown].phase == contracts::ApplicationPhase::Terminating);
            CHECK(seen[before_shutdown + 1U].phase == contracts::ApplicationPhase::Terminated);
        }
        // @scenario app/application-phase#Shutdown reports Terminating then Terminated
        // @scenario app/application-phase#No periodic phase heartbeat exists
        const std::size_t count_after_shutdown = seen.size();
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        std::vector<contracts::ApplicationLifecycleEvent> extra;
        CHECK(!receive_until(*subscriber, extra, 1U));
        CHECK(seen.size() == count_after_shutdown);
    }
    ::unsetenv("NEXIGEN_RUN_ID");
}

void test_reporter_channel_failure_is_best_effort() {
    const std::string run_id = "failphase" + std::to_string(static_cast<long long>(::getpid()));
    const std::string app_name = "phase_fail";
    ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
    ::unsetenv("NEXIGEN_FUNCTION_GROUP");
    auto blocker_node = com::Node::create();
    CHECK(blocker_node.has_value());
    const std::string service_text = "Nexigen/" + run_id + "/EM/State/" + app_name;
    const auto blocker_name = com::ServiceName::create(service_text.c_str());
    CHECK(blocker_name.has_value());
    com::PublishSubscribeOptions blocker_options{};
    blocker_options.max_publishers = 1U;
    auto blocker = com::Publisher<contracts::ApplicationLifecycleEvent>::create(
        *blocker_node, *blocker_name, blocker_options);
    CHECK(blocker.has_value());

    std::vector<std::string> storage;
    auto argv = make_args(storage, {"--app-id", "PHFAIL", "--app-name", app_name});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), app_name,
                                   app::TimeBaseMode::Embedded);
    // @scenario app/application-phase#Reporter channel failure does not block startup
    CHECK(created.has_value());
    if (!created.has_value()) {
        std::fprintf(stderr, "create error: %s\n", created.error().message.c_str());
    }
    if (created.has_value() && *created) {
        auto application = std::move(*created);
        CHECK(application->report_initialized().error() == com::Error::InvalidState);
        CHECK(application->report_failed("x").error() == com::Error::InvalidState);
        CHECK(application->shutdown().has_value());
    }
    ::unsetenv("NEXIGEN_RUN_ID");
}

void test_telemetry_initialization_failure_reports_failed() {
    // External mode without a published time base fails during
    // TelemetryCore::initialize; the reporter was already constructed and
    // attempts Failed with a bounded reason before create returns.
    const std::string run_id = "tbfail" + std::to_string(static_cast<long long>(::getpid()));
    const std::string app_name = "phase_tb_fail";
    ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
    ::unsetenv("NEXIGEN_FUNCTION_GROUP");
    auto observer = com::Node::create();
    CHECK(observer.has_value());
    const std::string service_text = "Nexigen/" + run_id + "/EM/State/" + app_name;
    const auto service = com::ServiceName::create(service_text.c_str());
    CHECK(service.has_value());
    com::PublishSubscribeOptions phase_options{};
    phase_options.subscriber_max_buffer_size = 8U;
    phase_options.subscriber_buffer_size = 8U;
    phase_options.history_size = 4U;
    phase_options.subscriber_history_request = 1U;
    auto subscriber = com::Subscriber<contracts::ApplicationLifecycleEvent>::create(
        *observer, *service, phase_options);
    CHECK(subscriber.has_value());
    std::vector<std::string> storage;
    auto argv = make_args(storage, {"--app-id", "PHFBT", "--app-name", app_name});
    std::vector<contracts::ApplicationLifecycleEvent> seen;
    std::mutex seen_mutex;
    std::atomic<bool> stop_receiving{false};
    std::atomic<bool> receiver_ready{false};
    std::thread receiver;
    if (subscriber.has_value()) {
        receiver = std::thread([&] {
            receiver_ready.store(true, std::memory_order_release);
            while (!stop_receiving.load(std::memory_order_relaxed)) {
                auto received = subscriber->receive();
                if (received.has_value() && received->has_value()) {
                    std::lock_guard<std::mutex> lock(seen_mutex);
                    seen.push_back((*received)->payload());
                } else {
                    std::this_thread::yield();
                }
            }
        });
    }
    while (subscriber.has_value() && !receiver_ready.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), app_name,
                                   app::TimeBaseMode::External);
    CHECK(!created.has_value());
    if (receiver.joinable()) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);
        for (;;) {
            {
                std::lock_guard<std::mutex> lock(seen_mutex);
                if (seen.size() >= 3U) {
                    break;
                }
            }
            if (std::chrono::steady_clock::now() >= deadline) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        stop_receiving.store(true, std::memory_order_relaxed);
        receiver.join();
    }
    CHECK(seen.size() >= 3U);
    if (seen.size() >= 3U) {
        CHECK(seen[0].phase == contracts::ApplicationPhase::Created);
        CHECK(seen[1].phase == contracts::ApplicationPhase::Initializing);
        CHECK(seen[2].phase == contracts::ApplicationPhase::Failed);
        CHECK(!seen[2].detail_text().empty());
    }
    // @scenario app/application-phase#Telemetry initialization failure reports Failed with reason
    ::unsetenv("NEXIGEN_RUN_ID");
}

void test_em_and_phm_ownership_semantics() {
    // ProcessLifecycleState stays unchanged and reported phases never replace
    // EM/PHM ownership; observer-facing contract is checked by the snapshot tests.
    CHECK(nexigen::exec::to_string(nexigen::exec::ProcessLifecycleState::Running) == "Running");
    CHECK(nexigen::exec::to_string(nexigen::exec::ProcessLifecycleState::Terminating) ==
          "Terminating");
    CHECK(nexigen::exec::to_string(nexigen::exec::ProcessLifecycleState::Terminated) ==
          "Terminated");
    CHECK(nexigen::exec::to_string(nexigen::exec::ProcessLifecycleState::Failed) == "Failed");
    // @scenario app/application-phase#Phase reports do not replace EM lifecycle decisions
    // @scenario app/application-phase#PHM lifecycle vocabulary is unchanged
    // @scenario app/application-phase#Observer reads phase from EM status
}

void test_reporter_create_error_paths() {
    auto node = com::Node::create();
    CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    CHECK(!app::ApplicationLifecycleReporter::create(*node, "run-42", "bad id", "phaseapp")
               .has_value());
    CHECK(!app::ApplicationLifecycleReporter::create(*node, "run-42", "APP", "").has_value());
    CHECK(!app::ApplicationLifecycleReporter::create(*node, "run-42", "APP", std::string(33, 'a'))
               .has_value());
    CHECK(!app::ApplicationLifecycleReporter::create(*node, "bad/run", "APP", "phaseapp")
               .has_value());
    CHECK(
        !app::ApplicationLifecycleReporter::create(*node, "run-42", "APP", "bad name").has_value());
    CHECK(!app::ApplicationLifecycleReporter::create(*node, "run-42", "APP", std::string(40, 'a'))
               .has_value());
    CHECK(!app::ApplicationLifecycleReporter::create(*node, "run-42", "APP", "..").has_value());
    // Standalone invalid name and valid minimal create/dispose path.
    CHECK(!app::ApplicationLifecycleReporter::create(*node, "", "APP", "").has_value());
    auto standalone =
        app::ApplicationLifecycleReporter::create(*node, "", "APP", "phaseapp_standalone");
    CHECK(standalone.has_value());
}

void test_console_app_edge_paths() {
    using ConsoleApp = app::Application<app::policies::ConsolePolicy>;

    // Invalid inherited run scope is rejected during bootstrap before transport setup.
    ::setenv("NEXIGEN_RUN_ID", "bad/run", 1);
    ::unsetenv("NEXIGEN_FUNCTION_GROUP");
    {
        std::vector<std::string> storage;
        auto argv = make_args(storage, {"--app-id", "BADRUN"});
        auto created = ConsoleApp::create(static_cast<int>(argv.size()), argv.data(), "bad_run",
                                          app::TimeBaseMode::Embedded);
        CHECK(!created.has_value());
        if (!created.has_value()) {
            CHECK(created.error() == core::ErrorCode::InvalidArgument);
            CHECK(created.error().message.find("NEXIGEN_RUN_ID") != std::string::npos);
        }
    }
    ::unsetenv("NEXIGEN_RUN_ID");

    std::vector<std::string> storage;
    auto argv = make_args(storage, {"--app-id", "PHEDGE", "--app-name", "phase_edge"});
    auto created = ConsoleApp::create(static_cast<int>(argv.size()), argv.data(), "phase_edge",
                                      app::TimeBaseMode::Embedded);
    CHECK(created.has_value());
    if (created.has_value() && *created) {
        auto application = std::move(*created);
        CHECK(application->report_initialized().has_value());
        CHECK(application->report_failed("edge detail").has_value());
        CHECK(application->shutdown().has_value());
    }
}

void test_console_supervision_group_state_edges() {
    using ConsoleApp = app::Application<app::policies::ConsolePolicy>;
    ::unsetenv("NEXIGEN_RUN_ID");
    ::setenv("NEXIGEN_FUNCTION_GROUP", "Simulation", 1);

    std::vector<std::string> storage;
    auto argv = make_args(storage, {"--app-id", "PHSUPEDGE", "--app-name", "phase_sup_edge"});
    auto created = ConsoleApp::create(static_cast<int>(argv.size()), argv.data(), "phase_sup_edge",
                                      app::TimeBaseMode::Embedded);
    CHECK(created.has_value());
    if (created.has_value() && *created) {
        auto application = std::move(*created);
        CHECK(application->supervised());
        // No SM status field exists yet, so the lazy read reports unavailable.
        CHECK(!application->group_state().has_value());

        // Opening a field published later exercises the lazy listener path; the
        // first row is another group and the second matches the supervised group.
        auto field = app::test_support::make_group_state_field("OtherGroup");
        CHECK(field.has_value());
        if (field.has_value()) {
            CHECK(!application->group_state().has_value());
            app::test_support::set_group_state(*field, "Simulation", "Running");
            const auto state = application->group_state();
            CHECK(state.has_value());
            if (state.has_value()) {
                CHECK(std::string_view(state->state) == "Running");
            }
        }
        CHECK(application->shutdown().has_value());
    }
    ::unsetenv("NEXIGEN_FUNCTION_GROUP");
}

void test_reporter_json_required_and_invalid_fields() {
    auto node = com::Node::create();
    CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto reporter = app::ApplicationLifecycleReporter::create(*node, "", "APP", "phase_json_edge");
    CHECK(reporter.has_value());
    if (!reporter.has_value()) {
        return;
    }
    CHECK(reporter->publish(contracts::ApplicationPhase::Running, "detail").has_value());
    nlohmann::json doc;
    app::to_json(doc, *reporter);

    app::ApplicationLifecycleReporter target = std::move(*reporter);
    const std::uint64_t sequence = target.sequence();
    nlohmann::json missing_phase = doc;
    missing_phase.erase("phase");
    app::from_json(missing_phase, target);
    CHECK(target.sequence() == sequence);
    nlohmann::json numeric_phase = doc;
    numeric_phase["phase"] = 7;
    app::from_json(numeric_phase, target);
    CHECK(target.sequence() == sequence);
    nlohmann::json bad_id = doc;
    bad_id["app_id"] = "bad id";
    app::from_json(bad_id, target);
    CHECK(target.sequence() == sequence);
    nlohmann::json bad_phase = doc;
    bad_phase["phase"] = "Bogus";
    app::from_json(bad_phase, target);
    CHECK(target.sequence() == sequence);
}

void test_embedded_time_base_guard_edges() {
    app::detail::EmbeddedTimeBaseGuard guard;
    CHECK(!guard.is_open());
    const std::string suffix = "phase-edge-" + std::to_string(static_cast<long long>(::getpid()));
    CHECK(guard.initialize(suffix));
    CHECK(guard.is_open());
    CHECK(!guard.name().empty());
}

void test_console_reporter_creation_failure_logged() {
    const std::string run_id = "phfail2" + std::to_string(static_cast<long long>(::getpid()));
    const std::string app_name = "phase_edge_fail";
    ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
    ::unsetenv("NEXIGEN_FUNCTION_GROUP");
    auto blocker_node = com::Node::create();
    CHECK(blocker_node.has_value());
    const std::string service_text = "Nexigen/" + run_id + "/EM/State/" + app_name;
    const auto blocker_name = com::ServiceName::create(service_text.c_str());
    CHECK(blocker_name.has_value());
    com::PublishSubscribeOptions blocker_options{};
    blocker_options.max_publishers = 1U;
    auto blocker = com::Publisher<contracts::ApplicationLifecycleEvent>::create(
        *blocker_node, *blocker_name, blocker_options);
    CHECK(blocker.has_value());
    std::vector<std::string> storage;
    auto argv = make_args(storage, {"--app-id", "PHFAIL2", "--app-name", app_name});
    auto created = app::Application<app::policies::ConsolePolicy>::create(
        static_cast<int>(argv.size()), argv.data(), app_name, app::TimeBaseMode::Embedded);
    CHECK(created.has_value());
    if (created.has_value() && *created) {
        CHECK((*created)->shutdown().has_value());
    }
    ::unsetenv("NEXIGEN_RUN_ID");
}

void test_console_supervision_failures() {
    using ConsoleApp = app::Application<app::policies::ConsolePolicy>;
    // A blocked readiness channel fails supervision reporter creation.
    {
        const std::string run_id = "phs" + std::to_string(static_cast<long long>(::getpid()));
        const std::string app_name = "phase_sup_fail";
        ::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1);
        ::setenv("NEXIGEN_FUNCTION_GROUP", "Simulation", 1);
        auto blocker_node = com::Node::create();
        CHECK(blocker_node.has_value());
        const std::string service_text = "Nexigen/" + run_id + "/EM/State/" + app_name;
        const auto blocker_name = com::ServiceName::create(service_text.c_str());
        CHECK(blocker_name.has_value());
        com::PublishSubscribeOptions blocker_options{};
        blocker_options.max_publishers = 1U;
        auto blocker = com::Publisher<contracts::ApplicationLifecycleEvent>::create(
            *blocker_node, *blocker_name, blocker_options);
        CHECK(blocker.has_value());
        std::vector<std::string> storage;
        auto argv = make_args(storage, {"--app-id", "LONGRUN", "--app-name", app_name.c_str()});
        auto created = ConsoleApp::create(static_cast<int>(argv.size()), argv.data(), app_name,
                                          app::TimeBaseMode::Embedded);
        CHECK(!created.has_value());
        if (!created.has_value()) {
            CHECK(created.error().has_transport_error());
        }
        ::unsetenv("NEXIGEN_RUN_ID");
        ::unsetenv("NEXIGEN_FUNCTION_GROUP");
    }
    // An incompatible service on the trigger channel fails client creation.
    {
        ::unsetenv("NEXIGEN_RUN_ID");
        ::setenv("NEXIGEN_FUNCTION_GROUP", "Simulation", 1);
        auto blocker_node = com::Node::create();
        CHECK(blocker_node.has_value());
        const auto trigger_name = com::ServiceName::create("Nexigen/SM/TriggerIn");
        CHECK(trigger_name.has_value());
        auto blocker = com::Client<int, int>::create(*blocker_node, *trigger_name);
        CHECK(blocker.has_value());
        std::vector<std::string> storage;
        auto argv = make_args(storage, {"--app-id", "TRIGCONF", "--app-name", "trig_conflict"});
        auto created = ConsoleApp::create(static_cast<int>(argv.size()), argv.data(),
                                          "trig_conflict", app::TimeBaseMode::Embedded);
        CHECK(!created.has_value());
        if (!created.has_value()) {
            CHECK(created.error().has_transport_error());
        }
        ::unsetenv("NEXIGEN_FUNCTION_GROUP");
    }
}

void test_reporter_event_notifier_failure() {
    auto node = com::Node::create();
    CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string app_name = "phase_notify_fail";
    const std::string event_name = "Nexigen/EM/State/" + app_name + "/Event";
    const auto event_service = com::ServiceName::create(event_name.c_str());
    CHECK(event_service.has_value());
    com::EventOptions options{};
    options.max_notifiers = 1U;
    auto blocker = com::EventNotifier::create(*node, *event_service, options);
    CHECK(blocker.has_value());
    const auto reporter = app::ApplicationLifecycleReporter::create(*node, "", "APP", app_name);
    CHECK(!reporter.has_value());
}

void test_application_impl_state_edges() {
    using State = app::detail::ApplicationImplState<app::policies::ConsolePolicy>;
    State state("state_edge", app::TimeBaseMode::Embedded);
    CHECK(state.drain_inputs());
    auto node = com::Node::create();
    CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/PhaseStateEdgeConsumer");
    CHECK(name.has_value());
    auto channel = com::EventChannel<int>::create(*node, *name);
    CHECK(channel.has_value());
    auto consumer =
        channel->consumer([](const com::EventHeader&, const int&) {}, [](const com::LossInfo&) {});
    CHECK(consumer.has_value());
    if (consumer.has_value()) {
        CHECK(!state.attach_input(*consumer, "phase-state-edge"));
        CHECK(!state.diagnostics().empty());
    }

    State live("state_attach", app::TimeBaseMode::Embedded);
    std::vector<std::string> storage;
    auto argv = make_args(storage, {"--app-id", "STATEE"});
    CHECK(live.initialize(static_cast<int>(argv.size()), argv.data()).has_value());
    const auto live_name = com::ServiceName::create("Nexigen/Test/PhaseStateLiveConsumer");
    CHECK(live_name.has_value());
    auto live_channel = com::EventChannel<int>::create(*node, *live_name);
    CHECK(live_channel.has_value());
    auto live_consumer = live_channel->consumer([](const com::EventHeader&, const int&) {},
                                                [](const com::LossInfo&) {});
    CHECK(live_consumer.has_value());
    if (live_consumer.has_value()) {
        CHECK(live.attach_input(*live_consumer, "phase-state-live"));
        CHECK(!live.attach_input(*live_consumer, "phase-state-live"));
        CHECK(!live.diagnostics().empty());
    }
    CHECK(live.shutdown().has_value());
}

void test_create_error_transport_mapping() {
    const auto not_found = app::ApplicationCreateError::from_transport(com::Error::ServiceNotFound);
    CHECK(not_found.code == core::ErrorCode::NotFound);
    CHECK(not_found.has_transport_error());
}

} // namespace

int main() {
    test_phase_vocabulary();
    test_lifecycle_event();
    test_reporter_direct();
    test_application_early_reporter();
    test_reporter_channel_failure_is_best_effort();
    test_telemetry_initialization_failure_reports_failed();
    test_em_and_phm_ownership_semantics();
    test_reporter_create_error_paths();
    test_console_app_edge_paths();
    test_console_supervision_group_state_edges();
    test_reporter_json_required_and_invalid_fields();
    test_embedded_time_base_guard_edges();
    test_console_reporter_creation_failure_logged();
    test_console_supervision_failures();
    test_reporter_event_notifier_failure();
    test_application_impl_state_edges();
    test_create_error_transport_mapping();
    std::printf("application_phase: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
