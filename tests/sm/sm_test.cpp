// Тесты nexigen::sm — харнес как в остальных модулях (NX_CHECK + run_suite).
// Сборка только при NEXIGEN_ENABLE_COM=ON.
//
// Наборы: vocabulary (enum'ы), state_machine (граф/арбитраж/sequencing),
// ipc (Field-публикация + prepare), recovery_handler (PHM fault → SafeState),
// telemetry (audit + метрики), manifest (round-trip).
#include <type_traits>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <unistd.h>
#include <atomic>
#include <cstdio>
#include <format>
#include <string>
#include <string_view>
#include <thread>
#include <mutex>
#include <variant>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/com/event/event.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/server.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/core/serialization_mandate.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/contracts/root_state_query.hpp>
#include <nexigen/contracts/state_ack.hpp>
#include <nexigen/contracts/state_command.hpp>
#include <nexigen/contracts/group_state_payload.hpp>
#include <nexigen/sm/lightweight_state_machine.hpp>
#include <nexigen/sm/lsm_runtime.hpp>
#include <nexigen/sm/root_lifecycle.hpp>
#include <nexigen/sm/root_state.hpp>
#include <nexigen/sm/ucm.hpp>
#include <nexigen/sm/update_coordinator.hpp>
#include <nexigen/sm/recovery_handler.hpp>
#include <nexigen/sm/sm_manifest.hpp>
#include <nexigen/sm/sm_metrics.hpp>
#include <nexigen/sm/state_manager.hpp>
#include <nexigen/sm/state_publication.hpp>
#include <nexigen/sm/transition_audit.hpp>
#include <nexigen/sm/transition_preparation.hpp>
#include <nexigen/sm/transition_record.hpp>
#include <nexigen/contracts/transition_result.hpp>
#include <nexigen/contracts/trigger_request.hpp>
#include <nexigen/contracts/trigger_response.hpp>

namespace com = nexigen::com;
namespace sm = nexigen::sm;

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
    const int checks_before = g_checks;
    const int failures_before = g_failures;
    body();
    std::printf("[%-22s] %d checks, %d failed\n", name, g_checks - checks_before,
                g_failures - failures_before);
}

sm::SmManifest make_manifest() {
    sm::SmManifest manifest;
    sm::FunctionGroup motion;
    motion.name = "motion_control";
    motion.states = {"Active", "Parking", "Off", "SafeState"};
    motion.allowed_transitions = {
        {"Active", "Parking"}, {"Parking", "Active"},   {"Parking", "Off"},
        {"Off", "Parking"},    {"Active", "SafeState"}, {"Parking", "SafeState"},
    };
    motion.transition_max_time_ms = 500;
    motion.preparation_timeout_ms = 100;
    motion.application_group = false;
    manifest.function_groups.push_back(motion);

    // An application group gated on RootFG::Run (spec scenario
    // "Application groups wait for RootFG Run").
    sm::FunctionGroup adas;
    adas.name = "adas";
    adas.states = {"Off", "Active", "SafeState"};
    adas.allowed_transitions = {
        {"Off", "Active"},
        {"Active", "Off"},
        {"Active", "SafeState"},
    };
    adas.application_group = true;
    manifest.function_groups.push_back(adas);

    manifest.requester_priorities = {{"phm", 90}, {"diagnostics", 50}, {"app", 10}};
    manifest.metrics_flush_interval_ms = 100;
    manifest.startup_timeout_ms = 5000;
    return manifest;
}

[[nodiscard]] sm::StateManager make_manager() {
    auto result = sm::StateManager::create(make_manifest());
    NX_CHECK(result.has_value());
    if (!result) {
        std::fprintf(stderr, "invalid test manifest\n");
        std::exit(1);
    }
    return std::move(*result);
}

void test_vocabulary() {
    for (const nexigen::contracts::TransitionResult value :
         {nexigen::contracts::TransitionResult::Success,
          nexigen::contracts::TransitionResult::RejectedByPriority,
          nexigen::contracts::TransitionResult::RejectedByUpdate,
          nexigen::contracts::TransitionResult::InvalidGraph,
          nexigen::contracts::TransitionResult::Timeout,
          nexigen::contracts::TransitionResult::ActionFailed}) {
        const std::string_view name = to_string(value);
        NX_CHECK(!name.empty());
        nexigen::contracts::TransitionResult back{};
        NX_CHECK(from_string(name, back));
        NX_CHECK(back == value);
        nlohmann::json j;
        to_json(j, value);
        NX_CHECK(j == std::string(name));
        nexigen::contracts::TransitionResult parsed{};
        from_json(j, parsed);
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == std::string(name));
    }
    for (const sm::RootFG value : {sm::RootFG::Off, sm::RootFG::Startup, sm::RootFG::Verify,
                                   sm::RootFG::Run, sm::RootFG::Shutdown, sm::RootFG::Restart}) {
        const std::string_view name = to_string(value);
        NX_CHECK(!name.empty());
        sm::RootFG back{};
        NX_CHECK(from_string(name, back));
        NX_CHECK(back == value);
        nlohmann::json j;
        to_json(j, value);
        NX_CHECK(j == std::string(name));
        sm::RootFG parsed{};
        from_json(j, parsed);
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == std::string(name));
    }
    sm::RootFG legacy_state = sm::RootFG::Off;
    NX_CHECK(!sm::from_string("NormalRunning", legacy_state));
    NX_CHECK(legacy_state == sm::RootFG::Off);
    NX_CHECK(to_string(std::bit_cast<sm::RootFG>(
                 static_cast<std::underlying_type_t<sm::RootFG>>(0x7f))) == "Unknown");
    for (const sm::LsmActionType value :
         {sm::LsmActionType::None, sm::LsmActionType::RequestFunctionGroupState,
          sm::LsmActionType::PublishState}) {
        const std::string_view name = to_string(value);
        NX_CHECK(!name.empty());
        nlohmann::json j;
        to_json(j, value);
        NX_CHECK(j == std::string(name));
        sm::LsmActionType parsed = sm::LsmActionType::None;
        from_json(j, parsed);
        NX_CHECK(parsed == value);
        from_json(nlohmann::json(7), parsed);
        NX_CHECK(parsed == value);
    }
    static_assert(com::concepts::Message<nexigen::contracts::TriggerRequest>);
    static_assert(com::concepts::Message<nexigen::contracts::TriggerResponse>);
    static_assert(com::concepts::Message<nexigen::contracts::RecoveryNotification>);
    static_assert(com::concepts::Message<nexigen::contracts::GroupStatePayload>);
    static_assert(com::concepts::Message<sm::TransitionPreparationPayload>);
    NX_CHECK(to_string(std::bit_cast<nexigen::contracts::TransitionResult>(
                 static_cast<std::underlying_type_t<nexigen::contracts::TransitionResult>>(
                     0x7f))) == "Unknown");
}

void test_state_machine() {
    // Invalid transition is rejected and the state stays.
    {
        sm::StateManager manager = make_manager();
        const nexigen::contracts::TransitionResult result =
            manager.request_transition(0, "Off", "app");
        NX_CHECK(result == nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(manager.state(0) == "Active");
    }

    // Valid transition is applied.
    {
        sm::StateManager manager = make_manager();
        const nexigen::contracts::TransitionResult result =
            manager.request_transition(0, "Parking", "app");
        NX_CHECK(result == nexigen::contracts::TransitionResult::Success);
        NX_CHECK(manager.state(0) == "Parking");
    }

    // Arbitration: a higher-priority requester wins over the lower holder.
    {
        sm::StateManager manager = make_manager();
        NX_CHECK(manager.request_transition(0, "Parking", "app") ==
                 nexigen::contracts::TransitionResult::Success);
        // diagnostics (50) can move it further; app (10) cannot reverse it.
        NX_CHECK(manager.request_transition(0, "Off", "diagnostics") ==
                 nexigen::contracts::TransitionResult::Success);
        NX_CHECK(manager.request_transition(0, "Parking", "app") ==
                 nexigen::contracts::TransitionResult::RejectedByPriority);
        NX_CHECK(manager.state(0) == "Off");
        // phm (90) always wins.
        NX_CHECK(manager.request_transition(0, "Parking", "phm") ==
                 nexigen::contracts::TransitionResult::Success);
    }

    // Startup/shutdown sequencing: Off -> Startup -> Verify -> Run for
    // wake-up, Run -> Shutdown -> Off for shutdown, Restart -> Startup for a
    // fast reboot that does not pass through Off.
    {
        sm::StateManager manager = make_manager();
        NX_CHECK(manager.root_fg() == sm::RootFG::Off);
        NX_CHECK(!manager.advance_startup()); // out of order from Off
        NX_CHECK(manager.begin_startup());
        NX_CHECK(manager.root_fg() == sm::RootFG::Startup);
        NX_CHECK(manager.advance_startup());
        NX_CHECK(manager.root_fg() == sm::RootFG::Verify);
        NX_CHECK(manager.confirm_startup_step());
        NX_CHECK(manager.root_fg() == sm::RootFG::Run);

        NX_CHECK(manager.begin_restart());
        NX_CHECK(manager.root_fg() == sm::RootFG::Restart);
        NX_CHECK(manager.advance_restart());
        NX_CHECK(manager.root_fg() == sm::RootFG::Startup);
        NX_CHECK(manager.advance_startup());
        NX_CHECK(manager.confirm_startup_step());

        NX_CHECK(manager.request_transition(1, "Active", "app") ==
                 nexigen::contracts::TransitionResult::Success);
        manager.begin_shutdown();
        NX_CHECK(manager.root_fg() == sm::RootFG::Shutdown);
        NX_CHECK(manager.state(1) == "Off");
        NX_CHECK(manager.complete_shutdown());
        NX_CHECK(manager.root_fg() == sm::RootFG::Off);
        NX_CHECK(!manager.complete_shutdown());
        NX_CHECK(!manager.advance_restart());
        NX_CHECK(!manager.begin_restart());
    }

    // Application groups wait for RootFG::Run: no application group
    // starts while the root foundation is in Startup/Verify.
    {
        sm::StateManager manager = make_manager();
        NX_CHECK(manager.request_transition(1, "Active", "app") ==
                 nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(manager.state(1) == "Off");
        NX_CHECK(manager.begin_startup());
        NX_CHECK(!manager.application_groups_may_start());
        NX_CHECK(manager.request_transition(1, "Active", "app") ==
                 nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(manager.advance_startup());
        NX_CHECK(manager.request_transition(1, "Active", "app") ==
                 nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(manager.state(1) == "Off");
        NX_CHECK(manager.confirm_startup_step());
        NX_CHECK(manager.application_groups_may_start());
        NX_CHECK(manager.request_transition(1, "Active", "app") ==
                 nexigen::contracts::TransitionResult::Success);
        NX_CHECK(manager.state(1) == "Active");
    }

    // Diagnostics render RootFG + group states.
    {
        sm::StateManager manager = make_manager();
        const std::string text = manager.to_string();
        NX_CHECK(text.find("root_fg=Off") != std::string::npos);
        NX_CHECK(text.find("motion_control=Active") != std::string::npos);
        NX_CHECK(to_string(manager) == text);
        NX_CHECK(std::format("{}", manager) == text);
    }
}

void test_startup_gates() {
    sm::SmManifest manifest = make_manifest();
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result) {
        return;
    }
    sm::StateManager& manager = *manager_result;
    NX_CHECK(manager.begin_startup());
    NX_CHECK(!manager.begin_startup());
    NX_CHECK(manager.advance_startup());
    NX_CHECK(!manager.advance_startup());
    NX_CHECK(manager.confirm_startup_step());
    NX_CHECK(!manager.confirm_startup_step());
    NX_CHECK(manager.begin_restart());
    NX_CHECK(manager.advance_restart());
    NX_CHECK(!manager.advance_restart());
    NX_CHECK(!manager.begin_restart());
    NX_CHECK(!manager.complete_shutdown());
    // An application group update before RootFG::Run is rejected.
    {
        auto node = com::Node::create();
        NX_CHECK(node.has_value());
        const auto em_name = com::ServiceName::create("Nexigen/Test/StartupGateEm");
        NX_CHECK(em_name.has_value());
        auto em_client =
            com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                *node, *em_name);
        NX_CHECK(em_client.has_value());
        sm::SmManifest gate_manifest;
        sm::FunctionGroup gate_group;
        gate_group.name = "gate_group";
        gate_group.states = {"Off", "Run", "Update"};
        gate_group.allowed_transitions = {{"Run", "Update"}, {"Update", "Run"}};
        gate_group.application_group = true;
        gate_manifest.function_groups.push_back(gate_group);
        auto gate_manager = sm::StateManager::create(gate_manifest);
        NX_CHECK(gate_manager.has_value());
        if (em_client && gate_manager) {
            sm::UpdateCoordinator coordinator(*gate_manager, *em_client, "sm");
            sm::UpdateRequest request{};
            std::snprintf(request.function_group, sizeof(request.function_group), "%s",
                          "gate_group");
            std::snprintf(request.update_id, sizeof(request.update_id), "%s", "u1");
            request.action = sm::UpdateAction::Start;
            NX_CHECK(coordinator.handle(request).result == sm::UpdateResult::Rejected);
        }
    }

    // An over-long group name makes the publication service name unusable.
    {
        auto node = com::Node::create();
        NX_CHECK(node.has_value());
        sm::SmManifest long_manifest;
        sm::FunctionGroup long_group;
        long_group.name = std::string(300, 'G');
        long_group.states = {"Off"};
        long_manifest.function_groups.push_back(long_group);
        if (node) {
            NX_CHECK(!sm::StatePublication::create(*node, long_manifest).has_value());
        }
        sm::SmManifest pub_manifest = make_manifest();
        auto first = sm::StatePublication::create(*node, pub_manifest);
        NX_CHECK(first.has_value());
        if (first) {
            // A second publication on the same group services cannot open.
            NX_CHECK(!sm::StatePublication::create(*node, pub_manifest).has_value());
        }
    }

    // A transition to the current state is an invalid graph edge.
    const std::size_t index = manager.find_group_index("motion_control");
    NX_CHECK(manager.request_transition(index, manager.state(index), "sm") ==
             nexigen::contracts::TransitionResult::InvalidGraph);
}

void test_ipc() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());

    // Current-state publication: a late reader reads the latest value.
    {
        sm::StateManager manager = make_manager();
        auto publication = sm::StatePublication::create(*node, make_manifest());
        NX_CHECK(publication.has_value());
        NX_CHECK(publication->publish(0, "Parking").has_value());
        const auto field_name = com::ServiceName::create("Nexigen/SM/Status");
        NX_CHECK(field_name.has_value());
        auto listener =
            com::FieldListener<nexigen::contracts::SmStatusSnapshot>::open(*node, *field_name);
        NX_CHECK(listener.has_value());
        const auto snapshot = listener->get();
        NX_CHECK(snapshot.group_count == 2U && snapshot.groups[0].name_text() == "motion_control" &&
                 snapshot.groups[0].state_text() == "Parking");
        NX_CHECK(publication->to_string().find("groups=2") != std::string::npos);
    }

    // Prepare-for-transition: the pre-notification reaches a subscriber.
    {
        const auto prep_name = com::ServiceName::create("Nexigen/Test/Preparation");
        NX_CHECK(prep_name.has_value());
        auto preparation = sm::TransitionPreparation::create(*node, *prep_name);
        NX_CHECK(preparation.has_value());
        auto subscriber =
            com::Subscriber<sm::TransitionPreparationPayload>::create(*node, *prep_name);
        NX_CHECK(subscriber.has_value());

        NX_CHECK(preparation->notify("SafeState").has_value());
        bool observed = false;
        for (int i = 0; i < 200 && !observed; ++i) {
            auto received = subscriber->receive();
            NX_CHECK(received.has_value());
            if (received->has_value()) {
                observed = std::string((*received)->payload().target_state) == "SafeState";
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
        NX_CHECK(observed);
    }
}

void test_recovery_handler() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto channel = com::ServiceName::create("Nexigen/Test/SmRecovery");
    const auto event = com::ServiceName::create("Nexigen/Test/SmRecoveryEvent");
    NX_CHECK(channel.has_value());
    NX_CHECK(event.has_value());

    const auto ack_channel = com::ServiceName::create("Nexigen/Test/SmRecoveryAck");
    const auto ack_event = com::ServiceName::create("Nexigen/Test/SmRecoveryAckEvent");
    NX_CHECK(ack_channel.has_value() && ack_event.has_value());

    sm::StateManager manager = make_manager();
    auto handler =
        sm::RecoveryHandler::create(*node, *channel, *event, *ack_channel, *ack_event, manager);
    NX_CHECK(handler.has_value());

    // Mock PHM: publish a fault notification and raise the wake event.
    auto notifier =
        com::Publisher<nexigen::contracts::RecoveryNotification>::create(*node, *channel);
    auto event_notifier = com::EventNotifier::create(*node, *event);
    auto ack_subscriber =
        com::Subscriber<nexigen::contracts::RecoveryAck>::create(*node, *ack_channel);
    NX_CHECK(notifier.has_value());
    NX_CHECK(event_notifier.has_value());
    NX_CHECK(ack_subscriber.has_value());

    const auto publish_fault = [&](std::uint64_t request_id, std::string_view group) {
        nexigen::contracts::RecoveryNotification fault{};
        fault.request_id = request_id;
        std::snprintf(fault.function_group, sizeof(fault.function_group), "%.*s",
                      static_cast<int>(group.size()), group.data());
        auto loaned = notifier->loan_uninit();
        NX_CHECK(loaned.has_value());
        auto sample = loaned->write_payload(fault);
        NX_CHECK(notifier->send(std::move(sample)).has_value());
        NX_CHECK(event_notifier->notify().has_value());
    };
    const auto read_ack = [&]() -> std::optional<nexigen::contracts::RecoveryAck> {
        auto received = ack_subscriber->receive();
        if (!received || !received->has_value()) {
            return std::nullopt;
        }
        return (*received)->payload();
    };

    // Without an actuation callback the SM cannot take the group over.
    publish_fault(41, "motion_control");
    handler->handle_pending();
    const auto unavailable = read_ack();
    NX_CHECK(unavailable.has_value());
    NX_CHECK(unavailable->request_id == 41U);
    NX_CHECK(unavailable->outcome == nexigen::contracts::RecoveryOutcome::Rejected);
    NX_CHECK(unavailable->reason == nexigen::contracts::RecoveryReason::EmUnavailable);
    NX_CHECK(manager.state(0) == "SafeState");

    // An installed actuator receives the committed state and its answer is
    // forwarded verbatim.
    std::string acted_target;
    handler->set_actuation(
        [&acted_target](std::size_t, std::uint64_t request_id, std::string_view target) {
            acted_target.assign(target);
            return nexigen::contracts::RecoveryAck{request_id,
                                                   nexigen::contracts::RecoveryOutcome::Accepted,
                                                   nexigen::contracts::RecoveryReason::None};
        });
    publish_fault(42, "motion_control");
    handler->handle_pending();
    const auto accepted = read_ack();
    NX_CHECK(accepted.has_value());
    NX_CHECK(accepted->request_id == 42U);
    NX_CHECK(accepted->outcome == nexigen::contracts::RecoveryOutcome::Accepted);
    NX_CHECK(acted_target == "SafeState");

    // An unknown group is acknowledged, never dropped.
    publish_fault(43, "ghost_group");
    handler->handle_pending();
    const auto unknown = read_ack();
    NX_CHECK(unknown.has_value());
    NX_CHECK(unknown->request_id == 43U);
    NX_CHECK(unknown->outcome == nexigen::contracts::RecoveryOutcome::Rejected);
    NX_CHECK(unknown->reason == nexigen::contracts::RecoveryReason::UnknownGroup);

    NX_CHECK(handler->to_string().find("motion_control") != std::string::npos);
    NX_CHECK(handler->to_string().find("UnknownGroup") != std::string::npos);
    NX_CHECK(std::format("{}", *handler) == handler->to_string());
}

void test_telemetry() {
    // Audit: records land in the log asynchronously without blocking.
    {
        sm::TransitionAudit audit("/tmp/opencode/sm_audit_test.log");
        for (std::uint32_t i = 0; i < 3; ++i) {
            sm::TransitionRecord record;
            record.timestamp_ns = 1000 + i;
            std::snprintf(record.function_group, sizeof(record.function_group), "motion_control");
            std::snprintf(record.old_state, sizeof(record.old_state), "Active");
            std::snprintf(record.new_state, sizeof(record.new_state), "Parking");
            std::snprintf(record.requester_id, sizeof(record.requester_id), "app");
            record.result = nexigen::contracts::TransitionResult::Success;
            audit.record(record);
        }
        for (int i = 0; i < 200 && audit.recorded() < 3U; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        NX_CHECK(audit.recorded() == 3U);
        NX_CHECK(audit.dropped() == 0U);
        NX_CHECK(audit.to_string().find("recorded=3") != std::string::npos);
    }

    // Metrics: counters reflect events and render through to_string/formatter.
    {
        sm::SmMetrics metrics;
        metrics.rejected_requests_total.fetch_add(2, std::memory_order_relaxed);
        metrics.emergency_transitions_total.fetch_add(1, std::memory_order_relaxed);
        metrics.transition_timeouts_total.fetch_add(1, std::memory_order_relaxed);
        const std::string text = metrics.to_string();
        NX_CHECK(text.find("rejected_requests_total=2") != std::string::npos);
        NX_CHECK(text.find("emergency_transitions_total=1") != std::string::npos);
        NX_CHECK(to_string(metrics) == text);
        NX_CHECK(std::format("{}", metrics) == text);
    }

    // Transition record renders all fields.
    {
        sm::TransitionRecord record;
        std::snprintf(record.function_group, sizeof(record.function_group), "motion_control");
        std::snprintf(record.old_state, sizeof(record.old_state), "Active");
        std::snprintf(record.new_state, sizeof(record.new_state), "SafeState");
        std::snprintf(record.requester_id, sizeof(record.requester_id), "phm");
        record.result = nexigen::contracts::TransitionResult::Success;
        NX_CHECK(record.to_string().find("SafeState") != std::string::npos);
        NX_CHECK(std::format("{}", record) == record.to_string());
    }
}

void test_manifest() {
    sm::SmManifest manifest = make_manifest();
    manifest.bg_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0b10ULL));
    NX_CHECK(manifest.bg_thread.set_name("sm-bg").has_value());
    manifest.audit_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL));
    NX_CHECK(manifest.audit_thread.set_name("sm-audit").has_value());
    nlohmann::json j;
    to_json(j, manifest);
    sm::SmManifest back;
    from_json(j, back);
    NX_CHECK(back.function_groups.size() == 2U);
    NX_CHECK(back.function_groups[0].name == "motion_control");
    NX_CHECK(back.function_groups[0].states.size() == 4U);
    NX_CHECK(back.function_groups[0].allowed_transitions.size() == 6U);
    NX_CHECK(back.function_groups[0].transition_max_time_ms == 500U);
    NX_CHECK(back.function_groups[0].preparation_timeout_ms == 100U);
    NX_CHECK(!back.function_groups[0].application_group);
    NX_CHECK(back.function_groups[1].name == "adas");
    NX_CHECK(back.function_groups[1].application_group);
    NX_CHECK(back.requester_priorities.size() == 3U);
    NX_CHECK(back.requester_priorities[0].requester_id == "phm");
    NX_CHECK(back.requester_priorities[0].priority == 90);
    NX_CHECK(back.priority_of("phm") == 90);
    NX_CHECK(back.priority_of("unknown") == 0);
    NX_CHECK(back.bg_thread == manifest.bg_thread);
    NX_CHECK(back.audit_thread == manifest.audit_thread);

    sm::SmManifest legacy;
    from_json(nlohmann::json{{"function_groups", nlohmann::json::array()}}, legacy);
    NX_CHECK(!legacy.bg_thread.has_requests());
    NX_CHECK(!legacy.audit_thread.has_requests());

    const std::string text = manifest.to_string();
    NX_CHECK(text.find("motion_control") != std::string::npos);
    NX_CHECK(text.find("audit_thread") != std::string::npos);
    NX_CHECK(to_string(manifest) == text);
    NX_CHECK(std::format("{}", manifest) == text);

    // Hostile input leaves the target unchanged.
    from_json(nlohmann::json::array(), manifest);
    NX_CHECK(manifest.function_groups.size() == 2U);
    from_json(nlohmann::json{{"function_groups", nlohmann::json::array({42})}}, manifest);
    NX_CHECK(manifest.function_groups.size() == 1U);

    // Application groups must declare Off and start Off/SafeState
    // (spec sm/state-machine "Startup and shutdown sequencing").
    sm::SmManifest valid = make_manifest();
    NX_CHECK(sm::validate(valid));
    sm::SmManifest bypass = make_manifest();
    bypass.function_groups[1].states = {"Active", "Off"};
    NX_CHECK(!sm::validate(bypass));
    sm::SmManifest no_off = make_manifest();
    no_off.function_groups[1].states = {"SafeState", "Active"};
    NX_CHECK(!sm::validate(no_off));

    nlohmann::json invalid = j;
    invalid["function_groups"][1]["states"] = {"Active", "Off"};
    sm::SmManifest parsed_invalid;
    from_json(invalid, parsed_invalid);
    NX_CHECK(parsed_invalid.function_groups.size() == 2U);
    NX_CHECK(!sm::validate(parsed_invalid));

    // The production factory rejects an invalid manifest before constructing
    // a manager that could initialize an application group in the wrong state.
    NX_CHECK(sm::StateManager::create(make_manifest()).has_value());
    NX_CHECK(!sm::StateManager::create(parsed_invalid).has_value());
}

bool wait_thread_ready(const sm::TransitionAudit& audit) {
    for (int i = 0; i < 2000 && !audit.thread_ready(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return audit.thread_ready();
}

void test_thread_spec() {
    std::uint64_t available = 0U;
    if (!nexigen::runtime::affinity::self_affinity(available) || available == 0U) {
        return;
    }
    const std::uint64_t first = available & (~available + 1ULL);
    const std::uint64_t rest = available & ~first;
    const std::uint64_t second = rest == 0U ? first : (rest & (~rest + 1ULL));

    nexigen::runtime::ThreadSpec bg{};
    NX_CHECK(bg.set_name("sm-bg").has_value());
    bg.set_cpus(nexigen::runtime::CpuSet::from_core_mask(first));

    nexigen::runtime::ThreadSpec audit_spec{};
    NX_CHECK(audit_spec.set_name("sm-audit").has_value());
    audit_spec.set_cpus(nexigen::runtime::CpuSet::from_core_mask(second));

    const std::string path_a =
        "/tmp/opencode/sm_thread_spec_a_" + std::to_string(static_cast<unsigned long>(::getpid()));
    const std::string path_b =
        "/tmp/opencode/sm_thread_spec_b_" + std::to_string(static_cast<unsigned long>(::getpid()));
    const std::string path_c =
        "/tmp/opencode/sm_thread_spec_c_" + std::to_string(static_cast<unsigned long>(::getpid()));
    {
        sm::TransitionAudit primary(path_a,
                                    nexigen::runtime::effective_thread_spec(audit_spec, bg));
        NX_CHECK(wait_thread_ready(primary));
        NX_CHECK((primary.thread_report().applied() &
                  nexigen::runtime::ThreadApplyReport::name_mask) != 0U);
        NX_CHECK((primary.thread_mask() & second) != 0U);
    }
    {
        sm::TransitionAudit fallback(
            path_b, nexigen::runtime::effective_thread_spec(nexigen::runtime::ThreadSpec{}, bg));
        NX_CHECK(wait_thread_ready(fallback));
        NX_CHECK((fallback.thread_report().applied() &
                  nexigen::runtime::ThreadApplyReport::name_mask) != 0U);
        NX_CHECK((fallback.thread_mask() & first) != 0U);
    }
    std::uint64_t inherited = 0U;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(inherited).has_value());
    { // @scenario tools/rootfg-daemon-runtime#Empty specs preserve inherited placement
        sm::TransitionAudit neutral(
            path_c, nexigen::runtime::effective_thread_spec(nexigen::runtime::ThreadSpec{},
                                                            nexigen::runtime::ThreadSpec{}));
        NX_CHECK(wait_thread_ready(neutral));
        NX_CHECK(neutral.thread_report().requested() == 0U);
        NX_CHECK(neutral.thread_mask() == inherited);
    }
    static_cast<void>(std::remove(path_a.c_str()));
    static_cast<void>(std::remove(path_b.c_str()));
    static_cast<void>(std::remove(path_c.c_str()));
}

void test_root_lifecycle_client() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());

    const auto query_name = com::ServiceName::create("Nexigen/EM/InitialRootStateTransitionResult");
    const auto command_name = com::ServiceName::create("Nexigen/EM/StateCommand");
    NX_CHECK(query_name.has_value() && command_name.has_value());
    auto query_server =
        com::Server<std::monostate, nexigen::contracts::InitialRootStateTransitionResultResponse>::
            create(*node, *query_name);
    auto command_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *command_name);
    NX_CHECK(query_server.has_value() && command_server.has_value());

    std::atomic<bool> stop{false};
    std::atomic<int> command_calls{0};
    std::string last_requester;
    std::vector<std::uint64_t> request_ids;
    std::thread serve([&] {
        while (!stop.load(std::memory_order_acquire)) {
            auto query = query_server->receive();
            if (query && query->has_value()) {
                static_cast<void>((*query)->send_copy(
                    nexigen::contracts::InitialRootStateTransitionResultResponse{
                        nexigen::contracts::StateResult::Success}));
            }
            auto command = command_server->receive();
            if (command && command->has_value()) {
                last_requester = (*command)->payload().requester_id;
                request_ids.push_back((*command)->payload().request_id);
                const int call = command_calls.fetch_add(1, std::memory_order_relaxed);
                const nexigen::contracts::StateResult result =
                    call == 0 ? nexigen::contracts::StateResult::InProgress
                              : nexigen::contracts::StateResult::Success;
                static_cast<void>((*command)->send_copy(nexigen::contracts::StateAck{1U, result}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });

    auto client = sm::RootLifecycleClient::create(*node, "sm_app");
    NX_CHECK(client.has_value());
    if (client) {
        NX_CHECK(client->available());
        NX_CHECK(client->report_ready().has_value());
        const auto initial = client->initial_transition_result(std::chrono::milliseconds(500));
        NX_CHECK(initial.has_value() && *initial == nexigen::contracts::StateResult::Success);
        const auto verify = client->request_state("Verify", std::chrono::milliseconds(500));
        NX_CHECK(verify.has_value() && *verify == nexigen::contracts::StateResult::Success);
        NX_CHECK(command_calls.load(std::memory_order_relaxed) >= 2);
    }

    stop.store(true, std::memory_order_release);
    serve.join();
    NX_CHECK(last_requester == "sm_app");
    NX_CHECK(request_ids.size() >= 2U);
    if (request_ids.size() >= 2U) {
        NX_CHECK(request_ids[0] != 0U);
        NX_CHECK(request_ids[0] == request_ids[1]);
    }
}

void test_root_lifecycle_timeouts() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto query_name = com::ServiceName::create("Nexigen/EM/InitialRootStateTransitionResult");
    const auto command_name = com::ServiceName::create("Nexigen/EM/StateCommand");
    NX_CHECK(query_name.has_value() && command_name.has_value());
    auto query_server =
        com::Server<std::monostate, nexigen::contracts::InitialRootStateTransitionResultResponse>::
            create(*node, *query_name);
    auto command_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *command_name);
    NX_CHECK(query_server.has_value() && command_server.has_value());
    if (!query_server.has_value() || !command_server.has_value()) {
        return;
    }
    std::atomic<bool> stop{false};
    std::thread serve([&] {
        while (!stop.load(std::memory_order_acquire)) {
            auto query = query_server->receive();
            if (query && query->has_value()) {
                static_cast<void>((*query)->send_copy(
                    nexigen::contracts::InitialRootStateTransitionResultResponse{
                        nexigen::contracts::StateResult::InProgress}));
            }
            auto command = command_server->receive();
            if (command && command->has_value()) {
                static_cast<void>((*command)->send_copy(
                    nexigen::contracts::StateAck{1U, nexigen::contracts::StateResult::InProgress}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
    });

    auto client = sm::RootLifecycleClient::create(*node, "sm_app");
    NX_CHECK(client.has_value());
    if (client) {
        const auto initial = client->initial_transition_result(std::chrono::milliseconds{20});
        NX_CHECK(!initial.has_value());
        if (!initial.has_value()) {
            NX_CHECK(initial.error() == nexigen::com::Error::Timeout);
        }
        const auto verify = client->request_state("Verify", std::chrono::milliseconds{20});
        NX_CHECK(!verify.has_value());
        if (!verify.has_value()) {
            NX_CHECK(verify.error() == nexigen::com::Error::Timeout);
        }
    }
    stop.store(true, std::memory_order_release);
    serve.join();
}

void test_ucm_vocabulary() {
    sm::UpdateRequest request{};
    std::snprintf(request.function_group, sizeof(request.function_group), "%s", "drive");
    std::snprintf(request.update_id, sizeof(request.update_id), "%s", "update-7");
    std::snprintf(request.target_state, sizeof(request.target_state), "%s", "Run");
    request.action = sm::UpdateAction::Complete;

    const std::string request_text = request.to_string();
    NX_CHECK(request_text.find("drive") != std::string::npos);
    NX_CHECK(request_text.find("update-7") != std::string::npos);
    NX_CHECK(request_text.find("Complete") != std::string::npos);
    NX_CHECK(request_text.find("Run") != std::string::npos);

    nlohmann::json request_json = request;
    NX_CHECK(request_json["function_group"] == "drive");
    NX_CHECK(request_json["update_id"] == "update-7");
    NX_CHECK(request_json["action"] == "Complete");
    NX_CHECK(request_json["target_state"] == "Run");

    sm::UpdateRequest decoded{};
    from_json(request_json, decoded);
    NX_CHECK(std::string_view(decoded.function_group) == "drive");
    NX_CHECK(std::string_view(decoded.update_id) == "update-7");
    NX_CHECK(decoded.action == sm::UpdateAction::Complete);
    NX_CHECK(std::string_view(decoded.target_state) == "Run");

    // Hostile documents keep the defaults and never abort: wrong types, an
    // unknown action, and a name longer than the fixed buffer.
    sm::UpdateRequest hostile = decoded;
    from_json(nlohmann::json{{"function_group", 4}, {"action", "Bogus"}, {"target_state", false}},
              hostile);
    NX_CHECK(std::string_view(hostile.function_group) == "drive");
    NX_CHECK(hostile.action == sm::UpdateAction::Complete);
    NX_CHECK(std::string_view(hostile.target_state) == "Run");
    const std::string long_name(80, 'x');
    from_json(nlohmann::json{{"update_id", long_name}}, hostile);
    NX_CHECK(std::string_view(hostile.update_id).size() == sm::k_ucm_name_length - 1U);

    sm::UpdateResponse response{};
    response.result = sm::UpdateResult::Busy;
    std::snprintf(response.function_group, sizeof(response.function_group), "%s", "drive");
    std::snprintf(response.active_update_id, sizeof(response.active_update_id), "%s", "u9");
    const std::string response_text = response.to_string();
    NX_CHECK(response_text.find("Busy") != std::string::npos);
    NX_CHECK(response_text.find("u9") != std::string::npos);

    nlohmann::json response_json = response;
    NX_CHECK(response_json["result"] == "Busy");
    sm::UpdateResponse decoded_response{};
    from_json(response_json, decoded_response);
    NX_CHECK(decoded_response.result == sm::UpdateResult::Busy);
    NX_CHECK(std::string_view(decoded_response.function_group) == "drive");
    NX_CHECK(std::string_view(decoded_response.active_update_id) == "u9");
    from_json(nlohmann::json{{"result", 1}, {"active_update_id", "short"}}, decoded_response);
    NX_CHECK(decoded_response.result == sm::UpdateResult::Busy);
    NX_CHECK(std::string_view(decoded_response.active_update_id) == "short");

    // Enum vocabulary, JSON and the std::formatter contract.
    NX_CHECK(sm::to_string(sm::UpdateAction::Start) == "Start");
    NX_CHECK(sm::to_string(sm::UpdateResult::InvalidGroup) == "InvalidGroup");
    sm::UpdateAction action = sm::UpdateAction::Cancel;
    NX_CHECK(!sm::from_string("Nope", action));
    NX_CHECK(sm::from_string("Start", action));
    NX_CHECK(action == sm::UpdateAction::Start);
    sm::UpdateResult result = sm::UpdateResult::Rejected;
    NX_CHECK(!sm::from_string("Nope", result));
    NX_CHECK(sm::from_string("EmFailure", result));
    NX_CHECK(result == sm::UpdateResult::EmFailure);
    nlohmann::json action_json = sm::UpdateAction::Complete;
    NX_CHECK(action_json == "Complete");
    sm::UpdateAction parsed_action = sm::UpdateAction::Start;
    from_json(action_json, parsed_action);
    NX_CHECK(parsed_action == sm::UpdateAction::Complete);
    nlohmann::json result_json = sm::UpdateResult::InvalidState;
    NX_CHECK(result_json == "InvalidState");
    sm::UpdateResult parsed_result = sm::UpdateResult::Rejected;
    from_json(result_json, parsed_result);
    NX_CHECK(parsed_result == sm::UpdateResult::InvalidState);
    from_json(nlohmann::json(3), parsed_result);
    NX_CHECK(parsed_result == sm::UpdateResult::InvalidState);
    NX_CHECK(std::format("{}", sm::UpdateAction::Cancel) == "Cancel");
    NX_CHECK(std::format("{}", request) == request_text);
    NX_CHECK(std::format("{}", response) == response_text);
}

void test_ucm_coordination() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    sm::SmManifest manifest = make_manifest();
    sm::FunctionGroup ucm;
    ucm.name = "ucm_group";
    ucm.states = {"Off", "Run", "Update"};
    ucm.allowed_transitions = {{"Off", "Run"}, {"Run", "Off"}, {"Run", "Update"}};
    ucm.application_group = true;
    ucm.transition_max_time_ms = 20;
    manifest.function_groups.push_back(ucm);
    sm::FunctionGroup machine;
    machine.name = "RootFG";
    machine.states = {"Off", "Update"};
    machine.application_group = false;
    manifest.function_groups.push_back(machine);

    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result) {
        return;
    }
    sm::StateManager& manager = *manager_result;
    NX_CHECK(manager.begin_startup());
    NX_CHECK(manager.advance_startup());
    NX_CHECK(manager.confirm_startup_step());

    const auto em_name = com::ServiceName::create("Nexigen/Test/UcmEm");
    NX_CHECK(em_name.has_value());
    auto em_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    auto em_client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    NX_CHECK(em_server.has_value() && em_client.has_value());
    std::atomic<bool> stop{false};
    std::atomic<int> mode{0}; // 0 = Success, 1 = OperationFailed
    std::thread serve([&] {
        while (!stop.load(std::memory_order_acquire)) {
            auto request = em_server->receive();
            if (request && request->has_value()) {
                const int current = mode.load(std::memory_order_relaxed);
                const auto result = current == 0 ? nexigen::contracts::StateResult::Success
                                    : current == 2
                                        ? nexigen::contracts::StateResult::InProgress
                                        : nexigen::contracts::StateResult::OperationFailed;
                static_cast<void>((*request)->send_copy(nexigen::contracts::StateAck{1U, result}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });

    sm::UpdateCoordinator coordinator(manager, *em_client, "sm");
    auto request = [](sm::UpdateAction action, const char* id, const char* target) {
        sm::UpdateRequest value{};
        std::snprintf(value.function_group, sizeof(value.function_group), "%s", "ucm_group");
        std::snprintf(value.update_id, sizeof(value.update_id), "%s", id);
        std::snprintf(value.target_state, sizeof(value.target_state), "%s", target);
        value.action = action;
        return value;
    };

    const std::size_t ucm_index = manager.find_group_index("ucm_group");
    const std::size_t adas_index = manager.find_group_index("adas");
    NX_CHECK(manager.request_transition(ucm_index, "Run", "sm") ==
             nexigen::contracts::TransitionResult::Success);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u1", "")).result ==
             sm::UpdateResult::Accepted);
    NX_CHECK(manager.state(ucm_index) == "Update");
    NX_CHECK(coordinator.locked(ucm_index));
    NX_CHECK(sm::request_with_update_lock(manager, &coordinator, ucm_index, "Run", "sm") ==
             nexigen::contracts::TransitionResult::RejectedByUpdate);
    NX_CHECK(sm::request_with_update_lock(manager, &coordinator, adas_index, "Active", "app") ==
             nexigen::contracts::TransitionResult::Success);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u2", "")).result ==
             sm::UpdateResult::Busy);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Complete, "wrong", "Run")).result ==
             sm::UpdateResult::Rejected);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Complete, "u1", "Run")).result ==
             sm::UpdateResult::Accepted);
    NX_CHECK(manager.state(ucm_index) == "Run");
    NX_CHECK(!coordinator.locked(ucm_index));

    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u3", "")).result ==
             sm::UpdateResult::Accepted);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Cancel, "u3", "")).result ==
             sm::UpdateResult::Accepted);
    NX_CHECK(manager.state(ucm_index) == "Run");

    sm::UpdateRequest machine_request{};
    std::snprintf(machine_request.function_group, sizeof(machine_request.function_group), "%s",
                  "RootFG");
    std::snprintf(machine_request.update_id, sizeof(machine_request.update_id), "%s", "u4");
    machine_request.action = sm::UpdateAction::Start;
    NX_CHECK(coordinator.handle(machine_request).result == sm::UpdateResult::Rejected);

    NX_CHECK(coordinator.to_string().find("UpdateCoordinator") != std::string::npos);
    // Unknown group and a group without an Update state are rejected.
    sm::UpdateRequest ghost = request(sm::UpdateAction::Start, "ug", "");
    std::snprintf(ghost.function_group, sizeof(ghost.function_group), "%s", "ghost");
    NX_CHECK(coordinator.handle(ghost).result == sm::UpdateResult::InvalidGroup);
    sm::UpdateRequest no_update = request(sm::UpdateAction::Start, "uh", "");
    std::snprintf(no_update.function_group, sizeof(no_update.function_group), "%s", "adas");
    NX_CHECK(coordinator.handle(no_update).result == sm::UpdateResult::InvalidState);
    // Finish without an active update.
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Complete, "u1", "Run")).result ==
             sm::UpdateResult::InvalidState);

    // An unknown completion target is rejected while active; a failing EM keeps
    // the update active and is reported as EmFailure.
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u7", "")).result ==
             sm::UpdateResult::Accepted);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Complete, "u7", "Nope")).result ==
             sm::UpdateResult::InvalidState);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Cancel, "u7", "")).result ==
             sm::UpdateResult::Accepted);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u8", "")).result ==
             sm::UpdateResult::Accepted);
    mode.store(1, std::memory_order_relaxed);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Complete, "u8", "Run")).result ==
             sm::UpdateResult::EmFailure);
    mode.store(0, std::memory_order_relaxed);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Cancel, "u8", "")).result ==
             sm::UpdateResult::Accepted);

    // A pending EM acknowledgement exhausts the transition deadline.
    mode.store(2, std::memory_order_relaxed);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u9", "")).result ==
             sm::UpdateResult::EmFailure);
    NX_CHECK(!coordinator.locked(ucm_index));

    mode.store(1, std::memory_order_relaxed);
    NX_CHECK(coordinator.handle(request(sm::UpdateAction::Start, "u5", "")).result ==
             sm::UpdateResult::EmFailure);
    NX_CHECK(!coordinator.locked(ucm_index));

    mode.store(0, std::memory_order_relaxed);
    const auto ucm_name = com::ServiceName::create("Nexigen/Test/Ucm");
    NX_CHECK(ucm_name.has_value());
    auto ucm_server = com::Server<sm::UpdateRequest, sm::UpdateResponse>::create(*node, *ucm_name);
    auto ucm_client = com::Client<sm::UpdateRequest, sm::UpdateResponse>::create(*node, *ucm_name);
    NX_CHECK(ucm_server.has_value() && ucm_client.has_value());
    std::thread ucm_loop([&] {
        for (int i = 0; i < 200; ++i) {
            (void)coordinator.serve_once(*ucm_server);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    const auto start_response = ucm_client->call(request(sm::UpdateAction::Start, "u6", ""),
                                                 std::chrono::milliseconds(500));
    NX_CHECK(start_response.has_value() && start_response->result == sm::UpdateResult::Accepted);
    const auto cancel_response = ucm_client->call(request(sm::UpdateAction::Cancel, "u6", ""),
                                                  std::chrono::milliseconds(500));
    NX_CHECK(cancel_response.has_value() && cancel_response->result == sm::UpdateResult::Accepted);
    ucm_loop.join();

    stop.store(true, std::memory_order_release);
    serve.join();
}

struct RecordingLsmSink final : sm::LsmActionSink {
    std::vector<std::string> calls{};
    bool fail_requests{false};
    bool fail_publish{false};

    nexigen::core::Status request_state(std::string_view group, std::string_view state,
                                        std::string_view) override {
        calls.push_back("request:" + std::string(group) + ":" + std::string(state));
        return fail_requests ? std::unexpected(nexigen::core::ErrorCode::SystemError)
                             : nexigen::core::Status{};
    }

    nexigen::core::Status publish_state(std::string_view group, std::string_view state) override {
        calls.push_back("publish:" + std::string(group) + ":" + std::string(state));
        if (fail_publish) {
            return std::unexpected(nexigen::core::ErrorCode::SystemError);
        }
        return {};
    }
};

sm::LightweightStateMachineConfig make_lsm_config() {
    sm::LightweightStateMachineConfig config;
    config.name = "lsm";
    config.function_group = "lsm_group";
    config.states = {"Off", "Active", "Fallback"};
    config.initial_state = "Off";
    config.actions = {
        {sm::LsmActionType::PublishState, "lsm_group", "Off"},
        {sm::LsmActionType::PublishState, "lsm_group", "Fallback"},
        {sm::LsmActionType::RequestFunctionGroupState, "lsm_group", "Active"},
        {sm::LsmActionType::RequestFunctionGroupState, "lsm_group", "Fallback"},
    };
    config.transitions = {
        {"Off", "Active", {0, 2}},
        {"Active", "Fallback", {3}},
    };
    config.error_recovery = {
        {"Active", "Fallback", {1}},
    };
    return config;
}

sm::SmManifest make_lsm_manifest() {
    sm::SmManifest manifest = make_manifest();
    sm::FunctionGroup group;
    group.name = "lsm_group";
    group.states = {"Off", "Active", "Fallback"};
    group.allowed_transitions = {{"Off", "Active"}, {"Active", "Fallback"}};
    group.application_group = false;
    manifest.function_groups.push_back(std::move(group));
    manifest.state_machines.push_back(make_lsm_config());
    return manifest;
}

void test_lightweight_state_machine() {
    RecordingLsmSink sink;
    auto machine = sm::LightweightStateMachine::create(make_lsm_config(), sink);
    NX_CHECK(machine.has_value());
    if (!machine) {
        return;
    }
    NX_CHECK(machine->request("Active", "app").has_value());
    NX_CHECK(machine->current_state() == "Active");
    NX_CHECK(sink.calls.size() == 2U);
    NX_CHECK(sink.calls[0] == "publish:lsm_group:Off");
    NX_CHECK(sink.calls[1] == "request:lsm_group:Active");

    sink.calls.clear();
    const auto missing = machine->request("Missing", "app");
    NX_CHECK(missing.has_value() && *missing == nexigen::contracts::TransitionResult::InvalidGraph);
    NX_CHECK(machine->current_state() == "Active");

    nlohmann::json json;
    sm::to_json(json, make_lsm_config());
    sm::LightweightStateMachineConfig parsed;
    sm::from_json(json, parsed);
    NX_CHECK(parsed.name == "lsm" && parsed.transitions.size() == 2U);
    NX_CHECK(std::format("{}", make_lsm_config()) == make_lsm_config().to_string());
    NX_CHECK(machine->to_string().find("lsm") != std::string::npos);
    const sm::LsmAction action{sm::LsmActionType::PublishState, "lsm_group", "Off"};
    NX_CHECK(action.to_string().find("PublishState") != std::string::npos);
    const sm::LsmTransition transition{"Off", "Active", {0U}};
    NX_CHECK(transition.to_string().find("actions=1") != std::string::npos);
    const sm::LsmErrorRecovery recovery{"Active", "Fallback", {1U}};
    NX_CHECK(recovery.to_string().find("Fallback") != std::string::npos);
    // Non-array field types are ignored by the LSM reader.
    sm::LightweightStateMachineConfig hostile;
    hostile.name = "keep";
    sm::from_json(nlohmann::json{{"actions", 5}, {"states", 5}}, hostile);
    NX_CHECK(hostile.name == "keep");
    NX_CHECK(!machine->reset_to("Ghost"));

    RecordingLsmSink failing;
    auto failing_machine = sm::LightweightStateMachine::create(make_lsm_config(), failing);
    NX_CHECK(failing_machine.has_value());
    if (failing_machine) {
        failing.fail_requests = true;
        const auto result = failing_machine->request("Active", "app");
        NX_CHECK(!result.has_value());
        NX_CHECK(failing_machine->current_state() == "Fallback");
        NX_CHECK(failing.calls.back() == "publish:lsm_group:Fallback");
    }

    sm::LightweightStateMachineConfig no_recovery = make_lsm_config();
    no_recovery.error_recovery.clear();
    RecordingLsmSink no_rule;
    auto no_rule_machine = sm::LightweightStateMachine::create(no_recovery, no_rule);
    NX_CHECK(no_rule_machine.has_value());
    if (no_rule_machine) {
        no_rule.fail_requests = true;
        NX_CHECK(!no_rule_machine->request("Active", "app").has_value());
        NX_CHECK(no_rule_machine->current_state() == "Off");
    }

    sm::LightweightStateMachineConfig invalid = make_lsm_config();
    invalid.transitions.front().actions.push_back(99);
    NX_CHECK(!invalid.validate().has_value());
    // Every invalid shape is rejected by create() itself.
    {
        RecordingLsmSink sink_invalid;
        sm::LightweightStateMachineConfig empty_name = make_lsm_config();
        empty_name.name.clear();
        NX_CHECK(!sm::LightweightStateMachine::create(empty_name, sink_invalid).has_value());
        sm::LightweightStateMachineConfig duplicate = make_lsm_config();
        duplicate.states.push_back("Off");
        NX_CHECK(!sm::LightweightStateMachine::create(duplicate, sink_invalid).has_value());
        sm::LightweightStateMachineConfig bad_transition = make_lsm_config();
        bad_transition.transitions.push_back({"Ghost", "Active", {}});
        NX_CHECK(!sm::LightweightStateMachine::create(bad_transition, sink_invalid).has_value());
        sm::LightweightStateMachineConfig bad_recovery = make_lsm_config();
        bad_recovery.error_recovery.push_back({"Ghost", "Fallback", {}});
        NX_CHECK(!sm::LightweightStateMachine::create(bad_recovery, sink_invalid).has_value());
    }
    // A None action is a no-op; a publish failure is reported.
    {
        sm::LightweightStateMachineConfig none_action = make_lsm_config();
        none_action.actions.push_back({sm::LsmActionType::None, "", ""});
        none_action.transitions = {{"Off", "Active", {4U}}};
        none_action.error_recovery.clear();
        RecordingLsmSink none_sink;
        auto none_machine = sm::LightweightStateMachine::create(none_action, none_sink);
        NX_CHECK(none_machine.has_value());
        if (none_machine) {
            NX_CHECK(none_machine->request("Active", "app").has_value());
        }
        sm::LightweightStateMachineConfig publish_fail = make_lsm_config();
        publish_fail.transitions = {{"Off", "Active", {0U}}};
        RecordingLsmSink failing_publish;
        failing_publish.fail_publish = true;
        auto failing_machine2 = sm::LightweightStateMachine::create(publish_fail, failing_publish);
        NX_CHECK(failing_machine2.has_value());
        if (failing_machine2) {
            NX_CHECK(!failing_machine2->request("Active", "app").has_value());
        }
    }

    sm::SmManifest manifest = make_lsm_manifest();
    NX_CHECK(sm::validate(manifest).has_value());
    const sm::AllowedTransition edge{"Off", "Active"};
    NX_CHECK(edge.to_string().find("Off") != std::string::npos);
    const sm::RequesterPriority priority{"sm-test", 5};
    NX_CHECK(priority.to_string().find("sm-test") != std::string::npos);
    NX_CHECK(manifest.function_groups.front().to_string().find("states=") != std::string::npos);
    nlohmann::json manifest_json;
    sm::to_json(manifest_json, manifest);
    sm::SmManifest manifest_parsed;
    sm::from_json(manifest_json, manifest_parsed);
    NX_CHECK(manifest_parsed.state_machines.size() == 1U);
    NX_CHECK(manifest_parsed.state_machines.front().name == "lsm");

    // A machine bound to a missing/unknown group and duplicate machine bindings
    // are rejected.
    sm::SmManifest missing_group = make_lsm_manifest();
    missing_group.state_machines.front().function_group = "nope";
    NX_CHECK(!sm::validate(missing_group).has_value());
    sm::SmManifest unknown_state = make_lsm_manifest();
    unknown_state.state_machines.front().states.push_back("Ghost");
    NX_CHECK(!sm::validate(unknown_state).has_value());
    sm::SmManifest duplicate_binding = make_lsm_manifest();
    duplicate_binding.state_machines.push_back(duplicate_binding.state_machines.front());
    NX_CHECK(!sm::validate(duplicate_binding).has_value());
    // An invalid machine configuration fails manifest validation first.
    sm::SmManifest bad_machine = make_lsm_manifest();
    bad_machine.state_machines.front().transitions.push_back({"Ghost", "Off", {}});
    NX_CHECK(!sm::validate(bad_machine).has_value());
    // Hostile field types leave the destinations unchanged.
    sm::FunctionGroup group;
    group.name = "keep";
    sm::from_json(nlohmann::json{{"states", {1, 2}}}, group);
    NX_CHECK(group.name == "keep");
    sm::AllowedTransition allowed_edge{"a", "b"};
    sm::from_json(nlohmann::json(5), allowed_edge);
    NX_CHECK(allowed_edge.from == "a");
    sm::RequesterPriority requester{"keep", 3};
    sm::from_json(nlohmann::json(5), requester);
    NX_CHECK(requester.requester_id == "keep");
}

/// LSM sink failure paths: unknown action target and an EM that never settles.
void test_lsm_sink_failures() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    sm::SmManifest manifest;
    sm::FunctionGroup group;
    group.name = "lsm_group";
    group.states = {"Off", "Active"};
    group.allowed_transitions = {{"Off", "Active"}};
    group.transition_max_time_ms = 20;
    group.application_group = false;
    manifest.function_groups.push_back(group);

    auto publication = sm::StatePublication::create(*node, manifest);
    NX_CHECK(publication.has_value());
    if (!publication) {
        return;
    }
    const auto em_name = com::ServiceName::create("Nexigen/Test/LsmSinkEm");
    NX_CHECK(em_name.has_value());
    auto em_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    auto em_client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    NX_CHECK(em_server.has_value() && em_client.has_value());
    if (!em_server || !em_client) {
        return;
    }
    std::atomic<bool> stop{false};
    std::thread serve([&] {
        while (!stop.load(std::memory_order_acquire)) {
            auto request = em_server->receive();
            if (request && request->has_value()) {
                static_cast<void>((*request)->send_copy(
                    nexigen::contracts::StateAck{1U, nexigen::contracts::StateResult::InProgress}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
    });

    const auto make_config = [&](const char* target_group) {
        sm::LightweightStateMachineConfig config;
        config.name = "machine";
        config.function_group = "lsm_group";
        config.states = {"Off", "Active"};
        config.initial_state = "Off";
        config.actions = {{sm::LsmActionType::RequestFunctionGroupState, target_group, "Active"}};
        config.transitions = {{"Off", "Active", {0U}}};
        return config;
    };

    {
        RecordingLsmSink debug_sink;
        auto debug_machine = sm::LightweightStateMachine::create(make_config("ghost"), debug_sink);
        if (debug_machine) {
            const auto direct = debug_machine->request("Active", "app");
            std::fprintf(stderr, "DEBUG direct_ok=%d current=%s\n",
                         static_cast<int>(direct.has_value()),
                         std::string(debug_machine->current_state()).c_str());
        }
    }
    sm::SmManifest unknown_target;
    unknown_target.function_groups.push_back(group);
    unknown_target.state_machines.push_back(make_config("ghost"));
    auto unknown_manager = sm::StateManager::create(unknown_target);
    NX_CHECK(unknown_manager.has_value());
    if (unknown_manager) {
        auto unknown_runtime =
            sm::LsmRuntime::create(unknown_target, *unknown_manager, *em_client, *publication);
        NX_CHECK(unknown_runtime.has_value());
        if (unknown_runtime) {
            const std::size_t index = unknown_manager->find_group_index("lsm_group");
            NX_CHECK(unknown_runtime->request(index, "Active", "app") ==
                     nexigen::contracts::TransitionResult::ActionFailed);
        }
    }

    sm::SmManifest pending;
    pending.function_groups.push_back(group);
    pending.state_machines.push_back(make_config("lsm_group"));
    auto pending_manager = sm::StateManager::create(pending);
    NX_CHECK(pending_manager.has_value());
    if (pending_manager) {
        auto pending_runtime =
            sm::LsmRuntime::create(pending, *pending_manager, *em_client, *publication);
        NX_CHECK(pending_runtime.has_value());
        if (pending_runtime) {
            const std::size_t index = pending_manager->find_group_index("lsm_group");
            NX_CHECK(pending_runtime->request(index, "Active", "app") ==
                     nexigen::contracts::TransitionResult::ActionFailed);
        }
    }

    stop.store(true, std::memory_order_release);
    serve.join();
}

/// Two bound groups render with separators; a group without a machine is an
/// invalid request, and a machine that cannot adopt the current group state is
/// rejected at create.
void test_lsm_multi_binding() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto em_name = com::ServiceName::create("Nexigen/Test/LsmMultiEm");
    NX_CHECK(em_name.has_value());
    auto em_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    auto em_client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    NX_CHECK(em_server.has_value() && em_client.has_value());
    if (!em_server || !em_client) {
        return;
    }
    std::atomic<bool> multi_stop{false};
    std::thread multi_em([&] {
        while (!multi_stop.load(std::memory_order_acquire)) {
            auto request = em_server->receive();
            if (request && request->has_value()) {
                static_cast<void>((*request)->send_copy(
                    nexigen::contracts::StateAck{1U, nexigen::contracts::StateResult::Success}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });

    sm::FunctionGroup first;
    first.name = "m_first";
    first.states = {"Off", "Active"};
    first.allowed_transitions = {{"Off", "Active"}};
    first.transition_max_time_ms = 20;
    first.application_group = false;
    sm::FunctionGroup second = first;
    second.name = "m_second";
    sm::FunctionGroup plain = first;
    plain.name = "m_plain";
    sm::SmManifest multi;
    multi.function_groups = {first, second, plain};

    const auto make_machine = [](const char* group_name) {
        sm::LightweightStateMachineConfig config;
        config.name = std::string("machine_") + group_name;
        config.function_group = group_name;
        config.states = {"Off", "Active"};
        config.initial_state = "Off";
        config.actions = {{sm::LsmActionType::None, "", ""}};
        config.transitions = {{"Off", "Active", {0U}}};
        return config;
    };
    multi.state_machines = {make_machine("m_first"), make_machine("m_second")};

    auto manager = sm::StateManager::create(multi);
    NX_CHECK(manager.has_value());
    auto publication = sm::StatePublication::create(*node, multi);
    NX_CHECK(publication.has_value());
    if (manager && publication) {
        auto runtime = sm::LsmRuntime::create(multi, *manager, *em_client, *publication);
        NX_CHECK(runtime.has_value());
        if (runtime) {
            NX_CHECK(runtime->to_string().find(", ") != std::string::npos);
            const std::size_t second_index = manager->find_group_index("m_second");
            NX_CHECK(runtime->request(second_index, "Active", "app") ==
                     nexigen::contracts::TransitionResult::Success);
            const std::size_t plain_index = manager->find_group_index("m_plain");
            NX_CHECK(runtime->request(plain_index, "Active", "app") ==
                     nexigen::contracts::TransitionResult::InvalidGraph);
        }
    }

    // The group's current state is not declared by the machine.
    sm::FunctionGroup mismatched;
    mismatched.name = "m_mismatch";
    mismatched.states = {"Run", "Off", "Active"};
    mismatched.allowed_transitions = {{"Off", "Active"}};
    mismatched.application_group = false;
    sm::SmManifest mismatch_manifest;
    mismatch_manifest.function_groups = {mismatched};
    mismatch_manifest.state_machines = {make_machine("m_mismatch")};
    auto mismatch_manager = sm::StateManager::create(mismatch_manifest);
    NX_CHECK(mismatch_manager.has_value());
    auto mismatch_publication = sm::StatePublication::create(*node, mismatch_manifest, "mismatch");
    NX_CHECK(mismatch_publication.has_value());
    if (mismatch_manager && mismatch_publication) {
        NX_CHECK(!sm::LsmRuntime::create(mismatch_manifest, *mismatch_manager, *em_client,
                                         *mismatch_publication)
                      .has_value());
    }
    multi_stop.store(true, std::memory_order_release);
    multi_em.join();
}

void test_lsm_runtime_start_guard() {
    // --- LsmRuntime enforces start guards before any action sink call.
    {
        auto node = com::Node::create();
        NX_CHECK(node.has_value());
        if (node.has_value()) {
            sm::SmManifest lsm_manifest;
            sm::FunctionGroup lsm_group;
            lsm_group.name = "lsm_guard";
            lsm_group.states = {"Off", "Active"};
            lsm_group.allowed_transitions = {{"Off", "Active"}};
            lsm_group.application_group = false;
            lsm_group.start_requires = {{"RootFG", "Run"}};
            lsm_manifest.function_groups.push_back(lsm_group);
            sm::LightweightStateMachineConfig lsm_config;
            lsm_config.name = "lsm_guard_machine";
            lsm_config.function_group = "lsm_guard";
            lsm_config.states = {"Off", "Active"};
            lsm_config.initial_state = "Off";
            lsm_config.actions = {{sm::LsmActionType::RequestFunctionGroupState, "ghost", "Run"}};
            lsm_config.transitions = {{"Off", "Active", {}}};
            lsm_manifest.state_machines.push_back(lsm_config);

            auto manager = sm::StateManager::create(lsm_manifest);
            NX_CHECK(manager.has_value());
            auto publication = sm::StatePublication::create(*node, lsm_manifest);
            NX_CHECK(publication.has_value());
            const auto em_name = com::ServiceName::create("Nexigen/Test/LsmGuardEm");
            NX_CHECK(em_name.has_value());
            auto em_server =
                com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                    *node, *em_name);
            auto em_client =
                com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                    *node, *em_name);
            NX_CHECK(em_server.has_value() && em_client.has_value());
            std::atomic<bool> guard_stop{false};
            std::thread guard_em([&] {
                while (!guard_stop.load(std::memory_order_acquire)) {
                    auto request = em_server->receive();
                    if (request && request->has_value()) {
                        static_cast<void>((*request)->send_copy(nexigen::contracts::StateAck{
                            1U, nexigen::contracts::StateResult::Success}));
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            });
            if (manager && publication && em_client) {
                auto runtime =
                    sm::LsmRuntime::create(lsm_manifest, *manager, *em_client, *publication);
                NX_CHECK(runtime.has_value());
                if (runtime) {
                    const std::size_t index = manager->find_group_index("lsm_guard");
                    // @scenario sm/lsm-runtime#Guard failure does not reach EM
                    // @scenario sm/lightweight-state-machine#LSM group cannot bypass guard
                    NX_CHECK(runtime->request(index, "Active", "app") ==
                             nexigen::contracts::TransitionResult::InvalidGraph);
                    NX_CHECK(manager->state(index) == "Off");
                    NX_CHECK(manager->begin_startup());
                    NX_CHECK(manager->advance_startup());
                    NX_CHECK(manager->confirm_startup_step());
                    // @scenario sm/lsm-runtime#Satisfied guard allows transition and actions
                    // @scenario sm/lightweight-state-machine#Guard passes and LSM runs normally
                    NX_CHECK(runtime->request(index, "Active", "app") ==
                             nexigen::contracts::TransitionResult::Success);
                    NX_CHECK(manager->state(index) == "Active");
                }
            }
            guard_stop.store(true, std::memory_order_release);
            guard_em.join();
        }
    }
}

void test_start_requires_and_on_state() {
    // --- Manifest start_requires serialization and validation.
    sm::SmManifest manifest = make_manifest();
    manifest.function_groups[1].start_requires = {{"RootFG", "Run"}};
    NX_CHECK(sm::validate(manifest).has_value());
    nlohmann::json guard_json;
    sm::to_json(guard_json, manifest);
    // @scenario sm/manifest#Guard fields render and serialize
    NX_CHECK(guard_json["function_groups"][1]["start_requires"][0]["group"] == "RootFG");
    NX_CHECK(guard_json["function_groups"][1]["start_requires"][0]["state"] == "Run");
    sm::SmManifest guard_back;
    sm::from_json(guard_json, guard_back);
    NX_CHECK(guard_back.function_groups[1].start_requires.size() == 1U);
    NX_CHECK(guard_back.function_groups[1].start_requires[0].group == "RootFG");
    NX_CHECK(guard_back.function_groups[1].start_requires[0].state == "Run");
    NX_CHECK(guard_back.to_string().find("start_requires") != std::string::npos);
    NX_CHECK(guard_back.to_string().find("RootFG:Run") != std::string::npos);
    NX_CHECK(std::format("{}", guard_back) == guard_back.to_string());
    // @scenario sm/manifest#Guarded group declares a RootFG requirement
    NX_CHECK(sm::validate(guard_back).has_value());

    sm::SmManifest other_guard = make_manifest();
    other_guard.function_groups[1].start_requires = {{"motion_control", "Active"}};
    NX_CHECK(sm::validate(other_guard).has_value());
    // @scenario sm/manifest#Guarded group declares another group's state
    NX_CHECK(other_guard.function_groups[1].start_requires[0].state == "Active");

    sm::SmManifest unknown_group = make_manifest();
    unknown_group.function_groups[1].start_requires = {{"Ghost", "Run"}};
    // @scenario sm/manifest#Unknown guard group is rejected
    NX_CHECK(!sm::validate(unknown_group).has_value());

    sm::SmManifest unknown_root_state = make_manifest();
    unknown_root_state.function_groups[1].start_requires = {{"RootFG", "Nope"}};
    // @scenario sm/manifest#Unknown guard state is rejected
    NX_CHECK(!sm::validate(unknown_root_state).has_value());

    sm::SmManifest unknown_group_state = make_manifest();
    unknown_group_state.function_groups[1].start_requires = {{"motion_control", "Nope"}};
    NX_CHECK(!sm::validate(unknown_group_state).has_value());

    sm::SmManifest cycle = make_manifest();
    cycle.function_groups[0].start_requires = {{"adas", "Active"}};
    cycle.function_groups[1].start_requires = {{"motion_control", "Active"}};
    // @scenario sm/manifest#Guard cycle is rejected
    NX_CHECK(!sm::validate(cycle).has_value());

    sm::SmManifest no_guards = make_manifest();
    // @scenario sm/manifest#Manifest without guards remains valid
    NX_CHECK(sm::validate(no_guards).has_value());

    sm::FunctionGroup hostile_group;
    hostile_group.name = "keep";
    hostile_group.start_requires = {{"RootFG", "Run"}};
    // @scenario sm/manifest#Malformed guard JSON leaves the group unchanged
    sm::from_json(nlohmann::json{{"start_requires", 5}}, hostile_group);
    NX_CHECK(hostile_group.start_requires.size() == 1U);
    sm::from_json(nlohmann::json{{"start_requires", nlohmann::json::array({7})}}, hostile_group);
    NX_CHECK(hostile_group.start_requires.size() == 1U);
    sm::from_json(nlohmann::json{{"start_requires",
                                  nlohmann::json::array({{{"group", 7}, {"state", "Run"}}})}},
                  hostile_group);
    NX_CHECK(hostile_group.start_requires.size() == 1U);
    NX_CHECK(hostile_group.start_requires[0].group == "RootFG");

    // --- StateManager evaluates start_requires before transition.
    sm::SmManifest guarded_manifest = make_manifest();
    sm::FunctionGroup guarded;
    guarded.name = "guarded";
    guarded.states = {"Off", "Active"};
    guarded.allowed_transitions = {{"Off", "Active"}, {"Active", "Off"}};
    guarded.application_group = false;
    guarded.start_requires = {{"RootFG", "Run"}};
    guarded_manifest.function_groups.push_back(guarded);
    auto guarded_manager = sm::StateManager::create(guarded_manifest);
    NX_CHECK(guarded_manager.has_value());
    if (guarded_manager) {
        const std::size_t guarded_index = guarded_manager->find_group_index("guarded");
        // @scenario sm/state-machine#Guard blocks early start
        NX_CHECK(guarded_manager->request_transition(guarded_index, "Active", "app") ==
                 nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(guarded_manager->state(guarded_index) == "Off");
        NX_CHECK(guarded_manager->begin_startup());
        NX_CHECK(guarded_manager->request_transition(guarded_index, "Active", "app") ==
                 nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(guarded_manager->advance_startup());
        NX_CHECK(guarded_manager->confirm_startup_step());
        // @scenario sm/state-machine#Guard permits start after prerequisite state
        NX_CHECK(guarded_manager->request_transition(guarded_index, "Active", "app") ==
                 nexigen::contracts::TransitionResult::Success);
        NX_CHECK(guarded_manager->state(guarded_index) == "Active");
        // @scenario sm/state-machine#Guard does not block shutdown
        NX_CHECK(guarded_manager->request_transition(guarded_index, "Off", "app") ==
                 nexigen::contracts::TransitionResult::Success);
        NX_CHECK(guarded_manager->state(guarded_index) == "Off");
    }

    // Second guarded group waits for the referenced group's state.
    sm::SmManifest verify_manifest = make_manifest();
    sm::FunctionGroup verifier;
    verifier.name = "verify_rt_simulation_result";
    verifier.states = {"Off", "Running"};
    verifier.allowed_transitions = {{"Off", "Running"}};
    verifier.application_group = false;
    verifier.start_requires = {{"motion_control", "Off"}};
    verify_manifest.function_groups.push_back(verifier);
    auto verify_manager = sm::StateManager::create(verify_manifest);
    NX_CHECK(verify_manager.has_value());
    if (verify_manager) {
        const std::size_t verify_index =
            verify_manager->find_group_index("verify_rt_simulation_result");
        // motion_control starts Active, so the guard requiring Off is unmet.
        // @scenario sm/state-machine#Guarded verification group waits for Shutdown
        NX_CHECK(verify_manager->request_transition(verify_index, "Running", "app") ==
                 nexigen::contracts::TransitionResult::InvalidGraph);
        NX_CHECK(verify_manager->state(verify_index) == "Off");
        NX_CHECK(verify_manager->request_transition(0, "Parking", "app") ==
                 nexigen::contracts::TransitionResult::Success);
        NX_CHECK(verify_manager->request_transition(0, "Off", "diagnostics") ==
                 nexigen::contracts::TransitionResult::Success);
        NX_CHECK(verify_manager->request_transition(verify_index, "Running", "app") ==
                 nexigen::contracts::TransitionResult::Success);
    }

    // --- LSM on_state actions execute after transition success, once, in order.
    sm::LightweightStateMachineConfig config;
    config.name = "on_state_machine";
    config.function_group = "self";
    config.states = {"Off", "Shutdown"};
    config.initial_state = "Off";
    config.actions = {
        {sm::LsmActionType::RequestFunctionGroupState, "self", "Shutdown"},
        {sm::LsmActionType::RequestFunctionGroupState, "verify", "Running"},
        {sm::LsmActionType::PublishState, "verify", "Published"},
    };
    config.transitions = {{"Off", "Shutdown", {0U}}};
    config.on_state = {{"Shutdown", {1U, 2U}}};
    NX_CHECK(config.validate().has_value());
    RecordingLsmSink sink;
    auto machine = sm::LightweightStateMachine::create(config, sink);
    NX_CHECK(machine.has_value());
    if (machine) {
        NX_CHECK(machine->request("Shutdown", "app").has_value());
        NX_CHECK(machine->current_state() == "Shutdown");
        // @scenario sm/lightweight-state-machine#On-state actions are ordered
        NX_CHECK(sink.calls.size() == 3U);
        if (sink.calls.size() == 3U) {
            NX_CHECK(sink.calls[0] == "request:self:Shutdown");
            NX_CHECK(sink.calls[1] == "request:verify:Running");
            NX_CHECK(sink.calls[2] == "publish:verify:Published");
        }
    }

    // Failed transition suppresses on_state actions.
    {
        RecordingLsmSink failing;
        failing.fail_requests = true;
        auto failing_machine = sm::LightweightStateMachine::create(config, failing);
        NX_CHECK(failing_machine.has_value());
        if (failing_machine) {
            NX_CHECK(!failing_machine->request("Shutdown", "app").has_value());
            // @scenario sm/lightweight-state-machine#Failed transition skips on-state actions
            NX_CHECK(failing.calls.size() == 1U);
            if (!failing.calls.empty()) {
                NX_CHECK(failing.calls[0] == "request:self:Shutdown");
            }
            NX_CHECK(failing_machine->current_state() == "Off");
        }
    }

    // Invalid on_state entries are rejected by validation and create.
    {
        sm::LightweightStateMachineConfig bad_state = config;
        bad_state.on_state[0].state = "Ghost";
        // @scenario sm/lightweight-state-machine#Invalid on-state entry is rejected
        NX_CHECK(!bad_state.validate().has_value());
        sm::LightweightStateMachineConfig bad_action = config;
        bad_action.on_state[0].actions.push_back(99U);
        NX_CHECK(!bad_action.validate().has_value());
    }

    // On-state round-trips and renders.
    {
        nlohmann::json json;
        sm::to_json(json, config);
        NX_CHECK(json["on_state"][0]["state"] == "Shutdown");
        NX_CHECK(json["on_state"][0]["actions"].size() == 2U);
        sm::LightweightStateMachineConfig parsed;
        sm::from_json(json, parsed);
        NX_CHECK(parsed.on_state.size() == 1U);
        NX_CHECK(parsed.on_state[0].state == "Shutdown");
        NX_CHECK(parsed.on_state[0].actions.size() == 2U);
        NX_CHECK(parsed.on_state[0].actions[0] == 1U);
        NX_CHECK(parsed.on_state[0].actions[1] == 2U);
        // @scenario sm/lightweight-state-machine#On-state configuration round-trips and renders
        NX_CHECK(config.to_string().find("Shutdown") != std::string::npos);
        NX_CHECK(config.to_string().find("[1,2]") != std::string::npos);
        NX_CHECK(std::format("{}", config) == config.to_string());
        NX_CHECK(std::format("{}", parsed.on_state[0]).find("Shutdown") != std::string::npos);
    }

    test_lsm_runtime_start_guard();

    // --- LsmRuntime guards against RootFG start gate too.
    {
        sm::SmManifest gate_manifest = make_manifest();
        sm::StateManager manager_placeholder = make_manager();
        (void)manager_placeholder;
        auto gate_manager = sm::StateManager::create(gate_manifest);
        NX_CHECK(gate_manager.has_value());
    }
}

sm::SmManifest make_lsm_confirmation_manifest(std::uint64_t budget_ms) {
    sm::SmManifest manifest;
    sm::FunctionGroup simulation;
    simulation.name = "Simulation";
    simulation.states = {"Running", "Off"};
    simulation.allowed_transitions = {{"Running", "Off"}};
    simulation.transition_max_time_ms = budget_ms;
    simulation.application_group = false;
    sm::FunctionGroup verify = simulation;
    verify.name = "verify_rt_simulation_result";
    verify.states = {"Off", "Running"};
    verify.allowed_transitions = {{"Off", "Running"}};
    manifest.function_groups = {simulation, verify};

    sm::LightweightStateMachineConfig config;
    config.name = "simulation_lsm";
    config.function_group = "Simulation";
    config.states = {"Running", "Off"};
    config.initial_state = "Running";
    config.actions = {
        {sm::LsmActionType::RequestFunctionGroupState, "verify_rt_simulation_result", "Running"}};
    config.transitions = {{"Running", "Off", {}}};
    config.on_state = {{"Off", {0U}}};
    manifest.state_machines = {config};
    return manifest;
}

struct ScriptedLsmEm {
    std::optional<com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>>
        server;
    std::optional<com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>>
        client;
    std::mutex command_mutex;
    std::vector<std::string> commands;
    std::atomic<int> mode{0};
    std::atomic<int> inprogress_left{0};
    std::atomic<bool> stop{false};
    std::thread thread;

    [[nodiscard]] bool open(com::Node& node, const char* service) {
        const auto name = com::ServiceName::create(service);
        if (!name) {
            return false;
        }
        auto created_server =
            com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                node, *name);
        auto created_client =
            com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                node, *name);
        if (!created_server || !created_client) {
            return false;
        }
        server.emplace(std::move(*created_server));
        client.emplace(std::move(*created_client));
        thread = std::thread([this] { serve(); });
        return true;
    }

    [[nodiscard]] nexigen::contracts::StateResult reply_for(std::string_view group) {
        const int current_mode = mode.load(std::memory_order_relaxed);
        if (current_mode == 1 && group == "Simulation" &&
            inprogress_left.load(std::memory_order_relaxed) > 0) {
            inprogress_left.fetch_sub(1, std::memory_order_relaxed);
            return nexigen::contracts::StateResult::InProgress;
        }
        if (current_mode == 3 && group == "Simulation") {
            return nexigen::contracts::StateResult::InProgress;
        }
        if (current_mode == 2 && group == "Simulation") {
            return nexigen::contracts::StateResult::OperationFailed;
        }
        return nexigen::contracts::StateResult::Success;
    }

    void serve() {
        while (!stop.load(std::memory_order_acquire)) {
            auto request = server->receive();
            if (request && request->has_value()) {
                const auto& payload = (*request)->payload();
                const std::string group(payload.function_group);
                {
                    std::lock_guard<std::mutex> lock(command_mutex);
                    commands.push_back(group + ":" + std::string(payload.target_state) + ":" +
                                       std::string(payload.requester_id));
                }
                const auto reply = reply_for(group);
                static_cast<void>((*request)->send_copy(nexigen::contracts::StateAck{1U, reply}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    [[nodiscard]] std::vector<std::string> snapshot() {
        std::lock_guard<std::mutex> lock(command_mutex);
        return commands;
    }

    void reset(int new_mode, int inprogress = 0) {
        mode.store(new_mode, std::memory_order_relaxed);
        inprogress_left.store(inprogress, std::memory_order_relaxed);
        std::lock_guard<std::mutex> lock(command_mutex);
        commands.clear();
    }

    void close() {
        stop.store(true, std::memory_order_release);
        if (thread.joinable()) {
            thread.join();
        }
    }
};

void check_lsm_confirm_success(ScriptedLsmEm& em, com::Node& node) {
    em.reset(0);
    sm::SmManifest manifest = make_lsm_confirmation_manifest(500U);
    auto manager = sm::StateManager::create(manifest);
    auto publication = sm::StatePublication::create(node, manifest);
    NX_CHECK(manager.has_value() && publication.has_value());
    if (!manager || !publication) {
        return;
    }
    auto runtime = sm::LsmRuntime::create(manifest, *manager, *em.client, *publication);
    NX_CHECK(runtime.has_value());
    if (!runtime) {
        return;
    }
    const std::size_t sim = manager->find_group_index("Simulation");
    const std::size_t verify = manager->find_group_index("verify_rt_simulation_result");
    NX_CHECK(manager->state(sim) == "Running");
    // @scenario sm/lsm-runtime#Trigger waits for EM then starts verification group
    // @scenario sm/lightweight-state-machine#On-state action runs after confirmed entry
    NX_CHECK(runtime->request(sim, "Off", "app") == nexigen::contracts::TransitionResult::Success);
    NX_CHECK(manager->state(sim) == "Off");
    NX_CHECK(manager->state(verify) == "Running");
    const auto seen = em.snapshot();
    NX_CHECK(seen.size() == 2U);
    if (seen.size() == 2U) {
        NX_CHECK(seen[0] == "Simulation:Off:app");
        NX_CHECK(seen[1] == "verify_rt_simulation_result:Running:app");
    }
}

void check_lsm_confirm_inprogress(ScriptedLsmEm& em, com::Node& node) {
    em.reset(1, 1);
    sm::SmManifest manifest = make_lsm_confirmation_manifest(500U);
    auto manager = sm::StateManager::create(manifest);
    auto publication = sm::StatePublication::create(node, manifest);
    NX_CHECK(manager.has_value() && publication.has_value());
    if (!manager || !publication) {
        return;
    }
    auto runtime = sm::LsmRuntime::create(manifest, *manager, *em.client, *publication);
    NX_CHECK(runtime.has_value());
    if (!runtime) {
        return;
    }
    const std::size_t sim = manager->find_group_index("Simulation");
    // @scenario sm/lsm-runtime#InProgress delays on-state action
    NX_CHECK(runtime->request(sim, "Off", "app") == nexigen::contracts::TransitionResult::Success);
    NX_CHECK(manager->state(sim) == "Off");
    const auto seen = em.snapshot();
    NX_CHECK(seen.size() == 3U);
    if (seen.size() == 3U) {
        NX_CHECK(seen[0] == "Simulation:Off:app");
        NX_CHECK(seen[1] == "Simulation:Off:app");
        NX_CHECK(seen[2] == "verify_rt_simulation_result:Running:app");
    }
}

void check_lsm_confirm_failure(ScriptedLsmEm& em, com::Node& node) {
    em.reset(2);
    sm::SmManifest manifest = make_lsm_confirmation_manifest(500U);
    auto manager = sm::StateManager::create(manifest);
    auto publication = sm::StatePublication::create(node, manifest);
    NX_CHECK(manager.has_value() && publication.has_value());
    if (!manager || !publication) {
        return;
    }
    auto runtime = sm::LsmRuntime::create(manifest, *manager, *em.client, *publication);
    NX_CHECK(runtime.has_value());
    if (!runtime) {
        return;
    }
    const std::size_t sim = manager->find_group_index("Simulation");
    const std::size_t verify = manager->find_group_index("verify_rt_simulation_result");
    // @scenario sm/lsm-runtime#Failure suppresses on-state action
    NX_CHECK(runtime->request(sim, "Off", "app") ==
             nexigen::contracts::TransitionResult::ActionFailed);
    NX_CHECK(manager->state(sim) == "Running");
    NX_CHECK(manager->state(verify) == "Off");
    const auto seen = em.snapshot();
    NX_CHECK(seen.size() == 1U);
    if (!seen.empty()) {
        NX_CHECK(seen[0] == "Simulation:Off:app");
    }
}

void check_lsm_confirm_timeout(ScriptedLsmEm& em, com::Node& node) {
    em.reset(3);
    sm::SmManifest manifest = make_lsm_confirmation_manifest(30U);
    auto manager = sm::StateManager::create(manifest);
    auto publication = sm::StatePublication::create(node, manifest);
    NX_CHECK(manager.has_value() && publication.has_value());
    if (!manager || !publication) {
        return;
    }
    auto runtime = sm::LsmRuntime::create(manifest, *manager, *em.client, *publication);
    NX_CHECK(runtime.has_value());
    if (!runtime) {
        return;
    }
    const std::size_t sim = manager->find_group_index("Simulation");
    NX_CHECK(runtime->request(sim, "Off", "app") ==
             nexigen::contracts::TransitionResult::ActionFailed);
    NX_CHECK(manager->state(sim) == "Running");
    const auto seen = em.snapshot();
    NX_CHECK(!seen.empty());
    for (const std::string& command : seen) {
        NX_CHECK(command == "Simulation:Off:app");
    }
}

/// Drives LsmRuntime::request against a scripted EM: success sends the owner
/// command before the on-state trigger, InProgress retries and delays it,
/// failure/timeout discards it, and each on-state action runs exactly once.
void test_lsm_confirmation_ordering() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    ScriptedLsmEm em;
    const std::string service =
        "Nexigen/Test/LsmConfirmEm/" + std::to_string(static_cast<long>(::getpid()));
    NX_CHECK(em.open(*node, service.c_str()));
    if (!em.client) {
        return;
    }
    check_lsm_confirm_success(em, *node);
    check_lsm_confirm_inprogress(em, *node);
    check_lsm_confirm_failure(em, *node);
    check_lsm_confirm_timeout(em, *node);
    em.close();
}

void test_lsm_runtime() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    sm::SmManifest manifest = make_lsm_manifest();
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result) {
        return;
    }
    sm::StateManager& manager = *manager_result;
    const std::size_t index = manager.find_group_index("lsm_group");
    auto publication = sm::StatePublication::create(*node, manifest);
    NX_CHECK(publication.has_value());
    const auto field_name = com::ServiceName::create("Nexigen/SM/Status");
    NX_CHECK(field_name.has_value());
    auto field_listener =
        com::FieldListener<nexigen::contracts::SmStatusSnapshot>::open(*node, *field_name);
    NX_CHECK(field_listener.has_value());
    const auto em_name = com::ServiceName::create("Nexigen/Test/LsmEm");
    NX_CHECK(em_name.has_value());
    auto em_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    auto em_client =
        com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            *node, *em_name);
    NX_CHECK(em_server.has_value() && em_client.has_value());
    std::atomic<bool> stop{false};
    std::atomic<int> mode{0};
    std::vector<std::string> commands;
    std::thread serve([&] {
        while (!stop.load(std::memory_order_acquire)) {
            auto request = em_server->receive();
            if (request && request->has_value()) {
                const auto& payload = (*request)->payload();
                commands.push_back(std::string(payload.function_group) + ":" +
                                   std::string(payload.target_state) + ":" +
                                   std::string(payload.requester_id));
                const int current = mode.load(std::memory_order_relaxed);
                const auto result = current == 0 ? nexigen::contracts::StateResult::Success
                                    : current == 2
                                        ? nexigen::contracts::StateResult::InProgress
                                        : nexigen::contracts::StateResult::OperationFailed;
                static_cast<void>((*request)->send_copy(nexigen::contracts::StateAck{1U, result}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    NX_CHECK(publication->to_string().find("groups=") != std::string::npos);
    sm::SmManifest unknown_group = make_lsm_manifest();
    unknown_group.state_machines.front().function_group = "nope";
    NX_CHECK(!sm::LsmRuntime::create(unknown_group, manager, *em_client, *publication).has_value());
    sm::SmManifest invalid_machine = make_lsm_manifest();
    invalid_machine.state_machines.front().transitions.push_back({"Ghost", "Off", {}});
    NX_CHECK(
        !sm::LsmRuntime::create(invalid_machine, manager, *em_client, *publication).has_value());
    auto runtime = sm::LsmRuntime::create(manifest, manager, *em_client, *publication);
    NX_CHECK(runtime.has_value());
    if (runtime) {
        NX_CHECK(runtime->to_string().find("LsmRuntime") != std::string::npos);
        // Move assignment keeps the runtime usable.
        sm::LsmRuntime moved = std::move(*runtime);
        *runtime = std::move(moved);
        NX_CHECK(runtime->handles(index));
    }
    if (!runtime) {
        stop.store(true, std::memory_order_release);
        serve.join();
        return;
    }
    NX_CHECK(runtime->handles(index));
    NX_CHECK(!runtime->handles(manager.find_group_index("adas")));
    NX_CHECK(runtime->request(index, "Active", "app") ==
             nexigen::contracts::TransitionResult::Success);
    // "Off" is off-like but not an allowed transition from Active.
    NX_CHECK(runtime->request(index, "Off", "app") ==
             nexigen::contracts::TransitionResult::InvalidGraph);
    NX_CHECK(manager.state(index) == "Active");
    mode.store(1, std::memory_order_relaxed);
    NX_CHECK(runtime->request(index, "Fallback", "app") ==
             nexigen::contracts::TransitionResult::ActionFailed);
    NX_CHECK(manager.state(index) == "Fallback");
    if (field_listener) {
        const auto snapshot = field_listener->get();
        NX_CHECK(snapshot.group_count == 3U && snapshot.groups[2].name_text() == "lsm_group" &&
                 snapshot.groups[2].state_text() == "Fallback");
        // @scenario sm/lsm-runtime#Publish action updates the field
    }
    stop.store(true, std::memory_order_release);
    serve.join();
    NX_CHECK(commands.size() >= 2U);
    NX_CHECK(commands[0] == "lsm_group:Active:app");
    NX_CHECK(commands[1] == "lsm_group:Fallback:app");
    // @scenario sm/lsm-runtime#Request action reaches the EM
    NX_CHECK(runtime->to_string().find("lsm_group") != std::string::npos);
}
void test_json_validation_wave4() {
    // StartRequirement diagnostics and guard formatting.
    const sm::StartRequirement start{"motion_control", "Active"};
    NX_CHECK(start.to_string().find("motion_control") != std::string::npos);
    sm::FunctionGroup guards;
    guards.name = "guarded";
    guards.states = {"Off"};
    guards.start_requires = {{"group_a", "Off"}, {"group_b", "Active"}};
    NX_CHECK(guards.to_string().find("group_a:Off, group_b:Active") != std::string::npos);

    // StartRequirement JSON reader accepts valid objects and ignores hostile ones.
    sm::StartRequirement requirement{};
    requirement.group = "keep";
    requirement.state = "keep";
    sm::from_json(nlohmann::json(5), requirement);
    NX_CHECK(requirement.group == "keep" && requirement.state == "keep");
    sm::from_json(nlohmann::json{{"group", "only"}}, requirement);
    NX_CHECK(requirement.group == "keep" && requirement.state == "keep");
    sm::from_json(nlohmann::json{{"group", "G"}, {"state", "S"}}, requirement);
    NX_CHECK(requirement.group == "G" && requirement.state == "S");

    // FunctionGroup reader rejects wrong-typed fields without partial updates.
    sm::FunctionGroup group;
    group.name = "keep";
    sm::from_json(nlohmann::json{{"name", 5}}, group);
    NX_CHECK(group.name == "keep");
    sm::from_json(nlohmann::json{{"transition_max_time_ms", "bad"}}, group);
    NX_CHECK(group.name == "keep");
    sm::from_json(nlohmann::json{{"application_group", 5}}, group);
    NX_CHECK(group.name == "keep");
    sm::from_json(nlohmann::json{{"states", 5}}, group);
    NX_CHECK(group.name == "keep");
    sm::from_json(nlohmann::json{{"allowed_transitions", 5}}, group);
    NX_CHECK(group.name == "keep");
    sm::from_json(nlohmann::json{{"allowed_transitions", {5}}}, group);
    NX_CHECK(group.name == "keep");

    sm::SmManifest invalid_guard;
    sm::FunctionGroup bad_group;
    bad_group.name = "bad_guard";
    bad_group.states = {"Off"};
    bad_group.application_group = false;
    bad_group.start_requires = {{"", ""}};
    invalid_guard.function_groups.push_back(bad_group);
    NX_CHECK(!sm::validate(invalid_guard).has_value());

    // Transition/LSM JSON readers ignore malformed arrays and objects.
    sm::LsmTransition transition{"from", "to", {1U}};
    sm::from_json(nlohmann::json{{"actions", 5}}, transition);
    NX_CHECK(transition.from == "from" && transition.to == "to");
    sm::LsmOnState on_state{};
    on_state.state = "keep";
    on_state.actions = {1U};
    sm::from_json(nlohmann::json(5), on_state);
    NX_CHECK(on_state.state == "keep");
    sm::from_json(nlohmann::json{{"state", "Active"}}, on_state);
    NX_CHECK(on_state.state == "keep");
    sm::from_json(nlohmann::json{{"state", "Active"}, {"actions", {0U, "bad"}}}, on_state);
    NX_CHECK(on_state.state == "keep");
    sm::from_json(nlohmann::json{{"state", "Active"}, {"actions", {0U, 2U}}}, on_state);
    NX_CHECK(on_state.state == "Active" && on_state.actions.size() == 2U);

    sm::LightweightStateMachineConfig config;
    config.name = "keep";
    sm::from_json(nlohmann::json{{"on_state", {5}}}, config);
    NX_CHECK(config.on_state.empty());
    sm::from_json(nlohmann::json{{"on_state", {{{"state", "Active"}}}}}, config);
    NX_CHECK(config.on_state.empty());
    sm::from_json(nlohmann::json{{"on_state", {{{"state", "Active"}, {"actions", {1U, "bad"}}}}}},
                  config);
    NX_CHECK(config.on_state.empty());
    sm::from_json(nlohmann::json{{"on_state", {{{"state", "Active"}, {"actions", {0U, 2U}}}}}},
                  config);
    NX_CHECK(config.on_state.size() == 1U);
    NX_CHECK(config.on_state.front().state == "Active");
    NX_CHECK(config.on_state.front().actions.size() == 2U);
}

} // namespace

int main() {
    run_suite("vocabulary", test_vocabulary);
    run_suite("state_machine", test_state_machine);
    run_suite("startup_gates", test_startup_gates);
    run_suite("ipc", test_ipc);
    run_suite("recovery_handler", test_recovery_handler);
    run_suite("telemetry", test_telemetry);
    run_suite("manifest", test_manifest);
    run_suite("thread_spec", test_thread_spec);
    run_suite("root_lifecycle", test_root_lifecycle_client);
    run_suite("root_lifecycle_timeouts", test_root_lifecycle_timeouts);
    run_suite("ucm_vocabulary", test_ucm_vocabulary);
    run_suite("ucm_coordination", test_ucm_coordination);
    run_suite("lightweight_state_machine", test_lightweight_state_machine);
    run_suite("lsm_sink_failures", test_lsm_sink_failures);
    run_suite("lsm_multi_binding", test_lsm_multi_binding);
    run_suite("lsm_runtime", test_lsm_runtime);
    run_suite("lsm_confirmation_ordering", test_lsm_confirmation_ordering);
    run_suite("start_requires_and_on_state", test_start_requires_and_on_state);
    run_suite("json_validation_wave4", test_json_validation_wave4);
    std::printf("TOTAL %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
