// nexigen-sm — State Manager process (change add-sm; spec sm/lifecycle +
// sm/state-machine; design D1/D6).
//
// Foreground process launched and supervised by the EM (never a standalone
// daemon): loads the SM manifest, locks its pages, pins the arbitration
// thread to the RT core under SCHED_FIFO, publishes Function Group states as
// Fields, serves TriggerIn requests, handles PHM recovery notifications, and
// commands the EM through the StateClient channel. The arbitration thread
// blocks on one WaitSet; 0% CPU while idle.
//
// Usage: nexigen-sm --config <path> [--rt-core <mask>] [--priority <n>]
//                   [--audit-log <path>] [--help]
// Env (EM-provided): EASY_SM_RT_CPU_MASK
#include <csignal>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <sys/mman.h>

#include <nlohmann/json.hpp>

#include <nexigen/com/pubsub/client.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/server.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/waitset.hpp>
#include <nexigen/runtime/affinity.hpp>
#include <nexigen/core/integrity/verified_file.hpp>
#include <nexigen/core/settings_io.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/contracts/state_ack.hpp>
#include <nexigen/contracts/state_command.hpp>
#include <nexigen/phm/checkpoint.hpp>
#include <nexigen/sm/recovery_handler.hpp>
#include <nexigen/sm/sm_manifest.hpp>
#include <nexigen/sm/sm_metrics.hpp>
#include <nexigen/sm/root_lifecycle.hpp>
#include <nexigen/sm/lsm_runtime.hpp>
#include <nexigen/sm/state_manager.hpp>
#include <nexigen/sm/state_publication.hpp>
#include <nexigen/sm/transition_audit.hpp>
#include <nexigen/sm/transition_preparation.hpp>
#include <nexigen/sm/transition_record.hpp>
#include <nexigen/contracts/trigger_request.hpp>
#include <nexigen/contracts/trigger_response.hpp>
#include <nexigen/sm/ucm.hpp>
#include <nexigen/sm/update_coordinator.hpp>

namespace {

using Clock = std::chrono::steady_clock;

template <std::size_t N> void copy_c_string(char (&dest)[N], std::string_view source) noexcept {
    const std::size_t length = source.size() < N - 1U ? source.size() : N - 1U;
    source.copy(dest, length);
    dest[length] = '\0';
}

volatile std::sig_atomic_t g_stop = 0;

void stop_handler(int /*signal*/) {
    g_stop = 1;
}

void print_usage() {
    std::printf("nexigen-sm - State Manager\n"
                "Usage: nexigen-sm --config <path> [--config-sha256 <hex>]\n"
                "                  [--rt-core <mask>] [--priority <n>]\n"
                "                  [--audit-log <path>] [--help]\n");
}

struct Options {
    std::string config_path{};
    std::string config_sha256{};
    std::uint64_t rt_core_mask{0};
    std::int32_t priority{85};
    std::string audit_log{"/tmp/nexigen-sm-audit.log"};
    std::string app_name{};
};

[[nodiscard]] bool take_value(int argc, char* argv[], int& index, std::string& target) {
    if (index + 1 >= argc) {
        return false;
    }
    target = argv[++index];
    return true;
}

/// @brief Handle the repeated `--flag <value>` string options.
[[nodiscard]] bool take_string_option(std::string_view argument, int argc, char* argv[], int& index,
                                      Options& options) {
    std::string* target = nullptr;
    if (argument == "--config") {
        target = &options.config_path;
    } else if (argument == "--config-sha256") {
        target = &options.config_sha256;
    } else if (argument == "--audit-log") {
        target = &options.audit_log;
    } else if (argument == "--app-name") {
        target = &options.app_name;
    }
    return target != nullptr && take_value(argc, argv, index, *target);
}

enum class OptionScan { Handled, MissingValue, Unknown };

/// @brief Consume the numeric options; leaves `index` on the value.
[[nodiscard]] OptionScan scan_numeric_option(Options& options, std::string_view argument, int argc,
                                             char* argv[], int& index) {
    std::string text;
    if (argument == "--rt-core") {
        if (!take_value(argc, argv, index, text)) {
            return OptionScan::MissingValue;
        }
        options.rt_core_mask = std::strtoull(text.c_str(), nullptr, 0);
        return OptionScan::Handled;
    }
    if (argument == "--priority") {
        if (!take_value(argc, argv, index, text)) {
            return OptionScan::MissingValue;
        }
        options.priority = static_cast<std::int32_t>(std::strtol(text.c_str(), nullptr, 10));
        return OptionScan::Handled;
    }
    return OptionScan::Unknown;
}

/// @brief Whether `argument` is one of the string options.
[[nodiscard]] bool is_string_option(std::string_view argument) noexcept {
    return argument == "--config" || argument == "--config-sha256" || argument == "--audit-log" ||
           argument == "--app-name";
}

[[nodiscard]] std::optional<int> parse_args(int argc, char* argv[], Options& options) {
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "--help" || argument == "-h") {
            print_usage();
            return 0;
        }
        const OptionScan numeric = scan_numeric_option(options, argument, argc, argv, index);
        if (numeric == OptionScan::Handled) {
            continue;
        }
        if (numeric == OptionScan::MissingValue) {
            return 2;
        }
        if (is_string_option(argument)) {
            if (!take_string_option(argument, argc, argv, index, options)) {
                return 2;
            }
            continue;
        }
        std::fprintf(stderr, "nexigen-sm: unknown argument '%s'\n", argument.c_str());
        return 2;
    }
    if (options.config_path.empty()) {
        std::fprintf(stderr, "nexigen-sm: --config <path> is required\n");
        return 2;
    }
    if (options.app_name.empty()) {
        if (const char* env = std::getenv("NEXIGEN_APP_NAME"); env != nullptr) {
            options.app_name = env;
        }
    }
    return std::nullopt;
}

/// One accepted transition that awaits its preparation deadline before the
/// final EM command (prepare-for-transition handshake, timeout branch).
/// Fixed buffers keep the arbitration loop allocation-free (REQ_SM_012).
struct PendingTransition {
    std::size_t group_index{0};
    char target_state[nexigen::sm::k_holder_requester_length]{};
    char requester_id[nexigen::sm::k_holder_requester_length]{};
    std::uint64_t request_id{0};
    Clock::time_point deadline{};
};

using TriggerServer =
    nexigen::com::Server<nexigen::contracts::TriggerRequest, nexigen::contracts::TriggerResponse>;
using EmClient =
    nexigen::com::Client<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>;
using UpdateServer = nexigen::com::Server<nexigen::sm::UpdateRequest, nexigen::sm::UpdateResponse>;

/// Serve one TriggerIn request: arbitrate, journal, publish, prepare.
void serve_one_request(TriggerServer& server, nexigen::sm::StateManager& manager,
                       nexigen::sm::StatePublication& publication,
                       nexigen::sm::TransitionPreparation* preparation,
                       nexigen::sm::UpdateCoordinator* update, nexigen::sm::LsmRuntime* lsm,
                       nexigen::sm::TransitionAudit& audit, nexigen::sm::SmMetrics& metrics,
                       std::vector<PendingTransition>& pending, std::uint64_t request_id,
                       Clock::time_point now) {
    auto received = server.receive();
    if (!received || !received->has_value()) {
        return;
    }
    const nexigen::contracts::TriggerRequest& request = (*received)->payload();
    const Clock::time_point started = Clock::now();
    const std::size_t index = manager.find_group_index(request.function_group);
    const bool known = index != static_cast<std::size_t>(-1);
    const std::string_view old_state = known ? manager.state(index) : std::string_view{};
    nexigen::contracts::TransitionResult result =
        nexigen::contracts::TransitionResult::InvalidGraph;
    if (known) {
        if (update != nullptr && update->locked(index)) {
            result = nexigen::contracts::TransitionResult::RejectedByUpdate;
        } else if (lsm != nullptr && lsm->handles(index)) {
            result = lsm->request(index, request.target_state, request.requester_id);
        } else {
            result = manager.request_transition(index, request.target_state, request.requester_id);
        }
    }
    metrics.arbitration_latency_us.store(
        static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - started).count()),
        std::memory_order_relaxed);
    if (result == nexigen::contracts::TransitionResult::RejectedByPriority ||
        result == nexigen::contracts::TransitionResult::RejectedByUpdate) {
        metrics.rejected_requests_total.fetch_add(1, std::memory_order_relaxed);
    }

    nexigen::sm::TransitionRecord record;
    record.timestamp_ns = static_cast<std::uint64_t>(now.time_since_epoch().count());
    std::snprintf(record.function_group, sizeof(record.function_group), "%s",
                  request.function_group);
    copy_c_string(record.old_state, old_state);
    std::snprintf(record.new_state, sizeof(record.new_state), "%s", request.target_state);
    std::snprintf(record.requester_id, sizeof(record.requester_id), "%s", request.requester_id);
    record.result = result;
    audit.record(record);

    (void)(*received)->send_copy(nexigen::contracts::TriggerResponse{result});
    if (result == nexigen::contracts::TransitionResult::Success) {
        (void)publication.publish(index, manager.state(index));
        if (preparation != nullptr) {
            (void)preparation->notify(manager.state(index));
        }
        if (lsm == nullptr || !lsm->handles(index)) {
            const auto timeout = std::chrono::milliseconds(manager.preparation_timeout_ms(index));
            PendingTransition pending_transition;
            pending_transition.group_index = index;
            copy_c_string(pending_transition.target_state, manager.state(index));
            std::snprintf(pending_transition.requester_id, sizeof(pending_transition.requester_id),
                          "%s", request.requester_id);
            pending_transition.request_id = request_id;
            pending_transition.deadline = now + timeout;
            pending.push_back(pending_transition);
        }
    }
}

/// Drive pending transitions: send the final EM command once the preparation
/// deadline elapsed. SafeState commands ride the emergency channel (REQ_EM_007).
void drive_pending(nexigen::sm::StateManager& manager, EmClient& em_client,
                   EmClient& em_emergency_client, nexigen::sm::SmMetrics& metrics,
                   std::vector<PendingTransition>& pending, Clock::time_point now) {
    for (std::size_t i = 0; i < pending.size();) {
        if (now < pending[i].deadline) {
            ++i;
            continue;
        }
        const std::size_t index = pending[i].group_index;
        nexigen::contracts::StateCommand command{};
        copy_c_string(command.function_group, manager.group_name(index));
        std::snprintf(command.target_state, sizeof(command.target_state), "%s",
                      pending[i].target_state);
        std::snprintf(command.requester_id, sizeof(command.requester_id), "%s",
                      pending[i].requester_id);
        command.request_id = pending[i].request_id;
        const bool safe_state = std::string_view(pending[i].target_state) == "SafeState";
        const auto started = Clock::now();
        const auto ack =
            safe_state
                ? em_emergency_client.call(
                      command, std::chrono::milliseconds(manager.transition_max_time_ms(index)))
                : em_client.call(command,
                                 std::chrono::milliseconds(manager.transition_max_time_ms(index)));
        const std::uint64_t elapsed_us = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - started).count());
        if (ack.has_value()) {
            metrics.last_transition_duration_us.store(elapsed_us, std::memory_order_relaxed);
            if (ack->result == nexigen::contracts::StateResult::InProgress) {
                // The EM accepted the request but is still waiting for
                // readiness/completion; retry while the transition is alive.
                pending[i].deadline = Clock::now() + std::chrono::milliseconds(50);
                ++i;
                continue;
            }
            if (ack->result == nexigen::contracts::StateResult::OperationCanceled) {
                // A newer request superseded this one: drop it without a
                // SafeState fallback.
                pending.erase(pending.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
            if (ack->result != nexigen::contracts::StateResult::Success) {
                metrics.transition_timeouts_total.fetch_add(1, std::memory_order_relaxed);
                if (manager.has_state(index, "SafeState")) {
                    manager.force_state(index, "SafeState");
                } else if (manager.has_state(index, "Off")) {
                    manager.force_state(index, "Off");
                }
            }
        } else {
            // Transition watchdog (REQ_SM_014): force the stalled group into
            // SafeState or Off instead of staying in an intermediate state.
            metrics.transition_timeouts_total.fetch_add(1, std::memory_order_relaxed);
            if (manager.has_state(index, "SafeState")) {
                manager.force_state(index, "SafeState");
            } else if (manager.has_state(index, "Off")) {
                manager.force_state(index, "Off");
            }
        }
        pending.erase(pending.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

/// Every endpoint the arbitration loop touches. Guards are held here so the
/// attachments outlive the loop.
struct Session {
    std::optional<nexigen::com::Node> node{};
    std::optional<nexigen::com::WaitSet> waitset{};
    std::optional<nexigen::sm::StatePublication> publication{};
    std::optional<TriggerServer> trigger_server{};
    std::optional<nexigen::sm::RecoveryHandler> recovery{};
    std::optional<nexigen::com::WaitSetGuard> recovery_guard{};
    std::optional<EmClient> em_client{};
    std::optional<EmClient> em_emergency_client{};
    std::optional<nexigen::phm::CheckpointEmitter> health{};
    std::optional<nexigen::sm::TransitionPreparation> preparation{};
    std::optional<nexigen::com::WaitSetGuard> tick_guard{};
    std::optional<UpdateServer> update_server{};
    std::uint64_t next_request_id{1};
};

/// Load the manifest (REQ_SM_019) and require at least one function group.
[[nodiscard]] bool load_manifest(const Options& options, nexigen::sm::SmManifest& manifest) {
    std::string text;
    if (options.config_sha256.empty()) {
        const auto read = nexigen::core::settings_io::read_text_file(options.config_path, text);
        if (read != nexigen::core::settings_io::FileRead::Ok) {
            std::fprintf(stderr, "nexigen-sm: cannot open config '%s'\n",
                         options.config_path.c_str());
            return false;
        }
    } else {
        auto verified =
            nexigen::core::integrity::read_verified(options.config_path, options.config_sha256);
        if (!verified) {
            std::fprintf(stderr, "nexigen-sm: config digest verification failed\n");
            return false;
        }
        text = std::move(*verified);
    }
    const nlohmann::json parsed = nlohmann::json::parse(text, nullptr, false);
    if (parsed.is_discarded()) {
        std::fprintf(stderr, "nexigen-sm: config '%s' is not valid JSON\n",
                     options.config_path.c_str());
        return false;
    }
    from_json(parsed, manifest);
    if (manifest.function_groups.empty()) {
        std::fprintf(stderr, "nexigen-sm: config declares no function groups\n");
        return false;
    }
    if (!nexigen::sm::validate(manifest)) {
        std::fprintf(stderr,
                     "nexigen-sm: config has an application group that does not declare Off or "
                     "does not start Off/SafeState\n");
        return false;
    }
    return true;
}

/// Lock pages (REQ_SM_012), pin to the RT core and apply SCHED_FIFO
/// (REQ_SM_015/016). mlockall is best-effort: unprivileged dev environments may
/// lack CAP_IPC_LOCK, so it only warns.
[[nodiscard]] bool configure_realtime(const Options& options) {
    if (::mlockall(MCL_CURRENT | MCL_FUTURE) != 0) {
        std::fprintf(stderr, "nexigen-sm: warning: mlockall failed (CAP_IPC_LOCK?)\n");
    }

    std::uint64_t rt_mask = options.rt_core_mask;
    if (rt_mask == 0U) {
        const char* env = std::getenv("EASY_SM_RT_CPU_MASK");
        if (env != nullptr) {
            rt_mask = std::strtoull(env, nullptr, 0);
        }
    }
    if (rt_mask != 0U) {
        const auto pinned = nexigen::runtime::affinity::pin_self(rt_mask);
        if (!pinned) {
            std::fprintf(stderr, "nexigen-sm: core pinning failed\n");
            return false;
        }
    }
    nexigen::runtime::ThreadSpec spec;
    (void)spec.set_name("sm-arbitration");
    if (rt_mask != 0U) {
        spec.set_cpus(nexigen::runtime::CpuSet::from_core_mask(rt_mask));
    }
    const auto scheduled =
        spec.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, options.priority);
    if (!scheduled) {
        std::fprintf(stderr, "nexigen-sm: invalid scheduler config\n");
        return false;
    }
    nexigen::runtime::ThreadApplyReport report;
    const auto applied = nexigen::runtime::apply_thread_spec_self(spec, report);
    if (!applied) {
        std::fprintf(stderr, "nexigen-sm: applying thread spec failed\n");
        return false;
    }
    return true;
}

/// Node + WaitSet.
[[nodiscard]] bool open_transport(Session& session) {
    auto node = nexigen::com::Node::create();
    if (!node) {
        std::fprintf(stderr, "nexigen-sm: node creation failed\n");
        return false;
    }
    session.node.emplace(std::move(*node));

    auto waitset = nexigen::com::WaitSet::create_without_signal_handling();
    if (!waitset) {
        std::fprintf(stderr, "nexigen-sm: waitset creation failed\n");
        return false;
    }
    session.waitset.emplace(std::move(*waitset));
    return true;
}

/// State publication, TriggerIn server, and the PHM recovery channel.
[[nodiscard]] bool open_state_channels(Session& session, nexigen::sm::StateManager& manager,
                                       const nexigen::sm::SmManifest& manifest) {
    auto publication = nexigen::sm::StatePublication::create(*session.node, manifest);
    if (!publication) {
        std::fprintf(stderr, "nexigen-sm: state publication failed\n");
        return false;
    }
    session.publication.emplace(std::move(*publication));

    const auto trigger_name = nexigen::com::ServiceName::create("Nexigen/SM/TriggerIn");
    if (!trigger_name) {
        std::fprintf(stderr, "nexigen-sm: trigger server creation failed\n");
        return false;
    }
    auto trigger_server = TriggerServer::create(*session.node, *trigger_name);
    if (!trigger_server) {
        std::fprintf(stderr, "nexigen-sm: trigger server creation failed\n");
        return false;
    }
    session.trigger_server.emplace(std::move(*trigger_server));

    const auto recovery_channel = nexigen::com::ServiceName::create("Nexigen/SM/Recovery");
    const auto recovery_event = nexigen::com::ServiceName::create("Nexigen/SM/RecoveryEvent");
    const auto ack_channel = nexigen::com::ServiceName::create("Nexigen/SM/RecoveryAck");
    const auto ack_event = nexigen::com::ServiceName::create("Nexigen/SM/RecoveryAckEvent");
    if (!recovery_channel || !recovery_event || !ack_channel || !ack_event) {
        std::fprintf(stderr, "nexigen-sm: recovery handler creation failed\n");
        return false;
    }
    auto recovery = nexigen::sm::RecoveryHandler::create(
        *session.node, *recovery_channel, *recovery_event, *ack_channel, *ack_event, manager);
    if (!recovery) {
        std::fprintf(stderr, "nexigen-sm: recovery handler creation failed\n");
        return false;
    }
    session.recovery.emplace(std::move(*recovery));
    auto recovery_guard = session.waitset->attach_notification(session.recovery->listener());
    if (!recovery_guard) {
        std::fprintf(stderr, "nexigen-sm: recovery attach failed\n");
        return false;
    }
    session.recovery_guard.emplace(std::move(*recovery_guard));
    return true;
}

/// Optional EM/PHM channels plus the flush tick. A failed optional client stays
/// absent, exactly like the pre-refactor Result it replaces.
void open_control_channels(Session& session, const nexigen::sm::SmManifest& manifest) {
    const auto em_channel = nexigen::com::ServiceName::create("Nexigen/EM/StateCommand");
    const auto em_emergency_channel =
        nexigen::com::ServiceName::create("Nexigen/EM/StateCommandEmergency");
    if (em_channel) {
        auto client = EmClient::create(*session.node, *em_channel);
        if (client) {
            session.em_client.emplace(std::move(*client));
        }
    }
    if (em_emergency_channel) {
        auto client = EmClient::create(*session.node, *em_emergency_channel);
        if (client) {
            session.em_emergency_client.emplace(std::move(*client));
        }
    }

    const auto health_name = nexigen::com::ServiceName::create("Nexigen/SM/Health");
    if (health_name) {
        auto health = nexigen::phm::CheckpointEmitter::create(*session.node, *health_name);
        if (health) {
            session.health.emplace(std::move(*health));
        }
    }

    const auto prep_name = nexigen::com::ServiceName::create("Nexigen/SM/Preparation");
    if (prep_name) {
        auto preparation = nexigen::sm::TransitionPreparation::create(*session.node, *prep_name);
        if (preparation) {
            session.preparation.emplace(std::move(*preparation));
        }
    }

    const auto tick_interval = std::chrono::milliseconds(
        manifest.metrics_flush_interval_ms == 0U ? 100U : manifest.metrics_flush_interval_ms);
    auto tick_guard = session.waitset->attach_interval(tick_interval);
    if (!tick_guard) {
        std::fprintf(stderr, "nexigen-sm: interval attach failed\n");
        return;
    }
    session.tick_guard.emplace(std::move(*tick_guard));
}

/// Install the recovery actuation: publish the committed state and command the
/// Emergency Manager on the same thread, then report what happened.
///
/// The acknowledgement is what PHM waits on, so it must reflect an attempted
/// transition, not just a local state write.
void install_recovery_actuation(Session& session, nexigen::sm::StateManager& manager) {
    if (!session.recovery) {
        return;
    }
    session.recovery->set_actuation(
        [&session, &manager](std::size_t index, std::uint64_t request_id,
                             std::string_view target_state) -> nexigen::contracts::RecoveryAck {
            using nexigen::contracts::RecoveryAck;
            using nexigen::contracts::RecoveryOutcome;
            using nexigen::contracts::RecoveryReason;
            if (session.publication) {
                static_cast<void>(session.publication->publish(index, target_state));
            }
            if (!session.em_emergency_client) {
                return nexigen::contracts::RecoveryAck{
                    request_id, nexigen::contracts::RecoveryOutcome::Rejected,
                    nexigen::contracts::RecoveryReason::EmUnavailable};
            }
            nexigen::contracts::StateCommand command{};
            copy_c_string(command.function_group, manager.group_name(index));
            std::snprintf(command.target_state, sizeof(command.target_state), "%s",
                          std::string(target_state).c_str());
            std::snprintf(command.requester_id, sizeof(command.requester_id), "%s", "phm-recovery");
            command.request_id = request_id;
            const auto answer = session.em_emergency_client->call(
                command, std::chrono::milliseconds(manager.transition_max_time_ms(index)));
            if (!answer.has_value()) {
                return nexigen::contracts::RecoveryAck{
                    request_id, nexigen::contracts::RecoveryOutcome::Rejected,
                    nexigen::contracts::RecoveryReason::EmRejected};
            }
            switch (answer->result) {
                case nexigen::contracts::StateResult::Success:
                    return nexigen::contracts::RecoveryAck{
                        request_id, nexigen::contracts::RecoveryOutcome::Accepted,
                        nexigen::contracts::RecoveryReason::None};
                case nexigen::contracts::StateResult::InProgress:
                    return nexigen::contracts::RecoveryAck{
                        request_id, nexigen::contracts::RecoveryOutcome::InProgress,
                        nexigen::contracts::RecoveryReason::None};
                default:
                    return nexigen::contracts::RecoveryAck{
                        request_id, nexigen::contracts::RecoveryOutcome::Rejected,
                        nexigen::contracts::RecoveryReason::EmRejected};
            }
        });
}

/// Arbitration loop (REQ_SM_013): block in the kernel, wake on the recovery
/// event or the flush tick, and exit when the stop handler fires.
void run_loop(Session& session, nexigen::sm::StateManager& manager,
              nexigen::sm::TransitionAudit& audit, nexigen::sm::SmMetrics& metrics,
              std::vector<PendingTransition>& pending, nexigen::sm::UpdateCoordinator* update,
              nexigen::sm::LsmRuntime* lsm) {
    while (g_stop == 0) {
        const auto waited = session.waitset->wait_and_process_once_with_timeout(
            [&](nexigen::com::WaitSetAttachmentId attachment) -> nexigen::com::CallbackProgression {
                const Clock::time_point now = Clock::now();
                if (attachment.has_event_from(*session.recovery_guard)) {
                    (void)session.recovery->listener().try_wait([](nexigen::com::EventId) {});
                    session.recovery->handle_pending();
                    metrics.emergency_transitions_total.fetch_add(1, std::memory_order_relaxed);
                }
                if (attachment.has_event_from(*session.tick_guard)) {
                    if (session.update_server && update != nullptr) {
                        (void)update->serve_once(*session.update_server);
                    }
                    for (std::size_t i = 0; i < manager.group_count() * 2U; ++i) {
                        serve_one_request(*session.trigger_server, manager, *session.publication,
                                          session.preparation ? &*session.preparation : nullptr,
                                          update, lsm, audit, metrics, pending,
                                          session.next_request_id++, now);
                    }
                    if (session.em_client && session.em_emergency_client) {
                        drive_pending(manager, *session.em_client, *session.em_emergency_client,
                                      metrics, pending, now);
                    }
                    if (session.health) {
                        (void)session.health->emit(1);
                    }
                }
                return nexigen::com::CallbackProgression::Continue;
            },
            std::chrono::milliseconds(200));
        (void)waited;
    }
}

/// Result of the EM-gated startup attempt.
enum class StartupGate { Success, Failed, Unavailable };

/// Report SM readiness, read the EM's initial RootFG result, and command
/// `Verify` and `Run` before the SM advances its own platform state.
[[nodiscard]] StartupGate gate_machine_startup(nexigen::sm::StateManager& manager,
                                               nexigen::sm::RootLifecycleClient& lifecycle,
                                               const nexigen::sm::SmManifest& manifest) {
    const std::uint64_t budget_ms =
        manifest.startup_timeout_ms == 0U ? 5000U : manifest.startup_timeout_ms;
    const auto timeout = std::chrono::milliseconds(budget_ms);
    (void)lifecycle.report_ready();
    const auto initial = lifecycle.initial_transition_result(timeout);
    if (!initial) {
        std::fprintf(stderr, "nexigen-sm: EM lifecycle unavailable (%s); synchronous fallback\n",
                     std::string(nexigen::com::to_string(initial.error())).c_str());
        return StartupGate::Unavailable;
    }
    if (*initial == nexigen::contracts::StateResult::InvalidArgument ||
        *initial == nexigen::contracts::StateResult::InvalidTransition) {
        std::fprintf(stderr, "nexigen-sm: no RootFG integration; synchronous fallback\n");
        return StartupGate::Unavailable;
    }
    if (*initial != nexigen::contracts::StateResult::Success) {
        std::fprintf(stderr, "nexigen-sm: initial RootFG transition failed: %s\n",
                     std::string(nexigen::contracts::to_string(*initial)).c_str());
        return StartupGate::Failed;
    }
    (void)manager.advance_startup();
    const auto verify = lifecycle.request_state("Verify", timeout);
    if (!verify || *verify != nexigen::contracts::StateResult::Success) {
        std::fprintf(stderr, "nexigen-sm: RootFG Verify failed: %s\n",
                     verify ? std::string(nexigen::contracts::to_string(*verify)).c_str()
                            : std::string(nexigen::com::to_string(verify.error())).c_str());
        return StartupGate::Failed;
    }
    (void)manager.confirm_startup_step();
    const auto run = lifecycle.request_state("Run", timeout);
    if (!run || *run != nexigen::contracts::StateResult::Success) {
        std::fprintf(stderr, "nexigen-sm: RootFG Run failed: %s\n",
                     run ? std::string(nexigen::contracts::to_string(*run)).c_str()
                         : std::string(nexigen::com::to_string(run.error())).c_str());
        return StartupGate::Failed;
    }
    return StartupGate::Success;
}

/// Open the UCM channel and coordinator when the EM client is available.
[[nodiscard]] std::optional<nexigen::sm::UpdateCoordinator>
open_update_coordinator(Session& session, nexigen::sm::StateManager& manager,
                        const Options& options) {
    const auto name = nexigen::com::ServiceName::create("Nexigen/UCM/UpdateRequest");
    if (!name) {
        return std::nullopt;
    }
    auto server = UpdateServer::create(*session.node, *name);
    if (!server || !session.em_client) {
        return std::nullopt;
    }
    session.update_server.emplace(std::move(*server));
    return nexigen::sm::UpdateCoordinator(manager, *session.em_client,
                                          options.app_name.empty() ? "sm" : options.app_name);
}

/// Open the LSM runtime when the manifest declares state machines.
[[nodiscard]] nexigen::core::Result<std::unique_ptr<nexigen::sm::LsmRuntime>>
open_lsm_runtime(const nexigen::sm::SmManifest& manifest, nexigen::sm::StateManager& manager,
                 Session& session) {
    if (manifest.state_machines.empty()) {
        return std::unique_ptr<nexigen::sm::LsmRuntime>{};
    }
    if (!session.em_client || !session.publication) {
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
    auto created = nexigen::sm::LsmRuntime::create(manifest, manager, *session.em_client,
                                                   *session.publication);
    if (!created) {
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
    return std::make_unique<nexigen::sm::LsmRuntime>(std::move(*created));
}

/// Run the EM-gated or synchronous startup sequence; returns 1 on failure.
[[nodiscard]] int advance_platform_startup(nexigen::sm::StateManager& manager,
                                           const nexigen::sm::SmManifest& manifest,
                                           nexigen::sm::RootLifecycleClient* lifecycle) {
    if (lifecycle == nullptr) {
        (void)manager.advance_startup();
        (void)manager.confirm_startup_step();
        return 0;
    }
    const StartupGate gate = gate_machine_startup(manager, *lifecycle, manifest);
    if (gate == StartupGate::Failed) {
        return 1;
    }
    if (gate == StartupGate::Unavailable) {
        (void)manager.advance_startup();
        (void)manager.confirm_startup_step();
    }
    return 0;
}

[[nodiscard]] int run_sm(const Options& options) {
    nexigen::sm::SmManifest manifest;
    if (!load_manifest(options, manifest)) {
        return 1;
    }
    if (!configure_realtime(options)) {
        return 1;
    }

    auto manager_result = nexigen::sm::StateManager::create(manifest);
    if (!manager_result) {
        std::fprintf(stderr, "nexigen-sm: manifest rejected: application group must declare Off "
                             "and start Off/SafeState\n");
        return 1;
    }
    nexigen::sm::StateManager& manager = *manager_result;

    // A required audit-thread failure must be reported before transport and
    // recovery-handler setup, so the diagnostic is deterministic even when the
    // transport environment is unavailable.
    const nexigen::runtime::ThreadSpec audit_spec =
        nexigen::runtime::effective_thread_spec(manifest.audit_thread, manifest.bg_thread);
    nexigen::sm::TransitionAudit audit(options.audit_log, audit_spec);
    if (!audit.startup_status()) {
        std::fprintf(stderr, "nexigen-sm: audit thread not started (%s)\n",
                     std::string(nexigen::core::to_string(audit.startup_status().error())).c_str());
        return 1;
    }

    Session session;
    if (!open_transport(session)) {
        return 1;
    }
    if (!open_state_channels(session, manager, manifest)) {
        return 1;
    }
    open_control_channels(session, manifest);
    install_recovery_actuation(session, manager);
    nexigen::sm::SmMetrics metrics;
    std::vector<PendingTransition> pending;
    pending.reserve(manifest.function_groups.size());

    auto update = open_update_coordinator(session, manager, options);

    auto lsm_result = open_lsm_runtime(manifest, manager, session);
    if (!lsm_result) {
        std::fprintf(stderr, "nexigen-sm: LSM runtime creation failed\n");
        return 1;
    }
    std::unique_ptr<nexigen::sm::LsmRuntime> lsm = std::move(*lsm_result);

    std::optional<nexigen::sm::RootLifecycleClient> lifecycle;
    if (!options.app_name.empty()) {
        auto created = nexigen::sm::RootLifecycleClient::create(*session.node, options.app_name);
        if (created) {
            lifecycle.emplace(std::move(*created));
        }
    }

    std::signal(SIGINT, stop_handler);
    std::signal(SIGTERM, stop_handler);

    // Startup sequencing (REQ_SM_001/005): Off -> Startup -> Verify -> Run.
    // The SM enters its own Startup, reports readiness, then gates Verify/Run
    // on the EM's RootFG result. Without an EM the synchronous fallback
    // remains.
    (void)manager.begin_startup();
    if (advance_platform_startup(manager, manifest, lifecycle ? &*lifecycle : nullptr) != 0) {
        return 1;
    }
    std::printf("nexigen-sm: ready (kRunning), supervising %zu function group(s)\n",
                manager.group_count());
    std::fflush(stdout);

    run_loop(session, manager, audit, metrics, pending, update ? &*update : nullptr,
             lsm ? lsm.get() : nullptr);

    // Shutdown sequencing (REQ_SM_005): application groups to Off, request
    // RootFG Shutdown (never Off), then EM owns the final Off. The host
    // advances synchronously when no EM lifecycle client is available.
    manager.begin_shutdown();
    if (lifecycle) {
        (void)lifecycle->request_state("Shutdown", std::chrono::milliseconds(500));
    }
    (void)manager.complete_shutdown();
    std::printf("nexigen-sm: stopping\n");
    return 0;
}

} // namespace

auto main(int argc, char* argv[]) -> int {
    Options options;
    const std::optional<int> parsed = parse_args(argc, argv, options);
    if (parsed.has_value()) {
        return *parsed;
    }
    return run_sm(options);
}
