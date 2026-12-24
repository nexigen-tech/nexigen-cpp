// Tests for SM status snapshot PODs and StatePublication (spec
// sm/status-snapshot).
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <format>
#include <string>
#include <thread>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/sm/sm_manifest.hpp>
#include <nexigen/contracts/sm_group_status.hpp>
#include <nexigen/contracts/sm_status_snapshot.hpp>
#include <nexigen/sm/state_publication.hpp>

namespace sm = nexigen::sm;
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

std::string unique_run(std::string_view prefix) {
    return std::string(prefix) + "-" + std::to_string(static_cast<long long>(::getpid()));
}

sm::SmManifest make_manifest() {
    sm::SmManifest manifest{};
    sm::FunctionGroup first{};
    first.name = "motion_control";
    first.states = {"Off", "Active"};
    first.application_group = false;
    manifest.function_groups.push_back(first);
    sm::FunctionGroup second{};
    second.name = "Simulation";
    second.states = {"Parking", "Running"};
    second.application_group = false;
    manifest.function_groups.push_back(second);
    return manifest;
}

void test_snapshot_layout_json_and_diagnostics() {
    static_assert(sizeof(contracts::SmGroupStatus) == 72U);
    static_assert(alignof(contracts::SmGroupStatus) == 8U);
    static_assert(sizeof(contracts::SmStatusSnapshot) == 18496U);
    static_assert(alignof(contracts::SmStatusSnapshot) == 64U);
    CHECK(contracts::kSmStatusMaxGroups == 256U);
    contracts::SmStatusSnapshot snapshot{};
    snapshot.owner = core::AppId::from_literal("SM");
    snapshot.heartbeat_seq = 9U;
    snapshot.mono_ns = 123456U;
    snapshot.group_count = 2U;
    snapshot.groups[0].set_name("motion_control");
    snapshot.groups[0].set_state("SafeState");
    snapshot.groups[0].last_change_mono_ns = 111U;
    snapshot.groups[1].set_name("Simulation");
    snapshot.groups[1].set_state("Running");
    snapshot.groups[1].last_change_mono_ns = 222U;
    nlohmann::json encoded;
    contracts::to_json(encoded, snapshot);
    contracts::SmStatusSnapshot decoded{};
    contracts::from_json(encoded, decoded);
    CHECK(decoded.owner == snapshot.owner);
    CHECK(decoded.heartbeat_seq == 9U);
    CHECK(decoded.mono_ns == 123456U);
    CHECK(decoded.group_count == 2U);
    CHECK(decoded.groups[0].name_text() == "motion_control");
    CHECK(decoded.groups[0].state_text() == "SafeState");
    CHECK(decoded.groups[1].last_change_mono_ns == 222U);
    const std::string text = decoded.to_string();
    CHECK(text.find("motion_control") != std::string::npos);
    CHECK(text.find("SafeState") != std::string::npos);
    CHECK(std::format("{}", decoded) == text);
    CHECK(std::format("{}", snapshot.groups[0]) == snapshot.groups[0].to_string());
    CHECK(contracts::is_fresh(decoded, decoded.mono_ns + contracts::kSmStatusTtlNs));
    CHECK(!contracts::is_fresh(decoded, decoded.mono_ns + contracts::kSmStatusTtlNs + 1U));

    contracts::SmStatusSnapshot hostile = snapshot;
    contracts::from_json(nlohmann::json::array(), hostile);
    CHECK(hostile.group_count == 2U);
    contracts::from_json(nlohmann::json{{"group_count", 999}}, hostile);
    CHECK(hostile.group_count == 2U);
    contracts::from_json(nlohmann::json{{"mono_ns", "bad"}}, hostile);
    CHECK(hostile.mono_ns == 123456U);
    auto too_many = nlohmann::json::array();
    for (int i = 0; i < 257; ++i) {
        too_many.push_back(nlohmann::json{{"name", "g"}, {"state", "S"}});
    }
    contracts::from_json(nlohmann::json{{"groups", too_many}}, hostile);
    CHECK(hostile.group_count == 2U);
    contracts::SmGroupStatus hostile_group = snapshot.groups[0];
    contracts::from_json(nlohmann::json{{"name", 5}}, hostile_group);
    CHECK(hostile_group.name_text() == "motion_control");
    contracts::from_json(nlohmann::json{{"state", std::string(100, 'x')}}, hostile_group);
    CHECK(hostile_group.state_text() == "SafeState");
    // @scenario sm/status-snapshot#SM snapshot and group round-trip through JSON and diagnostics
    // @scenario sm/status-snapshot#Hostile SM snapshot JSON is ignored
}

void test_state_publication_single_field() {
    auto node = com::Node::create();
    CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto manifest = make_manifest();
    const std::string run_id = unique_run("run-status");
    const std::string service_text = "Nexigen/" + run_id + "/SM/Status";
    auto publication = sm::StatePublication::create(*node, manifest, run_id);
    CHECK(publication.has_value());
    if (!publication.has_value()) {
        return;
    }
    const auto field_name = com::ServiceName::create(service_text.c_str());
    CHECK(field_name.has_value());
    auto listener = com::FieldListener<contracts::SmStatusSnapshot>::open(*node, *field_name);
    CHECK(listener.has_value());
    if (listener.has_value()) {
        const auto initial = listener->get();
        CHECK(initial.group_count == 2U);
        CHECK(initial.groups[0].name_text() == "motion_control");
        CHECK(initial.groups[0].state_text() == "Off");
        CHECK(initial.groups[1].name_text() == "Simulation");
        CHECK(initial.groups[1].state_text() == "Parking");
        CHECK(initial.groups[0].last_change_mono_ns != 0U);
    }
    // Legacy per-group state services are never created.
    const auto legacy_name = com::ServiceName::create("Nexigen/SM/State/motion_control");
    CHECK(legacy_name.has_value());
    auto legacy_open = node->handle()
                           .service_builder(legacy_name->handle())
                           .blackboard_opener<com::FieldKey>()
                           .open();
    CHECK(!legacy_open.has_value());
    // @scenario sm/status-snapshot#No legacy per-group state fields exist
    // @scenario sm/status-snapshot#Snapshot lists all Function Groups

    const auto before = publication->snapshot();
    CHECK(publication->publish(0U, "Active").has_value());
    const auto after = publication->snapshot();
    CHECK(after.groups[0].state_text() == "Active");
    CHECK(after.groups[0].last_change_mono_ns >= before.groups[0].last_change_mono_ns);
    CHECK(after.heartbeat_seq > before.heartbeat_seq);
    if (listener.has_value()) {
        // @scenario sm/status-snapshot#State change updates the single snapshot immediately
        CHECK(listener->get().groups[0].state_text() == "Active");
        // @scenario sm/status-snapshot#Late subscriber reads the current states
    }

    const auto before_hb = publication->snapshot();
    CHECK(publication->heartbeat(before_hb.mono_ns + 1'000'000'000ULL).has_value());
    const auto after_hb = publication->snapshot();
    CHECK(after_hb.heartbeat_seq > before_hb.heartbeat_seq);
    CHECK(after_hb.mono_ns == before_hb.mono_ns + 1'000'000'000ULL);
    CHECK(after_hb.groups[0].state_text() == before_hb.groups[0].state_text());
    CHECK(after_hb.groups[0].last_change_mono_ns == before_hb.groups[0].last_change_mono_ns);
    // @scenario sm/status-snapshot#Heartbeat refreshes liveness without state changes
    CHECK(!publication->publish(99U, "Off").has_value());
    CHECK(publication->to_string().find(service_text) != std::string::npos);
    CHECK(std::format("{}", *publication) == publication->to_string());
    nlohmann::json doc;
    sm::to_json(doc, *publication);
    contracts::SmStatusSnapshot restored{};
    contracts::from_json(doc, restored);
    CHECK(restored.group_count == 2U);
    CHECK(restored.groups[0].state_text() == "Active");
    sm::from_json(doc, *publication);
    CHECK(publication->snapshot().groups[0].state_text() == "Active");
    const std::uint64_t seq_before = publication->snapshot().heartbeat_seq;
    sm::from_json(nlohmann::json{{"groups", "bad"}}, *publication);
    CHECK(publication->snapshot().heartbeat_seq == seq_before);
}

void test_field_creation_failure_and_standalone() {
    auto node = com::Node::create();
    CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto manifest = make_manifest();
    // Standalone service name is Nexigen/SM/Status.
    {
        auto standalone = sm::StatePublication::create(*node, manifest);
        CHECK(standalone.has_value());
        if (standalone.has_value()) {
            const auto name = com::ServiceName::create("Nexigen/SM/Status");
            CHECK(name.has_value());
            auto listener = com::FieldListener<contracts::SmStatusSnapshot>::open(*node, *name);
            CHECK(listener.has_value());
        }
    }
    // A conflicting service on the status name prevents SM publication.
    auto blocker_node = com::Node::create();
    CHECK(blocker_node.has_value());
    const std::string conflict_run = unique_run("run-conflict");
    const auto conflict_name =
        com::ServiceName::create(("Nexigen/" + conflict_run + "/SM/Status").c_str());
    CHECK(conflict_name.has_value());
    auto blocker = com::Field<int>::create(*blocker_node, *conflict_name, 1);
    CHECK(blocker.has_value());
    auto failed = sm::StatePublication::create(*node, manifest, conflict_run);
    CHECK(!failed.has_value());
    // @scenario sm/status-snapshot#Snapshot field creation failure prevents SM readiness
}

void test_snapshot_bounds_and_overflow() {
    sm::SmManifest manifest{};
    for (int i = 0; i < 300; ++i) {
        sm::FunctionGroup group{};
        group.name = "g" + std::to_string(i);
        group.states = {"Off"};
        group.application_group = false;
        manifest.function_groups.push_back(group);
    }
    auto node = com::Node::create();
    CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    auto publication = sm::StatePublication::create(*node, manifest, unique_run("run-many"));
    CHECK(publication.has_value());
    if (publication.has_value()) {
        CHECK(publication->snapshot().group_count == 256U);
        CHECK(publication->group_count() == 256U);
        CHECK(publication->snapshot().groups[255].name_text() == "g255");
        CHECK(!publication->publish(256U, "Off").has_value());
        // @scenario sm/status-snapshot#Snapshot bounds are enforced
    }
    static_assert(std::is_trivially_copyable_v<contracts::SmStatusSnapshot>);
    static_assert(std::is_trivially_copyable_v<contracts::SmGroupStatus>);
    // @scenario sm/status-snapshot#Snapshot layout is fixed
}

void test_observer_boundary() {
    auto node = com::Node::create();
    CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto manifest = make_manifest();
    const std::string run_id = unique_run("run-observer");
    auto publication = sm::StatePublication::create(*node, manifest, run_id);
    CHECK(publication.has_value());
    if (!publication.has_value()) {
        return;
    }
    auto observer_node = com::Node::create();
    CHECK(observer_node.has_value());
    const auto status_name = com::ServiceName::create(("Nexigen/" + run_id + "/SM/Status").c_str());
    CHECK(status_name.has_value());
    auto listener =
        com::FieldListener<contracts::SmStatusSnapshot>::open(*observer_node, *status_name);
    CHECK(listener.has_value());
    if (listener.has_value()) {
        CHECK(publication->publish(0U, "Active").has_value());
        CHECK(listener->get().groups[0].state_text() == "Active");
        // @scenario sm/status-snapshot#Observer sees transitions without TriggerIn

        // Control messages are not embedded in the status snapshot diagnostic.
        nlohmann::json document;
        sm::to_json(document, *publication);
        CHECK(!document.contains("trigger"));
        CHECK(!document.contains("command"));
        CHECK(!document.contains("recovery"));
        // @scenario sm/status-snapshot#Control channels remain separate from status

        // A second writer cannot open the status Field from the observer side.
        auto observer_write = com::Field<contracts::SmStatusSnapshot>::create(
            *observer_node, *status_name, contracts::SmStatusSnapshot{});
        CHECK(!observer_write.has_value());
        // @scenario sm/status-snapshot#Observer cannot mutate state through the snapshot

        // An invalid publish is rejected without blocking later arbitration.
        CHECK(!publication->publish(999U, "Bad").has_value());
        CHECK(publication->publish(1U, "Running").has_value());
        CHECK(listener->get().groups[1].state_text() == "Running");
        // @scenario sm/status-snapshot#Publication failure does not block arbitration
    }
}

} // namespace

int main() {
    test_snapshot_layout_json_and_diagnostics();
    test_state_publication_single_field();
    test_field_creation_failure_and_standalone();
    test_snapshot_bounds_and_overflow();
    test_observer_boundary();
    std::printf("sm_status_snapshot: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
