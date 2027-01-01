// Wiring tests for the nexigen-sm daemon main.cpp (specs sm/ipc, sm/manifest).
// The daemon translation unit is included under a renamed entry point so the
// production channel setup, TriggerIn/UCM dispatcher, recovery channels and
// preparation handshake are exercised without spawning a daemon process.
#include "../../tools/nexigen-sm/sm_options.hpp"
#include "../../tools/nexigen-sm/sm_state.hpp"

using namespace nexigen::tools::sm;

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>
#include "../support/com_raw_test_support.hpp"

namespace sm = nexigen::sm;
namespace com = nexigen::com;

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

sm::SmManifest make_wiring_manifest() {
    sm::SmManifest manifest;
    sm::FunctionGroup motion;
    motion.name = "motion_control";
    motion.states = {"Off", "Active", "SafeState"};
    motion.allowed_transitions = {
        {"Off", "Active"}, {"Active", "Off"}, {"Active", "SafeState"}, {"SafeState", "Active"}};
    motion.application_group = false;
    motion.transition_max_time_ms = 100;
    motion.preparation_timeout_ms = 30;
    manifest.function_groups.push_back(motion);
    manifest.requester_priorities = {{"app", 10}, {"diagnostics", 50}};
    manifest.metrics_flush_interval_ms = 1000;
    return manifest;
}

std::optional<nexigen::contracts::TransitionResult>
send_trigger_and_serve(Session& session, sm::StateManager& manager, sm::TransitionAudit& audit,
                       sm::SmMetrics& metrics, std::vector<PendingTransition>& pending,
                       std::uint64_t& next_request_id, sm::UpdateCoordinator* update,
                       sm::LsmRuntime* lsm, const char* group, const char* target,
                       const char* requester, Clock::time_point now) {
    const std::string trigger_service = channel_name(session, "SM/TriggerIn");
    const auto trigger_name = com::ServiceName::create(trigger_service.c_str());
    if (!trigger_name.has_value() || !session.node.has_value() ||
        !session.trigger_server.has_value() || !session.publication.has_value()) {
        return std::nullopt;
    }
    auto client =
        com::Client<nexigen::contracts::TriggerRequest,
                    nexigen::contracts::TriggerResponse>::create(*session.node, *trigger_name);
    if (!client.has_value()) {
        return std::nullopt;
    }
    nexigen::contracts::TriggerRequest request{};
    std::snprintf(request.function_group, sizeof(request.function_group), "%s", group);
    std::snprintf(request.target_state, sizeof(request.target_state), "%s", target);
    std::snprintf(request.requester_id, sizeof(request.requester_id), "%s", requester);
    auto pending_response = client->send(request);
    if (!pending_response.has_value()) {
        return std::nullopt;
    }
    for (int attempt = 0; attempt < 1000; ++attempt) {
        serve_one_request(*session.trigger_server, manager, *session.publication,
                          session.preparation ? &*session.preparation : nullptr, update, lsm, audit,
                          metrics, pending, next_request_id++, now);
        const auto received = pending_response->receive();
        if (!received.has_value()) {
            return std::nullopt;
        }
        if (received->has_value()) {
            return (**received).result;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return std::nullopt;
}

bool open_scoped_transport(Session& session, const std::string& run_id) {
    auto scope = com::RunScope::create(run_id);
    NX_CHECK(scope.has_value());
    if (!scope.has_value()) {
        return false;
    }
    session.run_scope.emplace(std::move(*scope));
    NX_CHECK(open_transport(session));
    return session.node.has_value();
}

bool open_state_wiring(Session& session, sm::StateManager& manager, const sm::SmManifest& manifest,
                       const std::string& run_id) {
    if (!open_scoped_transport(session, run_id)) {
        return false;
    }
    NX_CHECK(open_state_channels(session, manager, manifest));
    return session.node.has_value() && session.publication.has_value() &&
           session.trigger_server.has_value();
}

bool open_control_wiring(Session& session, const sm::SmManifest& manifest,
                         const std::string& run_id) {
    if (!open_scoped_transport(session, run_id)) {
        return false;
    }
    open_control_channels(session, manifest);
    return true;
}

bool check_trigger_services(com::Node& node, const std::string& trigger_service) {
    static_cast<void>(node);
    const auto scoped_trigger = com::ServiceName::create(trigger_service.c_str());
    NX_CHECK(scoped_trigger.has_value());
    if (!scoped_trigger.has_value()) {
        return false;
    }
    const auto scoped_trigger_open =
        com::raw_test_support::raw_node()
            .service_builder(com::raw_test_support::raw_service_name(*scoped_trigger))
            .request_response<nexigen::contracts::TriggerRequest,
                              nexigen::contracts::TriggerResponse>()
            .open();
    NX_CHECK(scoped_trigger_open.has_value());
    const auto legacy_trigger = com::ServiceName::create("Nexigen/SM/TriggerIn");
    NX_CHECK(legacy_trigger.has_value());
    if (legacy_trigger.has_value()) {
        const auto legacy_trigger_open =
            com::raw_test_support::raw_node()
                .service_builder(com::raw_test_support::raw_service_name(*legacy_trigger))
                .request_response<nexigen::contracts::TriggerRequest,
                                  nexigen::contracts::TriggerResponse>()
                .open();
        // @scenario sm/ipc#TriggerIn has no unscoped fallback
        NX_CHECK(!legacy_trigger_open.has_value());
    }
    return true;
}

std::optional<com::ServiceName> check_preparation_services(com::Node& node,
                                                           const std::string& prep_service) {
    static_cast<void>(node);
    const auto scoped_prep = com::ServiceName::create(prep_service.c_str());
    NX_CHECK(scoped_prep.has_value());
    if (!scoped_prep.has_value()) {
        return std::nullopt;
    }
    const auto scoped_prep_open =
        com::raw_test_support::raw_node()
            .service_builder(com::raw_test_support::raw_service_name(*scoped_prep))
            .publish_subscribe<sm::TransitionPreparationPayload>()
            .open();
    NX_CHECK(scoped_prep_open.has_value());
    const auto legacy_prep = com::ServiceName::create("Nexigen/SM/Preparation");
    NX_CHECK(legacy_prep.has_value());
    if (legacy_prep.has_value()) {
        const auto legacy_prep_open =
            com::raw_test_support::raw_node()
                .service_builder(com::raw_test_support::raw_service_name(*legacy_prep))
                .publish_subscribe<sm::TransitionPreparationPayload>()
                .open();
        // @scenario sm/ipc#Legacy preparation service is removed
        NX_CHECK(!legacy_prep_open.has_value());
    }
    return *scoped_prep;
}

std::optional<com::Subscriber<sm::TransitionPreparationPayload>>
open_preparation_subscriber(com::Node& node, const std::optional<com::ServiceName>& scoped_prep) {
    std::optional<com::Subscriber<sm::TransitionPreparationPayload>> out;
    if (!scoped_prep.has_value()) {
        return out;
    }
    auto created = com::Subscriber<sm::TransitionPreparationPayload>::create(node, *scoped_prep);
    NX_CHECK(created.has_value());
    if (created.has_value()) {
        out.emplace(std::move(*created));
    }
    return out;
}

bool wait_for_preparation(
    std::optional<com::Subscriber<sm::TransitionPreparationPayload>>& subscriber) {
    bool prep_seen = false;
    if (!subscriber.has_value()) {
        return false;
    }
    for (int attempt = 0; attempt < 200 && !prep_seen; ++attempt) {
        auto received = subscriber->receive();
        NX_CHECK(received.has_value());
        if (received && received->has_value()) {
            prep_seen = std::string_view((*received)->payload().target_state) == "Active";
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    return prep_seen;
}

bool check_ucm_services(com::Node& node, const std::string& ucm_service,
                        std::optional<com::ServiceName>& scoped_ucm) {
    static_cast<void>(node);
    const auto scoped_ucm_result = com::ServiceName::create(ucm_service.c_str());
    NX_CHECK(scoped_ucm_result.has_value());
    if (!scoped_ucm_result.has_value()) {
        return false;
    }
    scoped_ucm = *scoped_ucm_result;
    const auto scoped_ucm_open =
        com::raw_test_support::raw_node()
            .service_builder(com::raw_test_support::raw_service_name(*scoped_ucm))
            .request_response<sm::UpdateRequest, sm::UpdateResponse>()
            .open();
    NX_CHECK(scoped_ucm_open.has_value());
    const auto legacy_ucm = com::ServiceName::create("Nexigen/UCM/UpdateRequest");
    NX_CHECK(legacy_ucm.has_value());
    if (legacy_ucm.has_value()) {
        const auto legacy_ucm_open =
            com::raw_test_support::raw_node()
                .service_builder(com::raw_test_support::raw_service_name(*legacy_ucm))
                .request_response<sm::UpdateRequest, sm::UpdateResponse>()
                .open();
        // @scenario sm/ipc#Legacy UCM service is not opened
        NX_CHECK(!legacy_ucm_open.has_value());
    }
    return true;
}

void serve_ucm_request(Session& session, sm::StateManager& manager,
                       sm::UpdateCoordinator& coordinator, const com::ServiceName& scoped_ucm) {
    auto client =
        com::Client<sm::UpdateRequest, sm::UpdateResponse>::create(*session.node, scoped_ucm);
    NX_CHECK(client.has_value());
    if (!client.has_value()) {
        return;
    }
    sm::UpdateRequest request{};
    std::snprintf(request.function_group, sizeof(request.function_group), "%s", "ucm_group");
    std::snprintf(request.update_id, sizeof(request.update_id), "%s", "u1");
    request.action = sm::UpdateAction::Start;
    auto pending_response = client->send(request);
    NX_CHECK(pending_response.has_value());
    std::optional<sm::UpdateResponse> response;
    if (pending_response.has_value()) {
        for (int attempt = 0; attempt < 1000 && !response.has_value(); ++attempt) {
            const auto served = coordinator.serve_once(*session.update_server);
            NX_CHECK(served.has_value());
            const auto received = pending_response->receive();
            if (received.has_value() && received->has_value()) {
                response = **received;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    // @scenario sm/ipc#UCM request is served
    NX_CHECK(response.has_value());
    if (response.has_value()) {
        NX_CHECK(response->result == sm::UpdateResult::Accepted);
    }
    const std::size_t ucm_index = manager.find_group_index("ucm_group");
    NX_CHECK(ucm_index != static_cast<std::size_t>(-1));
    NX_CHECK(manager.state(ucm_index) == "Update");
    NX_CHECK(coordinator.locked(ucm_index));
}

struct EmCommandRecorder {
    std::optional<com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>>
        server;
    std::atomic<bool> stop{false};
    std::mutex mutex;
    std::vector<std::string> commands;
    std::thread thread;

    ~EmCommandRecorder() { close(); }

    bool start(com::Node& node, const std::string& service) {
        static_cast<void>(node);
        const auto name = com::ServiceName::create(service.c_str());
        NX_CHECK(name.has_value());
        if (!name.has_value()) {
            return false;
        }
        auto created =
            com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                node, *name);
        NX_CHECK(created.has_value());
        if (!created.has_value()) {
            return false;
        }
        server.emplace(std::move(*created));
        thread = std::thread([this] { serve(); });
        return true;
    }

    void serve() {
        while (!stop.load(std::memory_order_acquire)) {
            auto request = server->receive();
            if (request && request->has_value()) {
                const auto& payload = (*request)->payload();
                {
                    const std::lock_guard<std::mutex> lock(mutex);
                    commands.push_back(std::string(payload.function_group) + ":" +
                                       std::string(payload.target_state) + ":" +
                                       std::string(payload.requester_id));
                }
                static_cast<void>((*request)->send_copy(
                    nexigen::contracts::StateAck{1U, nexigen::contracts::StateResult::Success}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    void close() {
        stop.store(true, std::memory_order_release);
        if (thread.joinable()) {
            thread.join();
        }
    }

    bool empty() {
        const std::lock_guard<std::mutex> lock(mutex);
        return commands.empty();
    }

    std::size_t size() {
        const std::lock_guard<std::mutex> lock(mutex);
        return commands.size();
    }

    std::string at(std::size_t index) {
        const std::lock_guard<std::mutex> lock(mutex);
        return commands[index];
    }

    bool wait_command(const std::string& expected, std::size_t index = 0) {
        for (int attempt = 0; attempt < 200; ++attempt) {
            {
                const std::lock_guard<std::mutex> lock(mutex);
                if (commands.size() > index && commands[index] == expected) {
                    return true;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }
};

struct RecoveryNames {
    std::optional<com::ServiceName> recovery;
    std::optional<com::ServiceName> event;
    std::optional<com::ServiceName> ack;
    std::optional<com::ServiceName> ack_event;
};

struct RecoveryEndpoints {
    std::optional<com::Publisher<nexigen::contracts::RecoveryNotification>> notifier;
    std::optional<com::EventNotifier> event_notifier;
    std::optional<com::Subscriber<nexigen::contracts::RecoveryAck>> ack_subscriber;
    std::optional<com::EventListener> ack_event_listener;
};

bool create_recovery_names(const std::string& recovery_service,
                           const std::string& recovery_event_service,
                           const std::string& ack_service, const std::string& ack_event_service,
                           RecoveryNames& names) {
    auto recovery = com::ServiceName::create(recovery_service.c_str());
    auto event = com::ServiceName::create(recovery_event_service.c_str());
    auto ack = com::ServiceName::create(ack_service.c_str());
    auto ack_event = com::ServiceName::create(ack_event_service.c_str());
    // @scenario sm/ipc#SM recovery pair is run-scoped
    NX_CHECK(recovery.has_value() && event.has_value() && ack.has_value() && ack_event.has_value());
    if (!recovery.has_value() || !event.has_value() || !ack.has_value() || !ack_event.has_value()) {
        return false;
    }
    names.recovery.emplace(std::move(*recovery));
    names.event.emplace(std::move(*event));
    names.ack.emplace(std::move(*ack));
    names.ack_event.emplace(std::move(*ack_event));
    return true;
}

void check_recovery_scoped_opens(com::Node& node, const RecoveryNames& names) {
    static_cast<void>(node);
    NX_CHECK(com::raw_test_support::raw_node()
                 .service_builder(com::raw_test_support::raw_service_name(*names.recovery))
                 .publish_subscribe<nexigen::contracts::RecoveryNotification>()
                 .open()
                 .has_value());
    NX_CHECK(com::raw_test_support::raw_node()
                 .service_builder(com::raw_test_support::raw_service_name(*names.event))
                 .event()
                 .open()
                 .has_value());
    NX_CHECK(com::raw_test_support::raw_node()
                 .service_builder(com::raw_test_support::raw_service_name(*names.ack))
                 .publish_subscribe<nexigen::contracts::RecoveryAck>()
                 .open()
                 .has_value());
    NX_CHECK(com::raw_test_support::raw_node()
                 .service_builder(com::raw_test_support::raw_service_name(*names.ack_event))
                 .event()
                 .open()
                 .has_value());
}

void check_no_unscoped_recovery(com::Node& node) {
    static_cast<void>(node);
    // @scenario sm/ipc#No unscoped recovery pair is created
    for (const char* legacy_name : {"Nexigen/SM/Recovery", "Nexigen/SM/RecoveryEvent",
                                    "Nexigen/SM/RecoveryAck", "Nexigen/SM/RecoveryAckEvent"}) {
        const auto legacy = com::ServiceName::create(legacy_name);
        NX_CHECK(legacy.has_value());
        if (!legacy.has_value()) {
            continue;
        }
        const std::string_view text(legacy_name);
        const bool is_event = text.find("Event") != std::string_view::npos;
        if (is_event) {
            NX_CHECK(!com::raw_test_support::raw_node()
                          .service_builder(com::raw_test_support::raw_service_name(*legacy))
                          .event()
                          .open()
                          .has_value());
        } else {
            NX_CHECK(!com::raw_test_support::raw_node()
                          .service_builder(com::raw_test_support::raw_service_name(*legacy))
                          .publish_subscribe<nexigen::contracts::RecoveryNotification>()
                          .open()
                          .has_value());
            NX_CHECK(!com::raw_test_support::raw_node()
                          .service_builder(com::raw_test_support::raw_service_name(*legacy))
                          .publish_subscribe<nexigen::contracts::RecoveryAck>()
                          .open()
                          .has_value());
        }
    }
}

bool open_recovery_endpoints(com::Node& node, const RecoveryNames& names,
                             RecoveryEndpoints& endpoints) {
    auto notifier =
        com::Publisher<nexigen::contracts::RecoveryNotification>::create(node, *names.recovery);
    auto event_notifier = com::EventNotifier::create(node, *names.event);
    auto ack_subscriber =
        com::Subscriber<nexigen::contracts::RecoveryAck>::create(node, *names.ack);
    auto ack_listener = com::EventListener::create(node, *names.ack_event);
    NX_CHECK(notifier.has_value() && event_notifier.has_value() && ack_subscriber.has_value() &&
             ack_listener.has_value());
    if (!notifier.has_value() || !event_notifier.has_value() || !ack_subscriber.has_value() ||
        !ack_listener.has_value()) {
        return false;
    }
    endpoints.notifier.emplace(std::move(*notifier));
    endpoints.event_notifier.emplace(std::move(*event_notifier));
    endpoints.ack_subscriber.emplace(std::move(*ack_subscriber));
    endpoints.ack_event_listener.emplace(std::move(*ack_listener));
    return true;
}

bool open_recovery_no_subscriber_endpoints(com::Node& node, const RecoveryNames& names,
                                           RecoveryEndpoints& endpoints) {
    auto notifier =
        com::Publisher<nexigen::contracts::RecoveryNotification>::create(node, *names.recovery);
    auto event_notifier = com::EventNotifier::create(node, *names.event);
    auto ack_listener = com::EventListener::create(node, *names.ack_event);
    NX_CHECK(notifier.has_value() && event_notifier.has_value() && ack_listener.has_value());
    if (!notifier.has_value() || !event_notifier.has_value() || !ack_listener.has_value()) {
        return false;
    }
    endpoints.notifier.emplace(std::move(*notifier));
    endpoints.event_notifier.emplace(std::move(*event_notifier));
    endpoints.ack_event_listener.emplace(std::move(*ack_listener));
    return true;
}

void publish_recovery_fault(RecoveryEndpoints& endpoints, sm::RecoveryHandler& handler,
                            std::uint64_t request_id) {
    nexigen::contracts::RecoveryNotification fault{};
    fault.request_id = request_id;
    std::snprintf(fault.function_group, sizeof(fault.function_group), "%s", "motion_control");
    NX_CHECK(endpoints.notifier->send_copy(fault).has_value());
    NX_CHECK(endpoints.event_notifier->notify().has_value());
    handler.handle_pending();
}

std::optional<nexigen::contracts::RecoveryAck> wait_recovery_ack(RecoveryEndpoints& endpoints) {
    std::optional<nexigen::contracts::RecoveryAck> ack_value;
    for (int attempt = 0; attempt < 200 && !ack_value.has_value(); ++attempt) {
        auto received = endpoints.ack_subscriber->receive();
        NX_CHECK(received.has_value());
        if (received && received->has_value()) {
            ack_value = (*received)->payload();
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return ack_value;
}

std::uint64_t wait_recovery_ack_events(RecoveryEndpoints& endpoints) {
    std::uint64_t ack_events = 0U;
    for (int attempt = 0; attempt < 200 && ack_events == 0U; ++attempt) {
        const auto drained =
            endpoints.ack_event_listener->try_wait([&](com::EventId) { ++ack_events; });
        NX_CHECK(drained.has_value());
        if (ack_events == 0U) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    return ack_events;
}

void test_ipc_scoped_channels() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    sm::SmManifest manifest = make_wiring_manifest();
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result.has_value()) {
        return;
    }
    sm::StateManager& manager = *manager_result;
    Session session;
    if (!open_state_wiring(session, manager, manifest, "sm-ipc-scoped-" + suffix)) {
        return;
    }
    open_control_channels(session, manifest);

    if (!check_trigger_services(*session.node, channel_name(session, "SM/TriggerIn"))) {
        return;
    }
    const auto scoped_prep =
        check_preparation_services(*session.node, channel_name(session, "SM/Preparation"));
    auto prep_subscriber = open_preparation_subscriber(*session.node, scoped_prep);

    const std::string audit_path = "/tmp/opencode/sm_ipc_audit_" + suffix + ".log";
    sm::TransitionAudit audit(audit_path);
    sm::SmMetrics metrics;
    std::vector<PendingTransition> pending;
    std::uint64_t next_request_id = 1U;
    const auto now = Clock::now();
    const auto result =
        send_trigger_and_serve(session, manager, audit, metrics, pending, next_request_id, nullptr,
                               nullptr, "motion_control", "Active", "app", now);
    // @scenario sm/ipc#Application requests a mode change
    NX_CHECK(result.has_value());
    if (result.has_value()) {
        NX_CHECK(*result == nexigen::contracts::TransitionResult::Success);
    }
    NX_CHECK(manager.state(0) == "Active");

    const bool prep_seen = wait_for_preparation(prep_subscriber);
    // @scenario sm/ipc#Services acknowledge before the switch
    NX_CHECK(prep_seen);
}

void test_ipc_ucm_scoped_service() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    sm::SmManifest manifest;
    sm::FunctionGroup ucm_group;
    ucm_group.name = "ucm_group";
    ucm_group.states = {"Off", "Run", "Update"};
    ucm_group.allowed_transitions = {{"Off", "Run"}, {"Run", "Off"}, {"Run", "Update"}};
    ucm_group.application_group = true;
    ucm_group.transition_max_time_ms = 100;
    manifest.function_groups.push_back(ucm_group);
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result.has_value()) {
        return;
    }
    sm::StateManager& manager = *manager_result;
    NX_CHECK(manager.begin_startup());
    NX_CHECK(manager.advance_startup());
    NX_CHECK(manager.confirm_startup_step());

    Session session;
    if (!open_control_wiring(session, manifest, "sm-ipc-ucm-" + suffix)) {
        return;
    }
    if (!session.em_client.has_value()) {
        return;
    }
    EmCommandRecorder em;
    if (!em.start(*session.node, channel_name(session, "EM/StateCommand"))) {
        return;
    }

    auto coordinator = open_update_coordinator(session, manager, Options{});
    NX_CHECK(coordinator.has_value());
    if (!coordinator.has_value()) {
        return;
    }
    std::optional<com::ServiceName> scoped_ucm;
    if (!check_ucm_services(*session.node, channel_name(session, "UCM/UpdateRequest"),
                            scoped_ucm)) {
        return;
    }
    if (scoped_ucm.has_value() && session.update_server.has_value()) {
        serve_ucm_request(session, manager, *coordinator, *scoped_ucm);
    }
}

void test_ipc_lsm_arbitration_and_unbound() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    sm::SmManifest manifest;
    sm::FunctionGroup lsm_group;
    lsm_group.name = "lsm_group";
    lsm_group.states = {"Off", "Active", "Fallback"};
    lsm_group.allowed_transitions = {{"Off", "Active"}, {"Active", "Fallback"}};
    lsm_group.application_group = false;
    lsm_group.transition_max_time_ms = 200;
    sm::FunctionGroup plain_group;
    plain_group.name = "plain_group";
    plain_group.states = {"Off", "Active"};
    plain_group.allowed_transitions = {{"Off", "Active"}};
    plain_group.application_group = false;
    plain_group.transition_max_time_ms = 200;
    manifest.function_groups = {lsm_group, plain_group};
    sm::LightweightStateMachineConfig config;
    config.name = "lsm_machine";
    config.function_group = "lsm_group";
    config.states = {"Off", "Active", "Fallback"};
    config.initial_state = "Off";
    config.actions = {{sm::LsmActionType::RequestFunctionGroupState, "lsm_group", "Active"}};
    config.transitions = {{"Off", "Active", {0U}}};
    manifest.state_machines = {config};
    manifest.requester_priorities = {{"app", 10}};
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result.has_value()) {
        return;
    }
    sm::StateManager& manager = *manager_result;

    Session session;
    if (!open_state_wiring(session, manager, manifest, "sm-ipc-lsm-" + suffix)) {
        return;
    }
    open_control_channels(session, manifest);
    if (!session.em_client.has_value()) {
        return;
    }
    EmCommandRecorder em;
    if (!em.start(*session.node, channel_name(session, "EM/StateCommand"))) {
        return;
    }

    auto lsm_result = open_lsm_runtime(manifest, manager, session);
    NX_CHECK(lsm_result.has_value());
    if (!lsm_result.has_value()) {
        return;
    }
    sm::LsmRuntime& lsm = **lsm_result;
    const std::string audit_path = "/tmp/opencode/sm_ipc_lsm_audit_" + suffix + ".log";
    sm::TransitionAudit audit(audit_path);
    sm::SmMetrics metrics;
    std::vector<PendingTransition> pending;
    std::uint64_t next_request_id = 1U;
    const auto now = Clock::now();
    const auto lsm_result_value =
        send_trigger_and_serve(session, manager, audit, metrics, pending, next_request_id, nullptr,
                               &lsm, "lsm_group", "Active", "app", now);
    // @scenario sm/ipc#LSM runs in the arbitration loop
    NX_CHECK(lsm_result_value.has_value());
    if (lsm_result_value.has_value()) {
        NX_CHECK(*lsm_result_value == nexigen::contracts::TransitionResult::Success);
    }
    const std::size_t lsm_index = manager.find_group_index("lsm_group");
    NX_CHECK(manager.state(lsm_index) == "Active");
    NX_CHECK(em.wait_command("lsm_group:Active:app"));

    const auto plain_result_value =
        send_trigger_and_serve(session, manager, audit, metrics, pending, next_request_id, nullptr,
                               &lsm, "plain_group", "Active", "app", now);
    // @scenario sm/ipc#No binding keeps the existing service
    NX_CHECK(plain_result_value.has_value());
    if (plain_result_value.has_value()) {
        NX_CHECK(*plain_result_value == nexigen::contracts::TransitionResult::Success);
    }
    const std::size_t plain_index = manager.find_group_index("plain_group");
    NX_CHECK(manager.state(plain_index) == "Active");
}

void test_ipc_recovery_scoped_ack() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    sm::SmManifest manifest = make_wiring_manifest();
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result.has_value()) {
        return;
    }
    sm::StateManager& manager = *manager_result;
    Session session;
    if (!open_state_wiring(session, manager, manifest, "sm-ipc-recovery-" + suffix)) {
        return;
    }
    if (!session.recovery.has_value() || !session.node.has_value()) {
        return;
    }
    RecoveryNames names;
    if (!create_recovery_names(channel_name(session, "SM/Recovery"),
                               channel_name(session, "SM/RecoveryEvent"),
                               channel_name(session, "SM/RecoveryAck"),
                               channel_name(session, "SM/RecoveryAckEvent"), names)) {
        return;
    }
    check_recovery_scoped_opens(*session.node, names);
    check_no_unscoped_recovery(*session.node);
    RecoveryEndpoints endpoints;
    if (!open_recovery_endpoints(*session.node, names, endpoints)) {
        return;
    }
    publish_recovery_fault(endpoints, *session.recovery, 77U);
    const auto ack_value = wait_recovery_ack(endpoints);
    const auto ack_events = wait_recovery_ack_events(endpoints);
    // @scenario sm/ipc#Acknowledgement reaches the PHM daemon
    NX_CHECK(ack_value.has_value());
    if (ack_value.has_value()) {
        NX_CHECK(ack_value->request_id == 77U);
        NX_CHECK(ack_value->outcome == nexigen::contracts::RecoveryOutcome::Rejected);
        NX_CHECK(ack_value->reason == nexigen::contracts::RecoveryReason::EmUnavailable);
    }
    NX_CHECK(ack_events > 0U);
    NX_CHECK(manager.state(0) == "SafeState");
}

void test_ipc_recovery_no_subscriber() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    sm::SmManifest manifest = make_wiring_manifest();
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result.has_value()) {
        return;
    }
    sm::StateManager& manager = *manager_result;
    Session session;
    if (!open_state_wiring(session, manager, manifest, "sm-ipc-nosub-" + suffix)) {
        return;
    }
    if (!session.recovery.has_value() || !session.node.has_value()) {
        return;
    }
    const auto recovery = com::ServiceName::create(channel_name(session, "SM/Recovery").c_str());
    const auto recovery_event =
        com::ServiceName::create(channel_name(session, "SM/RecoveryEvent").c_str());
    const auto ack_event =
        com::ServiceName::create(channel_name(session, "SM/RecoveryAckEvent").c_str());
    NX_CHECK(recovery.has_value() && recovery_event.has_value() && ack_event.has_value());
    if (!recovery.has_value() || !recovery_event.has_value() || !ack_event.has_value()) {
        return;
    }
    RecoveryNames names;
    names.recovery.emplace(*recovery);
    names.event.emplace(*recovery_event);
    names.ack_event.emplace(*ack_event);
    RecoveryEndpoints endpoints;
    if (!open_recovery_no_subscriber_endpoints(*session.node, names, endpoints)) {
        return;
    }
    publish_recovery_fault(endpoints, *session.recovery, 78U);
    const auto ack_events = wait_recovery_ack_events(endpoints);
    // @scenario sm/ipc#No PHM subscriber is harmless
    NX_CHECK(ack_events > 0U);
    NX_CHECK(manager.state(0) == "SafeState");
    NX_CHECK(session.recovery->last_ack().request_id == 78U);
    NX_CHECK(manager.request_transition(0, "Active", "app") ==
             nexigen::contracts::TransitionResult::Success);
    NX_CHECK(manager.state(0) == "Active");
}

void test_ipc_health_scoped() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    sm::SmManifest manifest = make_wiring_manifest();
    Session session;
    if (!open_control_wiring(session, manifest, "sm-ipc-health-" + suffix)) {
        return;
    }
    NX_CHECK(session.health.has_value());
    if (!session.health.has_value()) {
        return;
    }
    const std::string health_service = channel_name(session, "SM/Health");
    const auto scoped_health = com::ServiceName::create(health_service.c_str());
    NX_CHECK(scoped_health.has_value());
    if (!scoped_health.has_value()) {
        return;
    }
    NX_CHECK(com::raw_test_support::raw_node()
                 .service_builder(com::raw_test_support::raw_service_name(*scoped_health))
                 .event()
                 .open()
                 .has_value());
    const auto legacy_health = com::ServiceName::create("Nexigen/SM/Health");
    NX_CHECK(legacy_health.has_value());
    if (legacy_health.has_value()) {
        NX_CHECK(!com::raw_test_support::raw_node()
                      .service_builder(com::raw_test_support::raw_service_name(*legacy_health))
                      .event()
                      .open()
                      .has_value());
    }
    auto listener = com::EventListener::create(*session.node, *scoped_health);
    NX_CHECK(listener.has_value());
    if (!listener.has_value()) {
        return;
    }
    NX_CHECK(session.health->emit(1U).has_value());
    std::uint64_t events = 0U;
    for (int attempt = 0; attempt < 200 && events == 0U; ++attempt) {
        const auto drained = listener->try_wait([&](com::EventId id) {
            if (id.as_value() == 1U) {
                ++events;
            }
        });
        NX_CHECK(drained.has_value());
        if (events == 0U) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    // @scenario sm/ipc#SM health channel is run-scoped
    NX_CHECK(events > 0U);
}

void test_ipc_prepare_timeout_forces_switch() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    sm::SmManifest manifest = make_wiring_manifest();
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result.has_value()) {
        return;
    }
    sm::StateManager& manager = *manager_result;
    Session session;
    if (!open_state_wiring(session, manager, manifest, "sm-ipc-prep-" + suffix)) {
        return;
    }
    open_control_channels(session, manifest);
    if (!session.em_client.has_value() || !session.em_emergency_client.has_value()) {
        return;
    }
    EmCommandRecorder em;
    if (!em.start(*session.node, channel_name(session, "EM/StateCommand"))) {
        return;
    }
    const std::string audit_path = "/tmp/opencode/sm_ipc_prep_audit_" + suffix + ".log";
    sm::TransitionAudit audit(audit_path);
    sm::SmMetrics metrics;
    std::vector<PendingTransition> pending;
    std::uint64_t next_request_id = 1U;
    const auto t0 = Clock::now();
    const auto result =
        send_trigger_and_serve(session, manager, audit, metrics, pending, next_request_id, nullptr,
                               nullptr, "motion_control", "Active", "app", t0);
    NX_CHECK(result.has_value());
    if (result.has_value()) {
        NX_CHECK(*result == nexigen::contracts::TransitionResult::Success);
    }
    NX_CHECK(pending.size() == 1U);
    drive_pending(manager, *session.em_client, *session.em_emergency_client, audit, metrics,
                  pending, t0 + std::chrono::milliseconds(10));
    NX_CHECK(em.empty());
    NX_CHECK(pending.size() == 1U);
    drive_pending(manager, *session.em_client, *session.em_emergency_client, audit, metrics,
                  pending, t0 + std::chrono::milliseconds(100));
    // @scenario sm/ipc#Timeout forces the switch
    NX_CHECK(pending.empty());
    NX_CHECK(em.size() == 1U);
    if (em.size() == 1U) {
        NX_CHECK(em.at(0) == "motion_control:Active:app");
    }
}

} // namespace

void run_ipc_wiring_tests(int& checks, int& failures) {
    g_checks = 0;
    g_failures = 0;
    run_suite("ipc_scoped_channels", test_ipc_scoped_channels);
    run_suite("ipc_ucm_scoped", test_ipc_ucm_scoped_service);
    run_suite("ipc_lsm_wiring", test_ipc_lsm_arbitration_and_unbound);
    run_suite("ipc_recovery_scoped", test_ipc_recovery_scoped_ack);
    run_suite("ipc_recovery_no_subscriber", test_ipc_recovery_no_subscriber);
    run_suite("ipc_health_scoped", test_ipc_health_scoped);
    run_suite("ipc_prepare_timeout", test_ipc_prepare_timeout_forces_switch);
    checks += g_checks;
    failures += g_failures;
}
