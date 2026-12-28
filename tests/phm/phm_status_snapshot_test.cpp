// Tests for PHM status snapshot PODs and PHM manifest health_service (specs
// phm/status-snapshot and phm/manifest).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/contracts/recovery_action.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/phm/claim_registry.hpp>
#include <nexigen/phm/phm_manifest.hpp>
#include <nexigen/phm/phm_process_status.hpp>
#include <nexigen/phm/phm_status_snapshot.hpp>

namespace phm = nexigen::phm;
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

void test_snapshot_pod_json_and_truncation() {
    static_assert(sizeof(phm::PhmProcessStatus) == 96U);
    static_assert(alignof(phm::PhmProcessStatus) == 8U);
    static_assert(sizeof(phm::PhmStatusSnapshot) == 24640U);
    static_assert(alignof(phm::PhmStatusSnapshot) == 64U);
    CHECK(phm::kPhmStatusMaxProcesses == 256U);
    phm::PhmStatusSnapshot snapshot{};
    snapshot.owner = core::AppId::from_literal("PHMD");
    snapshot.process_count = 2U;
    snapshot.watchdog_state = phm::WatchdogState::Armed;
    snapshot.set_truncated(true);
    snapshot.heartbeat_seq = 12U;
    snapshot.mono_ns = 777U;
    snapshot.watchdog_feeds_total = 4U;
    snapshot.last_watchdog_mono_ns = 666U;
    phm::PhmProcessStatus& first = snapshot.processes[0];
    first.set_name("camera");
    first.supervision = phm::SupervisionStatus::Failed;
    first.health = phm::HealthState::Warning;
    first.health_reported = 1U;
    first.claim_required = 1U;
    first.claim_verified = 0U;
    first.suspended = 1U;
    first.has_checkpoint = 1U;
    first.flags = phm::kPhmProcessFlagHasFault | phm::kPhmProcessFlagHasRecovery;
    first.last_checkpoint_id = 9U;
    first.checkpoints_accepted_total = 11U;
    first.last_checkpoint_mono_ns = 500U;
    first.last_fault_mono_ns = 510U;
    first.last_recovery_mono_ns = 520U;
    first.last_fault = phm::FaultKind::DeadlineFailure;
    first.last_recovery = nexigen::contracts::RecoveryAction::SwitchFunctionGroupState;
    first.last_watchdog_mono_ns = 530U;
    snapshot.processes[1].set_name("planner");
    snapshot.processes[1].health = phm::HealthState::Ok;

    nlohmann::json encoded;
    phm::to_json(encoded, snapshot);
    phm::PhmStatusSnapshot decoded{};
    phm::from_json(encoded, decoded);
    CHECK(decoded.owner == snapshot.owner);
    CHECK(decoded.process_count == 2U);
    CHECK(decoded.truncated());
    CHECK(decoded.watchdog_state == phm::WatchdogState::Armed);
    CHECK(decoded.heartbeat_seq == 12U);
    CHECK(decoded.mono_ns == 777U);
    CHECK(decoded.watchdog_feeds_total == 4U);
    CHECK(decoded.processes[0].name_text() == "camera");
    CHECK(decoded.processes[0].supervision == phm::SupervisionStatus::Failed);
    CHECK(decoded.processes[0].health == phm::HealthState::Warning);
    CHECK(decoded.processes[0].health_reported == 1U);
    CHECK(decoded.processes[0].claim_required == 1U);
    CHECK(decoded.processes[0].claim_verified == 0U);
    CHECK(decoded.processes[0].suspended == 1U);
    CHECK(decoded.processes[0].has_checkpoint == 1U);
    CHECK(decoded.processes[0].has_fault());
    CHECK(decoded.processes[0].has_recovery());
    CHECK(decoded.processes[0].last_checkpoint_id == 9U);
    CHECK(decoded.processes[0].checkpoints_accepted_total == 11U);
    CHECK(decoded.processes[0].last_checkpoint_mono_ns == 500U);
    CHECK(decoded.processes[0].last_fault == phm::FaultKind::DeadlineFailure);
    CHECK(decoded.processes[0].last_recovery ==
          nexigen::contracts::RecoveryAction::SwitchFunctionGroupState);
    CHECK(decoded.processes[0].last_watchdog_mono_ns == 530U);
    const std::string text = decoded.to_string();
    CHECK(text.find("camera") != std::string::npos);
    CHECK(text.find("Failed") != std::string::npos);
    CHECK(text.find("Warning") != std::string::npos);
    CHECK(std::format("{}", decoded) == text);
    CHECK(std::format("{}", snapshot.processes[0]) == snapshot.processes[0].to_string());
    CHECK(phm::is_fresh(decoded, decoded.mono_ns + phm::kPhmStatusTtlNs));
    CHECK(!phm::is_fresh(decoded, decoded.mono_ns + phm::kPhmStatusTtlNs + 1U));
    // clang-format off
    // @scenario phm/status-snapshot#Snapshot covers supervision, health, claim, and freshness fields
    // clang-format on
    // @scenario phm/status-snapshot#Snapshot is a fixed-layout message

    phm::PhmStatusSnapshot hostile = snapshot;
    phm::from_json(nlohmann::json::array(), hostile);
    CHECK(hostile.process_count == 2U);
    phm::from_json(nlohmann::json{{"process_count", 999}}, hostile);
    CHECK(hostile.process_count == 2U);
    phm::from_json(nlohmann::json{{"watchdog_state", "Bogus"}}, hostile);
    CHECK(hostile.watchdog_state == phm::WatchdogState::Armed);
    phm::from_json(nlohmann::json{{"processes", "bad"}}, hostile);
    CHECK(hostile.process_count == 2U);
    phm::PhmStatusSnapshot cleared = snapshot;
    phm::from_json(nlohmann::json{{"processes", nlohmann::json::array()}}, cleared);
    CHECK(cleared.process_count == 0U);
    auto too_many = nlohmann::json::array();
    for (int i = 0; i < 300; ++i) {
        too_many.push_back(nlohmann::json{{"name", "p"}});
    }
    phm::from_json(nlohmann::json{{"processes", too_many}}, hostile);
    CHECK(hostile.process_count == 2U);
    phm::PhmProcessStatus bad_row = snapshot.processes[0];
    phm::from_json(nlohmann::json{{"health", "Bad"}}, bad_row);
    CHECK(bad_row.health == phm::HealthState::Warning);
    phm::from_json(nlohmann::json{{"name", 3}}, bad_row);
    CHECK(bad_row.name_text() == "camera");
    // @scenario phm/status-snapshot#Snapshot and process entry round-trip
    // @scenario phm/status-snapshot#Hostile PHM snapshot JSON is ignored

    // Truncation flag helper.
    phm::PhmStatusSnapshot trunc{};
    trunc.set_truncated(true);
    CHECK(trunc.truncated());
    trunc.set_truncated(false);
    CHECK(!trunc.truncated());
}

void test_manifest_health_service() {
    phm::SupervisedProcess process{};
    process.name = "receiver";
    process.service_name = "Nexigen/run-7/PHM/SIM_RECV";
    CHECK(phm::resolve_health_service(process) == "Nexigen/run-7/PHM/SIM_RECV/health");
    // @scenario phm/manifest#Default health service follows the checkpoint service
    process.health_service = "Nexigen/run-7/PHM/SIM_RECV/custom-health";
    CHECK(phm::resolve_health_service(process) == "Nexigen/run-7/PHM/SIM_RECV/custom-health");
    // @scenario phm/manifest#Explicit health service overrides the default
    const std::string text = process.to_string();
    CHECK(text.find("Nexigen/run-7/PHM/SIM_RECV/custom-health") != std::string::npos);
    CHECK(std::format("{}", process) == text);

    phm::PhmManifest manifest{};
    manifest.processes.push_back(process);
    phm::SupervisedProcess omitted{};
    omitted.name = "plain";
    omitted.service_name = "Nexigen/run-7/PHM/PLAIN";
    manifest.processes.push_back(omitted);
    nlohmann::json encoded;
    phm::to_json(encoded, manifest);
    phm::PhmManifest decoded{};
    phm::from_json(encoded, decoded);
    CHECK(decoded.processes.size() == 2U);
    CHECK(decoded.processes[0].health_service == process.health_service);
    CHECK(decoded.processes[1].health_service.empty());
    const std::string manifest_text = decoded.to_string();
    CHECK(manifest_text.find("Nexigen/run-7/PHM/SIM_RECV/custom-health") != std::string::npos);
    CHECK(manifest_text.find("Nexigen/run-7/PHM/PLAIN/health") != std::string::npos);
    CHECK(std::format("{}", decoded) == manifest_text);
    // @scenario phm/manifest#Health service round-trips and renders

    std::string error;
    CHECK(phm::validate_phm_manifest(decoded, error).has_value());
    phm::SupervisedProcess hostile = process;
    phm::from_json(nlohmann::json{{"health_service", 9}}, hostile);
    CHECK(hostile.health_service == process.health_service);
    phm::from_json(nlohmann::json::array(), hostile);
    CHECK(hostile.health_service == process.health_service);
    // @scenario phm/manifest#Hostile health-service JSON is ignored

    phm::PhmManifest invalid{};
    phm::SupervisedProcess bad{};
    bad.name = "bad";
    bad.service_name = "Nexigen/run-7/PHM/BAD";
    bad.health_service = std::string(300U, 'a');
    invalid.processes.push_back(bad);
    error.clear();
    const auto status = phm::validate_phm_manifest(invalid, error);
    CHECK(!status.has_value() && status.error() == core::ErrorCode::InvalidArgument);
    // @scenario phm/manifest#Invalid health service is rejected
}

void test_claim_gating_opt_in() {
    phm::PhmManifest manifest{};
    phm::SupervisedProcess ungated{};
    ungated.name = "ungated";
    ungated.service_name = "Nexigen/run-7/PHM/UNGATED";
    ungated.health_service = "Nexigen/run-7/PHM/UNGATED/custom";
    manifest.processes.push_back(ungated);
    phm::SupervisedProcess gated = ungated;
    gated.name = "gated";
    gated.expected_uid = 1000U;
    manifest.processes.push_back(gated);
    phm::ClaimRegistry registry(manifest);
    // @scenario phm/manifest#An absent field keeps the legacy path
    CHECK(!registry.requires_claim(0U));
    CHECK(registry.accepts(0U));
    CHECK(!registry.accepts(1U));
    CHECK(registry.requires_claim(1U));
    // @scenario phm/manifest#Entry without expected_uid requires no claim
    // @scenario phm/manifest#Entry with expected_uid still requires a verified claim
    // @scenario phm/manifest#Default application settings do not add claim wiring
}

void test_hostile_process_and_snapshot_fields() {
    phm::PhmProcessStatus row{};
    row.set_name("row");
    row.health = phm::HealthState::Warning;
    row.health_reported = 1U;
    row.flags = phm::kPhmProcessFlagHasFault;

    // A valid minimal row round-trips and updates the destination.
    nlohmann::json minimal = nlohmann::json::parse(R"({"name":"next"})");
    phm::from_json(minimal, row);
    CHECK(row.name_text() == "next");
    // Missing bool bytes/flags are accepted as absent.
    CHECK(row.health_reported == 1U);
    CHECK(row.flags == phm::kPhmProcessFlagHasFault);

    const auto expect_row_unchanged = [&](const nlohmann::json& input) {
        const phm::PhmProcessStatus before = row;
        phm::from_json(input, row);
        CHECK(row.name_text() == before.name_text());
        CHECK(row.health == before.health);
        CHECK(row.health_reported == before.health_reported);
        CHECK(row.flags == before.flags);
    };
    expect_row_unchanged(nlohmann::json::parse(R"({"health":5})"));
    expect_row_unchanged(nlohmann::json::parse(R"({"has_fault":"bad"})"));
    expect_row_unchanged(nlohmann::json::parse(R"({"health_reported":2})"));
    expect_row_unchanged(nlohmann::json::parse(R"({"health_reported":-1})"));
    expect_row_unchanged(nlohmann::json::parse(R"({"health_reported":"bad"})"));
    // Valid unsigned and signed zero/one encodings are accepted.
    {
        phm::PhmProcessStatus parsed = row;
        phm::from_json(nlohmann::json::parse(R"({"health_reported":1,"claim_required":0})"),
                       parsed);
        CHECK(parsed.health_reported == 1U);
        CHECK(parsed.claim_required == 0U);
        nlohmann::json signed_zero = nlohmann::json::object();
        signed_zero["health_reported"] = nlohmann::json::number_integer_t{0};
        phm::from_json(signed_zero, parsed);
        CHECK(parsed.health_reported == 0U);
    }

    phm::PhmStatusSnapshot snapshot{};
    snapshot.version = 1U;
    snapshot.process_count = 1U;
    snapshot.flags = phm::kPhmStatusFlagTruncated;
    snapshot.set_truncated(true);
    const auto expect_snapshot_unchanged = [&](const nlohmann::json& input) {
        const phm::PhmStatusSnapshot before = snapshot;
        phm::from_json(input, snapshot);
        CHECK(snapshot.version == before.version);
        CHECK(snapshot.process_count == before.process_count);
        CHECK(snapshot.flags == before.flags);
        CHECK(snapshot.owner == before.owner);
    };
    expect_snapshot_unchanged(nlohmann::json::parse(R"({"watchdog_state":5})"));
    expect_snapshot_unchanged(nlohmann::json::parse(R"({"owner":5})"));
    expect_snapshot_unchanged(nlohmann::json::parse(R"({"owner":"bad id"})"));
    expect_snapshot_unchanged(nlohmann::json::parse(R"({"truncated":"yes"})"));
    expect_snapshot_unchanged(nlohmann::json::parse(R"({"processes":[1]})"));
    expect_snapshot_unchanged(nlohmann::json::parse(R"({"processes":[{"name":"x","health":5}]})"));
    // A snapshot without a processes array is accepted, and truncated false clears the flag.
    {
        phm::PhmStatusSnapshot parsed{};
        parsed.flags = phm::kPhmStatusFlagTruncated;
        phm::from_json(nlohmann::json::parse(R"({"truncated":false})"), parsed);
        CHECK(!parsed.truncated());
        CHECK(parsed.process_count == 0U);
    }
}

} // namespace

int main() {
    test_snapshot_pod_json_and_truncation();
    test_manifest_health_service();
    test_claim_gating_opt_in();
    test_hostile_process_and_snapshot_fields();
    std::printf("phm_status_snapshot: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
