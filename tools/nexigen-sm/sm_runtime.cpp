// nexigen::tools::sm — arbitration loop, startup gate, telemetry and daemon run.
#include "sm_state.hpp"

#include <format>

namespace nexigen::tools::sm {

std::atomic<bool> g_stop{false};

void stop_handler(int /*signal*/) {
    g_stop.store(true, std::memory_order_relaxed);
}

void process_tick_event(Session& session, nexigen::sm::StateManager& manager,
                        nexigen::sm::TransitionAudit& audit, nexigen::sm::SmMetrics& metrics,
                        std::vector<PendingTransition>& pending,
                        nexigen::sm::UpdateCoordinator* update, nexigen::sm::LsmRuntime* lsm,
                        nexigen::sm_telemetry_detail::SmTelemetry& telemetry,
                        Clock::time_point now) {
    if (session.update_server && update != nullptr) {
        (void)update->serve_once(*session.update_server);
    }
    for (std::size_t i = 0; i < manager.group_count() * 2U; ++i) {
        serve_one_request(*session.trigger_server, manager, *session.publication,
                          session.preparation ? &*session.preparation : nullptr, update, lsm, audit,
                          metrics, pending, session.next_request_id++, now);
    }
    if (session.em_client && session.em_emergency_client) {
        drive_pending(manager, *session.em_client, *session.em_emergency_client, audit, metrics,
                      pending, now);
    }
    if (session.health) {
        (void)session.health->emit(1);
    }
    telemetry.tick(now, metrics, audit);
}

void process_waitset_event(Session& session, nexigen::sm::StateManager& manager,
                           nexigen::sm::TransitionAudit& audit, nexigen::sm::SmMetrics& metrics,
                           std::vector<PendingTransition>& pending,
                           nexigen::sm::UpdateCoordinator* update, nexigen::sm::LsmRuntime* lsm,
                           nexigen::sm_telemetry_detail::SmTelemetry& telemetry,
                           const nexigen::com::WaitSetAttachmentId& attachment) {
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
        process_tick_event(session, manager, audit, metrics, pending, update, lsm, telemetry, now);
    }
}

/// Arbitration loop (REQ_SM_013): block in the kernel, wake on the recovery
/// event or the flush tick, and exit when the stop handler fires.
void run_loop(Session& session, nexigen::sm::StateManager& manager,
              nexigen::sm::TransitionAudit& audit, nexigen::sm::SmMetrics& metrics,
              std::vector<PendingTransition>& pending, nexigen::sm::UpdateCoordinator* update,
              nexigen::sm::LsmRuntime* lsm, nexigen::sm_telemetry_detail::SmTelemetry& telemetry) {
    while (!g_stop.load(std::memory_order_relaxed)) {
        const auto waited = session.waitset->wait_and_process_once_with_timeout(
            [&](const nexigen::com::WaitSetAttachmentId& attachment)
                -> nexigen::com::CallbackProgression {
                process_waitset_event(session, manager, audit, metrics, pending, update, lsm,
                                      telemetry, attachment);
                return nexigen::com::CallbackProgression::Continue;
            },
            std::chrono::milliseconds(200));
        (void)waited;
    }
}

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

int prepare_sm_startup(const Options& options, std::optional<nexigen::com::RunScope>& start_scope,
                       nexigen::sm::SmManifest& manifest) {
    if (!resolve_start_scope(start_scope)) {
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: invalid NEXIGEN_RUN_ID\n");
        return 1;
    }
    if (!load_manifest(options, manifest)) {
        return 1;
    }
    if (!apply_main_thread_overrides(options, manifest.main_thread)) {
        return 1;
    }
    std::string app_id_error;
    static_cast<void>(nexigen::sm_telemetry_detail::resolve_app_id(options.app_id, app_id_error));
    if (!app_id_error.empty()) {
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: %s\n", app_id_error.c_str());
        return 2;
    }
    return 0;
}

[[nodiscard]] int run_sm(const Options& options) {
    std::optional<nexigen::com::RunScope> start_scope;
    nexigen::sm::SmManifest manifest;
    const int prepared = prepare_sm_startup(options, start_scope, manifest);
    if (prepared != 0) {
        return prepared;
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

} // namespace nexigen::tools::sm
