// Daemon wiring tests for the state-machine lifecycle path (spec
// sm/state-machine): startup failure abort, standalone synchronous fallback,
// and pending-transition cancellation in the arbitration driver.
#include "../../tools/nexigen-sm/sm_options.hpp"
#include "../../tools/nexigen-sm/sm_state.hpp"

using namespace nexigen::tools::sm;

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "sm_test_support.hpp"

namespace {

sm::SmManifest make_lifecycle_manifest() {
    sm::SmManifest manifest;
    sm::FunctionGroup group;
    group.name = "FG";
    group.states = {"Off", "Active", "SafeState"};
    group.allowed_transitions = {
        {"Off", "Active"},
        {"Active", "SafeState"},
        {"SafeState", "Active"},
    };
    group.application_group = false;
    group.transition_max_time_ms = 100;
    manifest.function_groups.push_back(group);
    manifest.startup_timeout_ms = 100;
    return manifest;
}

class ScopedRunEnv {
public:
    explicit ScopedRunEnv(std::string value) : owned_(std::move(value)) {
        const char* current = std::getenv("NEXIGEN_RUN_ID");
        if (current != nullptr) {
            had_previous_ = true;
            previous_ = current;
        }
        ::setenv("NEXIGEN_RUN_ID", owned_.c_str(), 1);
    }
    ~ScopedRunEnv() {
        if (had_previous_) {
            ::setenv("NEXIGEN_RUN_ID", previous_.c_str(), 1);
        } else {
            ::unsetenv("NEXIGEN_RUN_ID");
        }
    }
    ScopedRunEnv(const ScopedRunEnv&) = delete;
    ScopedRunEnv& operator=(const ScopedRunEnv&) = delete;

private:
    std::string owned_;
    std::string previous_;
    bool had_previous_{false};
};

struct RootLifecycleTestServers {
    std::optional<
        com::Server<std::monostate, nexigen::contracts::InitialRootStateTransitionResultResponse>>
        query_server;
    std::optional<com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>>
        command_server;
    std::atomic<bool> stop{false};
    std::thread thread;

    ~RootLifecycleTestServers() { close(); }

    void serve(nexigen::contracts::StateResult query_result,
               nexigen::contracts::StateResult command_result) {
        while (!stop.load(std::memory_order_acquire)) {
            auto query = query_server->receive();
            if (query && query->has_value()) {
                static_cast<void>((*query)->send_copy(
                    nexigen::contracts::InitialRootStateTransitionResultResponse{query_result}));
            }
            auto command = command_server->receive();
            if (command && command->has_value()) {
                static_cast<void>(
                    (*command)->send_copy(nexigen::contracts::StateAck{1U, command_result}));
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
};

bool open_answering_lifecycle_servers(RootLifecycleTestServers& servers, com::Node& node,
                                      const std::string& run_id,
                                      nexigen::contracts::StateResult query_result,
                                      nexigen::contracts::StateResult command_result) {
    const auto query_name = com::ServiceName::create(
        ("Nexigen/" + run_id + "/EM/InitialRootStateTransitionResult").c_str());
    NX_CHECK(query_name.has_value());
    const auto command_name =
        com::ServiceName::create(("Nexigen/" + run_id + "/EM/StateCommand").c_str());
    NX_CHECK(command_name.has_value());
    if (!query_name.has_value() || !command_name.has_value()) {
        return false;
    }
    auto query_server =
        com::Server<std::monostate, nexigen::contracts::InitialRootStateTransitionResultResponse>::
            create(*&node, *query_name);
    auto command_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            node, *command_name);
    NX_CHECK(query_server.has_value() && command_server.has_value());
    if (!query_server.has_value() || !command_server.has_value()) {
        return false;
    }
    servers.query_server.emplace(std::move(*query_server));
    servers.command_server.emplace(std::move(*command_server));
    servers.thread = std::thread(
        [&servers, query_result, command_result] { servers.serve(query_result, command_result); });
    return true;
}

bool open_silent_lifecycle_servers(RootLifecycleTestServers& servers, com::Node& node,
                                   const std::string& run_id) {
    const auto query_name = com::ServiceName::create(
        ("Nexigen/" + run_id + "/EM/InitialRootStateTransitionResult").c_str());
    NX_CHECK(query_name.has_value());
    const auto command_name =
        com::ServiceName::create(("Nexigen/" + run_id + "/EM/StateCommand").c_str());
    NX_CHECK(command_name.has_value());
    if (!query_name.has_value() || !command_name.has_value()) {
        return false;
    }
    auto query_server =
        com::Server<std::monostate, nexigen::contracts::InitialRootStateTransitionResultResponse>::
            create(node, *query_name);
    NX_CHECK(query_server.has_value());
    auto command_server =
        com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
            node, *command_name);
    NX_CHECK(command_server.has_value());
    if (!query_server.has_value() || !command_server.has_value()) {
        return false;
    }
    servers.query_server.emplace(std::move(*query_server));
    servers.command_server.emplace(std::move(*command_server));
    return true;
}

void run_initial_startup_failure_case(const std::string& suffix) {
    const std::string run_id = "sm-startup-fail-" + suffix;
    ScopedRunEnv env(run_id);
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    RootLifecycleTestServers servers;
    if (!open_answering_lifecycle_servers(servers, *node, run_id,
                                          nexigen::contracts::StateResult::OperationFailed,
                                          nexigen::contracts::StateResult::Success)) {
        return;
    }
    sm::SmManifest manifest = make_lifecycle_manifest();
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result.has_value()) {
        return;
    }
    NX_CHECK(manager_result->begin_startup());
    auto lifecycle = sm::RootLifecycleClient::create(*node, "sm_startup_fail");
    NX_CHECK(lifecycle.has_value());
    if (!lifecycle.has_value()) {
        return;
    }
    nexigen::sm_telemetry_detail::SmTelemetry telemetry;
    // @scenario sm/state-machine#Startup failure aborts visibly
    NX_CHECK(advance_platform_startup(*manager_result, manifest, &*lifecycle, telemetry) == 1);
    NX_CHECK(manager_result->root_fg() == sm::RootFG::Startup);
}

void run_verify_failure_case(const std::string& suffix) {
    const std::string run_id = "sm-verify-fail-" + suffix;
    ScopedRunEnv env(run_id);
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    RootLifecycleTestServers servers;
    if (!open_answering_lifecycle_servers(servers, *node, run_id,
                                          nexigen::contracts::StateResult::Success,
                                          nexigen::contracts::StateResult::OperationFailed)) {
        return;
    }
    sm::SmManifest manifest = make_lifecycle_manifest();
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result.has_value()) {
        return;
    }
    NX_CHECK(manager_result->begin_startup());
    auto lifecycle = sm::RootLifecycleClient::create(*node, "sm_verify_fail");
    NX_CHECK(lifecycle.has_value());
    if (!lifecycle.has_value()) {
        return;
    }
    nexigen::sm_telemetry_detail::SmTelemetry telemetry;
    // Verify failure shares the same abort path.
    NX_CHECK(advance_platform_startup(*manager_result, manifest, &*lifecycle, telemetry) == 1);
    NX_CHECK(manager_result->root_fg() == sm::RootFG::Verify);
}

void run_standalone_fallback_case(const std::string& suffix) {
    const std::string run_id = "sm-fallback-" + suffix;
    ScopedRunEnv env(run_id);
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    RootLifecycleTestServers servers;
    if (!open_silent_lifecycle_servers(servers, *node, run_id)) {
        return;
    }
    sm::SmManifest manifest = make_lifecycle_manifest();
    manifest.startup_timeout_ms = 20;
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result.has_value()) {
        return;
    }
    NX_CHECK(manager_result->begin_startup());
    auto lifecycle = sm::RootLifecycleClient::create(*node, "sm_fallback");
    NX_CHECK(lifecycle.has_value());
    if (!lifecycle.has_value()) {
        return;
    }
    nexigen::sm_telemetry_detail::SmTelemetry telemetry;
    // @scenario sm/state-machine#Standalone SM keeps the synchronous fallback
    NX_CHECK(advance_platform_startup(*manager_result, manifest, &*lifecycle, telemetry) == 0);
    NX_CHECK(manager_result->root_fg() == sm::RootFG::Run);
}

struct CancellingEmServer {
    std::optional<com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>>
        em_server;
    std::optional<com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>>
        em_client;
    std::atomic<bool> stop{false};
    std::atomic<std::uint64_t> seen_request_id{0U};
    std::thread thread;

    ~CancellingEmServer() { close(); }

    bool start(com::Node& node, const std::string& suffix) {
        const auto em_name =
            com::ServiceName::create(("Nexigen/Test/SmCancelEm/" + suffix).c_str());
        NX_CHECK(em_name.has_value());
        if (!em_name.has_value()) {
            return false;
        }
        auto server =
            com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                node, *em_name);
        auto client =
            com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                node, *em_name);
        NX_CHECK(server.has_value() && client.has_value());
        if (!server.has_value() || !client.has_value()) {
            return false;
        }
        em_server.emplace(std::move(*server));
        em_client.emplace(std::move(*client));
        thread = std::thread([this] { serve(); });
        return true;
    }

    void serve() {
        while (!stop.load(std::memory_order_acquire)) {
            auto request = em_server->receive();
            if (request && request->has_value()) {
                const auto& payload = (*request)->payload();
                seen_request_id.store(payload.request_id, std::memory_order_relaxed);
                static_cast<void>((*request)->send_copy(nexigen::contracts::StateAck{
                    1U, nexigen::contracts::StateResult::OperationCanceled}));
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
};

void run_cancellation_case(const std::string& suffix) {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    CancellingEmServer em;
    if (!em.start(*node, suffix)) {
        return;
    }
    sm::SmManifest manifest = make_lifecycle_manifest();
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result.has_value()) {
        return;
    }
    manager_result->force_state(0U, "Active");
    NX_CHECK(manager_result->state(0U) == "Active");
    const std::string audit_path = "/tmp/opencode/sm_cancel_audit_" + suffix + ".log";
    sm::TransitionAudit audit(audit_path);
    sm::SmMetrics metrics;
    std::vector<PendingTransition> pending;
    PendingTransition entry;
    entry.group_index = 0U;
    std::snprintf(entry.target_state, sizeof(entry.target_state), "%s", "SafeState");
    std::snprintf(entry.requester_id, sizeof(entry.requester_id), "%s", "app");
    entry.request_id = 99U;
    entry.deadline = Clock::now() - std::chrono::milliseconds(10);
    pending.push_back(entry);
    drive_pending(*manager_result, *em.em_client, *em.em_client, audit, metrics, pending,
                  Clock::now());
    // @scenario sm/state-machine#Cancellation drops the pending transition
    NX_CHECK(pending.empty());
    NX_CHECK(manager_result->state(0U) == "Active");
    NX_CHECK(metrics.transition_timeouts_total.load(std::memory_order_relaxed) == 0U);
    NX_CHECK(em.seen_request_id.load(std::memory_order_relaxed) == 99U);
    NX_CHECK(audit.recorded() == 0U);
}

struct TriggerRequesterHarness {
    std::optional<
        com::Server<nexigen::contracts::TriggerRequest, nexigen::contracts::TriggerResponse>>
        trigger_server;
    std::optional<
        com::Client<nexigen::contracts::TriggerRequest, nexigen::contracts::TriggerResponse>>
        trigger_client;
    std::optional<com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>>
        em_server;
    std::optional<com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>>
        em_client;
    std::atomic<bool> stop{false};
    std::atomic<bool> em_seen{false};
    std::mutex em_mutex;
    std::string em_requester;
    std::uint64_t em_request_id = 0U;
    std::thread em_thread;

    ~TriggerRequesterHarness() { close(); }

    bool open(com::Node& node, const std::string& suffix) {
        const auto trigger_service =
            com::ServiceName::create(("Nexigen/Test/SmTriggerReq/" + suffix).c_str());
        const auto em_service =
            com::ServiceName::create(("Nexigen/Test/SmTriggerReqEm/" + suffix).c_str());
        NX_CHECK(trigger_service.has_value() && em_service.has_value());
        if (!trigger_service.has_value() || !em_service.has_value()) {
            return false;
        }
        auto trigger_server_new =
            com::Server<nexigen::contracts::TriggerRequest,
                        nexigen::contracts::TriggerResponse>::create(node, *trigger_service);
        auto trigger_client_new =
            com::Client<nexigen::contracts::TriggerRequest,
                        nexigen::contracts::TriggerResponse>::create(node, *trigger_service);
        auto em_server_new =
            com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                node, *em_service);
        auto em_client_new =
            com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>::create(
                node, *em_service);
        NX_CHECK(trigger_server_new.has_value() && trigger_client_new.has_value());
        NX_CHECK(em_server_new.has_value() && em_client_new.has_value());
        if (!trigger_server_new.has_value() || !trigger_client_new.has_value() ||
            !em_server_new.has_value() || !em_client_new.has_value()) {
            return false;
        }
        this->trigger_server.emplace(std::move(*trigger_server_new));
        this->trigger_client.emplace(std::move(*trigger_client_new));
        this->em_server.emplace(std::move(*em_server_new));
        this->em_client.emplace(std::move(*em_client_new));
        em_thread = std::thread([this] { serve(); });
        return true;
    }

    void serve() {
        while (!stop.load(std::memory_order_acquire)) {
            auto request = em_server->receive();
            if (request && request->has_value()) {
                const auto& payload = (*request)->payload();
                {
                    const std::lock_guard<std::mutex> lock(em_mutex);
                    em_requester = payload.requester_id;
                    em_request_id = payload.request_id;
                    em_seen.store(true, std::memory_order_release);
                }
                static_cast<void>((*request)->send_copy(
                    nexigen::contracts::StateAck{1U, nexigen::contracts::StateResult::Success}));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    void close() {
        stop.store(true, std::memory_order_release);
        if (em_thread.joinable()) {
            em_thread.join();
        }
    }
};

std::optional<nexigen::contracts::TriggerResponse>
exchange_trigger(TriggerRequesterHarness& harness, sm::StateManager& manager,
                 sm::StatePublication& publication, sm::TransitionAudit& audit,
                 sm::SmMetrics& metrics, std::vector<PendingTransition>& pending,
                 const nexigen::contracts::TriggerRequest& trigger) {
    auto pending_response = harness.trigger_client->send(trigger);
    NX_CHECK(pending_response.has_value());
    std::optional<nexigen::contracts::TriggerResponse> trigger_response;
    if (pending_response.has_value()) {
        for (int attempt = 0; attempt < 500 && !trigger_response.has_value(); ++attempt) {
            serve_one_request(*harness.trigger_server, manager, publication, nullptr, nullptr,
                              nullptr, audit, metrics, pending, 1U, Clock::now());
            const auto received = pending_response->receive();
            if (received.has_value() && received->has_value()) {
                trigger_response = **received;
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
    }
    return trigger_response;
}

void wait_for_em_seen(const std::atomic<bool>& em_seen) {
    for (int attempt = 0; attempt < 200 && !em_seen.load(std::memory_order_acquire); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

} // namespace

void test_state_machine_lifecycle_wiring() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    run_initial_startup_failure_case(suffix);
    run_verify_failure_case(suffix);
    run_standalone_fallback_case(suffix);
    run_cancellation_case(suffix);
}

void test_trigger_requester_reaches_em() {
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    TriggerRequesterHarness harness;
    if (!harness.open(*node, suffix)) {
        return;
    }
    sm::SmManifest manifest = make_lifecycle_manifest();
    auto manager_result = sm::StateManager::create(manifest);
    NX_CHECK(manager_result.has_value());
    if (!manager_result.has_value()) {
        return;
    }
    auto publication = sm::StatePublication::create(*node, manifest, "sm-trigger-" + suffix);
    NX_CHECK(publication.has_value());
    if (!publication.has_value()) {
        return;
    }
    const std::string audit_path = "/tmp/opencode/sm_trigger_req_audit_" + suffix + ".log";
    sm::TransitionAudit audit(audit_path);
    sm::SmMetrics metrics;
    std::vector<PendingTransition> pending;
    nexigen::contracts::TriggerRequest trigger{};
    std::snprintf(trigger.function_group, sizeof(trigger.function_group), "%s", "FG");
    std::snprintf(trigger.target_state, sizeof(trigger.target_state), "%s", "Active");
    std::snprintf(trigger.requester_id, sizeof(trigger.requester_id), "%s", "phm");
    const auto trigger_response =
        exchange_trigger(harness, *manager_result, *publication, audit, metrics, pending, trigger);
    NX_CHECK(trigger_response.has_value());
    if (trigger_response.has_value()) {
        NX_CHECK(trigger_response->result == nexigen::contracts::TransitionResult::Success);
    }
    NX_CHECK(pending.size() == 1U);
    if (pending.size() == 1U) {
        NX_CHECK(std::string_view(pending[0].requester_id) == "phm");
        NX_CHECK(pending[0].request_id == 1U);
    }
    drive_pending(*manager_result, *harness.em_client, *harness.em_client, audit, metrics, pending,
                  Clock::now() + std::chrono::seconds(10));
    NX_CHECK(pending.empty());
    wait_for_em_seen(harness.em_seen);
    harness.close();
    NX_CHECK(harness.em_seen.load(std::memory_order_acquire));
    {
        const std::lock_guard<std::mutex> lock(harness.em_mutex);
        // @scenario exec/state-client-access-control#Trigger requester reaches the EM
        NX_CHECK(harness.em_requester == "phm");
        NX_CHECK(harness.em_request_id == 1U);
    }
    std::filesystem::remove(audit_path);
}
