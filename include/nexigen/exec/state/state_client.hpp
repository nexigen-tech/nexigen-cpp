// nexigen::exec — StateClient receiver (change add-sm; change
// add-em-orchestration adds Function Groups + SafeState priority;
// specs exec/state-client + exec/app-suite; design D3/D4).
//
// The EM-side receiver of the State Manager's SetState commands: a
// request-response server on the ordinary channel plus an emergency channel
// (`<channel>Emergency`) reserved for PHM SafeState commands, which
// serve_once drains first — SafeState always overtakes queued ordinary
// transitions. Commands map Function Groups onto the EM's managed processes
// (FunctionGroupRegistry) and execute through the existing ExecutionManager
// start/stop machinery.
//
// NOTE: the definition lives in src/exec/state_client.cpp, built into the
// NEXIGEN_ENABLE_COM-gated `nexigen_state_client` target (the class depends
// on nexigen::com, which only exists behind the gate).
#pragma once

#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nexigen/app/run_identity.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/server.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/exec/control/control_host.hpp>
#include <nexigen/exec/control/execution_manager.hpp>
#include <nexigen/exec/state/execution_state_tracker.hpp>
#include <nexigen/exec/control/function_group_registry.hpp>
#include <nexigen/contracts/state_ack.hpp>
#include <nexigen/contracts/state_command.hpp>
#include <nexigen/contracts/application_lifecycle_event.hpp>
#include <nexigen/recorder/recorder_status.hpp>

namespace nexigen::exec {

/// @brief The EM-side receiver of `SetState` commands from the State Manager.
///
/// Owns the ordinary request-response server and its emergency companion
/// (`<name>Emergency`), borrows the `FunctionGroupRegistry` and
/// `ExecutionManager` that execute switches, and records the last command for
/// diagnostics. The caller pumps `serve_once` from one control thread; the
/// class is not synchronized internally. SafeState commands on the emergency
/// channel always overtake queued ordinary transitions. Cold path only.
///
/// @note Spec `exec/state-client`, requirement "StateClient command
///       reception".
/// @note Spec `exec/state-client`, requirement "SafeState priority".
/// @warning `registry` and `manager` must outlive the client, and the client
///          must be served from a single thread.
class StateClient {
public:
    /// @brief Open the ordinary command channel plus its emergency channel and
    ///        bind the execution dependencies.
    ///
    /// Creates a server on `name` and on `<name>Emergency`, then stores the
    /// group registry, the manager, and the run identity used to derive
    /// instance directories.
    ///
    /// @param node Com node owning both servers; must outlive the client.
    /// @param name Ordinary command service name.
    /// @param registry Function Group registry; borrowed, must outlive the
    ///        client.
    /// @param manager ExecutionManager used to start and stop processes;
    ///        borrowed, must outlive the client.
    /// @param identity Run identity used to derive `<run_dir>/<app>/<instance>`
    ///        directories and the run-scoped readiness channel.
    /// @param tracker Optional readiness/completion tracker; borrowed, must
    ///        outlive the client. When present, a switch to `Run` is confirmed
    ///        only after every bound daemon reported readiness and every bound
    ///        oneshot exited 0. A null tracker keeps the legacy unconditional
    ///        confirmation. The client opens the per-application
    ///        `Nexigen/<run_id>/EM/State/<app>` event listeners (or standalone
    ///        `Nexigen/EM/State/<app>` when no run id is set) and feeds the
    ///        tracker from them, so the host only has to pump `serve_once`.
    /// @return A ready client, or the com error from either server or a state
    ///         channel creation.
    /// @note Spec `exec/state-client`, requirement "StateClient command
    ///       reception".
    /// @note Spec `exec/state-client`, requirement "SafeState priority".
    /// @note Spec `exec/process-types`, requirement "State change is confirmed
    ///       by readiness and completion".
    [[nodiscard]] static com::Result<StateClient>
    create(com::Node& node, const com::ServiceName& name, FunctionGroupRegistry& registry,
           ExecutionManager& manager, const app::RunIdentity& identity,
           ExecutionStateTracker* tracker = nullptr) noexcept;

    /// @brief Move construct a client, transferring both servers.
    StateClient(StateClient&&) noexcept = default;

    /// @brief Move assign a client, transferring both servers.
    /// @return The destination client.
    StateClient& operator=(StateClient&&) noexcept = default;

    /// @brief Install suite-owned process start/stop handlers.
    ///
    /// @param start Handler invoked instead of `ExecutionManager::start`.
    /// @param stop Handler invoked instead of `ExecutionManager::stop`.
    void set_process_handlers(ProcessHandler start, ProcessHandler stop) noexcept {
        start_handler_ = std::move(start);
        stop_handler_ = std::move(stop);
    }

    /// @brief Request one Function Group state through the receiver logic.
    ///
    /// @param group Function Group name.
    /// @param target Target state name.
    /// @return Transition result.
    [[nodiscard]] nexigen::contracts::StateResult request_state(std::string_view group,
                                                                std::string_view target) noexcept;

    /// @brief Execute one received `SetState` command.
    ///
    /// Applies requester authorization, RootFG `Off` ownership, and the
    /// shared transition engine. Used by `serve_from` and by tests that need to
    /// exercise the exact command path.
    ///
    /// @param command Command to execute.
    /// @return Transition result.
    [[nodiscard]] nexigen::contracts::StateResult
    execute(const nexigen::contracts::StateCommand& command) noexcept;

    /// @brief Current state of one Function Group.
    ///
    /// @param group Function Group name.
    /// @return The state name, `Undefined` after a failed transition, or an
    ///         empty view for an unknown group.
    [[nodiscard]] std::string_view group_state(std::string_view group) const noexcept;

    /// @brief Whether a transition is currently running for one group.
    ///
    /// @param group Function Group name.
    /// @return `true` while a requested state has not been confirmed yet.
    [[nodiscard]] bool transition_active(std::string_view group) const noexcept;

    /// @brief Reset every group to its first declared state.
    ///
    /// Drops in-flight transitions and re-arms the tracker so a subsequent
    /// request starts the configured processes again. Used before a
    /// whole-suite restart.
    void reset_groups() noexcept;

    /// @brief Record the EM-owned `RootFG` `Off` state.
    ///
    /// `Off` cannot be requested through `execute`; the suite supervisor calls
    /// this on operator stop or terminal failure.
    void shutdown_machine() noexcept;

    /// @brief Serve one pending command.
    ///
    /// First drains the per-application readiness channels into the tracker,
    /// then the emergency channel (SafeState overtakes), then the ordinary
    /// channel. A handled command is executed and acknowledged; the
    /// last-command diagnostic is updated.
    ///
    /// @return `true` when a command was handled, `false` when none was
    ///         pending, or the com error from a state channel, receive, or
    ///         acknowledge.
    /// @note Spec `exec/state-client`, requirement "SafeState priority".
    /// @note Spec `exec/state-client`, scenario "Ordinary transitions proceed afterwards".
    /// @note Spec `exec/process-types`, requirement "Daemon readiness is
    ///       reported".
    [[nodiscard]] com::Result<bool> serve_once() noexcept;

    /// @brief Stop every application bound to a group and reset the tracker.
    ///
    /// Used by the EM host on shutdown. Unknown and duplicate bindings are
    /// handled once; a failed stop does not prevent the remaining stops.
    ///
    /// @note Spec `exec/state-client`, requirement "Function Group execution".
    void stop_all() noexcept;

    /// @brief Whether the configured metrics bridge is waiting for a fresh
    ///        recorder `Recording` heartbeat.
    ///
    /// @return `true` while the bridge is configured but intentionally unstarted
    ///         because the recorder has not yet reported fresh `Recording`.
    /// @note Spec `exec/root-function-group`, scenario "Bridge does not gate
    ///       RootFG readiness"; observable awaiting state.
    [[nodiscard]] bool awaiting_recorder() const noexcept { return bridge_awaiting_recorder_; }

    /// @brief Cold-path diagnostic (mandate 9): service name + last command.
    ///
    /// @return `StateClient(service=<name>, last_command=<text>)`.
    /// @note Spec `exec/state-client`, requirement "StateClient diagnostics".
    [[nodiscard]] std::string to_string() const;

private:
    /// @brief One application's readiness event channel.
    struct StateChannel {
        std::string app{}; ///< Application whose state is reported.
        std::optional<com::Subscriber<nexigen::contracts::ApplicationLifecycleEvent>> subscriber{};
    };

    /// @brief Open per-application phase channels and register tracker rows.
    ///
    /// @param node Com node owning the subscribers.
    /// @param registry Function Group registry.
    /// @param identity Run identity supplying the run scope.
    /// @param tracker Readiness tracker receiving the initial registrations.
    /// @return Channels on success, or a mapped construction error.
    [[nodiscard]] static com::Result<std::vector<StateChannel>>
    create_phase_channels(com::Node& node, const FunctionGroupRegistry& registry,
                          const app::RunIdentity& identity,
                          ExecutionStateTracker* tracker) noexcept;

    /// @brief One in-flight Function Group transition.
    struct GroupTransition {
        bool active{false};                       ///< Transition currently running.
        std::string requested{};                  ///< Requested state.
        std::vector<std::string> target_apps{};   ///< Applications configured for the target.
        std::vector<std::string> pending_start{}; ///< Applications waiting for dependencies.
        std::uint64_t deadline_ns{0};             ///< Startup deadline for the current attempt.
        std::uint32_t attempts{0};                ///< Startup attempts used.
        std::uint64_t request_id{0};              ///< Requester id owning the transition.
    };

    /// @brief Construct a client from prepared servers and borrowed services.
    ///
    /// @param name Ordinary command service name.
    /// @param server Ordinary request-response server.
    /// @param emergency_server Emergency SafeState server.
    /// @param registry Borrowed Function Group registry.
    /// @param manager Borrowed execution manager.
    /// @param identity Run identity for instance directory derivation.
    /// @param tracker Optional readiness/completion tracker.
    /// @param state_channels Per-application readiness listeners.
    StateClient(com::ServiceName name,
                com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck> server,
                com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>
                    emergency_server,
                FunctionGroupRegistry* registry, ExecutionManager* manager,
                app::RunIdentity identity, ExecutionStateTracker* tracker,
                std::vector<StateChannel> state_channels,
                std::optional<com::Subscriber<recorder::RecorderStatus>> recorder_status) noexcept;

    /// @brief Receive from one channel, execute the command, and acknowledge.
    ///
    /// @param server Channel to poll.
    /// @return `true` when a command was received and acknowledged, `false`
    ///         when none was pending, or a com error.
    [[nodiscard]] com::Result<bool>
    serve_from(com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>&
                   server) noexcept;

    /// @brief Execute one `SetState` command through the transition engine.
    ///
    /// Stops the group's bound processes for Off-like targets and starts them
    /// otherwise. An unmapped group is rejected; a failing start/stop
    /// acknowledges rejection. On full success the registry's group state is
    /// updated.
    ///
    /// @param command Command to execute.
    /// @return `true` when the whole group switched, `false` on an unknown
    ///         group or a failed process step.
    /// @note Spec `exec/state-client`, requirement "Function Group execution".
    /// @note Spec `exec/state-client-access-control`, requirement
    ///       "Function-Group-port authorization".
    [[nodiscard]] nexigen::contracts::StateResult
    execute_impl(const nexigen::contracts::StateCommand& command, bool enforce_access) noexcept;

    /// @brief Start or replace one group transition.
    ///
    /// @param index Group index.
    /// @param target Requested state.
    /// @param request_id Requester id; 0 = no cancellation semantics.
    /// @return Transition result for the new request.
    [[nodiscard]] nexigen::contracts::StateResult
    begin_transition(std::size_t index, std::string_view target, std::uint64_t request_id) noexcept;

    /// @brief Execute a transition once the request-id checks passed.
    ///
    /// @param index Group index.
    /// @param target Requested state.
    /// @param request_id Requester id.
    /// @param current Effective source state.
    /// @return Transition result.
    [[nodiscard]] nexigen::contracts::StateResult
    start_transition(std::size_t index, std::string_view target, std::uint64_t request_id,
                     std::string_view current) noexcept;

    /// @brief Apply full-group stop targets (RootFG Off and off-like app states).
    [[nodiscard]] nexigen::contracts::StateResult
    apply_stop_target(std::size_t index, std::string_view target, bool& handled) noexcept;
    /// @brief Fill transition fields and place the optional recorder first.
    void prepare_group_transition(std::size_t index, GroupTransition& transition,
                                  std::string_view target, std::uint64_t request_id) noexcept;

    /// @brief Advance an in-flight transition.
    ///
    /// @param index Group index.
    /// @return `InProgress`, `Success`, or a terminal failure.
    [[nodiscard]] nexigen::contracts::StateResult advance_transition(std::size_t index) noexcept;

    /// @brief Commit a satisfied transition.
    [[nodiscard]] nexigen::contracts::StateResult
    complete_transition(std::size_t index, GroupTransition& transition) noexcept;
    /// @brief Detect and record a failed target application.
    [[nodiscard]] bool transition_failed(std::size_t index, GroupTransition& transition) noexcept;
    /// @brief Effective restart budget across the transition's target apps.
    [[nodiscard]] std::uint32_t restart_budget(const GroupTransition& transition) const noexcept;
    /// @brief Stop and restart applications that have not started yet.
    void restart_attempting_apps(std::size_t index, GroupTransition& transition) noexcept;

    /// @brief Stop applications that are not needed or that change configuration.
    ///
    /// @param index Group index.
    /// @param current Current/in-flight state.
    /// @param target Requested state.
    /// @return `Success` or `OperationFailed`.
    [[nodiscard]] nexigen::contracts::StateResult
    stop_unneeded(std::size_t index, std::string_view current, std::string_view target) noexcept;

    /// @brief Stop one application using the current state's termination timeout.
    ///
    /// @param index Group index.
    /// @param app_name Application name.
    /// @return `Success` or `OperationFailed`.
    [[nodiscard]] nexigen::contracts::StateResult stop_app(std::size_t index,
                                                           std::string_view app_name) noexcept;

    /// @brief Start one application in one state.
    ///
    /// @param index Group index.
    /// @param app_name Application name.
    /// @param state Target state.
    /// @return `Success` or `OperationFailed`.
    [[nodiscard]] nexigen::contracts::StateResult
    start_app(std::size_t index, std::string_view app_name, std::string_view state) noexcept;

    /// @brief Start target applications whose dependencies are satisfied.
    ///
    /// @param index Group index.
    void launch_ready_apps(std::size_t index) noexcept;

    /// @brief Stop every application bound to one group.
    ///
    /// @param index Group index.
    /// @return `Success` when every stop succeeded; `OperationFailed` otherwise.
    [[nodiscard]] nexigen::contracts::StateResult stop_group(std::size_t index) noexcept;

    /// @brief Whether a bound application must not be started again.
    ///
    /// A ready daemon, an already-exited or failed process, and a oneshot
    /// still awaiting its `exit.json` are skipped so a retried `Run` cannot
    /// launch a second instance.
    ///
    /// @param app_name Application name.
    /// @return `true` when the application must be skipped.
    [[nodiscard]] bool should_skip_start(std::string_view app_name) const noexcept;

    /// @brief Drain pending readiness events into the tracker.
    ///
    /// @return Empty status, or a com error from a listener.
    [[nodiscard]] com::Status poll_state_channels() noexcept;

    /// @brief Drain recorder status samples and track the latest `Recording`
    ///        heartbeat.
    void poll_recorder_status() noexcept;
    /// @brief Whether the latest recorder heartbeat is fresh (2 s TTL).
    [[nodiscard]] bool recorder_fresh() noexcept;
    /// @brief Schedule a retry for an unstarted metrics bridge.
    ///
    /// @param state RootFG state in which the bridge configuration exists.
    void schedule_optional_bridge_retry(std::string_view state) noexcept;
    /// @brief Start the optional metrics bridge once the recorder is fresh.
    void retry_optional_bridge() noexcept;
    /// @brief Whether a process startup configuration's dependencies are ready.
    ///
    /// @param config Startup configuration; null means no declared dependencies.
    /// @return `true` when every dependency and the time-base gate are ready.
    [[nodiscard]] bool
    dependencies_ready_for(const StateDependentStartupConfig* config) const noexcept;
    /// @brief Record that the optional bridge is awaiting a recorder heartbeat.
    ///
    /// @param transition Active RootFG transition.
    void schedule_bridge_awaiting(const GroupTransition& transition) noexcept;
    /// @brief Isolate optional process launch failures from RootFG transitions.
    ///
    /// @param app Optional process name.
    /// @param transition Active RootFG transition.
    /// @return `true` when the failure was isolated as non-gating.
    [[nodiscard]] bool handle_optional_launch_failure(std::string_view app,
                                                      const GroupTransition& transition) noexcept;
    /// @brief Reset optional retry state after a successful process launch.
    ///
    /// @param app Launched process name.
    void note_launch_success(std::string_view app) noexcept;
    /// @brief Resolve the active RootFG state for a pending bridge retry.
    ///
    /// @param bridge Configured bridge process name.
    /// @param state Receives the resolved state when retry may proceed.
    /// @return `true` when a retry should be attempted now.
    [[nodiscard]] bool prepare_bridge_retry_state(const std::string& bridge,
                                                  std::string& state) noexcept;
    /// @brief Schedule the optional bridge relaunch after an unexpected exit.
    ///
    /// Mirrors the optional recorder retry behavior while RootFG is active:
    /// fresh recorder heartbeats schedule a bounded retry; a stale heartbeat
    /// leaves the bridge awaiting recorder and relaunches once Recording is
    /// fresh again.
    void handle_optional_bridge_exit() noexcept;

    /// @brief Poll `exit.json` for all pending processes and record their result.
    void poll_process_exits() noexcept;

    /// @brief Schedule a background retry for the optional recorder process.
    void schedule_optional_recorder_retry(std::string_view state) noexcept;
    /// @brief Retry the optional recorder when its timer is due.
    void retry_optional_recorder() noexcept;

    /// @brief Control instance directory of one application.
    ///
    /// @param app_name Application name.
    /// @return `<run_dir>/<app_name>/<instance_id>` from the stored identity.
    [[nodiscard]] std::string instance_dir_for(std::string_view app_name) const;

    com::ServiceName service_name_; ///< Ordinary service name.
    com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>
        server_; ///< Ordinary command server.
    com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>
        emergency_server_;                          ///< Emergency SafeState server.
    FunctionGroupRegistry* registry_{nullptr};      ///< Borrowed group registry.
    ExecutionManager* manager_{nullptr};            ///< Borrowed execution manager.
    app::RunIdentity identity_;                     ///< Run identity for instance paths.
    ExecutionStateTracker* tracker_{nullptr};       ///< Optional readiness tracker.
    std::vector<StateChannel> state_channels_{};    ///< Per-application readiness channels.
    std::vector<std::string> pending_exits_{};      ///< Started processes awaiting `exit.json`.
    std::vector<GroupTransition> transitions_{};    ///< One transition state per group.
    std::vector<std::uint64_t> last_request_ids_{}; ///< Last accepted id per group.
    ProcessHandler start_handler_{};                ///< Suite-owned start callback.
    ProcessHandler stop_handler_{};                 ///< Suite-owned stop callback.
    std::string last_command_{};                    ///< Last handled command diagnostic.
    bool optional_retry_pending_{false};            ///< Recorder retry scheduled.
    std::uint64_t optional_retry_due_ns_{0};        ///< Next recorder retry deadline.
    std::uint32_t optional_retries_used_{0};        ///< Recorder retries used in this episode.
    std::string optional_retry_state_{};            ///< RootFG state for recorder retry.
    std::optional<com::Subscriber<recorder::RecorderStatus>>
        recorder_status_{};                  ///< Recorder heartbeat.
    std::uint64_t recorder_heartbeat_ns_{0}; ///< Last fresh `Recording` sample.
    bool recorder_have_heartbeat_{false};    ///< Whether a heartbeat was seen.
    bool bridge_awaiting_recorder_{false};   ///< Bridge configured, waiting for recorder.
    std::uint64_t bridge_retry_due_ns_{0};   ///< Next bridge launch/retry instant.
    std::uint32_t bridge_retries_used_{0};   ///< Bridge launch retries used.
    std::string bridge_retry_state_{};       ///< RootFG state for bridge launch.
};

/// @brief Free helper (mandate 9): mirrors the member.
///
/// @param client Client to render.
/// @return The same text as `client.to_string()`.
[[nodiscard]] inline std::string to_string(const StateClient& client) {
    return client.to_string();
}

} // namespace nexigen::exec

/// @brief The StateClient formats as its diagnostic string (mandate 11).
template <> struct std::formatter<nexigen::exec::StateClient> : std::formatter<std::string_view> {
    /// @brief Format the client through its `to_string()` member.
    ///
    /// @tparam Ctx `std::formatter` context type.
    /// @param client Client to format.
    /// @param ctx Format context receiving the text.
    /// @return The context's output iterator.
    template <class Ctx> auto format(const nexigen::exec::StateClient& client, Ctx& ctx) const {
        const std::string text = client.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
