// nexigen-phmd — telemetry setup, metric registry, polling and placement reporting.
#include "phmd_state.hpp"

namespace nexigen::tools::phmd {

void log_event(TelemetryRuntime& tel, core::LogLevel level, std::string_view event) noexcept {
    if (tel.logger.has_value()) {
        tel.logger->log(level, "event={}", event);
    }
}

void log_line(TelemetryRuntime& tel, core::LogLevel level, std::string_view line) noexcept {
    if (tel.logger.has_value()) {
        tel.logger->log(level, "{}", line);
    }
}

void emit_phm_line(TelemetryRuntime& tel, core::LogLevel level, std::string_view line) {
    std::fprintf(stderr, "OBS-BOOT nexigen-phmd: %.*s\n", static_cast<int>(line.size()),
                 line.data());
    log_line(tel, level, line);
}

void register_fault_kind_metrics(PhmMetrics& m, phm::FaultKind kind) noexcept {
    switch (kind) {
        case phm::FaultKind::AliveFailure:    m.faults_alive_total->inc(); break;
        case phm::FaultKind::LogicalFailure:  m.faults_logical_total->inc(); break;
        case phm::FaultKind::DeadlineFailure: m.faults_deadline_total->inc(); break;
        case phm::FaultKind::UnknownGroup:    m.faults_unknown_group_total->inc(); break;
    }
}

void record_fault(TelemetryRuntime& tel, phm::FaultStorage& faults,
                  const phm::FaultRecord& record) noexcept {
    faults.record(record);
    if (tel.metrics.has_value()) {
        tel.metrics->faults_total->inc();
        register_fault_kind_metrics(*tel.metrics, record.kind);
    }
    if (tel.logger.has_value()) {
        tel.logger->warning("event=fault kind={} process_index={} checkpoint_id={} timestamp_ns={}",
                            phm::to_string(record.kind), record.process_index, record.checkpoint_id,
                            record.timestamp_ns);
    }
}

void mark_watchdog(bool& watchdog_reaction, TelemetryRuntime& tel, std::string_view reason,
                   std::uint64_t count) noexcept {
    watchdog_reaction = true;
    if (tel.metrics.has_value()) {
        tel.metrics->watchdog_triggers_total->add(count);
    }
    if (tel.logger.has_value()) {
        tel.logger->warning("event=watchdog_triggered reason={} count={}", reason, count);
    }
}

bool add_counter(metrics::Meter& meter, const char* name, PhmCounter*& target, std::string& error) {
    auto created =
        meter.create_counter<metrics::ConcurrencyPolicy::MultiThreaded,
                             metrics::AccessPolicy::Readable, metrics::ResetPolicy::Cumulative>(
            name, "1");
    if (!created) {
        error = std::string(name) + ": " + std::string(core::to_string(created.error()));
        return false;
    }
    target = *created;
    return true;
}

bool add_gauge(metrics::Meter& meter, const char* name, PhmGauge*& target, std::string& error) {
    auto created =
        meter.create_gauge<std::int64_t, metrics::ConcurrencyPolicy::MultiThreaded,
                           metrics::AccessPolicy::Readable, metrics::ResetPolicy::Cumulative>(name,
                                                                                              "1");
    if (!created) {
        error = std::string(name) + ": " + std::string(core::to_string(created.error()));
        return false;
    }
    target = *created;
    return true;
}

struct CounterRegistration {
    const char* name;
    PhmCounter* PhmMetrics::* member;
};

struct GaugeRegistration {
    const char* name;
    PhmGauge* PhmMetrics::* member;
};

[[nodiscard]] bool register_phm_metrics(metrics::MetricProvider& provider, PhmMetrics& m,
                                        std::string& error) {
    auto meter_result = provider.get_meter("phmd", "1.0.0");
    if (!meter_result) {
        error = "meter phmd/1.0.0: " + std::string(core::to_string(meter_result.error()));
        return false;
    }
    metrics::Meter& meter = **meter_result;
    static constexpr CounterRegistration counters[] = {
        {"phmd.supervision_ticks_total", &PhmMetrics::supervision_ticks_total},
        {"phmd.checkpoints_accepted_total", &PhmMetrics::checkpoints_accepted_total},
        {"phmd.checkpoint_rejections_total", &PhmMetrics::checkpoint_rejections_total},
        {"phmd.faults_total", &PhmMetrics::faults_total},
        {"phmd.faults_alive_total", &PhmMetrics::faults_alive_total},
        {"phmd.faults_logical_total", &PhmMetrics::faults_logical_total},
        {"phmd.faults_deadline_total", &PhmMetrics::faults_deadline_total},
        {"phmd.faults_unknown_group_total", &PhmMetrics::faults_unknown_group_total},
        {"phmd.faults_dropped_total", &PhmMetrics::faults_dropped_total},
        {"phmd.fault_log_write_failures_total", &PhmMetrics::fault_log_write_failures_total},
        {"phmd.recovery_dispatches_total", &PhmMetrics::recovery_dispatches_total},
        {"phmd.recovery_failures_total", &PhmMetrics::recovery_failures_total},
        {"phmd.recovery_rejected_total", &PhmMetrics::recovery_rejected_total},
        {"phmd.recovery_ack_timeouts_total", &PhmMetrics::recovery_ack_timeouts_total},
        {"phmd.watchdog_feeds_total", &PhmMetrics::watchdog_feeds_total},
        {"phmd.watchdog_triggers_total", &PhmMetrics::watchdog_triggers_total},
        {"phmd.security_events_total", &PhmMetrics::security_events_total},
        {"phmd.security_event_publish_failures_total",
         &PhmMetrics::security_event_publish_failures_total},
        {"phmd.telemetry_mirror_failures_total", &PhmMetrics::telemetry_mirror_failures_total},
        {"phmd.telemetry_spool_dropped_total", &PhmMetrics::telemetry_spool_dropped_total},
        {"phmd.telemetry_replay_records_total", &PhmMetrics::telemetry_replay_records_total},
        {"phmd.status_publish_failures_total", &PhmMetrics::status_publish_failures_total},
        {"phmd.health_listener_degraded_total", &PhmMetrics::health_listener_degraded_total},
    };
    for (const CounterRegistration& entry : counters) {
        if (!add_counter(meter, entry.name, m.*(entry.member), error)) {
            return false;
        }
    }
    static constexpr GaugeRegistration gauges[] = {
        {"phmd.processes_supervised", &PhmMetrics::processes_supervised},
        {"phmd.processes_expired", &PhmMetrics::processes_expired},
    };
    for (const GaugeRegistration& entry : gauges) {
        if (!add_gauge(meter, entry.name, m.*(entry.member), error)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::string profile_file(const Options& options, const char* name) {
    if (options.telemetry_settings.empty()) {
        return {};
    }
    std::string path = options.telemetry_settings;
    if (path.back() != '/') {
        path.push_back('/');
    }
    path += name;
    return path;
}

[[nodiscard]] std::string resolve_spool_path(const phm::PhmManifest& manifest) {
    if (!manifest.telemetry_spool_path.empty()) {
        return manifest.telemetry_spool_path;
    }
    const char* instance_dir = std::getenv("NEXIGEN_INSTANCE_DIR");
    if (instance_dir != nullptr && *instance_dir != '\0') {
        return std::string(instance_dir) + "/telemetry-spool";
    }
    return "/tmp/nexigen-phmd-telemetry-spool";
}

[[nodiscard]] bool init_metric_stack(const Options& options, com::Node& node,
                                     const metrics::Settings& metric_settings,
                                     const runtime::CpuSet& background_cpus,
                                     TelemetryRuntime& tel) {
    // Build the metric sink/provider and register every instrument before any
    // transport endpoint opens. Registration failures name the instrument.
    metrics::ValidatedComMetricSinkConfig::Builder sink_builder;
    sink_builder.set_app_id(options.app_id_value);
    if (!metric_settings.sinks().com().service_name.empty()) {
        sink_builder.set_service_name(metric_settings.sinks().com().service_name);
    }
    sink_builder.set_subscriber_max_buffer_size(
        metric_settings.sinks().com().subscriber_max_buffer_size);
    const auto sink_config = sink_builder.build();
    if (sink_config) {
        tel.metric_sink.emplace(*sink_config, &node, nullptr);
    } else {
        // Preserve the historical degraded startup path: an invalid sink
        // config is reported when the sink start is attempted, while metric
        // registration still proceeds with an unstarted placeholder sink.
        tel.metric_sink_configured = false;
        const char* const saved_run_id = std::getenv("NEXIGEN_RUN_ID");
        const std::optional<std::string> saved_scope =
            saved_run_id != nullptr ? std::optional<std::string>{saved_run_id} : std::nullopt;
        ::unsetenv("NEXIGEN_RUN_ID");
        metrics::ValidatedComMetricSinkConfig::Builder fallback_builder;
        fallback_builder.set_service_name("Nexigen/Metrics/nexigen");
        fallback_builder.set_app_id(options.app_id_value);
        const auto fallback_config = fallback_builder.build();
        if (saved_scope.has_value()) {
            ::setenv("NEXIGEN_RUN_ID", saved_scope->c_str(), 1);
        }
        if (!fallback_config) {
            return false;
        }
        tel.metric_sink.emplace(*fallback_config, &node, nullptr);
    }

    metrics::ValidatedMetricProviderConfig::Builder provider_builder;
    provider_builder.set_collect_interval(std::chrono::nanoseconds{0});
    provider_builder.set_background_cpus(background_cpus);
    provider_builder.set_capacity(metric_settings.options().capacity());
    provider_builder.set_publish_unchanged(metric_settings.options().publish_unchanged());
    const auto provider_config = provider_builder.build();
    if (!provider_config) {
        std::fprintf(stderr,
                     "OBS-BOOT nexigen-phmd: metrics provider config invalid (invalid_argument)\n");
        return false;
    }
    tel.metric_provider.emplace(*provider_config, *tel.metric_sink);
    PhmMetrics phm_metrics{};
    std::string metric_error;
    if (!register_phm_metrics(*tel.metric_provider, phm_metrics, metric_error)) {
        std::fprintf(stderr, "OBS-BOOT nexigen-phmd: metric registration failed for '%s'\n",
                     metric_error.c_str());
        return false;
    }
    tel.metrics.emplace(phm_metrics);
    return true;
}

void open_telemetry_spool(const phm::PhmManifest& manifest, TelemetryRuntime& tel) {
    const std::string spool_path = resolve_spool_path(manifest);
    com::ValidatedTelemetrySpoolConfig::Builder spool_builder;
    spool_builder.set_path(spool_path);
    spool_builder.set_max_bytes(manifest.telemetry_spool_max_bytes);
    core::Status core_status = std::unexpected(core::ErrorCode::InvalidArgument);
    if (const auto validated = spool_builder.build(); validated.has_value()) {
        core_status = tel.spool.open(*validated);
    }
    tel.spool_opened = core_status.has_value();
    if (tel.spool_opened) {
        return;
    }
    tel.metrics->telemetry_mirror_failures_total->inc();
    std::fprintf(stderr,
                 "OBS-BOOT nexigen-phmd: event=telemetry_mirror_degraded "
                 "detail=spool_open_failed path=%s\n",
                 spool_path.c_str());
}

void start_telemetry_sinks(const Options& options, const logging::Settings& log_settings,
                           const runtime::CpuSet& background_cpus, TelemetryRuntime& tel) {
    logging::LoggerPolicyConfig::Builder policy_builder;
    policy_builder.set_initial_level(log_settings.options().initial_log_level())
        .set_worker_poll_interval_us(log_settings.options().worker_poll_interval_us())
        .set_spam_protection(log_settings.options().spam_protection());
    auto policy = policy_builder.build();
    logging::ValidatedComLoggerConfig::Builder log_builder;
    log_builder.set_app_id(options.app_id_value);
    if (!log_settings.sinks().com().service_name.empty()) {
        log_builder.set_service_name(log_settings.sinks().com().service_name);
    }
    log_builder.set_policy(*policy);
    log_builder.set_throttle(log_settings.sinks().com().throttle);
    nexigen::runtime::ThreadSpec log_thread{};
    log_thread.set_cpus(background_cpus);
    log_builder.set_worker_thread(log_thread);
    tel.logger.emplace();
    const auto validated = log_builder.build();
    const core::Status logger_started =
        validated
            ? tel.logger->initialize(*validated, nullptr, tel.spool_opened ? &tel.spool : nullptr)
            : core::Status{std::unexpected(validated.error())};
    if (!logger_started) {
        std::fprintf(stderr,
                     "OBS-BOOT nexigen-phmd: event=telemetry_mirror_degraded "
                     "detail=logger_unavailable reason=%s\n",
                     std::string(core::to_string(logger_started.error())).c_str());
        tel.metrics->telemetry_mirror_failures_total->inc();
        tel.logger.reset();
    }

    if (tel.spool_opened && tel.logger.has_value()) {
        tel.metric_sink->set_spool(&tel.spool);
    }
    const core::Status sink_started =
        tel.metric_sink_configured
            ? tel.metric_sink->start()
            : core::Status{std::unexpected(core::ErrorCode::InvalidArgument)};
    tel.metrics_sink_started = sink_started.has_value();
    if (!tel.metrics_sink_started) {
        tel.metrics->telemetry_mirror_failures_total->inc();
        if (tel.logger.has_value()) {
            tel.logger->warning("event=telemetry_mirror_degraded detail=metrics_sink_unavailable");
        } else {
            std::fprintf(stderr, "OBS-BOOT nexigen-phmd: event=telemetry_mirror_degraded "
                                 "detail=metrics_sink_unavailable\n");
        }
    }
    if (!tel.spool_opened && tel.logger.has_value()) {
        tel.logger->warning("event=telemetry_mirror_degraded detail=spool_open_failed");
    }
}

void start_event_producer(const Options& options, com::Node& node, TelemetryRuntime& tel) {
    // The schema announcer worker and the typed event producer start before
    // configure_realtime; its worker inherits the caller's background affinity.
    tel.schema_announcer.emplace(node, phm::security_event_schema());
    auto scope = com::run_scope_from_env_if_present();
    if (!scope.has_value()) {
        return;
    }
    std::string events_service;
    if (scope->has_value()) {
        auto derived = (*scope)->channel("Events");
        if (!derived.has_value()) {
            return;
        }
        events_service = *derived;
    } else {
        events_service = "Nexigen/Events";
    }
    const auto events_name = com::ServiceName::create(events_service.c_str());
    if (!events_name.has_value()) {
        return;
    }
    com::ChannelConfig channel{};
    auto producer = com::EventProducer<phm::SecurityEvent>::create(node, *events_name, channel,
                                                                   options.app_id_value.text());
    if (producer) {
        tel.security_producer.emplace(std::move(*producer));
    } else if (tel.logger.has_value()) {
        tel.logger->warning("event=security_event_publish_failed detail=producer_unavailable");
    }
}

[[nodiscard]] bool init_telemetry(const Options& options, const phm::PhmManifest& manifest,
                                  com::Node& node, const runtime::CpuSet& background_cpus,
                                  TelemetryRuntime& tel) {
    logging::Settings log_settings{};
    const core::Status log_loaded = logging::load_logging_settings(
        core::SettingsPath{profile_file(options, "logging.json")}, log_settings, false);
    if (!log_loaded) {
        std::fprintf(stderr,
                     "OBS-BOOT nexigen-phmd: logging profile invalid (%s), using "
                     "best-effort settings\n",
                     std::string(core::to_string(log_loaded.error())).c_str());
    }
    metrics::Settings metric_settings{};
    const core::Status metric_loaded = metrics::load_metrics_settings(
        core::SettingsPath{profile_file(options, "metrics.json")}, metric_settings, false);
    if (!metric_loaded) {
        std::fprintf(stderr,
                     "OBS-BOOT nexigen-phmd: metrics profile invalid (%s), using "
                     "best-effort settings\n",
                     std::string(core::to_string(metric_loaded.error())).c_str());
    }
    if (!init_metric_stack(options, node, metric_settings, background_cpus, tel)) {
        return false;
    }
    open_telemetry_spool(manifest, tel);
    start_telemetry_sinks(options, log_settings, background_cpus, tel);
    start_event_producer(options, node, tel);
    return true;
}

void poll_telemetry(TelemetryRuntime& tel, TelemetryWatch& watch) {
    const std::uint64_t dropped = tel.spool.dropped();
    if (dropped > watch.spool_dropped) {
        const std::uint64_t delta = dropped - watch.spool_dropped;
        watch.spool_dropped = dropped;
        if (tel.metrics.has_value()) {
            tel.metrics->telemetry_spool_dropped_total->add(delta);
        }
        if (tel.logger.has_value()) {
            tel.logger->warning("event=telemetry_mirror_degraded detail=spool_dropped count={}",
                                delta);
        }
    }
    const std::uint64_t replayed = tel.spool.replayed();
    if (replayed > watch.spool_replayed) {
        const std::uint64_t delta = replayed - watch.spool_replayed;
        watch.spool_replayed = replayed;
        if (tel.metrics.has_value()) {
            tel.metrics->telemetry_replay_records_total->add(delta);
        }
        if (tel.logger.has_value()) {
            tel.logger->info("event=telemetry_replay_completed count={}", delta);
        }
    }
    if (tel.spool_opened && tel.spool.degraded() && !watch.degraded_reported) {
        watch.degraded_reported = true;
        if (tel.metrics.has_value()) {
            tel.metrics->telemetry_mirror_failures_total->inc();
        }
        if (tel.logger.has_value()) {
            tel.logger->warning("event=telemetry_mirror_degraded detail=spool_io_failed");
        }
    }
}

void update_gauges(TelemetryRuntime& tel, phm::Supervisor& supervisor,
                   const phm::PhmManifest& manifest) {
    if (!tel.metrics.has_value()) {
        return;
    }
    std::int64_t expired = 0;
    for (std::size_t i = 0; i < manifest.processes.size(); ++i) {
        if (supervisor.status(i) == phm::SupervisionStatus::Expired) {
            ++expired;
        }
    }
    tel.metrics->processes_supervised->set(static_cast<std::int64_t>(manifest.processes.size()));
    tel.metrics->processes_expired->set(expired);
}

void harvest_metrics(TelemetryRuntime& tel) {
    if (!tel.metrics_sink_started || !tel.metric_provider.has_value()) {
        return;
    }
    if (tel.metric_provider->collect_now().has_value()) {
        return;
    }
    if (tel.metrics.has_value()) {
        tel.metrics->telemetry_mirror_failures_total->inc();
    }
    if (tel.logger.has_value()) {
        tel.logger->warning("event=telemetry_mirror_degraded detail=metrics_publish_failed");
    }
}

void report_fault_storage_placement(TelemetryRuntime& telemetry, const phm::FaultStorage& faults) {
    // BestEffort worker startup returns before the worker publishes its report;
    // wait for the acquire-ready snapshot before inspecting it.
    for (int attempt = 0; attempt < 2000 && !faults.thread_ready(); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    if (!faults.thread_ready()) {
        return;
    }
    if (faults.thread_report().failed() != 0U || faults.thread_report().rollback_failed() != 0U) {
        emit_phm_line(telemetry, core::LogLevel::Warning,
                      nexigen::tools::daemon_placement::thread_spec_warning_line(
                          faults.thread_report(), "fault_storage"));
    }
}

} // namespace nexigen::tools::phmd
