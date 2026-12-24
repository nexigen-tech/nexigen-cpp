// Unit tests for the bounded EM suite status snapshot vocabulary (spec
// exec/suite-status-snapshot).
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <type_traits>

#include <nlohmann/json.hpp>

#include <nexigen/contracts/application_phase.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/concepts/message_concept.hpp>
#include <nexigen/exec/suite/suite_status_app.hpp>
#include <nexigen/exec/suite/suite_status_snapshot.hpp>

namespace exec = nexigen::exec;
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

exec::SuiteStatusApp make_app(std::size_t index) {
    exec::SuiteStatusApp row{};
    row.set_app("app_" + std::to_string(index));
    row.set_instance("inst");
    row.app_id = core::AppId::from_literal("APP");
    row.pid = 1000U + static_cast<std::uint32_t>(index);
    row.attempt = 3U;
    row.restarts_used = 2U;
    row.lifecycle = exec::ProcessLifecycleState::Terminating;
    row.state = nexigen::contracts::AppState::Running;
    row.phase = nexigen::contracts::ApplicationPhase::Running;
    row.set_phase_reported(true);
    row.start_ticks = 42U;
    row.last_change_mono_ns = 1234U;
    row.last_phase_mono_ns = 5678U;
    return row;
}

void test_layouts_and_bounds() {
    static_assert(std::is_trivially_copyable_v<exec::SuiteStatusApp>);
    static_assert(core::concepts::Message<exec::SuiteStatusApp>);
    static_assert(sizeof(exec::SuiteStatusApp) == 128U);
    static_assert(alignof(exec::SuiteStatusApp) == 8U);
    static_assert(std::is_trivially_copyable_v<exec::SuiteStatusSnapshot>);
    static_assert(core::concepts::Message<exec::SuiteStatusSnapshot>);
    static_assert(sizeof(exec::SuiteStatusSnapshot) == 32896U);
    static_assert(alignof(exec::SuiteStatusSnapshot) == 64U);
    CHECK(exec::kMaxSuiteStatusApps == 256U);
    CHECK(exec::is_fresh(exec::SuiteStatusSnapshot{}, 0U));
    exec::SuiteStatusSnapshot old{};
    old.mono_ns = 100U;
    CHECK(exec::is_fresh(old, 100U + exec::kSuiteStatusTtlNs));
    CHECK(!exec::is_fresh(old, 101U + exec::kSuiteStatusTtlNs));
}

void test_json_and_diagnostics() {
    exec::SuiteStatusSnapshot snapshot{};
    snapshot.owner = core::AppId::from_literal("EM");
    snapshot.set_run_id("run-7");
    snapshot.pid = 999U;
    snapshot.suite_state = exec::SuiteState::Degraded;
    snapshot.start_ticks = 77U;
    snapshot.heartbeat_seq = 4U;
    snapshot.mono_ns = 555555U;
    snapshot.app_count = 2U;
    snapshot.apps[0] = make_app(0U);
    snapshot.apps[1] = make_app(1U);
    snapshot.apps[0].phase = nexigen::contracts::ApplicationPhase::Failed;
    snapshot.apps[0].set_phase_reported(false);

    nlohmann::json encoded;
    exec::to_json(encoded, snapshot);
    exec::SuiteStatusSnapshot decoded{};
    exec::from_json(encoded, decoded);
    CHECK(decoded.owner == snapshot.owner);
    CHECK(decoded.run_id_text() == "run-7");
    CHECK(decoded.pid == snapshot.pid);
    CHECK(decoded.suite_state == exec::SuiteState::Degraded);
    CHECK(decoded.app_count == 2U);
    CHECK(decoded.heartbeat_seq == 4U);
    CHECK(decoded.mono_ns == 555555U);
    CHECK(decoded.apps[0].app_text() == "app_0");
    CHECK(decoded.apps[0].app_id == snapshot.apps[0].app_id);
    CHECK(decoded.apps[0].phase == nexigen::contracts::ApplicationPhase::Failed);
    CHECK(!decoded.apps[0].phase_reported());
    CHECK(decoded.apps[0].last_phase_mono_ns == snapshot.apps[0].last_phase_mono_ns);
    CHECK(decoded.apps[1].pid == snapshot.apps[1].pid);
    CHECK(decoded.apps[1].lifecycle == exec::ProcessLifecycleState::Terminating);

    const std::string text = decoded.to_string();
    CHECK(text.find("run-7") != std::string::npos);
    CHECK(text.find("app_0") != std::string::npos);
    CHECK(text.find("Failed") != std::string::npos);
    CHECK(std::format("{}", decoded) == text);
    CHECK(std::format("{}", snapshot.apps[0]) == snapshot.apps[0].to_string());
    CHECK(decoded.apps[0].to_string().find("Terminating") != std::string::npos);

    // Hostile inputs leave both destinations unchanged.
    exec::SuiteStatusSnapshot hostile_snapshot = snapshot;
    exec::from_json(nlohmann::json::array(), hostile_snapshot);
    CHECK(hostile_snapshot.app_count == snapshot.app_count);
    exec::from_json(nlohmann::json{{"run_id", 5}, {"app_count", 2}}, hostile_snapshot);
    CHECK(hostile_snapshot.run_id_text() == "run-7");
    exec::from_json(nlohmann::json{{"version", "bad"}}, hostile_snapshot);
    CHECK(hostile_snapshot.version == snapshot.version);
    exec::SuiteStatusSnapshot cleared = snapshot;
    exec::from_json(nlohmann::json{{"apps", nlohmann::json::array()}}, cleared);
    CHECK(cleared.app_count == 0U);
    auto too_many = nlohmann::json::array();
    for (int i = 0; i < 257; ++i) {
        too_many.push_back(make_app(static_cast<std::size_t>(i)));
    }
    exec::from_json(nlohmann::json{{"apps", too_many}}, hostile_snapshot);
    CHECK(hostile_snapshot.app_count == 2U);

    exec::SuiteStatusApp hostile_app = snapshot.apps[0];
    exec::from_json(nlohmann::json{{"phase", "Bogus"}}, hostile_app);
    CHECK(hostile_app.phase == snapshot.apps[0].phase);
    exec::from_json(nlohmann::json{{"state", 4}}, hostile_app);
    CHECK(hostile_app.state == snapshot.apps[0].state);
    exec::from_json(nlohmann::json{{"app", std::string(80, 'x')}}, hostile_app);
    CHECK(hostile_app.app_text() == snapshot.apps[0].app_text());
    exec::from_json(nlohmann::json{{"lifecycle", "Nope"}}, hostile_app);
    CHECK(hostile_app.lifecycle == snapshot.apps[0].lifecycle);
}

void test_names_and_clamp_helpers() {
    exec::SuiteStatusApp row{};
    row.set_app("application-name-that-is-truncated-0000");
    CHECK(row.app_text().size() == exec::kSuiteStatusNameBytes);
    row.set_instance("instance-name-that-is-truncated-0000");
    CHECK(row.instance_text().size() == exec::kSuiteStatusNameBytes);
    row.set_phase_reported(true);
    CHECK(row.phase_reported());
    row.set_phase_reported(false);
    CHECK(!row.phase_reported());
    exec::SuiteStatusSnapshot snapshot{};
    snapshot.set_run_id("run-id");
    CHECK(snapshot.run_id_text() == "run-id");
    exec::SuiteStatusApp entries[exec::kMaxSuiteStatusApps]{};
    for (std::size_t i = 0; i < exec::kMaxSuiteStatusApps; ++i) {
        entries[i] = make_app(i);
    }
    snapshot.app_count = static_cast<std::uint16_t>(exec::kMaxSuiteStatusApps);
    for (std::size_t i = 0; i < exec::kMaxSuiteStatusApps; ++i) {
        snapshot.apps[i] = entries[i];
    }
    CHECK(snapshot.to_string().find("app_255") != std::string::npos);
}

} // namespace

int main() {
    test_layouts_and_bounds();
    test_json_and_diagnostics();
    test_names_and_clamp_helpers();
    std::printf("status_snapshot: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}

// @scenario exec/suite-status-snapshot#Snapshot carries bounded application entries
// @scenario exec/suite-status-snapshot#Snapshot is a fixed-layout message
// @scenario exec/suite-status-snapshot#Snapshot and entry round-trip through JSON and diagnostics
// @scenario exec/suite-status-snapshot#Hostile snapshot JSON is non-throwing
