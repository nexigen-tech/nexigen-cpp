// nexigen-phmd — manifest, placement, monitors, loop, shutdown and daemon run.
#include "phmd_state.hpp"

#include <format>

namespace nexigen::tools::phmd {

std::atomic<bool> g_stop{false};

void stop_handler(int /*signal*/) {
    g_stop.store(true, std::memory_order_relaxed);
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

/// @brief Cold-path lifecycle diagnostics: scoped service name and applied count.
///
/// @param session Active daemon session (supplies the run scope).
/// @param supervisor Supervision engine holding the lifecycle notification count.
/// @return Diagnostic text naming the run-scoped lifecycle service and count.
[[maybe_unused]] [[nodiscard]] std::string
lifecycle_diagnostics(const Session& session, const phm::Supervisor& supervisor) {
    return std::format("lifecycle_service={} lifecycle_notifications={}",
                       channel_name(session, "PHM/ExecutionState"),
                       supervisor.lifecycle_notifications());
}

[[nodiscard]] std::uint64_t monotonic_raw_now_ns() noexcept {
    ::timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
        return 0U;
    }
    return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

/// Load the PHM manifest and require at least one supervised process.
[[nodiscard]] bool load_manifest(const Options& options, phm::PhmManifest& manifest,
                                 std::string_view run_id) {
    std::string text;
    if (options.manifest_sha256.empty()) {
        const auto read = core::settings_io::read_text_file(options.manifest_path, text);
        if (read != core::settings_io::FileRead::Ok) {
            std::fprintf(stderr,
                         "OBS-BOOT nexigen-phmd: event=manifest_rejected: cannot open "
                         "manifest '%s'\n",
                         options.manifest_path.c_str());
            return false;
        }
    } else {
        auto verified =
            core::integrity::read_verified(options.manifest_path, options.manifest_sha256);
        if (!verified) {
            std::fprintf(stderr, "OBS-BOOT nexigen-phmd: event=manifest_rejected: manifest "
                                 "digest verification failed\n");
            return false;
        }
        text = std::move(*verified);
    }
    const nlohmann::json parsed = nlohmann::json::parse(text, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        std::fprintf(stderr,
                     "OBS-BOOT nexigen-phmd: event=manifest_rejected: manifest '%s' is not "
                     "valid JSON\n",
                     options.manifest_path.c_str());
        return false;
    }
    const phm::PhmManifest defaults{};
    if (!nexigen::tools::daemon_placement::strict_thread_field(parsed, "main_thread",
                                                               defaults.main_thread) ||
        !nexigen::tools::daemon_placement::strict_thread_field(parsed, "bg_thread",
                                                               defaults.bg_thread) ||
        !nexigen::tools::daemon_placement::strict_thread_field(parsed, "fault_storage_thread",
                                                               defaults.fault_storage_thread) ||
        !nexigen::tools::daemon_placement::strict_bool_field(parsed, "lock_memory")) {
        std::fprintf(stderr,
                     "OBS-BOOT nexigen-phmd: event=manifest_rejected: invalid thread spec\n");
        return false;
    }
    from_json(parsed, manifest);
    if (manifest.processes.empty()) {
        std::fprintf(stderr, "OBS-BOOT nexigen-phmd: event=manifest_rejected: manifest declares no "
                             "processes\n");
        return false;
    }
    std::string validation_error;
    if (const auto valid = phm::validate_phm_manifest(manifest, validation_error, run_id); !valid) {
        std::fprintf(stderr,
                     "OBS-BOOT nexigen-phmd: event=manifest_rejected: invalid manifest: %s\n",
                     validation_error.c_str());
        return false;
    }
    return true;
}

[[nodiscard]] bool apply_main_thread_overrides(const Options& options,
                                               runtime::ThreadSpec& main_thread) {
    if (options.numeric_invalid) {
        std::fprintf(stderr, "nexigen-phmd: invalid scheduler config\n");
        return false;
    }
    if (options.core_mask.has_value()) {
        main_thread.set_cpus(runtime::CpuSet::from_core_mask(*options.core_mask));
    }
    if (options.priority.has_value()) {
        const auto scheduled = main_thread.set_scheduler(main_thread.policy(), *options.priority);
        if (!scheduled) {
            std::fprintf(stderr, "nexigen-phmd: invalid scheduler config\n");
            return false;
        }
    }
    return main_thread.validate().has_value();
}

[[nodiscard]] bool apply_phm_runtime(const phm::PhmManifest& manifest, TelemetryRuntime& tel,
                                     runtime::ThreadApplyReport& report, bool& mlock_applied) {
    const core::Status status = runtime::apply_thread_spec_self(manifest.main_thread, report);
    if (!status) {
        emit_phm_line(tel, core::LogLevel::Error,
                      nexigen::tools::daemon_placement::thread_spec_failed_line(report));
        std::fprintf(stderr, "nexigen-phmd: applying thread spec failed\n");
        log_event(tel, core::LogLevel::Error, "configure_realtime_failed");
        return false;
    }
    if (report.failed() != 0U || report.rollback_failed() != 0U) {
        emit_phm_line(tel, core::LogLevel::Warning,
                      nexigen::tools::daemon_placement::thread_spec_warning_line(report));
    }
    mlock_applied = false;
    if (manifest.lock_memory) {
        mlock_applied = nexigen::tools::daemon_placement::try_mlock_memory();
        if (!mlock_applied) {
            emit_phm_line(tel, core::LogLevel::Warning, "event=mlockall_failed");
        }
    }
    const std::string summary =
        nexigen::tools::daemon_placement::runtime_placement_line(report, mlock_applied);
    std::fprintf(stderr, "OBS-BOOT nexigen-phmd: %s\n", summary.c_str());
    log_line(tel, core::LogLevel::Info, summary);
    return true;
}

/// One transport Node shared by telemetry and the monitoring channels.
[[nodiscard]] bool open_node(Session& session) {
    auto node = com::Node::create();
    if (!node) {
        std::fprintf(stderr, "OBS-BOOT nexigen-phmd: node creation failed\n");
        return false;
    }
    session.node.emplace(std::move(*node));
    return true;
}

/// Create the monitoring WaitSet after placement succeeds.
[[nodiscard]] bool open_waitset(Session& session) {
    auto waitset = com::WaitSet::create_without_signal_handling();
    if (!waitset) {
        std::fprintf(stderr, "OBS-BOOT nexigen-phmd: waitset creation failed\n");
        return false;
    }
    session.waitset.emplace(std::move(*waitset));
    return true;
}

/// One Node and one WaitSet shared by every monitored channel.
[[maybe_unused]] [[nodiscard]] bool open_transport(Session& session) {
    return open_node(session) && open_waitset(session);
}

namespace {

bool attach_health_listener(Session& session, std::size_t index, const phm::PhmManifest& manifest,
                            MonitoredProcess& entry, std::string& health_service) {
    health_service = phm::resolve_health_service(manifest.processes[index]);
    const auto health_name = com::ServiceName::create(health_service.c_str());
    if (!health_name.has_value()) {
        return false;
    }
    auto health_listener = com::EventListener::create(*session.node, *health_name);
    if (!health_listener.has_value()) {
        return false;
    }
    auto health_guard = session.waitset->attach_notification(*health_listener);
    if (!health_guard.has_value()) {
        return false;
    }
    entry.health_listener.emplace(std::move(*health_listener));
    entry.health_guard.emplace(std::move(*health_guard));
    return true;
}

void report_health_listener_degraded(const phm::PhmManifest& manifest, std::size_t index,
                                     const std::string& health_service, TelemetryRuntime* tel) {
    if (tel == nullptr) {
        return;
    }
    if (tel->metrics.has_value() && tel->metrics->health_listener_degraded_total != nullptr) {
        tel->metrics->health_listener_degraded_total->inc();
    }
    if (tel->logger.has_value()) {
        tel->logger->warning("event=health_listener_degraded process={} service={}",
                             std::string_view(manifest.processes[index].name),
                             std::string_view(health_service));
    } else {
        std::fprintf(stderr,
                     "OBS-BOOT nexigen-phmd: event=health_listener_degraded process=%s "
                     "service=%s\n",
                     manifest.processes[index].name.c_str(), health_service.c_str());
    }
}

} // namespace

/// Attach one listener per supervised process and track the shortest cycle.
[[nodiscard]] bool attach_processes(Session& session, const phm::PhmManifest& manifest,
                                    std::uint64_t& min_cycle_ms, TelemetryRuntime* tel) {
    for (std::size_t i = 0; i < manifest.processes.size(); ++i) {
        const auto name = com::ServiceName::create(manifest.processes[i].service_name.c_str());
        if (!name) {
            std::fprintf(stderr, "nexigen-phmd: bad service name for '%s'\n",
                         manifest.processes[i].name.c_str());
            return false;
        }
        auto listener = com::EventListener::create(*session.node, *name);
        if (!listener) {
            std::fprintf(stderr, "nexigen-phmd: cannot open channel for '%s'\n",
                         manifest.processes[i].name.c_str());
            return false;
        }
        auto guard = session.waitset->attach_notification(*listener);
        if (!guard) {
            std::fprintf(stderr, "nexigen-phmd: cannot attach channel for '%s'\n",
                         manifest.processes[i].name.c_str());
            return false;
        }
        const std::uint64_t cycle = manifest.processes[i].alive_reference_cycle_ms;
        if (min_cycle_ms == 0U || cycle < min_cycle_ms) {
            min_cycle_ms = cycle;
        }
        // The attachment id must be captured BEFORE the guard moves.
        auto attachment = com::WaitSetAttachmentId::from_guard(*guard);
        MonitoredProcess entry{i, std::move(*listener), std::move(*guard), std::move(attachment)};
        std::string health_service;
        const bool health_ok = attach_health_listener(session, i, manifest, entry, health_service);
        if (!health_ok) {
            report_health_listener_degraded(manifest, i, health_service, tel);
        }
        session.monitored.push_back(std::move(entry));
    }
    return true;
}

/// One shared alive tick at the shortest configured cycle.
[[nodiscard]] bool attach_alive_tick(Session& session, std::uint64_t min_cycle_ms) {
    const auto tick_interval = std::chrono::milliseconds(min_cycle_ms == 0U ? 100U : min_cycle_ms);
    auto tick_guard = session.waitset->attach_interval(tick_interval);
    if (!tick_guard) {
        std::fprintf(stderr, "nexigen-phmd: cannot attach alive tick\n");
        return false;
    }
    session.tick_guard.emplace(std::move(*tick_guard));
    return true;
}

/// Monitoring loop (REQ_PHM_012): sleep in the kernel, wake on a checkpoint or
/// on the alive tick.
void run_loop(Session& session, phm::Supervisor& supervisor, phm::FaultStorage& faults,
              const phm::PhmManifest& manifest, std::vector<phm::SupervisionStatus>& seen,
              phm::ClaimRegistry& registry, TelemetryRuntime& tel, FaultWatch& fault_watch,
              TelemetryWatch& telemetry_watch) {
    phm::RecoveryAckTracker pending{};
    RecorderWatch recorder_watch{};
    while (!g_stop.load(std::memory_order_relaxed)) {
        bool watchdog_reaction = false;
        bool alive_ticked = false;
        const auto waited = session.waitset->wait_and_process_once_with_timeout(
            [&](com::WaitSetAttachmentId attachment) -> com::CallbackProgression {
                const auto now = phm::Supervisor::Clock::now();
                drain_recorder_status(session, tel, recorder_watch, now);
                handle_attachment(session, supervisor, manifest, attachment, registry, faults,
                                  pending, watchdog_reaction, tel, alive_ticked);
                return com::CallbackProgression::Continue;
            },
            std::chrono::milliseconds(200));

        if (!waited && waited.error() != com::Error::InvalidArgument) {
            std::fprintf(stderr, "nexigen-phmd: wait failed\n");
            log_event(tel, core::LogLevel::Error, "waitset_failed");
        }

        const auto now = phm::Supervisor::Clock::now();
        // The wake events are hints, not the source of truth: a lost event must
        // not delay a lifecycle sample or hide an acknowledgement. Draining is
        // non-blocking and cheap, so every cycle re-reads them.
        drain_recorder_status(session, tel, recorder_watch, now);
        drain_acks(session, pending, watchdog_reaction, tel);
        drain_claims(session, registry, tel);
        drain_lifecycle(session, supervisor, manifest, registry, faults, pending, watchdog_reaction,
                        tel);

        apply_recovery(session, supervisor, faults, manifest, seen, pending, watchdog_reaction,
                       tel);
        expire_recoveries(pending, now, watchdog_reaction, tel);
        if (watchdog_reaction && session.watchdog) {
            session.watchdog->stop_feeding();
        }
        // One feed decision per cycle: healthy only when no armed process is
        // Expired. A suspended (Terminated) process keeps its Ok status.
        feed_watchdog(session, tel, supervisor, manifest);
        drain_health(session, tel);
        refresh_status_transitions(session, manifest, supervisor, registry, tel);
        const auto publish_now = std::chrono::steady_clock::now();
        const bool heartbeat_due =
            session.last_status_publish.time_since_epoch().count() == 0 ||
            publish_now - session.last_status_publish >= std::chrono::seconds(1);
        publish_status_snapshot(session, heartbeat_due, tel);

        update_gauges(tel, supervisor, manifest);
        poll_fault_storage(faults, tel, fault_watch);
        poll_telemetry(tel, telemetry_watch);
        if (alive_ticked) {
            poll_fault_storage(faults, tel, fault_watch);
            poll_telemetry(tel, telemetry_watch);
            harvest_metrics(tel);
        }
    }
}

/// Scan a fault log and report the counters; non-zero when a record is corrupt.
[[nodiscard]] int verify_log_mode(const std::string& path) {
    phm::FaultLogReport report{};
    const auto scanned = phm::verify_fault_log(path, report);
    if (!scanned) {
        std::fprintf(stderr, "nexigen-phmd: cannot scan '%s'\n", path.c_str());
        return 1;
    }
    std::printf("nexigen-phmd: %s\n", report.to_string().c_str());
    return report.corrupted == 0U ? 0 : 1;
}

void init_phmd_telemetry(const Options& options, const phm::PhmManifest& manifest, com::Node& node,
                         TelemetryRuntime& telemetry, bool& ready,
                         const runtime::CpuSet& background_cpus) {
    std::uint64_t available_mask = 0U;
    std::uint64_t background_mask = 0U;
    if (runtime::affinity::self_affinity(available_mask).has_value()) {
        for (std::uint32_t cpu = 0U; cpu < 64U; ++cpu) {
            if (background_cpus.contains(cpu)) {
                background_mask |= 1ULL << cpu;
            }
        }
    }
    const bool temp_background_pin = background_mask != 0U && background_mask != available_mask;
    if (temp_background_pin) {
        static_cast<void>(runtime::affinity::pin_self(background_mask));
    }
    ready = init_telemetry(options, manifest, node, background_cpus, telemetry);
    if (temp_background_pin) {
        static_cast<void>(runtime::affinity::pin_self(available_mask));
    }
}

[[nodiscard]] bool attach_monitors(Session& session, const phm::PhmManifest& manifest,
                                   TelemetryRuntime& telemetry) {
    std::uint64_t min_cycle_ms = 0;
    if (!attach_processes(session, manifest, min_cycle_ms, &telemetry)) {
        log_event(telemetry, core::LogLevel::Error, "startup_failed");
        return false;
    }
    if (!attach_alive_tick(session, min_cycle_ms)) {
        log_event(telemetry, core::LogLevel::Error, "startup_failed");
        return false;
    }
    return true;
}

[[nodiscard]] bool open_watchdog(Session& session, const phm::PhmManifest& manifest,
                                 TelemetryRuntime& telemetry) {
    auto watchdog = phm::Watchdog::create(session.watchdog_device, manifest.watchdog);
    if (!watchdog) {
        const std::string device = manifest.watchdog.device.empty() ? std::string("/dev/watchdog")
                                                                    : manifest.watchdog.device;
        std::fprintf(stderr, "nexigen-phmd: cannot open watchdog device '%s'\n", device.c_str());
        if (telemetry.logger.has_value()) {
            telemetry.logger->error("event=watchdog_device_unavailable device={}",
                                    std::string_view(device));
        }
        return false;
    }
    session.watchdog.emplace(std::move(*watchdog));
    if (session.watchdog->enabled()) {
        std::printf("nexigen-phmd: watchdog device=%s timeout_ms=%u feed_period_ms=%u\n",
                    session.watchdog->device_path().c_str(), session.watchdog->timeout_ms(),
                    manifest.watchdog.feed_period_ms);
        std::fflush(stdout);
    }
    return true;
}

void open_application_reporter(const Options& options, Session& session) {
    if (options.app_name.empty()) {
        return;
    }
    auto reporter = nexigen::sm::ApplicationStateReporter::create(*session.node, options.app_name);
    if (reporter) {
        session.reporter.emplace(std::move(*reporter));
    }
}

[[nodiscard]] TelemetryWatch announce_running(Session& session, phm::Supervisor& supervisor,
                                              const phm::PhmManifest& manifest,
                                              TelemetryRuntime& telemetry) {
    if (session.reporter) {
        (void)session.reporter->report(nexigen::contracts::AppState::Running);
    }
    update_gauges(telemetry, supervisor, manifest);
    TelemetryWatch telemetry_watch{};
    telemetry_watch.spool_dropped = telemetry.spool.dropped();
    telemetry_watch.spool_replayed = telemetry.spool.replayed();
    if (telemetry.logger.has_value()) {
        telemetry.logger->info("event=phmd_started processes={}", manifest.processes.size());
    }
    std::printf("nexigen-phmd: supervising %zu process(es)\n", manifest.processes.size());
    std::fflush(stdout);
    return telemetry_watch;
}

void shutdown_phmd(Session& session, TelemetryRuntime& telemetry) {
    if (session.watchdog) {
        session.watchdog->disarm();
    }
    if (telemetry.logger.has_value()) {
        telemetry.logger->info("event=phmd_stopping");
    }
    std::printf("nexigen-phmd: stopping\n");
}

[[nodiscard]] bool open_phmd_telemetry_stage(const Options& options,
                                             const phm::PhmManifest& manifest, Session& session,
                                             TelemetryRuntime& telemetry,
                                             const runtime::CpuSet& background_cpus,
                                             bool background_env_invalid) {
    if (!open_node(session)) {
        return false;
    }
    bool telemetry_ready = false;
    init_phmd_telemetry(options, manifest, *session.node, telemetry, telemetry_ready,
                        background_cpus);
    if (!telemetry_ready) {
        return false;
    }
    if (background_env_invalid) {
        emit_phm_line(telemetry, core::LogLevel::Warning, "event=background_cpus_invalid");
    }
    return true;
}

[[nodiscard]] bool start_phmd_main_placement(const phm::PhmManifest& manifest,
                                             TelemetryRuntime& telemetry, Session& session) {
    runtime::ThreadApplyReport main_report{};
    bool mlock_applied = false;
    if (!apply_phm_runtime(manifest, telemetry, main_report, mlock_applied)) {
        return false;
    }
    return open_waitset(session) && attach_monitors(session, manifest, telemetry);
}

[[nodiscard]] int run_phmd(const Options& options) {
    if (!options.verify_fault_log.empty()) {
        return verify_log_mode(options.verify_fault_log);
    }
    auto env_scope = com::run_scope_from_env_if_present();
    if (!env_scope.has_value()) {
        std::fprintf(stderr, "OBS-BOOT nexigen-phmd: invalid NEXIGEN_RUN_ID\n");
        return 1;
    }
    const std::string_view run_id =
        env_scope->has_value() ? (*env_scope)->run_id_view() : std::string_view{};
    phm::PhmManifest manifest;
    if (!load_manifest(options, manifest, run_id)) {
        return 1;
    }
    if (!apply_main_thread_overrides(options, manifest.main_thread)) {
        return 1;
    }
    runtime::CpuSet resolved_background_cpus{};
    bool background_env_invalid = false;
    const runtime::ThreadSpec resolved_background_spec =
        nexigen::tools::daemon_placement::resolve_background_spec(
            manifest.bg_thread, manifest.main_thread, resolved_background_cpus,
            background_env_invalid);
    Session session;
    if (env_scope->has_value()) {
        session.run_scope.emplace(std::move(**env_scope));
    }
    TelemetryRuntime telemetry;
    if (!open_phmd_telemetry_stage(options, manifest, session, telemetry, resolved_background_cpus,
                                   background_env_invalid)) {
        return 1;
    }

    phm::Supervisor supervisor(manifest);
    const runtime::ThreadSpec storage_spec =
        runtime::effective_thread_spec(manifest.fault_storage_thread, resolved_background_spec);
    phm::FaultStorage faults(options.fault_log, storage_spec);
    if (!faults.startup_status()) {
        std::fprintf(stderr, "nexigen-phmd: fault storage thread not started (%s)\n",
                     std::string(core::to_string(faults.startup_status().error())).c_str());
        if (telemetry.logger.has_value()) {
            telemetry.logger->error("event=fault_storage_unavailable");
        }
        return 1;
    }
    report_fault_storage_placement(telemetry, faults);
    FaultWatch fault_watch{};
    check_fault_open(faults, telemetry, fault_watch, options.fault_log);
    fault_watch.write_failures = faults.write_failures();
    fault_watch.dropped = faults.dropped();

    // Apply main-thread placement and optional memory locking only after the
    // telemetry and storage workers have started with background placement.
    if (!start_phmd_main_placement(manifest, telemetry, session)) {
        return 1;
    }

    std::vector<phm::SupervisionStatus> seen(manifest.processes.size(), phm::SupervisionStatus::Ok);
    phm::ClaimRegistry registry(manifest);
    open_recovery(session);
    open_lifecycle(session);
    open_claims(session);
    open_ack(session);
    open_recorder_status(session);
    if (!open_watchdog(session, manifest, telemetry)) {
        return 1;
    }
    open_application_reporter(options, session);
    initialize_status_publication(session, manifest, supervisor, registry, options, telemetry);

    std::signal(SIGINT, stop_handler);
    std::signal(SIGTERM, stop_handler);
    TelemetryWatch telemetry_watch = announce_running(session, supervisor, manifest, telemetry);
    run_loop(session, supervisor, faults, manifest, seen, registry, telemetry, fault_watch,
             telemetry_watch);
    shutdown_phmd(session, telemetry);
    return 0;
}

} // namespace nexigen::tools::phmd
