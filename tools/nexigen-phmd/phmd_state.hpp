// nexigen-phmd — private shared state, structs and cross-TU declarations.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/com/event/event.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/event/event_header.hpp>
#include <nexigen/com/event/event_producer.hpp>
#include <nexigen/com/pubsub/channel_config.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/waitset.hpp>
#include <nexigen/com/schema/schema_announcer.hpp>
#include <nexigen/com/telemetry_spool.hpp>
#include <nexigen/com/telemetry_spool_config.hpp>
#include <nexigen/com/telemetry_stream_kind.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/integrity/verified_file.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/settings_io.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/logging/com_logger.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/counter.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/metrics/gauge.hpp>
#include <nexigen/metrics/com_metric_sink.hpp>
#include <nexigen/metrics/com_metric_sink_config.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#include <nexigen/recorder/recorder_state.hpp>
#include <nexigen/recorder/recorder_status.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/sm/application_state_reporter.hpp>
#include <nexigen/exec/process/process_lifecycle.hpp>
#include <nexigen/contracts/recovery_ack.hpp>
#include <nexigen/phm/checkpoint_claim.hpp>
#include <nexigen/phm/claim_registry.hpp>
#include <nexigen/phm/em_lifecycle.hpp>
#include <nexigen/phm/fault_kind.hpp>
#include <nexigen/phm/fault_log_verify.hpp>
#include <nexigen/phm/fault_storage.hpp>
#include <nexigen/phm/phm_manifest.hpp>
#include <nexigen/phm/phm_status_snapshot.hpp>
#include <nexigen/phm/posix_watchdog_device.hpp>
#include <nexigen/phm/recovery.hpp>
#include <nexigen/phm/recovery_ack_tracker.hpp>
#include <nexigen/phm/security_event.hpp>
#include <nexigen/phm/security_event_kind.hpp>
#include <nexigen/phm/supervisor.hpp>
#include <nexigen/phm/watchdog.hpp>

#include "../detail/daemon_placement.hpp"
#include "phmd_options.hpp"

namespace nexigen::tools::phmd {

namespace com = nexigen::com;
namespace core = nexigen::core;
namespace logging = nexigen::logging;
namespace metrics = nexigen::metrics;
namespace phm = nexigen::phm;
namespace runtime = nexigen::runtime;

extern std::atomic<bool> g_stop;

void stop_handler(int signal);

/// One monitored process: its checkpoint listener attached to the WaitSet plus
/// the optional per-process health listener.
struct MonitoredProcess {
    std::size_t index{0};
    com::EventListener listener;
    com::WaitSetGuard guard;
    com::WaitSetAttachmentId attachment;
    std::optional<com::EventListener> health_listener{};
    std::optional<com::WaitSetGuard> health_guard{};
};

/// Every endpoint the monitoring loop touches. Guards are owned here so the
/// attachments outlive the loop.
struct Session {
    std::optional<com::RunScope> run_scope{};
    std::optional<com::Node> node{};
    std::optional<com::WaitSet> waitset{};
    std::vector<MonitoredProcess> monitored{};
    std::optional<com::WaitSetGuard> tick_guard{};
    std::optional<phm::RecoveryClient> recovery{};
    std::optional<com::Subscriber<nexigen::exec::ProcessLifecycleEvent>> lifecycle_subscriber{};
    std::optional<com::EventListener> lifecycle_listener{};
    std::optional<com::WaitSetGuard> lifecycle_guard{};
    std::optional<nexigen::sm::ApplicationStateReporter> reporter{};
    std::optional<com::Subscriber<phm::CheckpointClaim>> claim_subscriber{};
    std::optional<com::EventListener> claim_listener{};
    std::optional<com::WaitSetGuard> claim_guard{};
    std::optional<com::Subscriber<nexigen::recorder::RecorderStatus>> recorder_status_subscriber{};
    std::optional<com::Subscriber<nexigen::contracts::RecoveryAck>> ack_subscriber{};
    std::optional<com::EventListener> ack_listener{};
    std::optional<com::WaitSetGuard> ack_guard{};
    /// Run-scoped PHM status snapshot publisher and private writer value.
    std::optional<com::Field<phm::PhmStatusSnapshot>> status_field{};
    phm::PhmStatusSnapshot status_snapshot{};
    bool status_dirty{false};
    bool status_field_failed{false};
    bool health_degraded_reported{false};
    std::uint64_t status_publish_failures{0};
    std::chrono::steady_clock::time_point last_status_publish{};
    std::vector<phm::EmLifecycleState> status_lifecycle{};
    /// Declared before the watchdog so the device outlives every feed.
    phm::PosixWatchdogDevice watchdog_device{};
    std::optional<phm::Watchdog> watchdog{};
};

using PhmCounter =
    metrics::Counter<metrics::ConcurrencyPolicy::MultiThreaded, metrics::AccessPolicy::Readable,
                     metrics::ResetPolicy::Cumulative>;
using PhmGauge = metrics::Gauge<std::int64_t, metrics::ConcurrencyPolicy::MultiThreaded,
                                metrics::AccessPolicy::Readable, metrics::ResetPolicy::Cumulative>;

/// All metric instruments of the `phmd`/`1.0.0` catalogue.
struct PhmMetrics {
    PhmCounter* supervision_ticks_total{nullptr};
    PhmCounter* checkpoints_accepted_total{nullptr};
    PhmCounter* checkpoint_rejections_total{nullptr};
    PhmCounter* faults_total{nullptr};
    PhmCounter* faults_alive_total{nullptr};
    PhmCounter* faults_logical_total{nullptr};
    PhmCounter* faults_deadline_total{nullptr};
    PhmCounter* faults_unknown_group_total{nullptr};
    PhmCounter* faults_dropped_total{nullptr};
    PhmCounter* fault_log_write_failures_total{nullptr};
    PhmCounter* recovery_dispatches_total{nullptr};
    PhmCounter* recovery_failures_total{nullptr};
    PhmCounter* recovery_rejected_total{nullptr};
    PhmCounter* recovery_ack_timeouts_total{nullptr};
    PhmCounter* watchdog_feeds_total{nullptr};
    PhmCounter* watchdog_triggers_total{nullptr};
    PhmCounter* security_events_total{nullptr};
    PhmCounter* security_event_publish_failures_total{nullptr};
    PhmCounter* telemetry_mirror_failures_total{nullptr};
    PhmCounter* telemetry_spool_dropped_total{nullptr};
    PhmCounter* telemetry_replay_records_total{nullptr};
    PhmCounter* status_publish_failures_total{nullptr};
    PhmCounter* health_listener_degraded_total{nullptr};
    PhmGauge* processes_supervised{nullptr};
    PhmGauge* processes_expired{nullptr};
};

/// Telemetry runtime owned by the daemon. Declaration order is the lifetime
/// contract: providers die before their sink, sinks/loggers before the spool.
struct TelemetryRuntime {
    com::TelemetrySpool spool{};
    std::optional<logging::ComLogger<>> logger{};
    std::optional<metrics::ComMetricSink> metric_sink{};
    std::optional<metrics::MetricProvider> metric_provider{};
    std::optional<PhmMetrics> metrics{};
    std::optional<com::SchemaAnnouncer> schema_announcer{};
    std::optional<com::EventProducer<phm::SecurityEvent>> security_producer{};
    bool spool_opened{false};
    bool metrics_sink_started{false};
    bool metric_sink_configured{true};

    ~TelemetryRuntime() {
        if (metric_provider.has_value()) {
            static_cast<void>(metric_provider->quiesce());
        }
        schema_announcer.reset();
        if (logger.has_value()) {
            static_cast<void>(logger->flush());
            static_cast<void>(logger->quiesce());
        }
        if (spool_opened) {
            spool.close();
        }
    }

    TelemetryRuntime() = default;
    TelemetryRuntime(const TelemetryRuntime&) = delete;
    TelemetryRuntime& operator=(const TelemetryRuntime&) = delete;
    TelemetryRuntime(TelemetryRuntime&&) = delete;
    TelemetryRuntime& operator=(TelemetryRuntime&&) = delete;
};

struct FaultWatch {
    bool open_reported{false};
    std::uint64_t write_failures{0};
    std::uint64_t dropped{0};
};

struct TelemetryWatch {
    std::uint64_t spool_dropped{0};
    std::uint64_t spool_replayed{0};
    bool degraded_reported{false};
};

struct RecorderWatch {
    bool seen{false};
    bool ready{false};
    std::chrono::steady_clock::time_point last_seen{};
};

[[nodiscard]] std::string channel_name(const Session& session, std::string_view stream);
[[maybe_unused]] [[nodiscard]] std::string lifecycle_diagnostics(const Session& session,
                                                                 const phm::Supervisor& supervisor);
void log_event(TelemetryRuntime& tel, core::LogLevel level, std::string_view event) noexcept;
void log_line(TelemetryRuntime& tel, core::LogLevel level, std::string_view line) noexcept;
[[nodiscard]] std::uint64_t monotonic_raw_now_ns() noexcept;
void configure_status_snapshot(Session& session, const phm::PhmManifest& manifest,
                               const phm::Supervisor& supervisor,
                               const phm::ClaimRegistry& registry, const Options& options);
void mark_row_fault(Session& session, std::size_t index, phm::FaultKind kind) noexcept;
void mark_row_recovery(Session& session, std::size_t index,
                       nexigen::contracts::RecoveryAction action) noexcept;
void update_row_checkpoint(Session& session, std::size_t index, std::uint32_t checkpoint_id,
                           std::uint64_t now_raw) noexcept;
void initialize_status_publication(Session& session, const phm::PhmManifest& manifest,
                                   const phm::Supervisor& supervisor,
                                   const phm::ClaimRegistry& registry, const Options& options,
                                   TelemetryRuntime& tel);
void refresh_status_transitions(Session& session, const phm::PhmManifest& manifest,
                                const phm::Supervisor& supervisor,
                                const phm::ClaimRegistry& registry, TelemetryRuntime& tel);
void publish_status_snapshot(Session& session, bool heartbeat_due, TelemetryRuntime& tel);
void drain_health_one(Session& session, std::size_t process_index, TelemetryRuntime& tel);
void drain_health(Session& session, TelemetryRuntime& tel);
void emit_phm_line(TelemetryRuntime& tel, core::LogLevel level, std::string_view line);
void register_fault_kind_metrics(PhmMetrics& m, phm::FaultKind kind) noexcept;
void record_fault(TelemetryRuntime& tel, phm::FaultStorage& faults,
                  const phm::FaultRecord& record) noexcept;
void mark_watchdog(bool& watchdog_reaction, TelemetryRuntime& tel, std::string_view reason,
                   std::uint64_t count = 1U) noexcept;
[[nodiscard]] bool register_phm_metrics(metrics::MetricProvider& provider, PhmMetrics& m,
                                        std::string& error);
[[nodiscard]] std::string profile_file(const Options& options, const char* name);
[[nodiscard]] std::string resolve_spool_path(const phm::PhmManifest& manifest);
[[nodiscard]] bool init_metric_stack(const Options& options, com::Node& node,
                                     const metrics::Settings& metric_settings,
                                     const runtime::CpuSet& background_cpus, TelemetryRuntime& tel);
void open_telemetry_spool(const phm::PhmManifest& manifest, TelemetryRuntime& tel);
void start_telemetry_sinks(const Options& options, const logging::Settings& log_settings,
                           const runtime::CpuSet& background_cpus, TelemetryRuntime& tel);
void start_event_producer(const Options& options, com::Node& node, TelemetryRuntime& tel);
[[nodiscard]] bool init_telemetry(const Options& options, const phm::PhmManifest& manifest,
                                  com::Node& node, const runtime::CpuSet& background_cpus,
                                  TelemetryRuntime& tel);
[[nodiscard]] bool load_manifest(const Options& options, phm::PhmManifest& manifest,
                                 std::string_view run_id);
[[nodiscard]] bool apply_main_thread_overrides(const Options& options,
                                               runtime::ThreadSpec& main_thread);
[[nodiscard]] bool apply_phm_runtime(const phm::PhmManifest& manifest, TelemetryRuntime& tel,
                                     runtime::ThreadApplyReport& report, bool& mlock_applied);
[[nodiscard]] bool open_node(Session& session);
[[nodiscard]] bool open_waitset(Session& session);
[[maybe_unused]] [[nodiscard]] bool open_transport(Session& session);
[[nodiscard]] bool attach_processes(Session& session, const phm::PhmManifest& manifest,
                                    std::uint64_t& min_cycle_ms, TelemetryRuntime* tel = nullptr);
[[nodiscard]] bool attach_alive_tick(Session& session, std::uint64_t min_cycle_ms);
void open_recovery(Session& session);
void open_ack(Session& session);
void open_recorder_status(Session& session);
void drain_recorder_status(Session& session, TelemetryRuntime& tel, RecorderWatch& watch,
                           std::chrono::steady_clock::time_point now) noexcept;
void drain_acks(Session& session, phm::RecoveryAckTracker& pending, bool& watchdog_reaction,
                TelemetryRuntime& tel);
void expire_recoveries(phm::RecoveryAckTracker& pending, phm::Supervisor::Clock::time_point now,
                       bool& watchdog_reaction, TelemetryRuntime& tel);
void open_lifecycle(Session& session);
[[nodiscard]] phm::EmLifecycleState
to_phm_lifecycle(nexigen::exec::ProcessLifecycleState state) noexcept;
void handle_exhausted_process(Session& session, phm::Supervisor& supervisor,
                              const phm::PhmManifest& manifest, std::size_t i,
                              phm::FaultStorage& faults, phm::RecoveryAckTracker& pending,
                              bool& watchdog_reaction, TelemetryRuntime& tel);
void drain_lifecycle(Session& session, phm::Supervisor& supervisor,
                     const phm::PhmManifest& manifest, phm::ClaimRegistry& registry,
                     phm::FaultStorage& faults, phm::RecoveryAckTracker& pending,
                     bool& watchdog_reaction, TelemetryRuntime& tel);
void open_claims(Session& session);
void publish_security_event(TelemetryRuntime& tel, phm::SecurityEventKind kind,
                            std::string_view name, std::uint32_t pid, std::uint32_t uid);
void drain_claims(Session& session, phm::ClaimRegistry& registry, TelemetryRuntime& tel);
void handle_checkpoint_attachments(Session& session, phm::Supervisor& supervisor,
                                   phm::ClaimRegistry& registry, TelemetryRuntime& tel,
                                   const com::WaitSetAttachmentId& attachment,
                                   phm::Supervisor::Clock::time_point now);
void handle_tick_attachment(Session& session, phm::Supervisor& supervisor, TelemetryRuntime& tel,
                            phm::Supervisor::Clock::time_point now, bool& alive_ticked);
void handle_attachment(Session& session, phm::Supervisor& supervisor,
                       const phm::PhmManifest& manifest, const com::WaitSetAttachmentId& attachment,
                       phm::ClaimRegistry& registry, phm::FaultStorage& faults,
                       phm::RecoveryAckTracker& pending, bool& watchdog_reaction,
                       TelemetryRuntime& tel, bool& alive_ticked);
void apply_recovery(Session& session, phm::Supervisor& supervisor, phm::FaultStorage& faults,
                    const phm::PhmManifest& manifest, std::vector<phm::SupervisionStatus>& seen,
                    phm::RecoveryAckTracker& pending, bool& watchdog_reaction,
                    TelemetryRuntime& tel);
void check_fault_open(phm::FaultStorage& faults, TelemetryRuntime& tel, FaultWatch& watch,
                      std::string_view path);
void poll_fault_storage(phm::FaultStorage& faults, TelemetryRuntime& tel, FaultWatch& watch);
void poll_telemetry(TelemetryRuntime& tel, TelemetryWatch& watch);
void update_gauges(TelemetryRuntime& tel, phm::Supervisor& supervisor,
                   const phm::PhmManifest& manifest);
[[nodiscard]] bool any_expired_status(const phm::Supervisor& supervisor,
                                      const phm::PhmManifest& manifest) noexcept;
void feed_watchdog(Session& session, TelemetryRuntime& tel, const phm::Supervisor& supervisor,
                   const phm::PhmManifest& manifest);
void harvest_metrics(TelemetryRuntime& tel);
void run_loop(Session& session, phm::Supervisor& supervisor, phm::FaultStorage& faults,
              const phm::PhmManifest& manifest, std::vector<phm::SupervisionStatus>& seen,
              phm::ClaimRegistry& registry, TelemetryRuntime& tel, FaultWatch& fault_watch,
              TelemetryWatch& telemetry_watch);
[[nodiscard]] int verify_log_mode(const std::string& path);
void init_phmd_telemetry(const Options& options, const phm::PhmManifest& manifest, com::Node& node,
                         TelemetryRuntime& telemetry, bool& ready,
                         const runtime::CpuSet& background_cpus);
[[nodiscard]] bool attach_monitors(Session& session, const phm::PhmManifest& manifest,
                                   TelemetryRuntime& telemetry);
[[nodiscard]] bool open_watchdog(Session& session, const phm::PhmManifest& manifest,
                                 TelemetryRuntime& telemetry);
void open_application_reporter(const Options& options, Session& session);
[[nodiscard]] TelemetryWatch announce_running(Session& session, phm::Supervisor& supervisor,
                                              const phm::PhmManifest& manifest,
                                              TelemetryRuntime& telemetry);
void shutdown_phmd(Session& session, TelemetryRuntime& telemetry);
[[nodiscard]] bool open_phmd_telemetry_stage(const Options& options,
                                             const phm::PhmManifest& manifest, Session& session,
                                             TelemetryRuntime& telemetry,
                                             const runtime::CpuSet& background_cpus,
                                             bool background_env_invalid);
void report_fault_storage_placement(TelemetryRuntime& telemetry, const phm::FaultStorage& faults);
[[nodiscard]] bool start_phmd_main_placement(const phm::PhmManifest& manifest,
                                             TelemetryRuntime& telemetry, Session& session);
[[nodiscard]] int run_phmd(const Options& options);

} // namespace nexigen::tools::phmd
