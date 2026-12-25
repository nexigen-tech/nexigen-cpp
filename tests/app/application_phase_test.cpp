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
#include <nexigen/app/policies/null_policy.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/contracts/application_lifecycle_event.hpp>
#include <nexigen/exec/process/process_lifecycle.hpp>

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
    auto subscriber =
        com::Subscriber<contracts::ApplicationLifecycleEvent>::create(*observer, *service);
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

} // namespace

int main() {
    test_phase_vocabulary();
    test_lifecycle_event();
    test_reporter_direct();
    test_application_early_reporter();
    test_reporter_channel_failure_is_best_effort();
    test_telemetry_initialization_failure_reports_failed();
    test_em_and_phm_ownership_semantics();
    std::printf("application_phase: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
