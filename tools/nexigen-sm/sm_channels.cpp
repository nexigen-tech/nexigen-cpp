// nexigen::tools::sm — manifest, placement, runtime and channel setup.
#include "sm_state.hpp"

namespace nexigen::tools::sm {

bool load_manifest_text(const Options& options, std::string& text) {
    if (options.config_sha256.empty()) {
        const auto read = nexigen::core::settings_io::read_text_file(options.config_path, text);
        if (read != nexigen::core::settings_io::FileRead::Ok) {
            std::fprintf(stderr, "OBS-BOOT nexigen-sm: cannot open config '%s'\n",
                         options.config_path.c_str());
            return false;
        }
        return true;
    }
    auto verified =
        nexigen::core::integrity::read_verified(options.config_path, options.config_sha256);
    if (!verified) {
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: config digest verification failed\n");
        return false;
    }
    text = std::move(*verified);
    return true;
}

bool validate_manifest_json(const nlohmann::json& parsed, nexigen::sm::SmManifest& manifest) {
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

/// Load the manifest (REQ_SM_019) and require at least one function group.
[[nodiscard]] bool load_manifest(const Options& options, nexigen::sm::SmManifest& manifest) {
    std::string text;
    if (!load_manifest_text(options, text)) {
        return false;
    }
    const nlohmann::json parsed = nlohmann::json::parse(text, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: config '%s' is not valid JSON\n",
                     options.config_path.c_str());
        return false;
    }
    return validate_manifest_json(parsed, manifest);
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

bool open_recovery_channel(Session& session, nexigen::com::Node& node,
                           nexigen::com::WaitSet& waitset, nexigen::sm::StateManager& manager) {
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
    auto recovery = nexigen::sm::RecoveryHandler::create(node, *recovery_channel, *recovery_event,
                                                         *ack_channel, *ack_event, manager);
    if (!recovery) {
        std::fprintf(stderr, "nexigen-sm: recovery handler creation failed\n");
        return false;
    }
    auto& recovery_handler = session.recovery.emplace(std::move(*recovery));
    auto recovery_guard = waitset.attach_notification(recovery_handler.listener());
    if (!recovery_guard) {
        std::fprintf(stderr, "nexigen-sm: recovery attach failed\n");
        return false;
    }
    session.recovery_guard.emplace(std::move(*recovery_guard));
    return true;
}

/// State publication, TriggerIn server, and the PHM recovery channel.
[[nodiscard]] bool open_state_channels(Session& session, nexigen::sm::StateManager& manager,
                                       const nexigen::sm::SmManifest& manifest) {
    if (!session.node.has_value() || !session.waitset.has_value()) {
        std::fprintf(stderr, "nexigen-sm: transport not initialized\n");
        return false;
    }
    auto& node = *session.node;
    auto& waitset = *session.waitset;
    const std::string_view run_id =
        session.run_scope.has_value() ? session.run_scope->run_id_view() : std::string_view{};
    auto publication = nexigen::sm::StatePublication::create(node, manifest, run_id);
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
    auto trigger_server = TriggerServer::create(node, *trigger_name);
    if (!trigger_server) {
        std::fprintf(stderr, "nexigen-sm: trigger server creation failed\n");
        return false;
    }
    session.trigger_server.emplace(std::move(*trigger_server));
    return open_recovery_channel(session, node, waitset, manager);
}

void open_em_clients(Session& session, nexigen::com::Node& node) {
    const std::string em_service = channel_name(session, "EM/StateCommand");
    const std::string em_emergency_service = channel_name(session, "EM/StateCommandEmergency");
    const auto em_channel = nexigen::com::ServiceName::create(em_service.c_str());
    const auto em_emergency_channel =
        nexigen::com::ServiceName::create(em_emergency_service.c_str());
    if (em_channel) {
        auto client = EmClient::create(node, *em_channel);
        if (client) {
            session.em_client.emplace(std::move(*client));
        }
    }
    if (em_emergency_channel) {
        auto client = EmClient::create(node, *em_emergency_channel);
        if (client) {
            session.em_emergency_client.emplace(std::move(*client));
        }
    }
}

void open_health_channel(Session& session, nexigen::com::Node& node) {
    const std::string health_service = channel_name(session, "SM/Health");
    const auto health_name = nexigen::com::ServiceName::create(health_service.c_str());
    if (health_name) {
        auto health = nexigen::phm::CheckpointEmitter::create(node, *health_name);
        if (health) {
            session.health.emplace(std::move(*health));
        }
    }
}

void open_preparation_channel(Session& session, nexigen::com::Node& node) {
    const std::string prep_service = channel_name(session, "SM/Preparation");
    const auto prep_name = nexigen::com::ServiceName::create(prep_service.c_str());
    if (prep_name) {
        auto preparation = nexigen::sm::TransitionPreparation::create(node, *prep_name);
        if (preparation) {
            session.preparation.emplace(std::move(*preparation));
        }
    }
}

void attach_timing_guards(Session& session, nexigen::com::WaitSet& waitset,
                          const nexigen::sm::SmManifest& manifest) {
    const auto tick_interval = std::chrono::milliseconds(
        manifest.metrics_flush_interval_ms == 0U ? 100U : manifest.metrics_flush_interval_ms);
    auto tick_guard = waitset.attach_interval(tick_interval);
    if (!tick_guard) {
        std::fprintf(stderr, "nexigen-sm: interval attach failed\n");
        return;
    }
    session.tick_guard.emplace(std::move(*tick_guard));
    auto heartbeat_guard = waitset.attach_interval(std::chrono::milliseconds{1000});
    if (!heartbeat_guard) {
        std::fprintf(stderr, "nexigen-sm: heartbeat attach failed\n");
        return;
    }
    session.heartbeat_guard.emplace(std::move(*heartbeat_guard));
}

/// Optional EM/PHM channels plus the flush tick. A failed optional client stays
/// absent, exactly like the pre-refactor Result it replaces.
void open_control_channels(Session& session, const nexigen::sm::SmManifest& manifest) {
    if (!session.node.has_value() || !session.waitset.has_value()) {
        return;
    }
    auto& node = *session.node;
    auto& waitset = *session.waitset;
    open_em_clients(session, node);
    open_health_channel(session, node);
    open_preparation_channel(session, node);
    attach_timing_guards(session, waitset, manifest);
}

} // namespace nexigen::tools::sm
