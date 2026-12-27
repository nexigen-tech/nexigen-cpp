// nexigen-sm — daemon-side telemetry runtime (change
// platform-daemon-observability; spec sm/telemetry).
//
// Owns the low-level Iceoryx2 logging/metric sinks, the bounded raw-frame
// telemetry spool, the RecorderStatus subscription and the sm/1.0.0 metric
// instruments. Everything here is cold-start bootstrap or runs on the existing
// arbitration tick; no new real-time thread is created.
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/telemetry_spool.hpp>
#include <nexigen/com/telemetry_spool_config.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/logging/iceoryx2_logger.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/counter.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/metrics/gauge.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#include <nexigen/recorder/recorder_state.hpp>
#include <nexigen/recorder/recorder_status.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/sm/sm_manifest.hpp>
#include <nexigen/sm/sm_metrics.hpp>
#include <nexigen/sm/transition_audit.hpp>
#include <nexigen/sm/transition_record.hpp>

namespace nexigen::sm_telemetry_detail {

inline constexpr std::size_t kLogMessageCapacity = 320U;
using SmLogger = nexigen::logging::Iceoryx2Logger<128U, kLogMessageCapacity, 32U>;
using CounterType = nexigen::metrics::Counter<nexigen::metrics::ConcurrencyPolicy::MultiThreaded,
                                              nexigen::metrics::AccessPolicy::Readable,
                                              nexigen::metrics::ResetPolicy::Cumulative>;
using GaugeType =
    nexigen::metrics::Gauge<std::int64_t, nexigen::metrics::ConcurrencyPolicy::MultiThreaded,
                            nexigen::metrics::AccessPolicy::Readable,
                            nexigen::metrics::ResetPolicy::Cumulative>;

/// @brief Join a telemetry profile directory and a member file name.
[[nodiscard]] inline std::string profile_file(std::string_view dir, std::string_view name) {
    if (dir.empty()) {
        return {};
    }
    std::string out(dir);
    if (out.back() != '/') {
        out.push_back('/');
    }
    out += name;
    return out;
}

[[nodiscard]] inline std::string instance_dir_from_env() {
    const char* const env = std::getenv("NEXIGEN_INSTANCE_DIR");
    return env != nullptr ? std::string(env) : std::string{};
}

[[nodiscard]] inline std::string resolve_audit_log_path(std::string_view explicit_path) {
    if (!explicit_path.empty()) {
        return std::string(explicit_path);
    }
    const std::string instance_dir = instance_dir_from_env();
    if (!instance_dir.empty()) {
        return instance_dir + "/sm-audit.log";
    }
    return "/tmp/nexigen-sm-audit.log";
}

[[nodiscard]] inline std::string resolve_spool_path(std::string_view configured_path) {
    if (!configured_path.empty()) {
        return std::string(configured_path);
    }
    const std::string instance_dir = instance_dir_from_env();
    if (!instance_dir.empty()) {
        return instance_dir + "/telemetry-spool";
    }
    return "/tmp/nexigen-sm-telemetry-spool";
}

[[nodiscard]] inline core::AppId resolve_app_id(std::string_view text, std::string& error) {
    if (text.empty()) {
        return core::AppId::from_literal("SM01");
    }
    auto created = core::AppId::create(text);
    if (!created) {
        error = std::format("invalid --app-id '{}'", text);
        return {};
    }
    return *created;
}

/// @brief Daemon telemetry runtime: logger, metrics, spool, status, counters.
class SmTelemetry {
public:
    SmTelemetry() noexcept = default;
    ~SmTelemetry() { shutdown(); }

    SmTelemetry(const SmTelemetry&) = delete;
    SmTelemetry& operator=(const SmTelemetry&) = delete;

    [[nodiscard]] bool initialize(const nexigen::sm::SmManifest& manifest, core::AppId app_id,
                                  std::string_view telemetry_settings,
                                  const runtime::CpuSet& background_cpus,
                                  std::string& error) noexcept {
        error.clear();
        auto scope = com::run_scope_from_env_if_present();
        if (!scope.has_value()) {
            error = "invalid NEXIGEN_RUN_ID";
            return false;
        }
        app_id_ = app_id;
        telemetry_dir_.assign(telemetry_settings);
        if (!start_transport_and_spool(manifest, error)) {
            return false;
        }
        if (!start_logger(manifest, background_cpus, error)) {
            return false;
        }
        if (!start_metrics(manifest, background_cpus, error)) {
            return false;
        }
        open_status_subscription();
        if (spool_usable_) {
            initial_spool_replayed_ = spool_->replayed();
        }
        const std::uint64_t configured_ms =
            manifest.metrics_flush_interval_ms == 0U ? 100U : manifest.metrics_flush_interval_ms;
        effective_flush_ms_ = std::max<std::uint64_t>(configured_ms, 200U);
        last_metrics_publish_ = std::chrono::steady_clock::now();
        metrics_published_ = true;
        return true;
    }

    /// @brief Emit one logging-contour line or fall back to `OBS-BOOT` stderr.
    void log_event(core::LogLevel level, std::string_view line) noexcept {
        if (logger_ready_.load(std::memory_order_acquire) && logger_.has_value()) {
            logger_->log(level, "{}", line);
            return;
        }
        std::fprintf(stderr, "OBS-BOOT nexigen-sm: %.*s\n", static_cast<int>(line.size()),
                     line.data());
    }

    /// @brief Mirror one drained audit record into the logging contour.
    void log_transition(const nexigen::sm::TransitionRecord& record) noexcept {
        if (!logger_ready_.load(std::memory_order_acquire) || !logger_.has_value()) {
            extra_mirror_failures_.fetch_add(1U, std::memory_order_relaxed);
            return;
        }
        const std::string line = nexigen::sm::format_transition_mirror(record);
        log_event(core::LogLevel::Info, line);
    }

    /// @brief Drain the RecorderStatus heartbeat, refresh spool readiness,
    ///        synchronize counters and publish metrics when due.
    void tick(std::chrono::steady_clock::time_point now, nexigen::sm::SmMetrics& metrics,
              nexigen::sm::TransitionAudit& audit) noexcept {
        poll_recorder_status(now);
        update_audit_state(audit);
        update_spool_state();
        update_mirror_state();
        sync_sm_metrics(metrics);
        sync_runtime_counters(audit);
        publish_metrics_if_due(now);
    }

    /// @brief Flush final metric/log records while the transports are open.
    void flush() noexcept {
        if (metric_ready_ && provider_.has_value()) {
            static_cast<void>(provider_->collect_now());
        }
        if (logger_ready_.load(std::memory_order_acquire) && logger_.has_value()) {
            static_cast<void>(logger_->flush());
        }
    }

    /// @brief Stop workers and close transports; idempotent.
    void shutdown() noexcept {
        if (shutdown_done_) {
            return;
        }
        shutdown_done_ = true;
        if (spool_) {
            spool_->set_replay_callbacks(nullptr, nullptr, nullptr);
        }
        if (provider_) {
            static_cast<void>(provider_->quiesce());
        }
        provider_.reset();
        if (metric_sink_) {
            metric_sink_->stop();
        }
        metric_sink_.reset();
        metric_ready_ = false;
        if (logger_) {
            static_cast<void>(logger_->flush());
            static_cast<void>(logger_->quiesce());
        }
        logger_.reset();
        logger_ready_.store(false, std::memory_order_release);
        status_subscriber_.reset();
        if (spool_) {
            spool_->close();
        }
        spool_.reset();
        node_.reset();
    }

private:
    [[nodiscard]] bool start_transport_and_spool(const nexigen::sm::SmManifest& manifest,
                                                 std::string& error) noexcept {
        auto node = com::Node::create();
        if (!node) {
            error = "transport node creation failed";
            return false;
        }
        node_.emplace(std::move(*node));
        const std::string spool_path = resolve_spool_path(manifest.telemetry_spool_path);
        com::ValidatedTelemetrySpoolConfig::Builder spool_builder;
        spool_builder.set_path(spool_path);
        spool_builder.set_max_bytes(manifest.telemetry_spool_max_bytes);
        spool_.emplace();
        const auto validated = spool_builder.build();
        spool_usable_ = validated.has_value() && spool_->open(*validated).has_value();
        if (!spool_usable_) {
            extra_mirror_failures_.fetch_add(1U, std::memory_order_relaxed);
        }
        return true;
    }

    [[nodiscard]] bool start_logger(const nexigen::sm::SmManifest& manifest,
                                    const runtime::CpuSet& background_cpus,
                                    std::string& error) noexcept {
        logging::Settings log_settings{};
        const std::string log_path = profile_file(telemetry_dir_, "logging.json");
        const core::Status log_loaded =
            logging::load_logging_settings(core::SettingsPath{log_path}, log_settings, false);
        if (!log_loaded) {
            std::fprintf(stderr, "OBS-BOOT nexigen-sm: event=logging_settings_invalid detail=using "
                                 "best-effort settings\n");
        }
        const core::Status log_capacity =
            logging::check_capacity<128U, 32U, kLogMessageCapacity>(log_settings);
        if (!log_capacity) {
            error = "logging_capacity";
            return false;
        }
        logging::LoggerPolicyConfig::Builder policy_builder;
        policy_builder.set_initial_level(log_settings.options().initial_log_level())
            .set_worker_poll_interval_us(log_settings.options().worker_poll_interval_us())
            .set_spam_protection(log_settings.options().spam_protection());
        auto policy = policy_builder.build();
        logging::ValidatedIceoryx2LoggerConfig::Builder log_builder;
        log_builder.set_app_id(app_id_);
        if (!log_settings.sinks().iceoryx2().service_name.empty()) {
            log_builder.set_service_name(log_settings.sinks().iceoryx2().service_name);
        }
        log_builder.set_policy(std::move(*policy));
        log_builder.set_throttle(log_settings.sinks().iceoryx2().throttle);
        nexigen::runtime::ThreadSpec log_thread{};
        log_thread.set_cpus(background_cpus);
        log_builder.set_worker_thread(std::move(log_thread));
        const auto log_config = log_builder.build();
        if (!log_config) {
            error = "logging settings mapping failed: invalid_argument";
            return false;
        }
        logger_.emplace();
        const core::Status initialized =
            logger_->initialize(*log_config, nullptr, spool_usable_ ? &*spool_ : nullptr);
        if (!initialized) {
            error = std::format("logging initialization failed: {}",
                                core::to_string(initialized.error()));
            return false;
        }
        for (int attempt = 0; attempt < 2000 && !logger_->writer_started(); ++attempt) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (!logger_->writer_started() || logger_->writer_start_code() != core::ErrorCode::Ok) {
            error = std::format("logging writer failed: {}",
                                core::to_string(logger_->writer_start_code()));
            return false;
        }
        logger_ready_.store(true, std::memory_order_release);
        if (!spool_usable_) {
            spool_episode_active_ = true;
            mirror_episode_active_ = true;
            mirror_failures_observed_ = extra_mirror_failures_.load(std::memory_order_relaxed);
            const std::string spool_path = resolve_spool_path(manifest.telemetry_spool_path);
            log_event(core::LogLevel::Warning,
                      std::format("event=telemetry_mirror_degraded source=spool path={} "
                                  "detail=spool_open_failed",
                                  spool_path));
        }
        return true;
    }

    [[nodiscard]] bool start_metrics(const nexigen::sm::SmManifest& manifest,
                                     const runtime::CpuSet& background_cpus,
                                     std::string& error) noexcept {
        static_cast<void>(manifest);
        metrics::Settings metric_settings{};
        const std::string metrics_path = profile_file(telemetry_dir_, "metrics.json");
        const core::Status metrics_loaded = metrics::load_metrics_settings(
            core::SettingsPath{metrics_path}, metric_settings, false);
        if (!metrics_loaded) {
            log_event(core::LogLevel::Warning,
                      "event=metrics_settings_invalid detail=using best-effort settings");
        }
        metrics::ValidatedMetricProviderConfig::Builder provider_builder;
        // Synchronous harvest on the existing WaitSet tick; no new RT thread.
        provider_builder.set_collect_interval(std::chrono::nanoseconds{0});
        provider_builder.set_background_cpus(background_cpus);
        provider_builder.set_capacity(metric_settings.options().capacity());
        provider_builder.set_publish_unchanged(metric_settings.options().publish_unchanged());
        const auto provider_config = provider_builder.build();
        if (!provider_config) {
            error = "metrics provider config invalid";
            return false;
        }
        metrics::ValidatedIceoryx2MetricSinkConfig::Builder sink_builder;
        if (!metric_settings.sinks().iceoryx2().service_name.empty()) {
            sink_builder.set_service_name(metric_settings.sinks().iceoryx2().service_name);
        }
        sink_builder.set_subscriber_max_buffer_size(
            metric_settings.sinks().iceoryx2().subscriber_max_buffer_size);
        sink_builder.set_app_id(app_id_);
        const auto sink_config = sink_builder.build();
        if (!sink_config) {
            error = "metrics sink config invalid";
            return false;
        }
        metric_sink_.emplace(*sink_config, &*node_, spool_usable_ ? &*spool_ : nullptr);
        provider_.emplace(*provider_config, *metric_sink_);
        const core::Result<metrics::Meter*> meter_result = provider_->get_meter("sm", "1.0.0");
        if (!meter_result) {
            error = std::format("metric meter 'sm/1.0.0' registration failed: {}",
                                core::to_string(meter_result.error()));
            return false;
        }
        metrics::Meter* const meter = *meter_result;
        if (!register_instruments(*meter, error)) {
            return false;
        }
        const core::Status sink_started = metric_sink_->start();
        if (!sink_started) {
            error =
                std::format("metric sink start failed: {}", core::to_string(sink_started.error()));
            return false;
        }
        metric_ready_ = true;
        return true;
    }

    [[nodiscard]] bool create_counter(metrics::Meter& meter, std::string_view name,
                                      CounterType*& out, std::string& error) noexcept {
        const auto created =
            meter.create_counter<metrics::ConcurrencyPolicy::MultiThreaded,
                                 metrics::AccessPolicy::Readable, metrics::ResetPolicy::Cumulative>(
                name, "1");
        if (!created) {
            error = std::format("metric instrument '{}' registration failed: {}", name,
                                core::to_string(created.error()));
            return false;
        }
        out = *created;
        return true;
    }

    [[nodiscard]] bool create_gauge(metrics::Meter& meter, std::string_view name, GaugeType*& out,
                                    std::string& error) noexcept {
        const auto created =
            meter.create_gauge<std::int64_t, metrics::ConcurrencyPolicy::MultiThreaded,
                               metrics::AccessPolicy::Readable, metrics::ResetPolicy::Cumulative>(
                name, "us");
        if (!created) {
            error = std::format("metric instrument '{}' registration failed: {}", name,
                                core::to_string(created.error()));
            return false;
        }
        out = *created;
        return true;
    }

    [[nodiscard]] bool register_instruments(metrics::Meter& meter, std::string& error) noexcept {
        if (!create_gauge(meter, "sm.last_transition_duration_us", gauge_last_duration_, error)) {
            return false;
        }
        if (!create_gauge(meter, "sm.arbitration_latency_us", gauge_arbitration_latency_, error)) {
            return false;
        }
        if (!create_counter(meter, "sm.rejected_requests_total", counter_rejected_, error)) {
            return false;
        }
        if (!create_counter(meter, "sm.emergency_transitions_total", counter_emergency_, error)) {
            return false;
        }
        if (!create_counter(meter, "sm.transition_timeouts_total", counter_timeouts_, error)) {
            return false;
        }
        if (!create_counter(meter, "sm.transition_requests_total", counter_requests_, error)) {
            return false;
        }
        if (!create_counter(meter, "sm.transition_failures_total", counter_failures_, error)) {
            return false;
        }
        if (!create_counter(meter, "sm.audit_dropped_total", counter_audit_dropped_, error)) {
            return false;
        }
        if (!create_counter(meter, "sm.telemetry_mirror_failures_total", counter_mirror_failures_,
                            error)) {
            return false;
        }
        if (!create_counter(meter, "sm.telemetry_spool_dropped_total", counter_spool_dropped_,
                            error)) {
            return false;
        }
        return create_counter(meter, "sm.telemetry_replay_records_total", counter_replay_records_,
                              error);
    }

    void open_status_subscription() noexcept {
        auto scope = com::run_scope_from_env_if_present();
        if (!scope.has_value()) {
            return;
        }
        std::string status_service;
        if (scope->has_value()) {
            auto derived = (*scope)->channel("RecorderStatus");
            if (!derived.has_value()) {
                return;
            }
            status_service = *derived;
        } else {
            status_service = "Nexigen/RecorderStatus";
        }
        const auto status_name = com::ServiceName::create(status_service.c_str());
        if (!status_name) {
            return;
        }
        com::PublishSubscribeOptions status_options{};
        status_options.max_subscribers = 16U;
        status_options.history_size = 1U;
        status_options.subscriber_history_request = 1U;
        auto subscriber =
            com::Subscriber<recorder::RecorderStatus>::create(*node_, *status_name, status_options);
        if (subscriber) {
            status_subscriber_.emplace(std::move(*subscriber));
        }
    }

    void poll_recorder_status(std::chrono::steady_clock::time_point now) noexcept {
        if (status_subscriber_) {
            for (;;) {
                auto received = status_subscriber_->receive();
                if (!received || !received->has_value()) {
                    break;
                }
                const recorder::RecorderStatus& status = (*received)->payload();
                if (status.version != recorder::kRecorderStatusVersion) {
                    continue;
                }
                last_status_state_ = status.state;
                last_status_seen_ = now;
                have_status_ = true;
            }
        }
        bool ready = false;
        if (have_status_) {
            const bool fresh = now - last_status_seen_ <= std::chrono::milliseconds(2000);
            ready = fresh && (last_status_state_ == recorder::RecorderState::Recording ||
                              last_status_state_ == recorder::RecorderState::Degraded);
        }
        if (spool_usable_ && spool_) {
            spool_->set_recorder_ready(ready);
        }
    }

    void log_audit_episode(std::string_view event, std::uint64_t value) noexcept {
        log_event(core::LogLevel::Warning, std::format("event={} value={}", event, value));
    }

    void update_audit_state(nexigen::sm::TransitionAudit& audit) noexcept {
        const std::uint64_t dropped = audit.dropped();
        if (dropped > last_audit_dropped_) {
            if (!audit_overflow_episode_) {
                audit_overflow_episode_ = true;
                log_audit_episode("audit_dropped", dropped);
            }
        } else if (dropped == last_audit_dropped_) {
            audit_overflow_episode_ = false;
        }
        last_audit_dropped_ = dropped;

        const std::uint64_t failures = audit.write_failures();
        if (failures > last_audit_write_failures_) {
            if (!audit_write_episode_) {
                audit_write_episode_ = true;
                log_event(core::LogLevel::Warning,
                          std::format("event=audit_open_failed detail=write_failed failures={}",
                                      failures));
            }
        } else if (failures == last_audit_write_failures_) {
            audit_write_episode_ = false;
        }
        last_audit_write_failures_ = failures;
    }

    void update_spool_state() noexcept {
        if (!spool_usable_ || !spool_) {
            return;
        }
        const std::uint64_t dropped = spool_->dropped();
        if (dropped > last_spool_dropped_) {
            if (!spool_episode_active_) {
                spool_episode_active_ = true;
                log_event(core::LogLevel::Warning,
                          std::format("event=telemetry_mirror_degraded source=spool dropped={}",
                                      dropped));
            }
        } else if (spool_->degraded()) {
            if (!spool_episode_active_) {
                spool_episode_active_ = true;
                log_event(core::LogLevel::Warning,
                          "event=telemetry_mirror_degraded source=spool detail=io_degraded");
            }
        } else {
            spool_episode_active_ = false;
        }
        last_spool_dropped_ = dropped;

        const std::uint64_t replayed = spool_->replayed() >= initial_spool_replayed_
                                           ? spool_->replayed() - initial_spool_replayed_
                                           : 0U;
        const com::TelemetrySpoolMode current_mode = spool_->mode();
        if (current_mode == com::TelemetrySpoolMode::Live && replayed > last_replay_completed_) {
            const std::uint64_t count = replayed - last_replay_completed_;
            last_replay_completed_ = replayed;
            log_event(core::LogLevel::Info,
                      std::format("event=telemetry_replay_completed records={}", count));
        }
        (void)current_mode;
    }

    void update_mirror_state() noexcept {
        const std::uint64_t logger_dropped =
            logger_ready_.load(std::memory_order_acquire) && logger_ ? logger_->dropped().total()
                                                                     : 0U;
        const std::uint64_t total =
            extra_mirror_failures_.load(std::memory_order_relaxed) + logger_dropped;
        if (total > mirror_failures_observed_) {
            mirror_failures_observed_ = total;
            if (!mirror_episode_active_) {
                mirror_episode_active_ = true;
                log_event(core::LogLevel::Warning,
                          std::format("event=telemetry_mirror_degraded source=logger failures={}",
                                      total));
            }
        } else if (total == mirror_failures_observed_) {
            mirror_episode_active_ = false;
        }
    }

    void sync_sm_metrics(const nexigen::sm::SmMetrics& metrics) noexcept {
        if (!metric_ready_) {
            return;
        }
        const std::uint64_t duration =
            metrics.last_transition_duration_us.load(std::memory_order_relaxed);
        const std::uint64_t latency =
            metrics.arbitration_latency_us.load(std::memory_order_relaxed);
        gauge_last_duration_->set(clamp_i64(duration));
        gauge_arbitration_latency_->set(clamp_i64(latency));

        add_counter_delta(counter_rejected_,
                          metrics.rejected_requests_total.load(std::memory_order_relaxed),
                          applied_rejected_);
        add_counter_delta(counter_emergency_,
                          metrics.emergency_transitions_total.load(std::memory_order_relaxed),
                          applied_emergency_);
        add_counter_delta(counter_timeouts_,
                          metrics.transition_timeouts_total.load(std::memory_order_relaxed),
                          applied_timeouts_);
        add_counter_delta(counter_requests_,
                          metrics.transition_requests_total.load(std::memory_order_relaxed),
                          applied_requests_);
        add_counter_delta(counter_failures_,
                          metrics.transition_failures_total.load(std::memory_order_relaxed),
                          applied_failures_);
    }

    void sync_runtime_counters(const nexigen::sm::TransitionAudit& audit) noexcept {
        if (!metric_ready_) {
            return;
        }
        const std::uint64_t audit_total =
            audit.dropped() + audit.write_failures() + (audit.open_failed() ? 1U : 0U);
        add_counter_delta(counter_audit_dropped_, audit_total, applied_audit_dropped_);

        const std::uint64_t logger_dropped =
            logger_ready_.load(std::memory_order_acquire) && logger_ ? logger_->dropped().total()
                                                                     : 0U;
        const std::uint64_t mirror_total =
            extra_mirror_failures_.load(std::memory_order_relaxed) + logger_dropped;
        add_counter_delta(counter_mirror_failures_, mirror_total, applied_mirror_failures_);

        std::uint64_t spool_total = extra_spool_dropped_.load(std::memory_order_relaxed);
        std::uint64_t replay_total = 0U;
        if (spool_usable_ && spool_) {
            spool_total += spool_->dropped();
            replay_total = spool_->replayed() >= initial_spool_replayed_
                               ? spool_->replayed() - initial_spool_replayed_
                               : 0U;
        }
        add_counter_delta(counter_spool_dropped_, spool_total, applied_spool_dropped_);
        add_counter_delta(counter_replay_records_, replay_total, applied_replay_records_);
    }

    void publish_metrics_if_due(std::chrono::steady_clock::time_point now) noexcept {
        if (!metric_ready_ || !provider_) {
            return;
        }
        const auto interval = std::chrono::milliseconds(effective_flush_ms_);
        if (metrics_published_ && now - last_metrics_publish_ < interval) {
            return;
        }
        last_metrics_publish_ = now;
        metrics_published_ = true;
        const core::Status collected = provider_->collect_now();
        if (!collected) {
            extra_mirror_failures_.fetch_add(1U, std::memory_order_relaxed);
        }
    }

    [[nodiscard]] static std::int64_t clamp_i64(std::uint64_t value) noexcept {
        const auto max = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
        return static_cast<std::int64_t>(value > max ? max : value);
    }

    static void add_counter_delta(CounterType* counter, std::uint64_t total,
                                  std::uint64_t& applied) noexcept {
        if (counter != nullptr && total > applied) {
            counter->add(total - applied);
        }
        if (total > applied) {
            applied = total;
        }
    }

    core::AppId app_id_{};
    std::string telemetry_dir_{};
    std::optional<com::Node> node_{};
    std::optional<com::TelemetrySpool> spool_{};
    bool spool_usable_{false};
    std::optional<SmLogger> logger_{};
    std::atomic<bool> logger_ready_{false};
    std::optional<metrics::Iceoryx2MetricSink> metric_sink_{};
    std::optional<metrics::MetricProvider> provider_{};
    bool metric_ready_{false};
    std::optional<com::Subscriber<recorder::RecorderStatus>> status_subscriber_{};
    bool have_status_{false};
    recorder::RecorderState last_status_state_{recorder::RecorderState::Starting};
    std::chrono::steady_clock::time_point last_status_seen_{};

    GaugeType* gauge_last_duration_{nullptr};
    GaugeType* gauge_arbitration_latency_{nullptr};
    CounterType* counter_rejected_{nullptr};
    CounterType* counter_emergency_{nullptr};
    CounterType* counter_timeouts_{nullptr};
    CounterType* counter_requests_{nullptr};
    CounterType* counter_failures_{nullptr};
    CounterType* counter_audit_dropped_{nullptr};
    CounterType* counter_mirror_failures_{nullptr};
    CounterType* counter_spool_dropped_{nullptr};
    CounterType* counter_replay_records_{nullptr};

    std::uint64_t effective_flush_ms_{200U};
    std::chrono::steady_clock::time_point last_metrics_publish_{};
    bool metrics_published_{false};

    std::atomic<std::uint64_t> extra_mirror_failures_{0};
    std::atomic<std::uint64_t> extra_spool_dropped_{0};
    std::uint64_t initial_spool_replayed_{0};
    std::uint64_t applied_rejected_{0};
    std::uint64_t applied_emergency_{0};
    std::uint64_t applied_timeouts_{0};
    std::uint64_t applied_requests_{0};
    std::uint64_t applied_failures_{0};
    std::uint64_t applied_audit_dropped_{0};
    std::uint64_t applied_mirror_failures_{0};
    std::uint64_t applied_spool_dropped_{0};
    std::uint64_t applied_replay_records_{0};

    std::uint64_t last_audit_dropped_{0};
    std::uint64_t last_audit_write_failures_{0};
    bool audit_overflow_episode_{false};
    bool audit_write_episode_{false};
    bool spool_episode_active_{false};
    bool mirror_episode_active_{false};
    std::uint64_t last_spool_dropped_{0};
    std::uint64_t last_replay_completed_{0};
    std::uint64_t mirror_failures_observed_{0};
    bool shutdown_done_{false};
};

} // namespace nexigen::sm_telemetry_detail
