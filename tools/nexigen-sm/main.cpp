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
#include <atomic>
#include <cerrno>
#include <csignal>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <sys/mman.h>

#include <nlohmann/json.hpp>

#include <nexigen/com/pubsub/client.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/server.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/waitset.hpp>
#include <nexigen/runtime/thread_management.hpp>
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

#include "sm_telemetry.hpp"
#include "../detail/daemon_placement.hpp"

namespace {

using Clock = std::chrono::steady_clock;

template <std::size_t N> void copy_c_string(char (&dest)[N], std::string_view source) noexcept {
    const std::size_t length = source.size() < N - 1U ? source.size() : N - 1U;
    source.copy(dest, length);
    dest[length] = '\0';
}

std::atomic<bool> g_stop{false};

void stop_handler(int /*signal*/) {
    g_stop.store(true, std::memory_order_relaxed);
}

void print_usage() {
    std::printf("nexigen-sm - State Manager\n"
                "Usage: nexigen-sm --config <path> [--config-sha256 <hex>]\n"
                "                  [--rt-core <mask>] [--priority <n>]\n"
                "                  [--audit-log <path>] [--app-id <id>]\n"
                "                  [--telemetry-settings <suite-profile>] [--help]\n");
}

struct Options {
    std::string config_path{};
    std::string config_sha256{};
    std::optional<std::uint64_t> rt_core_mask{};
    std::optional<std::int32_t> priority{};
    bool numeric_invalid{false};
    std::string audit_log{};
    std::string app_id{};
    std::string telemetry_settings{};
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
    } else if (argument == "--app-id") {
        target = &options.app_id;
    } else if (argument == "--telemetry-settings") {
        target = &options.telemetry_settings;
    } else if (argument == "--app-name") {
        target = &options.app_name;
    }
    return target != nullptr && take_value(argc, argv, index, *target);
}

enum class OptionScan { Handled, MissingValue, Unknown };

[[nodiscard]] bool parse_u64(std::string_view text, std::uint64_t& out) noexcept {
    if (text.empty()) {
        return false;
    }
    const std::string owned(text);
    errno = 0;
    char* end = nullptr;
    const unsigned long long value = std::strtoull(owned.c_str(), &end, 0);
    if (errno != 0 || end == owned.c_str() || *end != '\0') {
        return false;
    }
    out = static_cast<std::uint64_t>(value);
    return true;
}

[[nodiscard]] bool parse_i32(std::string_view text, std::int32_t& out) noexcept {
    if (text.empty()) {
        return false;
    }
    const std::string owned(text);
    errno = 0;
    char* end = nullptr;
    const long value = std::strtol(owned.c_str(), &end, 10);
    if (errno != 0 || end == owned.c_str() || *end != '\0' ||
        value < std::numeric_limits<std::int32_t>::min() ||
        value > std::numeric_limits<std::int32_t>::max()) {
        return false;
    }
    out = static_cast<std::int32_t>(value);
    return true;
}

/// @brief Consume the numeric options; leaves `index` on the value.
[[nodiscard]] OptionScan scan_numeric_option(Options& options, std::string_view argument, int argc,
                                             char* argv[], int& index) {
    std::string text;
    if (argument == "--rt-core") {
        if (!take_value(argc, argv, index, text)) {
            return OptionScan::MissingValue;
        }
        std::uint64_t mask = 0U;
        if (parse_u64(text, mask)) {
            options.rt_core_mask = mask;
        } else {
            options.numeric_invalid = true;
        }
        return OptionScan::Handled;
    }
    if (argument == "--priority") {
        if (!take_value(argc, argv, index, text)) {
            return OptionScan::MissingValue;
        }
        std::int32_t priority = 0;
        if (parse_i32(text, priority)) {
            options.priority = priority;
        } else {
            options.numeric_invalid = true;
        }
        return OptionScan::Handled;
    }
    return OptionScan::Unknown;
}

/// @brief Whether `argument` is one of the string options.
[[nodiscard]] bool is_string_option(std::string_view argument) noexcept {
    return argument == "--config" || argument == "--config-sha256" || argument == "--audit-log" ||
           argument == "--app-id" || argument == "--telemetry-settings" || argument == "--app-name";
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
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: unknown argument '%s'\n", argument.c_str());
        return 2;
    }
    if (options.config_path.empty()) {
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: --config <path> is required\n");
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

void record_request_metrics(nexigen::sm::SmMetrics& metrics,
                            nexigen::contracts::TransitionResult result) noexcept {
    metrics.transition_requests_total.fetch_add(1, std::memory_order_relaxed);
    if (result != nexigen::contracts::TransitionResult::Success) {
        metrics.transition_failures_total.fetch_add(1, std::memory_order_relaxed);
    }
    if (result == nexigen::contracts::TransitionResult::RejectedByPriority ||
        result == nexigen::contracts::TransitionResult::RejectedByUpdate) {
        metrics.rejected_requests_total.fetch_add(1, std::memory_order_relaxed);
    }
}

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
    record_request_metrics(metrics, result);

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

/// Journal one final `drive_pending` outcome: the EM rejected/timed out the
/// handoff or the watchdog forced `SafeState`/`Off`.
void journal_final_outcome(nexigen::sm::StateManager& manager, nexigen::sm::TransitionAudit& audit,
                           nexigen::sm::SmMetrics& metrics, const PendingTransition& pending,
                           nexigen::contracts::TransitionResult result,
                           Clock::time_point now) noexcept {
    const std::size_t index = pending.group_index;
    nexigen::sm::TransitionRecord record;
    record.timestamp_ns = static_cast<std::uint64_t>(now.time_since_epoch().count());
    copy_c_string(record.function_group, manager.group_name(index));
    const std::string_view before = manager.state(index);
    copy_c_string(record.old_state, before);
    std::string_view after = before;
    if (manager.has_state(index, "SafeState")) {
        after = "SafeState";
    } else if (manager.has_state(index, "Off")) {
        after = "Off";
    }
    copy_c_string(record.new_state, after);
    copy_c_string(record.requester_id, std::string_view(pending.requester_id));
    record.result = result;
    if (after != before) {
        manager.force_state(index, after);
    }
    audit.record(record);
    metrics.transition_failures_total.fetch_add(1, std::memory_order_relaxed);
}

/// Drive pending transitions: send the final EM command once the preparation
/// deadline elapsed. SafeState commands ride the emergency channel (REQ_EM_007).
void drive_pending(nexigen::sm::StateManager& manager, EmClient& em_client,
                   EmClient& em_emergency_client, nexigen::sm::TransitionAudit& audit,
                   nexigen::sm::SmMetrics& metrics, std::vector<PendingTransition>& pending,
                   Clock::time_point now) {
    for (std::size_t i = 0; i < pending.size();) {
        if (now < pending[i].deadline) {
            ++i;
            continue;
        }
        const PendingTransition pending_transition = pending[i];
        const std::size_t index = pending_transition.group_index;
        nexigen::contracts::StateCommand command{};
        copy_c_string(command.function_group, manager.group_name(index));
        std::snprintf(command.target_state, sizeof(command.target_state), "%s",
                      pending_transition.target_state);
        std::snprintf(command.requester_id, sizeof(command.requester_id), "%s",
                      pending_transition.requester_id);
        command.request_id = pending_transition.request_id;
        const bool safe_state = std::string_view(pending_transition.target_state) == "SafeState";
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
                journal_final_outcome(manager, audit, metrics, pending_transition,
                                      nexigen::contracts::TransitionResult::ActionFailed, now);
            }
        } else {
            // Transition watchdog (REQ_SM_014): force the stalled group into
            // SafeState or Off instead of staying in an intermediate state.
            metrics.transition_timeouts_total.fetch_add(1, std::memory_order_relaxed);
            journal_final_outcome(manager, audit, metrics, pending_transition,
                                  nexigen::contracts::TransitionResult::Timeout, now);
        }
        pending.erase(pending.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

/// Every endpoint the arbitration loop touches. Guards are held here so the
/// attachments outlive the loop.
struct Session {
    std::optional<nexigen::com::RunScope> run_scope{};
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
    std::optional<nexigen::com::WaitSetGuard> heartbeat_guard{};
    std::optional<UpdateServer> update_server{};
    std::uint64_t next_request_id{1};
};

/// Load the manifest (REQ_SM_019) and require at least one function group.
[[nodiscard]] bool load_manifest(const Options& options, nexigen::sm::SmManifest& manifest) {
    std::string text;
    if (options.config_sha256.empty()) {
        const auto read = nexigen::core::settings_io::read_text_file(options.config_path, text);
        if (read != nexigen::core::settings_io::FileRead::Ok) {
            std::fprintf(stderr, "OBS-BOOT nexigen-sm: cannot open config '%s'\n",
                         options.config_path.c_str());
            return false;
        }
    } else {
        auto verified =
            nexigen::core::integrity::read_verified(options.config_path, options.config_sha256);
        if (!verified) {
            std::fprintf(stderr, "OBS-BOOT nexigen-sm: config digest verification failed\n");
            return false;
        }
        text = std::move(*verified);
    }
    const nlohmann::json parsed = nlohmann::json::parse(text, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: config '%s' is not valid JSON\n",
                     options.config_path.c_str());
        return false;
    }
    const nexigen::sm::SmManifest defaults{};
    if (!nexigen::tools::daemon_placement::strict_thread_field(parsed, "main_thread",
                                                               defaults.main_thread) ||
        !nexigen::tools::daemon_placement::strict_thread_field(parsed, "bg_thread",
                                                               defaults.bg_thread) ||
        !nexigen::tools::daemon_placement::strict_thread_field(parsed, "audit_thread",
                                                               defaults.audit_thread) ||
        !nexigen::tools::daemon_placement::strict_bool_field(parsed, "lock_memory")) {
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: invalid thread spec in config\n");
        return false;
    }
    from_json(parsed, manifest);
    if (manifest.function_groups.empty()) {
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: config declares no function groups\n");
        return false;
    }
    if (manifest.telemetry_spool_max_bytes == 0U) {
        std::fprintf(stderr,
                     "OBS-BOOT nexigen-sm: invalid telemetry_spool_max_bytes (must be > 0)\n");
        return false;
    }
    if (!nexigen::sm::validate(manifest)) {
        std::fprintf(stderr,
                     "OBS-BOOT nexigen-sm: config has an application group that does not declare "
                     "Off or does not start Off/SafeState\n");
        return false;
    }
    return true;
}

/// @brief Apply explicit CLI / environment legacy placement overrides onto `main_thread`.
///
/// Precedence is explicit CLI > `EASY_SM_RT_CPU_MASK` > config > default,
/// field by field; name, policy and mode keep their configured values.
[[nodiscard]] bool apply_main_thread_overrides(const Options& options,
                                               nexigen::runtime::ThreadSpec& main_thread) {
    if (options.numeric_invalid) {
        std::fprintf(stderr, "nexigen-sm: invalid scheduler config\n");
        return false;
    }
    if (options.rt_core_mask.has_value()) {
        main_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(*options.rt_core_mask));
    } else if (const char* env = std::getenv("EASY_SM_RT_CPU_MASK");
               env != nullptr && env[0] != '\0') {
        std::uint64_t mask = 0U;
        if (!parse_u64(env, mask)) {
            std::fprintf(stderr, "nexigen-sm: invalid scheduler config\n");
            return false;
        }
        main_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(mask));
    }
    if (options.priority.has_value()) {
        const auto scheduled = main_thread.set_scheduler(main_thread.policy(), *options.priority);
        if (!scheduled) {
            std::fprintf(stderr, "nexigen-sm: invalid scheduler config\n");
            return false;
        }
    }
    return main_thread.validate().has_value();
}

/// @brief Apply a `ThreadApplyReport`-inspecting main-thread spec + optional mlockall.
[[nodiscard]] bool apply_sm_runtime(const nexigen::sm::SmManifest& manifest,
                                    nexigen::sm_telemetry_detail::SmTelemetry& telemetry,
                                    nexigen::runtime::ThreadApplyReport& report,
                                    bool& mlock_applied) {
    using namespace nexigen;
    const core::Status status = runtime::apply_thread_spec_self(manifest.main_thread, report);
    if (!status) {
        const std::string line = tools::daemon_placement::thread_spec_failed_line(report);
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: %s\n", line.c_str());
        telemetry.log_event(core::LogLevel::Error, line);
        std::fprintf(stderr, "nexigen-sm: applying thread spec failed\n");
        return false;
    }
    if (report.failed() != 0U || report.rollback_failed() != 0U) {
        const std::string line = tools::daemon_placement::thread_spec_warning_line(report);
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: %s\n", line.c_str());
        telemetry.log_event(core::LogLevel::Warning, line);
    }
    mlock_applied = false;
    if (manifest.lock_memory) {
        mlock_applied = tools::daemon_placement::try_mlock_memory();
        if (!mlock_applied) {
            std::fprintf(stderr, "nexigen-sm: warning: mlockall failed (CAP_IPC_LOCK?)\n");
            telemetry.log_event(core::LogLevel::Warning, "event=mlockall_failed");
        }
    }
    const std::string summary =
        tools::daemon_placement::runtime_placement_line(report, mlock_applied);
    std::fprintf(stderr, "OBS-BOOT nexigen-sm: %s\n", summary.c_str());
    telemetry.log_event(core::LogLevel::Info, summary);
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

[[nodiscard]] std::string channel_name(const Session& session, std::string_view stream) {
    if (session.run_scope.has_value()) {
        auto derived = session.run_scope->channel(stream);
        return derived.has_value() ? *derived : std::string{};
    }
    std::string legacy = "Nexigen/";
    legacy.append(stream);
    return legacy;
}

/// State publication, TriggerIn server, and the PHM recovery channel.
[[nodiscard]] bool open_state_channels(Session& session, nexigen::sm::StateManager& manager,
                                       const nexigen::sm::SmManifest& manifest) {
    const std::string_view run_id =
        session.run_scope.has_value() ? session.run_scope->run_id_view() : std::string_view{};
    auto publication = nexigen::sm::StatePublication::create(*session.node, manifest, run_id);
    if (!publication) {
        std::fprintf(stderr, "nexigen-sm: state publication failed\n");
        return false;
    }
    session.publication.emplace(std::move(*publication));

    const std::string trigger_service = channel_name(session, "SM/TriggerIn");
    const auto trigger_name = nexigen::com::ServiceName::create(trigger_service.c_str());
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

    const std::string recovery_service = channel_name(session, "SM/Recovery");
    const std::string recovery_event_service = channel_name(session, "SM/RecoveryEvent");
    const std::string ack_service = channel_name(session, "SM/RecoveryAck");
    const std::string ack_event_service = channel_name(session, "SM/RecoveryAckEvent");
    const auto recovery_channel = nexigen::com::ServiceName::create(recovery_service.c_str());
    const auto recovery_event = nexigen::com::ServiceName::create(recovery_event_service.c_str());
    const auto ack_channel = nexigen::com::ServiceName::create(ack_service.c_str());
    const auto ack_event = nexigen::com::ServiceName::create(ack_event_service.c_str());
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
    const std::string em_service = channel_name(session, "EM/StateCommand");
    const std::string em_emergency_service = channel_name(session, "EM/StateCommandEmergency");
    const auto em_channel = nexigen::com::ServiceName::create(em_service.c_str());
    const auto em_emergency_channel =
        nexigen::com::ServiceName::create(em_emergency_service.c_str());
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

    const std::string health_service = channel_name(session, "SM/Health");
    const auto health_name = nexigen::com::ServiceName::create(health_service.c_str());
    if (health_name) {
        auto health = nexigen::phm::CheckpointEmitter::create(*session.node, *health_name);
        if (health) {
            session.health.emplace(std::move(*health));
        }
    }

    const std::string prep_service = channel_name(session, "SM/Preparation");
    const auto prep_name = nexigen::com::ServiceName::create(prep_service.c_str());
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
    auto heartbeat_guard = session.waitset->attach_interval(std::chrono::milliseconds{1000});
    if (!heartbeat_guard) {
        std::fprintf(stderr, "nexigen-sm: heartbeat attach failed\n");
        return;
    }
    session.heartbeat_guard.emplace(std::move(*heartbeat_guard));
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
              nexigen::sm::LsmRuntime* lsm, nexigen::sm_telemetry_detail::SmTelemetry& telemetry) {
    while (!g_stop.load(std::memory_order_relaxed)) {
        const auto waited = session.waitset->wait_and_process_once_with_timeout(
            [&](nexigen::com::WaitSetAttachmentId attachment) -> nexigen::com::CallbackProgression {
                const Clock::time_point now = Clock::now();
                if (attachment.has_event_from(*session.recovery_guard)) {
                    (void)session.recovery->listener().try_wait([](nexigen::com::EventId) {});
                    session.recovery->handle_pending();
                    metrics.emergency_transitions_total.fetch_add(1, std::memory_order_relaxed);
                }
                if (session.heartbeat_guard && session.publication &&
                    attachment.has_event_from(*session.heartbeat_guard)) {
                    static_cast<void>(session.publication->heartbeat());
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
                                      audit, metrics, pending, now);
                    }
                    if (session.health) {
                        (void)session.health->emit(1);
                    }
                    telemetry.tick(now, metrics, audit);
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
[[nodiscard]] StartupGate gate_machine_startup(
    nexigen::sm::StateManager& manager, nexigen::sm::RootLifecycleClient& lifecycle,
    const nexigen::sm::SmManifest& manifest, nexigen::sm_telemetry_detail::SmTelemetry& telemetry) {
    const std::uint64_t budget_ms =
        manifest.startup_timeout_ms == 0U ? 5000U : manifest.startup_timeout_ms;
    const auto timeout = std::chrono::milliseconds(budget_ms);
    (void)lifecycle.report_ready();
    const auto initial = lifecycle.initial_transition_result(timeout);
    if (!initial) {
        std::fprintf(stderr, "nexigen-sm: EM lifecycle unavailable (%s); synchronous fallback\n",
                     std::string(nexigen::com::to_string(initial.error())).c_str());
        telemetry.log_event(nexigen::core::LogLevel::Warning,
                            std::format("event=em_lifecycle_unavailable reason={}",
                                        nexigen::com::to_string(initial.error())));
        return StartupGate::Unavailable;
    }
    if (*initial == nexigen::contracts::StateResult::InvalidArgument ||
        *initial == nexigen::contracts::StateResult::InvalidTransition) {
        std::fprintf(stderr, "nexigen-sm: no RootFG integration; synchronous fallback\n");
        telemetry.log_event(nexigen::core::LogLevel::Warning,
                            std::format("event=em_lifecycle_unavailable reason={}",
                                        nexigen::contracts::to_string(*initial)));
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
    const std::string service = channel_name(session, "UCM/UpdateRequest");
    const auto name = nexigen::com::ServiceName::create(service.c_str());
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
                                           nexigen::sm::RootLifecycleClient* lifecycle,
                                           nexigen::sm_telemetry_detail::SmTelemetry& telemetry) {
    if (lifecycle == nullptr) {
        (void)manager.advance_startup();
        (void)manager.confirm_startup_step();
        return 0;
    }
    const StartupGate gate = gate_machine_startup(manager, *lifecycle, manifest, telemetry);
    if (gate == StartupGate::Failed) {
        return 1;
    }
    if (gate == StartupGate::Unavailable) {
        (void)manager.advance_startup();
        (void)manager.confirm_startup_step();
    }
    return 0;
}

template <class T> [[nodiscard]] T* optional_ptr(std::optional<T>& value) noexcept {
    return value.has_value() ? &*value : nullptr;
}

template <class T> [[nodiscard]] const T* optional_ptr(const std::optional<T>& value) noexcept {
    return value.has_value() ? &*value : nullptr;
}

struct BackgroundPlacement {
    nexigen::runtime::CpuSet cpus{};
    std::uint64_t pin_mask{0};
    std::uint64_t available_mask{0};
};

[[nodiscard]] BackgroundPlacement
compute_background_placement(const nexigen::sm::SmManifest& manifest,
                             const Options& options) noexcept {
    static_cast<void>(options);
    BackgroundPlacement placement{};
    if (!nexigen::runtime::affinity::self_affinity(placement.available_mask).has_value()) {
        placement.available_mask = 0U;
    }
    bool env_invalid = false;
    const nexigen::runtime::ThreadSpec resolved_bg =
        nexigen::tools::daemon_placement::resolve_background_spec(
            manifest.bg_thread, manifest.main_thread, placement.cpus, env_invalid);
    static_cast<void>(resolved_bg);
    for (std::uint32_t cpu = 0U; cpu < 64U; ++cpu) {
        if (placement.cpus.contains(cpu)) {
            placement.pin_mask |= 1ULL << cpu;
        }
    }
    if (placement.pin_mask == placement.available_mask) {
        placement.pin_mask = 0U;
    }
    return placement;
}

[[nodiscard]] bool start_sm_telemetry(const nexigen::sm::SmManifest& manifest,
                                      const Options& options, nexigen::core::AppId app_id,
                                      nexigen::sm_telemetry_detail::SmTelemetry& telemetry,
                                      std::string& error) noexcept {
    const BackgroundPlacement placement = compute_background_placement(manifest, options);
    if (placement.pin_mask != 0U) {
        static_cast<void>(nexigen::runtime::affinity::pin_self(placement.pin_mask));
    }
    const bool ready =
        telemetry.initialize(manifest, app_id, options.telemetry_settings, placement.cpus, error);
    if (placement.pin_mask != 0U) {
        static_cast<void>(nexigen::runtime::affinity::pin_self(placement.available_mask));
    }
    return ready;
}

void mirror_transition_thunk(void* context, const nexigen::sm::TransitionRecord& record) noexcept {
    static_cast<nexigen::sm_telemetry_detail::SmTelemetry*>(context)->log_transition(record);
}

[[nodiscard]] bool audit_started(const nexigen::sm::TransitionAudit& audit,
                                 nexigen::sm_telemetry_detail::SmTelemetry& telemetry,
                                 std::string_view path) noexcept {
    if (!audit.startup_status()) {
        const std::string diagnostic =
            std::string(nexigen::core::to_string(audit.startup_status().error()));
        std::fprintf(stderr, "nexigen-sm: audit thread not started (%s)\n", diagnostic.c_str());
        telemetry.log_event(nexigen::core::LogLevel::Error,
                            std::format("event=audit_thread_unavailable detail={}", diagnostic));
        return false;
    }
    // BestEffort worker startup returns before the flusher publishes its
    // report; wait for the acquire-ready snapshot before inspecting it.
    for (int attempt = 0; attempt < 2000 && !audit.thread_ready(); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    if (audit.thread_ready()) {
        const nexigen::runtime::ThreadApplyReport& report = audit.thread_report();
        if (report.failed() != 0U || report.rollback_failed() != 0U) {
            const std::string line =
                nexigen::tools::daemon_placement::thread_spec_warning_line(report, "audit");
            std::fprintf(stderr, "OBS-BOOT nexigen-sm: %s\n", line.c_str());
            telemetry.log_event(nexigen::core::LogLevel::Warning, line);
        }
    }
    if (audit.open_failed()) {
        telemetry.log_event(nexigen::core::LogLevel::Warning,
                            std::format("event=audit_open_failed path={}", path));
    }
    return true;
}

[[nodiscard]] bool resolve_start_scope(std::optional<nexigen::com::RunScope>& out) {
    auto env_scope = nexigen::com::run_scope_from_env_if_present();
    if (!env_scope.has_value()) {
        return false;
    }
    if (env_scope->has_value()) {
        out.emplace(std::move(**env_scope));
    }
    return true;
}

std::optional<nexigen::sm::RootLifecycleClient> open_lifecycle_client(nexigen::com::Node& node,
                                                                      const std::string& app_name) {
    if (app_name.empty()) {
        return std::nullopt;
    }
    auto created = nexigen::sm::RootLifecycleClient::create(node, app_name);
    if (!created) {
        return std::nullopt;
    }
    return std::move(*created);
}

[[nodiscard]] nexigen::runtime::ThreadSpec
resolve_sm_background(const nexigen::sm::SmManifest& manifest,
                      nexigen::sm_telemetry_detail::SmTelemetry& telemetry,
                      nexigen::runtime::CpuSet& resolved_cpus) {
    using namespace nexigen;
    bool invalid = false;
    runtime::ThreadSpec spec = tools::daemon_placement::resolve_background_spec(
        manifest.bg_thread, manifest.main_thread, resolved_cpus, invalid);
    if (invalid) {
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: event=background_cpus_invalid\n");
        telemetry.log_event(core::LogLevel::Warning, "event=background_cpus_invalid");
    }
    return spec;
}

void finish_sm_run(nexigen::sm::StateManager& manager,
                   std::optional<nexigen::sm::RootLifecycleClient>& lifecycle,
                   nexigen::sm_telemetry_detail::SmTelemetry& telemetry) {
    telemetry.log_event(nexigen::core::LogLevel::Info, "event=sm_stopping");
    telemetry.flush();
    // Shutdown sequencing (REQ_SM_005): application groups to Off, request
    // RootFG Shutdown (never Off), then EM owns the final Off. The host
    // advances synchronously when no EM lifecycle client is available.
    manager.begin_shutdown();
    if (lifecycle) {
        (void)lifecycle->request_state("Shutdown", std::chrono::milliseconds(500));
    }
    (void)manager.complete_shutdown();
    telemetry.flush();
    std::printf("nexigen-sm: stopping\n");
}

[[nodiscard]] int run_sm(const Options& options) {
    std::optional<nexigen::com::RunScope> start_scope;
    if (!resolve_start_scope(start_scope)) {
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: invalid NEXIGEN_RUN_ID\n");
        return 1;
    }
    nexigen::sm::SmManifest manifest;
    if (!load_manifest(options, manifest)) {
        return 1;
    }
    if (!apply_main_thread_overrides(options, manifest.main_thread)) {
        return 1;
    }

    std::string app_id_error;
    const nexigen::core::AppId app_id =
        nexigen::sm_telemetry_detail::resolve_app_id(options.app_id, app_id_error);
    if (!app_id_error.empty()) {
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: %s\n", app_id_error.c_str());
        return 2;
    }

    nexigen::sm_telemetry_detail::SmTelemetry telemetry;
    std::string telemetry_error;
    if (!start_sm_telemetry(manifest, options, app_id, telemetry, telemetry_error)) {
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: telemetry initialization failed: %s\n",
                     telemetry_error.c_str());
        return 1;
    }
    nexigen::runtime::CpuSet resolved_background_cpus{};
    const nexigen::runtime::ThreadSpec resolved_background_spec =
        resolve_sm_background(manifest, telemetry, resolved_background_cpus);

    auto manager_result = nexigen::sm::StateManager::create(manifest);
    if (!manager_result) {
        std::fprintf(stderr, "nexigen-sm: manifest rejected: application group must declare Off "
                             "and start Off/SafeState\n");
        telemetry.log_event(nexigen::core::LogLevel::Error,
                            "event=manifest_rejected detail=application_group_state");
        return 1;
    }
    nexigen::sm::StateManager& manager = *manager_result;

    // A required audit-thread failure must be reported before transport and
    // recovery-handler setup, so the diagnostic is deterministic even when the
    // transport environment is unavailable.
    const std::string audit_path =
        nexigen::sm_telemetry_detail::resolve_audit_log_path(options.audit_log);
    const nexigen::runtime::ThreadSpec audit_spec =
        nexigen::runtime::effective_thread_spec(manifest.audit_thread, resolved_background_spec);
    nexigen::sm::TransitionAudit audit(audit_path, audit_spec, &mirror_transition_thunk,
                                       &telemetry);
    if (!audit_started(audit, telemetry, audit_path)) {
        return 1;
    }

    nexigen::runtime::ThreadApplyReport main_report{};
    bool mlock_applied = false;
    if (!apply_sm_runtime(manifest, telemetry, main_report, mlock_applied)) {
        telemetry.log_event(nexigen::core::LogLevel::Error, "event=runtime_config_failed");
        return 1;
    }

    Session session;
    if (start_scope.has_value()) {
        session.run_scope.emplace(std::move(*start_scope));
    }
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

    std::optional<nexigen::sm::RootLifecycleClient> lifecycle =
        open_lifecycle_client(*session.node, options.app_name);

    std::signal(SIGINT, stop_handler);
    std::signal(SIGTERM, stop_handler);

    // Startup sequencing (REQ_SM_001/005): Off -> Startup -> Verify -> Run.
    // The SM enters its own Startup, reports readiness, then gates Verify/Run
    // on the EM's RootFG result. Without an EM the synchronous fallback
    // remains.
    (void)manager.begin_startup();
    if (advance_platform_startup(manager, manifest, optional_ptr(lifecycle), telemetry) != 0) {
        return 1;
    }
    telemetry.log_event(nexigen::core::LogLevel::Info,
                        std::format("event=sm_started groups={}", manager.group_count()));
    std::printf("nexigen-sm: ready (kRunning), supervising %zu function group(s)\n",
                manager.group_count());
    std::fflush(stdout);

    run_loop(session, manager, audit, metrics, pending, optional_ptr(update), lsm.get(), telemetry);
    finish_sm_run(manager, lifecycle, telemetry);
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
