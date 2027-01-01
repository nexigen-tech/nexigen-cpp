// nexigen::tools::bridge — BridgeSession reporting, startup sequence and initialization.
#include "bridge_runtime_internal.hpp"

namespace nexigen::tools::bridge {

void BridgeSession::report_em_failure(std::string_view detail) noexcept {
    ++em_failures_;
    if (publisher_) {
        publisher_->catalog().set_self(SelfCounterId::EmReportFailures, em_failures_);
    }
    if (logger_) {
        logger_->log(core::LogLevel::Warning, "event=em_report_failed detail={}",
                     detail.empty() ? std::string_view("publication") : detail);
    } else {
        std::fprintf(stderr, "nexigen-metrics-bridge: event=em_report_failed detail=%.*s\n",
                     static_cast<int>(detail.size()), detail.data());
    }
}

void BridgeSession::em_phase(contracts::ApplicationPhase phase, std::string_view detail) noexcept {
    if (!reporter_.has_value()) {
        return;
    }
    const auto published = reporter_->publish(phase, detail);
    if (!published) {
        report_em_failure(contracts::to_string(phase));
    }
}

void BridgeSession::queue_log(core::LogLevel level, std::string message) {
    pending_logs_.emplace_back(level, std::move(message));
}

void BridgeSession::flush_pending_logs() noexcept {
    if (logger_) {
        for (const auto& [level, message] : pending_logs_) {
            logger_->log(level, "{}", std::string_view(message));
        }
    } else {
        for (const auto& [level, message] : pending_logs_) {
            std::fprintf(stderr, "nexigen-metrics-bridge: level=%s %.*s\n",
                         std::string(core::to_string(level)).c_str(),
                         static_cast<int>(message.size()), message.data());
        }
    }
    pending_logs_.clear();
}

void BridgeSession::sync_self_counters() noexcept {
    if (!publisher_) {
        return;
    }
    auto& catalog = publisher_->catalog();
    catalog.set_self(SelfCounterId::ThreadSpecFailed, thread_spec_failed_);
    catalog.set_self(SelfCounterId::EmReportFailures, em_failures_);
    catalog.set_self(SelfCounterId::TimeBaseAttached, time_base_attached_ ? 1U : 0U);
    catalog.set_self(SelfCounterId::TimeBaseErrors, time_base_errors_);
    catalog.set_self(SelfCounterId::SpoolErrors, spool_errors_);
}

int BridgeSession::fail_after_phm(std::string_view detail) noexcept {
    if (phm_open_ && phm_.has_value()) {
        static_cast<void>(phm_->report_health(phm::HealthState::Error));
    }
    if (publisher_) {
        publisher_->catalog().set_phm_health_state("Error");
    }
    if (sink_) {
        sink_->stop();
    }
    em_phase(contracts::ApplicationPhase::Failed, detail);
    if (logger_) {
        logger_->log(core::LogLevel::Error, "event=startup_failed detail={}", detail);
    }
    startup_failure(detail);
    return 1;
}

bool BridgeSession::startup_preconditions_ok() noexcept {
    // Provider/config/memory preconditions run before Node, EM reporter, PHM,
    // spool, recorder subscription or any other transport is opened.
    const char* const failure =
        startup_precondition_failure(config_, inherited_rlimit_as(), read_cgroup_memory_max());
    if (failure[0] != '\0') {
        startup_failure(failure);
        return false;
    }
    return true;
}

bool BridgeSession::create_node_and_reporter() noexcept {
    // The lifecycle reporter is created immediately after the node and before
    // any placement, time-base, PHM, spool, sink or worker setup so failures
    // after this point report `Failed` to the EM.
    auto node = com::Node::create();
    if (!node.has_value()) {
        startup_failure("node_create_failed");
        return false;
    }
    node_ = std::make_unique<com::Node>(std::move(*node));
    auto reporter = app::ApplicationLifecycleReporter::create(*node_, config_.run_id,
                                                              config_.app_id, config_.app_name);
    if (!reporter.has_value()) {
        ++em_failures_;
        std::fprintf(stderr,
                     "nexigen-metrics-bridge: event=em_reporter_failed detail=create_failed\n");
        return true;
    }
    reporter_.emplace(std::move(*reporter));
    em_phase(contracts::ApplicationPhase::Initializing);
    return true;
}

bool BridgeSession::apply_main_thread() noexcept {
    runtime::ThreadApplyReport report{};
    const core::Status applied = runtime::apply_thread_spec_self(config_.threads.main, report);
    if (report.failed() == 0U) {
        return true;
    }
    ++thread_spec_failed_;
    if (!applied.has_value() &&
        config_.threads.main.apply_mode() == runtime::ThreadApplyMode::Required) {
        em_phase(contracts::ApplicationPhase::Failed, "main_thread_spec");
        startup_failure("main_thread_spec");
        return false;
    }
    queue_log(core::LogLevel::Warning,
              "event=thread_spec_warning role=main detail=placement_degraded");
    return true;
}

void BridgeSession::load_profiles(logging::Settings& log_settings,
                                  metrics::Settings& metrics_settings) noexcept {
    if (telemetry_settings_path_.empty()) {
        return;
    }
    const core::Status log_loaded = logging::load_logging_settings(
        core::SettingsPath{telemetry_settings_path_ + "/logging.json"}, log_settings);
    const core::Status metrics_loaded = metrics::load_metrics_settings(
        core::SettingsPath{telemetry_settings_path_ + "/metrics.json"}, metrics_settings);
    if (!log_loaded.has_value()) {
        for (const core::SettingsDiagnostic& diagnostic : log_settings.diagnostics()) {
            startup_warning("logging_settings " + diagnostic.field + " " + diagnostic.message);
        }
    }
    if (!metrics_loaded.has_value()) {
        for (const core::SettingsDiagnostic& diagnostic : metrics_settings.diagnostics()) {
            startup_warning("metrics_settings " + diagnostic.field + " " + diagnostic.message);
        }
    }
}

void BridgeSession::setup_time_base() noexcept {
    time_base_configured_ = !config_.time_base_segment.empty();
    if (!time_base_configured_) {
        return;
    }
    const core::Status attached = chrono::TimeBaseClock::attach(config_.time_base_segment);
    if (attached.has_value()) {
        time_base_attached_ = true;
        return;
    }
    ++time_base_errors_;
    queue_log(core::LogLevel::Warning, "event=time_base_unavailable segment_configured=true");
}

int BridgeSession::open_phm() noexcept {
    const auto checkpoint_name = com::ServiceName::create(config_.phm_checkpoint_service.c_str());
    const auto health_name = com::ServiceName::create(config_.phm_health_service.c_str());
    if (!checkpoint_name.has_value() || !health_name.has_value()) {
        em_phase(contracts::ApplicationPhase::Failed, "phm_name_invalid");
        startup_failure("phm_name_invalid");
        return 1;
    }
    auto entity =
        phm::SupervisedEntity::create(*node_, config_.app_name, *checkpoint_name, *health_name);
    if (!entity.has_value()) {
        em_phase(contracts::ApplicationPhase::Failed, "phm_channel_open_failed");
        startup_failure("phm_channel_open_failed");
        return 1;
    }
    phm_.emplace(std::move(*entity));
    phm_open_ = true;
    return 0;
}

int BridgeSession::open_spool() noexcept {
    if (config_.spool_path.empty()) {
        return 0;
    }
    auto spool = std::make_unique<com::TelemetrySpool>();
    com::ValidatedTelemetrySpoolConfig::Builder spool_builder;
    spool_builder.set_path(config_.spool_path);
    spool_builder.set_max_bytes(config_.spool_max_bytes);
    spool_builder.set_worker_thread(config_.threads.spool);
    const auto spool_config = spool_builder.build();
    const core::Status opened = spool_config ? spool->open(*spool_config)
                                             : core::Status{std::unexpected(spool_config.error())};
    if (!opened.has_value()) {
        if (spool->worker_spec_failed()) {
            ++thread_spec_failed_;
            ++spool_errors_;
            return fail_after_phm("spool_thread_spec");
        }
        ++spool_errors_;
        queue_log(core::LogLevel::Warning, "event=spool_unavailable detail=open_failed");
        return 0;
    }
    spool_ = std::move(spool);
    if (spool_->worker_spec_failed()) {
        ++thread_spec_failed_;
        queue_log(core::LogLevel::Warning,
                  "event=thread_spec_warning role=spool detail=placement_degraded");
    }
    return 0;
}

void BridgeSession::open_recorder_subscription() noexcept {
    if (spool_ == nullptr) {
        return;
    }
    const auto status_name =
        com::ServiceName::create(("Nexigen/" + config_.run_id + "/RecorderStatus").c_str());
    if (!status_name.has_value()) {
        return;
    }
    com::PublishSubscribeOptions options{};
    options.max_subscribers = 16U;
    options.history_size = 1U;
    auto subscriber =
        com::Subscriber<recorder::RecorderStatus>::create(*node_, *status_name, options);
    if (subscriber.has_value()) {
        recorder_status_.emplace(std::move(*subscriber));
    } else {
        queue_log(core::LogLevel::Warning,
                  "event=recorder_status_unavailable detail=subscribe_failed");
    }
}

int BridgeSession::start_sink(const metrics::Settings& metrics_settings) noexcept {
    metrics::ValidatedComMetricSinkConfig::Builder sink_builder;
    sink_builder.set_app_id(config_.app_id);
    sink_builder.set_service_name(config_.metrics_service);
    sink_builder.set_subscriber_max_buffer_size(
        metrics_settings.sinks().com().subscriber_max_buffer_size == 0U
            ? 256U
            : metrics_settings.sinks().com().subscriber_max_buffer_size);
    const auto sink_config = sink_builder.build();
    if (!sink_config) {
        return fail_after_phm("sink_config_invalid");
    }
    sink_.emplace(*sink_config, node_.get(), spool_.get());
    if (!sink_->start().has_value()) {
        return fail_after_phm("sink_start_failed");
    }
    return 0;
}

int BridgeSession::start_provider(
    const metrics::ValidatedMetricProviderConfig& provider_config) noexcept {
    provider_ = std::make_unique<metrics::MetricProvider>(provider_config, *sink_);
    auto host_meter = provider_->get_meter("host", "1");
    if (!host_meter.has_value()) {
        return fail_after_phm("meter_capacity_host");
    }
    host_meter_ = *host_meter;
    auto bridge_meter =
        provider_->get_meter(config_.bridge_meter.c_str(), config_.bridge_meter_version.c_str());
    if (!bridge_meter.has_value()) {
        return fail_after_phm("meter_capacity_bridge");
    }
    bridge_meter_ = *bridge_meter;
    publisher_ = std::make_unique<BridgePublisher>(
        host_meter_, bridge_meter_, config_.max_series, config_.publish_interval_ms,
        config_.lifetime_stats, config_.detail, config_.self_series_prefix);
    if (!publisher_->register_self_instruments().has_value()) {
        return fail_after_phm("self_instrument_capacity");
    }
    sync_self_counters();
    return 0;
}

int BridgeSession::start_logger(const logging::Settings& log_settings) noexcept {
    logging::LoggerPolicyConfig::Builder policy_builder;
    policy_builder.set_initial_level(log_settings.options().initial_log_level())
        .set_worker_poll_interval_us(log_settings.options().worker_poll_interval_us())
        .set_spam_protection(log_settings.options().spam_protection());
    auto policy = policy_builder.build();
    logging::ValidatedComLoggerConfig::Builder builder;
    builder.set_service_name(config_.log_service);
    builder.set_app_id(config_.app_id);
    builder.set_policy(std::move(*policy));
    builder.set_throttle(log_settings.sinks().com().throttle);
    builder.set_worker_thread(config_.threads.logger);
    const auto validated_log_config = builder.build();
    if (!validated_log_config) {
        return fail_after_phm("logger_config_invalid");
    }
    logger_ = std::make_unique<BridgeLogger>();
    if (!logger_
             ->initialize(*validated_log_config, config_.logger_counters ? bridge_meter_ : nullptr,
                          spool_.get())
             .has_value()) {
        if (config_.threads.logger.has_requests() &&
            config_.threads.logger.apply_mode() == runtime::ThreadApplyMode::Required) {
            ++thread_spec_failed_;
        }
        return fail_after_phm("logger_init_failed");
    }
    // BestEffort start returns before the worker publishes its apply report;
    // wait for the readiness snapshot before reading it.
    const auto report_deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    while (!logger_->writer_started() && std::chrono::steady_clock::now() < report_deadline) {
        std::this_thread::sleep_for(std::chrono::microseconds{50});
    }
    if (logger_->writer_started() && logger_->writer_thread_report().failed() != 0U) {
        ++thread_spec_failed_;
        sync_self_counters();
        logger_->log(core::LogLevel::Warning,
                     "event=thread_spec_warning role=logger detail=placement_degraded");
    }
    flush_pending_logs();
    return 0;
}

int BridgeSession::start_collector() noexcept {
    FrameSink frame_sink{};
    frame_sink.context = sink_.has_value() ? &*sink_ : nullptr;
    frame_sink.publish_batch = &publish_frames_thunk;
    collector_ = std::make_unique<CollectorState>(
        config_, *publisher_, *provider_, *sink_, logger_.get(),
        phm_.has_value() ? &*phm_ : nullptr, spool_.get(), &recorder_status_, frame_sink,
        time_base_configured_, time_base_attached_, time_base_errors_, !config_.spool_path.empty(),
        spool_ != nullptr, spool_ != nullptr && spool_->worker_spec_failed(), spool_errors_);
    collector_->probe_configured = !config_.probe_socket.empty();
    if (!collector_->time_base_attached && collector_->time_base_configured) {
        collector_->mark_time_base_warned();
    }
    const auto now_ts = chrono::Timestamp::now();
    const std::uint64_t now_ns = now_ts.has_value() ? now_ts->nanoseconds() : 0U;
    collector_->report_health(true, now_ns);
    collector_worker_ = std::make_unique<runtime::WorkerThread<CollectorState::Body>>();
    static constexpr std::size_t kCollectorStackBytes = 1024U * 1024U;
    const core::Status worker_started = collector_worker_->start(
        config_.threads.collector, CollectorState::Body{collector_.get()}, kCollectorStackBytes);
    if (!worker_started.has_value()) {
        if (config_.threads.collector.has_requests() &&
            config_.threads.collector.apply_mode() == runtime::ThreadApplyMode::Required) {
            ++thread_spec_failed_;
        }
        return fail_after_phm("collector_thread_start_failed");
    }
    while (!collector_worker_->ready()) {
        std::this_thread::sleep_for(std::chrono::microseconds(50));
    }
    if (collector_worker_->report().failed() != 0U) {
        ++thread_spec_failed_;
        sync_self_counters();
        collector_->note_thread_spec_failed(thread_spec_failed_);
        logger_->log(core::LogLevel::Warning,
                     "event=thread_spec_warning role=collector detail=placement_degraded");
        collector_->report_health(false, now_ns);
    }
    em_phase(contracts::ApplicationPhase::Initialized);
    collector_->start_allowed.store(true, std::memory_order_release);
    em_phase(contracts::ApplicationPhase::Running);
    return 0;
}

int BridgeSession::initialize() noexcept {
    if (!startup_preconditions_ok()) {
        return 1;
    }
    if (!create_node_and_reporter()) {
        return 1;
    }
    if (!apply_main_thread()) {
        return 1;
    }
    logging::Settings log_settings{};
    metrics::Settings metrics_settings{};
    load_profiles(log_settings, metrics_settings);
    setup_time_base();
    if (const int phm = open_phm(); phm != 0) {
        return phm;
    }
    if (const int spool = open_spool(); spool != 0) {
        return spool;
    }
    open_recorder_subscription();
    const auto provider_config = derive_provider_config(config_);
    if (!provider_config) {
        return fail_after_phm("provider_config_invalid");
    }
    if (const int sink = start_sink(metrics_settings); sink != 0) {
        return sink;
    }
    if (const int provider = start_provider(*provider_config); provider != 0) {
        return provider;
    }
    if (const int logger = start_logger(log_settings); logger != 0) {
        return logger;
    }
    return start_collector();
}

} // namespace nexigen::tools::bridge
