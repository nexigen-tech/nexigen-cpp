// nexigen-chronod — low-level telemetry runtime (logging, metrics, spool,
// replay and recorder readiness) for the time-base daemon.
//
// The runtime is deliberately cold-path only: it is created once at daemon
// start before `apply_daemon_runtime`/`mlockall`, and its publish-tick method
// performs the synchronous metric harvest plus recorder-status polling. No
// spans or Events streams are owned here.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#include <nexigen/chrono/time_base_daemon_config.hpp>
#include <nexigen/chrono/time_base_history_writer.hpp>
#include <nexigen/chrono/time_base_status.hpp>
#include <nexigen/chrono/sync_mode.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/com/telemetry_spool.hpp>
#include <nexigen/com/telemetry_spool_config.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/iceoryx2_logger.hpp>
#include <nexigen/logging/log_frame.hpp>
#include <nexigen/logging/log_service_options.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#include <nexigen/recorder/recorder_state.hpp>
#include <nexigen/recorder/recorder_status.hpp>

#include "chronod_metrics.hpp"

namespace nexigen::chronod {

/// @brief Resolve the configured spool file path from an explicit value.
///
/// @param configured_path Explicit configured spool path.
/// @return Non-empty spool file path.
[[nodiscard]] inline std::string resolve_spool_path_value(std::string_view configured_path) {
    if (!configured_path.empty()) {
        return std::string(configured_path);
    }
    const char* const instance_dir = std::getenv("NEXIGEN_INSTANCE_DIR");
    if (instance_dir != nullptr && instance_dir[0] != '\0') {
        std::string path{instance_dir};
        while (!path.empty() && path.back() == '/') {
            path.pop_back();
        }
        path += "/telemetry-spool";
        return path;
    }
    return "/tmp/nexigen-chronod-telemetry-spool";
}

/// @brief Resolve the configured spool file path.
///
/// An explicit path wins; otherwise `<instance_dir>/telemetry-spool` is used
/// when `NEXIGEN_INSTANCE_DIR` is present, falling back to
/// `/tmp/nexigen-chronod-telemetry-spool` outside a managed instance.
///
/// @param config Daemon configuration.
/// @return Non-empty spool file path.
[[nodiscard]] inline std::string resolve_spool_path(const chrono::TimeBaseDaemonConfig& config) {
    return resolve_spool_path_value(config.telemetry_spool_path);
}

/// @brief Resolve the configured spool file path from a validated config.
///
/// @param config Validated daemon configuration.
/// @return Non-empty spool file path.
[[nodiscard]] inline std::string
resolve_spool_path(const chrono::ValidatedTimeBaseDaemonConfig& config) {
    return resolve_spool_path_value(config.telemetry_spool_path());
}

/// @brief Publishes replayed raw Log/Metric frames with their stored headers.
///
/// Both telemetry sinks share one raw-frame spool callback slot; this adapter
/// is installed after the logger and metric sink have bound their own sinks
/// and dispatches each stored frame to the matching service publisher.
class SpoolReplayPublisher {
public:
    SpoolReplayPublisher() noexcept = default;
    SpoolReplayPublisher(const SpoolReplayPublisher&) = delete;
    SpoolReplayPublisher& operator=(const SpoolReplayPublisher&) = delete;

    /// @brief Create publishers and notifiers on the already-open services.
    ///
    /// @param node Transport node shared with the metric sink and subscriber.
    /// @param log_service Log service name configured by the suite profile.
    /// @param metric_service Metrics service name configured by the profile.
    /// @param metric_buffer Metric subscriber buffer depth matching the sink.
    /// @param error Receives a short failure detail.
    /// @return `true` once both replay publishers are ready.
    [[nodiscard]] bool create(com::Node& node, const std::string& log_service,
                              const std::string& metric_service, std::uint64_t metric_buffer,
                              std::string& error) {
        const auto log_name = com::ServiceName::create(log_service.c_str());
        if (!log_name) {
            error = "replay_log_service_name";
            return false;
        }
        auto log_publisher = com::Publisher<logging::LogFrame, com::TransportHeader>::create(
            node, *log_name, logging::log_service_options());
        if (!log_publisher) {
            error = "replay_log_publisher";
            return false;
        }
        log_publisher_.emplace(std::move(*log_publisher));
        const std::string log_event = log_service + "Event";
        const auto log_event_name = com::ServiceName::create(log_event.c_str());
        if (!log_event_name) {
            error = "replay_log_event_name";
            return false;
        }
        auto log_notifier = com::EventNotifier::create(node, *log_event_name);
        if (!log_notifier) {
            error = "replay_log_notifier";
            return false;
        }
        log_notifier_.emplace(std::move(*log_notifier));

        const auto metric_name = com::ServiceName::create(metric_service.c_str());
        if (!metric_name) {
            error = "replay_metric_service_name";
            return false;
        }
        auto metric_publisher = com::Publisher<metrics::MetricFrame, com::TransportHeader>::create(
            node, *metric_name, metric_buffer);
        if (!metric_publisher) {
            error = "replay_metric_publisher";
            return false;
        }
        metric_publisher_.emplace(std::move(*metric_publisher));
        const std::string metric_event = metric_service + "Event";
        const auto metric_event_name = com::ServiceName::create(metric_event.c_str());
        if (!metric_event_name) {
            error = "replay_metric_event_name";
            return false;
        }
        auto metric_notifier = com::EventNotifier::create(node, *metric_event_name);
        if (!metric_notifier) {
            error = "replay_metric_notifier";
            return false;
        }
        metric_notifier_.emplace(std::move(*metric_notifier));
        return true;
    }

    /// @brief Install this adapter as the spool's raw-frame replay callback.
    void install(com::TelemetrySpool& spool) noexcept {
        spool.set_replay_callbacks(&SpoolReplayPublisher::frame_thunk,
                                   &SpoolReplayPublisher::chunk_thunk, this);
    }

    /// @brief Notify replay listeners once for a dirty chunk (destructor path).
    void publish_pending() noexcept { replay_chunk(); }

private:
    void replay_frame(com::TelemetryStreamKind kind, const com::TransportHeader& header,
                      std::span<const std::byte> payload) noexcept {
        if (kind == com::TelemetryStreamKind::Log && payload.size() == sizeof(logging::LogFrame) &&
            log_publisher_.has_value()) {
            logging::LogFrame frame{};
            std::memcpy(&frame, payload.data(), sizeof(frame));
            if (log_publisher_->send_copy(frame, header).has_value()) {
                log_dirty_ = true;
            }
            return;
        }
        if (kind == com::TelemetryStreamKind::Metric &&
            payload.size() == sizeof(metrics::MetricFrame) && metric_publisher_.has_value()) {
            metrics::MetricFrame frame{};
            std::memcpy(&frame, payload.data(), sizeof(frame));
            if (metric_publisher_->send_copy(frame, header).has_value()) {
                metric_dirty_ = true;
            }
        }
    }

    void replay_chunk() noexcept {
        if (log_dirty_ && log_notifier_.has_value()) {
            static_cast<void>(log_notifier_->notify());
        }
        if (metric_dirty_ && metric_notifier_.has_value()) {
            static_cast<void>(metric_notifier_->notify());
        }
        log_dirty_ = false;
        metric_dirty_ = false;
    }

    static void frame_thunk(void* context, com::TelemetryStreamKind kind,
                            const com::TransportHeader& header,
                            std::span<const std::byte> payload) noexcept {
        static_cast<SpoolReplayPublisher*>(context)->replay_frame(kind, header, payload);
    }

    static void chunk_thunk(void* context) noexcept {
        static_cast<SpoolReplayPublisher*>(context)->replay_chunk();
    }

    std::optional<com::Publisher<logging::LogFrame, com::TransportHeader>> log_publisher_{};
    std::optional<com::EventNotifier> log_notifier_{};
    std::optional<com::Publisher<metrics::MetricFrame, com::TransportHeader>> metric_publisher_{};
    std::optional<com::EventNotifier> metric_notifier_{};
    bool log_dirty_{false};
    bool metric_dirty_{false};
};

/// @brief Runtime ownership for chronod logging, metrics, spool and replay.
class TelemetryRuntime {
public:
    using Logger = logging::Iceoryx2Logger<>;
    using StatusSubscriber = com::Subscriber<recorder::RecorderStatus>;

    TelemetryRuntime() noexcept = default;
    TelemetryRuntime(const TelemetryRuntime&) = delete;
    TelemetryRuntime& operator=(const TelemetryRuntime&) = delete;

    ~TelemetryRuntime() { stop(); }

    [[nodiscard]] bool active() const noexcept { return logger_ != nullptr; }

    /// @brief Start the telemetry contour from a validated daemon config.
    ///
    /// @param config Validated daemon configuration carrying spool path/budget.
    /// @param app_id Effective application identity (default `CHRN`).
    /// @param telemetry_settings Directory with `logging.json`/`metrics.json`;
    ///        empty loads defaults without environment overrides.
    /// @param error Receives a short failing-stage detail.
    /// @param background_cpus Resolved background CPU pool applied to telemetry
    ///        workers (`empty` inherits the caller's affinity).
    /// @return `true` when every telemetry component is ready.
    [[nodiscard]] bool start(const chrono::ValidatedTimeBaseDaemonConfig& config,
                             const core::AppId& app_id, const std::string& telemetry_settings,
                             std::string& error, const runtime::CpuSet& background_cpus = {}) {
        stop();
        auto scope = com::run_scope_from_env_if_present();
        if (!scope.has_value()) {
            error = "invalid NEXIGEN_RUN_ID";
            return false;
        }
        if (!load_settings(telemetry_settings, error)) {
            stop();
            return false;
        }
        if (!create_transport(error) || !open_spool_component(config) ||
            !create_metric_stack(app_id, background_cpus, error) || !start_metric_sink(error) ||
            !initialize_logger(app_id, background_cpus, error) || !initialize_replay(error) ||
            !open_recorder_status(error)) {
            stop();
            return false;
        }
        return true;
    }

    /// @brief Start the telemetry contour from a raw daemon config.
    ///
    /// Validates through `make_validated_time_base_daemon_config()` first and
    /// delegates to the validated overload.
    ///
    /// @param config Raw daemon configuration carrying spool path/budget.
    /// @param app_id Effective application identity (default `CHRN`).
    /// @param telemetry_settings Directory with `logging.json`/`metrics.json`.
    /// @param error Receives a short failing-stage detail.
    /// @param background_cpus Resolved background CPU pool.
    /// @return `true` when every telemetry component is ready.
    [[nodiscard]] bool start(const chrono::TimeBaseDaemonConfig& config, const core::AppId& app_id,
                             const std::string& telemetry_settings, std::string& error,
                             const runtime::CpuSet& background_cpus = {}) {
        const auto validated = chrono::make_validated_time_base_daemon_config(config);
        if (!validated) {
            error = "invalid config";
            return false;
        }
        return start(*validated, app_id, telemetry_settings, error, background_cpus);
    }

    /// @brief Stop telemetry workers, flush final frames and release handles.
    void stop() noexcept {
        if (provider_) {
            static_cast<void>(provider_->quiesce());
            provider_.reset();
        }
        if (logger_) {
            static_cast<void>(logger_->quiesce());
            logger_.reset();
        }
        if (sink_) {
            sink_->stop();
            sink_.reset();
        }
        if (spool_) {
            spool_->set_replay_callbacks(nullptr, nullptr, nullptr);
            spool_->close();
            spool_.reset();
        }
        replay_.reset();
        status_listener_.reset();
        status_subscriber_.reset();
        node_.reset();
        spool_open_ = false;
        spool_open_failed_ = false;
    }

    template <class... Args>
    void info(logging::detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        if (logger_) {
            logger_->info(fmt, std::forward<Args>(args)...);
        }
    }

    template <class... Args>
    void warning(logging::detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        if (logger_) {
            logger_->warning(fmt, std::forward<Args>(args)...);
        }
    }

    template <class... Args>
    void error(logging::detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        if (logger_) {
            logger_->error(fmt, std::forward<Args>(args)...);
        }
    }

    void record_publish(std::uint64_t latency_ns) noexcept {
        catalogue_.record_publish(latency_ns);
    }

    void record_clock_failure() noexcept { catalogue_.record_clock_failure(); }

    void add_domain_bind_failures(std::uint64_t count) noexcept {
        catalogue_.add_domain_bind_failures(count);
    }

    void set_domains_bound(std::uint64_t count) noexcept { catalogue_.set_domains_bound(count); }

    void set_state(chrono::TimeBaseStatus status, chrono::SyncMode mode) noexcept {
        catalogue_.set_time_base_status(status);
        catalogue_.set_sync_mode(mode);
    }

    void record_domain_uncertainty(std::uint64_t uncertainty_ns) noexcept {
        catalogue_.record_domain_uncertainty(uncertainty_ns);
    }

    /// @brief Sync history counters and log a new write-failure edge.
    void update_history(const chrono::TimeBaseHistoryWriter& history) noexcept {
        const std::uint64_t entries = history.entries_written();
        const std::uint64_t failures = history.write_failures();
        catalogue_.update_history(entries, failures);
        if (failures > last_history_failures_logged_) {
            last_history_failures_logged_ = failures;
            warning("event=history_write_failed failures={}", failures);
        }
    }

    /// @brief Publish tick: poll recorder readiness, spool counters and harvest.
    void publish_tick() noexcept {
        poll_recorder_status();
        sync_spool_telemetry();
        if (provider_) {
            static_cast<void>(provider_->collect_now());
        }
    }

    /// @brief Access the registered catalogue for diagnostics/tests.
    [[nodiscard]] MetricCatalogue& metrics() noexcept { return catalogue_; }

private:
    bool create_transport(std::string& error) {
        auto node = com::Node::create();
        if (!node) {
            error = "node_create";
            return false;
        }
        node_.emplace(std::move(*node));
        return true;
    }

    bool open_spool_component(const chrono::ValidatedTimeBaseDaemonConfig& config) {
        // The spool is fail-open: a failed open is reported and counted, while
        // the sinks continue publishing live when a recorder is available.
        const std::string spool_path = resolve_spool_path(config);
        auto spool = std::make_unique<com::TelemetrySpool>();
        com::TelemetrySpoolConfig spool_config{};
        spool_config.path = spool_path;
        spool_config.max_bytes = config.telemetry_spool_max_bytes();
        const auto validated = com::make_validated_telemetry_spool_config(spool_config);
        if (validated.has_value() && spool->open(*validated).has_value()) {
            spool_ = std::move(spool);
            spool_open_ = true;
        } else {
            spool_open_ = false;
            spool_open_failed_ = true;
        }
        spool_path_ = spool_path;
        return true;
    }

    bool create_metric_stack(const core::AppId& app_id, const runtime::CpuSet& background_cpus,
                             std::string& error) {
        com::TelemetrySpool* const tap = spool_open_ ? spool_.get() : nullptr;
        metrics::Iceoryx2MetricSinkConfig metric_config{};
        if (!metric_settings_.sinks.iceoryx2.service_name.empty()) {
            metric_config.service_name = metric_settings_.sinks.iceoryx2.service_name;
        }
        metric_config.subscriber_max_buffer_size =
            metric_settings_.sinks.iceoryx2.subscriber_max_buffer_size;
        metric_config.app_id = app_id;
        log_service_name_ = logging_config_.service_name;
        metric_service_name_ = metric_config.service_name;
        metric_buffer_ = metric_config.subscriber_max_buffer_size;

        sink_ = std::make_unique<metrics::Iceoryx2MetricSink>(metric_config, &*node_, tap);

        metrics::MetricProviderConfig provider_config = metric_settings_.options;
        provider_config.collect_interval = std::chrono::nanoseconds{0};
        provider_config.background_cpus = background_cpus;
        provider_ = std::make_unique<metrics::MetricProvider>(provider_config, *sink_);
        auto meter = provider_->get_meter(kMeterName, kMeterVersion);
        if (!meter.has_value()) {
            error = "metric_meter chronod/1.0.0";
            return false;
        }
        std::string_view failed_metric{};
        if (!catalogue_.register_on(**meter, failed_metric)) {
            error = "metric ";
            error += failed_metric;
            return false;
        }
        if (spool_open_failed_) {
            catalogue_.add_mirror_failures(1U);
        }
        return true;
    }

    bool start_metric_sink(std::string& error) {
        // The metric transport opens only after every instrument is registered.
        if (const core::Status started = sink_->start(); !started.has_value()) {
            error = "metric_sink_start";
            return false;
        }
        return true;
    }

    bool initialize_logger(const core::AppId& app_id, const runtime::CpuSet& background_cpus,
                           std::string& error) {
        com::TelemetrySpool* const tap = spool_open_ ? spool_.get() : nullptr;
        logging_config_.app_id = app_id;
        logging_config_.worker_thread.set_cpus(background_cpus);
        logger_ = std::make_unique<Logger>();
        if (const core::Status initialized = logger_->initialize(logging_config_, nullptr, tap);
            !initialized.has_value()) {
            error = "logger_initialize: ";
            error += logger_->startup_diagnostic();
            return false;
        }
        for (int attempt = 0; attempt < 2000 && !logger_->writer_started(); ++attempt) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        if (!logger_->writer_started() || logger_->writer_start_code() != core::ErrorCode::Ok) {
            error = "logger_worker_start";
            return false;
        }
        return true;
    }

    bool initialize_replay(std::string& error) {
        if (!spool_open_) {
            warning("event=telemetry_mirror_degraded detail=spool_open_failed path={}",
                    std::string_view(spool_path_));
            mirror_degraded_logged_ = true;
            return true;
        }
        replay_ = std::make_unique<SpoolReplayPublisher>();
        if (!replay_->create(*node_, log_service_name_, metric_service_name_, metric_buffer_,
                             error)) {
            return false;
        }
        // The logger and metric sink bind their own callbacks while they
        // start; replace them with the combined raw-frame dispatcher.
        replay_->install(*spool_);
        last_spool_mode_ = spool_->mode();
        return true;
    }

    bool load_settings(const std::string& telemetry_settings, std::string& error) {
        const std::string log_path =
            telemetry_settings.empty() ? std::string{} : telemetry_settings + "/logging.json";
        logging::Settings log_settings{};
        const core::Status log_loaded =
            logging::load_logging_settings(core::SettingsPath{log_path}, log_settings, false);
        if (!log_loaded.has_value()) {
            std::fprintf(stderr, "OBS-BOOT nexigen-chronod: logging settings: %s\n",
                         std::string(core::to_string(log_loaded.error())).c_str());
        }
        if (const core::Status capacity =
                logging::check_capacity<Logger::capacity(), Logger::max_threads(),
                                        Logger::message_capacity()>(log_settings);
            !capacity.has_value()) {
            error = "logging_capacity";
            return false;
        }
        logging_config_ = logging::Iceoryx2LoggerConfig{};
        const core::Status applied = logging::apply_to(log_settings, logging_config_);
        if (!applied.has_value()) {
            error = "logging_apply_settings";
            return false;
        }

        const std::string metrics_path =
            telemetry_settings.empty() ? std::string{} : telemetry_settings + "/metrics.json";
        metric_settings_ = metrics::Settings{};
        const core::Status metric_loaded = metrics::load_metrics_settings(
            core::SettingsPath{metrics_path}, metric_settings_, false);
        if (!metric_loaded.has_value()) {
            std::fprintf(stderr, "OBS-BOOT nexigen-chronod: metrics settings: %s\n",
                         std::string(core::to_string(metric_loaded.error())).c_str());
        }
        return true;
    }

    bool open_recorder_status(std::string& error) {
        auto scope = com::run_scope_from_env_if_present();
        if (!scope.has_value()) {
            error = "recorder_status_invalid_run_id";
            return false;
        }
        std::string service;
        if (scope->has_value()) {
            auto derived = (*scope)->channel("RecorderStatus");
            if (!derived.has_value()) {
                error = "recorder_status_service_name";
                return false;
            }
            service = *derived;
        } else {
            service = "Nexigen/RecorderStatus";
        }
        const auto name = com::ServiceName::create(service.c_str());
        if (!name) {
            error = "recorder_status_service_name";
            return false;
        }
        com::PublishSubscribeOptions options{};
        options.max_subscribers = 16U;
        options.history_size = 1U;
        auto subscriber = StatusSubscriber::create(*node_, *name, options);
        if (!subscriber) {
            error = "recorder_status_subscriber";
            return false;
        }
        status_subscriber_.emplace(std::move(*subscriber));
        const std::string event_service = service + "Event";
        const auto event_name = com::ServiceName::create(event_service.c_str());
        if (!event_name) {
            error = "recorder_status_event_name";
            return false;
        }
        auto listener = com::EventListener::create(*node_, *event_name);
        if (!listener) {
            error = "recorder_status_listener";
            return false;
        }
        status_listener_.emplace(std::move(*listener));
        return true;
    }

    void poll_recorder_status() noexcept {
        if (status_listener_.has_value()) {
            static_cast<void>(status_listener_->try_wait([](com::EventId) noexcept {}));
        }
        if (status_subscriber_.has_value()) {
            for (;;) {
                auto received = status_subscriber_->receive();
                if (!received.has_value() || !received->has_value()) {
                    break;
                }
                const recorder::RecorderStatus& status = (*received)->payload();
                if (status.version != recorder::kRecorderStatusVersion) {
                    continue;
                }
                if (status.state == recorder::RecorderState::Recording) {
                    last_heartbeat_ = std::chrono::steady_clock::now();
                    have_heartbeat_ = true;
                } else if (status.state == recorder::RecorderState::Stopped) {
                    have_heartbeat_ = false;
                }
            }
        }
        const bool fresh = have_heartbeat_ && std::chrono::steady_clock::now() - last_heartbeat_ <=
                                                  std::chrono::seconds{2};
        recorder_ready_ = fresh;
        if (spool_) {
            spool_->set_recorder_ready(fresh);
        }
    }

    void sync_spool_telemetry() noexcept {
        if (!spool_open_ || !spool_) {
            return;
        }
        if (spool_->degraded()) {
            if (!mirror_degraded_logged_) {
                mirror_degraded_logged_ = true;
                catalogue_.add_mirror_failures(1U);
                warning("event=telemetry_mirror_degraded detail=spool_io");
            }
        } else {
            mirror_degraded_logged_ = false;
        }

        const std::uint64_t dropped = spool_->dropped();
        if (dropped > last_dropped_) {
            catalogue_.add_spool_dropped(dropped - last_dropped_);
            last_dropped_ = dropped;
            if (!overflow_logged_) {
                overflow_logged_ = true;
                warning("event=telemetry_spool_overflow dropped={}", dropped);
            }
        }

        const std::uint64_t replayed = spool_->replayed();
        if (replayed > last_replayed_) {
            catalogue_.add_replay_records(replayed - last_replayed_);
            last_replayed_ = replayed;
        }

        const com::TelemetrySpoolMode mode = spool_->mode();
        if (last_spool_mode_ != com::TelemetrySpoolMode::Replaying &&
            mode == com::TelemetrySpoolMode::Replaying) {
            replay_episode_start_ = replayed;
        }
        if (last_spool_mode_ == com::TelemetrySpoolMode::Replaying &&
            mode == com::TelemetrySpoolMode::Live) {
            info("event=telemetry_replay_completed records={}", replayed - replay_episode_start_);
            overflow_logged_ = false;
        } else if (mode == com::TelemetrySpoolMode::Live && dropped == last_dropped_) {
            overflow_logged_ = false;
        }
        last_spool_mode_ = mode;
    }

    logging::Settings log_settings_{};
    metrics::Settings metric_settings_{};
    logging::Iceoryx2LoggerConfig logging_config_{};
    std::string log_service_name_{};
    std::string metric_service_name_{};
    std::uint64_t metric_buffer_{0U};

    std::optional<com::Node> node_{};
    std::string spool_path_{};
    std::unique_ptr<com::TelemetrySpool> spool_{};
    bool spool_open_{false};
    bool spool_open_failed_{false};
    std::unique_ptr<metrics::Iceoryx2MetricSink> sink_{};
    std::unique_ptr<metrics::MetricProvider> provider_{};
    std::unique_ptr<Logger> logger_{};
    std::unique_ptr<SpoolReplayPublisher> replay_{};
    std::optional<StatusSubscriber> status_subscriber_{};
    std::optional<com::EventListener> status_listener_{};
    MetricCatalogue catalogue_{};

    std::chrono::steady_clock::time_point last_heartbeat_{};
    bool have_heartbeat_{false};
    bool recorder_ready_{false};
    std::uint64_t last_dropped_{0U};
    std::uint64_t last_replayed_{0U};
    std::uint64_t replay_episode_start_{0U};
    std::uint64_t last_history_failures_logged_{0U};
    bool mirror_degraded_logged_{false};
    bool overflow_logged_{false};
    com::TelemetrySpoolMode last_spool_mode_{com::TelemetrySpoolMode::Buffering};
};

} // namespace nexigen::chronod
