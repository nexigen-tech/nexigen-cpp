// nexigen::tools::sm — private shared state, structs and cross-TU declarations.
#pragma once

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

#include "sm_options.hpp"
#include "sm_telemetry.hpp"
#include "../detail/daemon_placement.hpp"

namespace nexigen::tools::sm {

using Clock = std::chrono::steady_clock;

template <std::size_t N> void copy_c_string(char (&dest)[N], std::string_view source) noexcept {
    const std::size_t length = source.size() < N - 1U ? source.size() : N - 1U;
    source.copy(dest, length);
    dest[length] = '\0';
}
extern std::atomic<bool> g_stop;
void stop_handler(int /*signal*/);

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

struct BackgroundPlacement {
    nexigen::runtime::CpuSet cpus{};
    std::uint64_t pin_mask{0};
    std::uint64_t available_mask{0};
};
enum class StartupGate { Success, Failed, Unavailable };

// Cross-TU declarations.
void record_request_metrics(nexigen::sm::SmMetrics& metrics,
                            nexigen::contracts::TransitionResult result) noexcept;
void serve_one_request(TriggerServer& server, nexigen::sm::StateManager& manager,
                       nexigen::sm::StatePublication& publication,
                       nexigen::sm::TransitionPreparation* preparation,
                       nexigen::sm::UpdateCoordinator* update, nexigen::sm::LsmRuntime* lsm,
                       nexigen::sm::TransitionAudit& audit, nexigen::sm::SmMetrics& metrics,
                       std::vector<PendingTransition>& pending, std::uint64_t request_id,
                       Clock::time_point now);
void journal_final_outcome(nexigen::sm::StateManager& manager, nexigen::sm::TransitionAudit& audit,
                           nexigen::sm::SmMetrics& metrics, const PendingTransition& pending,
                           nexigen::contracts::TransitionResult result,
                           Clock::time_point now) noexcept;
void drive_pending(nexigen::sm::StateManager& manager, EmClient& em_client,
                   EmClient& em_emergency_client, nexigen::sm::TransitionAudit& audit,
                   nexigen::sm::SmMetrics& metrics, std::vector<PendingTransition>& pending,
                   Clock::time_point now);
void install_recovery_actuation(Session& session, nexigen::sm::StateManager& manager);

[[nodiscard]] bool load_manifest(const Options& options, nexigen::sm::SmManifest& manifest);
[[nodiscard]] bool apply_main_thread_overrides(const Options& options,
                                               nexigen::runtime::ThreadSpec& main_thread);
[[nodiscard]] bool apply_sm_runtime(const nexigen::sm::SmManifest& manifest,
                                    nexigen::sm_telemetry_detail::SmTelemetry& telemetry,
                                    nexigen::runtime::ThreadApplyReport& report,
                                    bool& mlock_applied);
[[nodiscard]] bool open_transport(Session& session);
[[nodiscard]] std::string channel_name(const Session& session, std::string_view stream);
[[nodiscard]] bool open_state_channels(Session& session, nexigen::sm::StateManager& manager,
                                       const nexigen::sm::SmManifest& manifest);
void open_control_channels(Session& session, const nexigen::sm::SmManifest& manifest);

void run_loop(Session& session, nexigen::sm::StateManager& manager,
              nexigen::sm::TransitionAudit& audit, nexigen::sm::SmMetrics& metrics,
              std::vector<PendingTransition>& pending, nexigen::sm::UpdateCoordinator* update,
              nexigen::sm::LsmRuntime* lsm, nexigen::sm_telemetry_detail::SmTelemetry& telemetry);
[[nodiscard]] StartupGate gate_machine_startup(
    nexigen::sm::StateManager& manager, nexigen::sm::RootLifecycleClient& lifecycle,
    const nexigen::sm::SmManifest& manifest, nexigen::sm_telemetry_detail::SmTelemetry& telemetry);
[[nodiscard]] std::optional<nexigen::sm::UpdateCoordinator>
open_update_coordinator(Session& session, nexigen::sm::StateManager& manager,
                        const Options& options);
[[nodiscard]] nexigen::core::Result<std::unique_ptr<nexigen::sm::LsmRuntime>>
open_lsm_runtime(const nexigen::sm::SmManifest& manifest, nexigen::sm::StateManager& manager,
                 Session& session);
[[nodiscard]] int advance_platform_startup(nexigen::sm::StateManager& manager,
                                           const nexigen::sm::SmManifest& manifest,
                                           nexigen::sm::RootLifecycleClient* lifecycle,
                                           nexigen::sm_telemetry_detail::SmTelemetry& telemetry);
[[nodiscard]] BackgroundPlacement
compute_background_placement(const nexigen::sm::SmManifest& manifest,
                             const Options& options) noexcept;
[[nodiscard]] bool start_sm_telemetry(const nexigen::sm::SmManifest& manifest,
                                      const Options& options, nexigen::core::AppId app_id,
                                      nexigen::sm_telemetry_detail::SmTelemetry& telemetry,
                                      std::string& error) noexcept;
void mirror_transition_thunk(void* context, const nexigen::sm::TransitionRecord& record) noexcept;
[[nodiscard]] bool audit_started(const nexigen::sm::TransitionAudit& audit,
                                 nexigen::sm_telemetry_detail::SmTelemetry& telemetry,
                                 std::string_view path) noexcept;
[[nodiscard]] bool resolve_start_scope(std::optional<nexigen::com::RunScope>& out);
std::optional<nexigen::sm::RootLifecycleClient> open_lifecycle_client(nexigen::com::Node& node,
                                                                      const std::string& app_name);
[[nodiscard]] nexigen::runtime::ThreadSpec
resolve_sm_background(const nexigen::sm::SmManifest& manifest,
                      nexigen::sm_telemetry_detail::SmTelemetry& telemetry,
                      nexigen::runtime::CpuSet& resolved_cpus);
void finish_sm_run(nexigen::sm::StateManager& manager,
                   std::optional<nexigen::sm::RootLifecycleClient>& lifecycle,
                   nexigen::sm_telemetry_detail::SmTelemetry& telemetry);
[[nodiscard]] int run_sm(const Options& options);

} // namespace nexigen::tools::sm
