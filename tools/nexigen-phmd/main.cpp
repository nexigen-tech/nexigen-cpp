// nexigen-phmd — Platform Health Management daemon (change add-phm;
// spec phm/supervision + phm/recovery; design D7 platform-daemon-observability).
//
// Loads a JSON health manifest, pins itself to the configured infrastructure
// core under SCHED_FIFO, and runs one WaitSet loop that multiplexes every
// monitored process's checkpoint channel plus a periodic alive tick. On an
// Expired status the daemon records a fault and applies the process's
// configured recovery rule through the PHM→EM recovery channel.
//
// Telemetry (logging/profile, metrics catalogue, common spool/replay and
// SecurityEvent producer/schema announcer) is initialized before
// configure_realtime; the durable CRC fault log stays the primary artifact.
//
// Usage: nexigen-phmd --manifest <path> [--manifest-sha256 <hex>]
//                    [--core <mask>] [--priority <n>] [--fault-log <path>]
//                    [--app-id <id>] [--telemetry-settings <suite-profile>]
//                    [--app-name <name>] [--help]
//        nexigen-phmd --verify-fault-log <path> [--help]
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
#include <nexigen/phm/security_event.hpp>
#include <nexigen/phm/supervisor.hpp>
#include <nexigen/phm/watchdog.hpp>

#include "../detail/daemon_placement.hpp"

namespace {

namespace com = nexigen::com;
namespace core = nexigen::core;
namespace logging = nexigen::logging;
namespace metrics = nexigen::metrics;
namespace phm = nexigen::phm;
namespace runtime = nexigen::runtime;

std::atomic<bool> g_stop{false};

void stop_handler(int /*signal*/) {
    g_stop.store(true, std::memory_order_relaxed);
}

void print_usage() {
    std::printf("nexigen-phmd - Platform Health Management daemon\n"
                "Usage: nexigen-phmd --manifest <path> [--manifest-sha256 <hex>]\n"
                "                    [--core <mask>] [--priority <n>] [--fault-log <path>]\n"
                "                    [--app-id <id>] [--telemetry-settings <suite-profile>]\n"
                "                    [--app-name <name>]\n"
                "       nexigen-phmd --verify-fault-log <path>\n"
                "                    [--help]\n");
}

struct Options {
    std::string manifest_path{};
    std::string manifest_sha256{};
    std::string verify_fault_log{};
    std::optional<std::uint64_t> core_mask{};
    std::optional<std::int32_t> priority{};
    bool numeric_invalid{false};
    std::string fault_log{};
    std::string app_name{};
    std::string app_id{"PHMD"};
    std::string telemetry_settings{};
    core::AppId app_id_value{core::AppId::from_literal("PHMD")};
};

[[nodiscard]] bool take_value(int argc, char* argv[], int& index, std::string& target) {
    if (index + 1 >= argc) {
        return false;
    }
    target = argv[++index];
    return true;
}

/// @brief Handle the repeated `--flag <value>` string options.
[[nodiscard]] bool take_string_option(std::string_view argument, int argc, char* argv[], int& index,
                                      Options& options) {
    std::string* target = nullptr;
    if (argument == "--manifest") {
        target = &options.manifest_path;
    } else if (argument == "--manifest-sha256") {
        target = &options.manifest_sha256;
    } else if (argument == "--verify-fault-log") {
        target = &options.verify_fault_log;
    } else if (argument == "--fault-log") {
        target = &options.fault_log;
    } else if (argument == "--app-name") {
        target = &options.app_name;
    } else if (argument == "--app-id") {
        target = &options.app_id;
    } else if (argument == "--telemetry-settings") {
        target = &options.telemetry_settings;
    }
    return target != nullptr && take_value(argc, argv, index, *target);
}

enum class OptionScan { Handled, MissingValue, Unknown };

[[nodiscard]] bool parse_u64(std::string_view text, std::uint64_t& out) noexcept {
    if (text.empty()) {
        return false;
    }
    const std::string owned(text);
    errno = 0;
    char* end = nullptr;
    const unsigned long long value = std::strtoull(owned.c_str(), &end, 0);
    if (errno != 0 || end == owned.c_str() || *end != '\0') {
        return false;
    }
    out = static_cast<std::uint64_t>(value);
    return true;
}

[[nodiscard]] bool parse_i32(std::string_view text, std::int32_t& out) noexcept {
    if (text.empty()) {
        return false;
    }
    const std::string owned(text);
    errno = 0;
    char* end = nullptr;
    const long value = std::strtol(owned.c_str(), &end, 10);
    if (errno != 0 || end == owned.c_str() || *end != '\0' ||
        value < std::numeric_limits<std::int32_t>::min() ||
        value > std::numeric_limits<std::int32_t>::max()) {
        return false;
    }
    out = static_cast<std::int32_t>(value);
    return true;
}

/// @brief Consume the numeric options; leaves `index` on the value.
[[nodiscard]] OptionScan scan_numeric_option(Options& options, std::string_view argument, int argc,
                                             char* argv[], int& index) {
    std::string text;
    if (argument == "--core") {
        if (!take_value(argc, argv, index, text)) {
            return OptionScan::MissingValue;
        }
        std::uint64_t mask = 0U;
        if (parse_u64(text, mask)) {
            options.core_mask = mask;
        } else {
            options.numeric_invalid = true;
        }
        return OptionScan::Handled;
    }
    if (argument == "--priority") {
        if (!take_value(argc, argv, index, text)) {
            return OptionScan::MissingValue;
        }
        std::int32_t priority = 0;
        if (parse_i32(text, priority)) {
            options.priority = priority;
        } else {
            options.numeric_invalid = true;
        }
        return OptionScan::Handled;
    }
    return OptionScan::Unknown;
}

/// @brief Whether `argument` is one of the string options.
[[nodiscard]] bool is_string_option(std::string_view argument) noexcept {
    return argument == "--manifest" || argument == "--manifest-sha256" ||
           argument == "--verify-fault-log" || argument == "--fault-log" ||
           argument == "--app-name" || argument == "--app-id" || argument == "--telemetry-settings";
}

[[nodiscard]] bool apply_option_defaults(Options& options) {
    if (options.app_name.empty()) {
        if (const char* env = std::getenv("NEXIGEN_APP_NAME"); env != nullptr) {
            options.app_name = env;
        }
    }
    if (options.fault_log.empty()) {
        const char* instance_dir = std::getenv("NEXIGEN_INSTANCE_DIR");
        if (instance_dir != nullptr && *instance_dir != '\0') {
            options.fault_log = std::string(instance_dir) + "/phmd-faults.log";
        } else {
            options.fault_log = "/tmp/nexigen-phmd-faults.log";
        }
    }
    const auto parsed_id = core::AppId::create(options.app_id);
    if (!parsed_id) {
        std::fprintf(stderr, "OBS-BOOT nexigen-phmd: invalid --app-id '%s'\n",
                     options.app_id.c_str());
        return false;
    }
    options.app_id_value = *parsed_id;
    return true;
}

[[nodiscard]] std::optional<int> parse_args(int argc, char* argv[], Options& options) {
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "--help" || argument == "-h") {
            print_usage();
            return 0;
        }
        const OptionScan numeric = scan_numeric_option(options, argument, argc, argv, index);
        if (numeric == OptionScan::Handled) {
            continue;
        }
        if (numeric == OptionScan::MissingValue) {
            return 2;
        }
        if (is_string_option(argument)) {
            if (!take_string_option(argument, argc, argv, index, options)) {
                return 2;
            }
            continue;
        }
        std::fprintf(stderr, "OBS-BOOT nexigen-phmd: unknown argument '%s'\n", argument.c_str());
        return 2;
    }
    if (options.manifest_path.empty() && options.verify_fault_log.empty()) {
        std::fprintf(stderr, "OBS-BOOT nexigen-phmd: --manifest <path> or --verify-fault-log "
                             "<path> is required\n");
        return 2;
    }
    if (!apply_option_defaults(options)) {
        return 2;
    }
    return std::nullopt;
}

// One monitored process: its checkpoint listener attached to the WaitSet plus
// the optional per-process health listener.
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
    std::optional<logging::Iceoryx2Logger<>> logger{};
    std::optional<metrics::Iceoryx2MetricSink> metric_sink{};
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

[[nodiscard]] std::uint64_t monotonic_raw_now_ns() noexcept {
    ::timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
        return 0U;
    }
    return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

void configure_status_snapshot(Session& session, const phm::PhmManifest& manifest,
                               const phm::Supervisor& supervisor,
                               const phm::ClaimRegistry& registry, const Options& options) {
    phm::PhmStatusSnapshot snapshot{};
    snapshot.version = phm::kPhmStatusVersion;
    snapshot.owner = options.app_id_value;
    const std::size_t count = std::min(manifest.processes.size(), phm::kPhmStatusMaxProcesses);
    snapshot.process_count = static_cast<std::uint16_t>(count);
    snapshot.set_truncated(manifest.processes.size() > phm::kPhmStatusMaxProcesses);
    snapshot.mono_ns = monotonic_raw_now_ns();
    snapshot.heartbeat_seq = 1U;
    snapshot.watchdog_state =
        session.watchdog ? session.watchdog->state() : phm::WatchdogState::Disabled;
    for (std::size_t i = 0; i < count; ++i) {
        phm::PhmProcessStatus row{};
        row.set_name(manifest.processes[i].name);
        row.supervision = supervisor.status(i);
        const bool required = registry.requires_claim(i);
        row.claim_required = required ? 1U : 0U;
        row.claim_verified = required && registry.accepts(i) ? 1U : 0U;
        snapshot.processes[i] = row;
    }
    session.status_snapshot = snapshot;
    session.status_lifecycle.assign(manifest.processes.size(), phm::EmLifecycleState::Unknown);
    session.status_dirty = false;
}

void mark_row_fault(Session& session, std::size_t index, phm::FaultKind kind) noexcept {
    if (index >= session.status_snapshot.process_count) {
        return;
    }
    phm::PhmProcessStatus& row = session.status_snapshot.processes[index];
    row.flags |= phm::kPhmProcessFlagHasFault;
    row.last_fault = kind;
    row.last_fault_mono_ns = monotonic_raw_now_ns();
    session.status_dirty = true;
}

void mark_row_recovery(Session& session, std::size_t index,
                       nexigen::contracts::RecoveryAction action) noexcept {
    if (index >= session.status_snapshot.process_count) {
        return;
    }
    phm::PhmProcessStatus& row = session.status_snapshot.processes[index];
    row.flags |= phm::kPhmProcessFlagHasRecovery;
    row.last_recovery = action;
    row.last_recovery_mono_ns = monotonic_raw_now_ns();
    session.status_dirty = true;
}

void update_row_checkpoint(Session& session, std::size_t index, std::uint32_t checkpoint_id,
                           std::uint64_t now_raw) noexcept {
    if (index >= session.status_snapshot.process_count) {
        return;
    }
    phm::PhmProcessStatus& row = session.status_snapshot.processes[index];
    row.has_checkpoint = 1U;
    row.last_checkpoint_id = checkpoint_id;
    row.last_checkpoint_mono_ns = now_raw;
    row.checkpoints_accepted_total += 1U;
}

void log_status_degraded(Session& session, TelemetryRuntime& tel, std::string_view detail) {
    ++session.status_publish_failures;
    if (tel.metrics.has_value() && tel.metrics->status_publish_failures_total != nullptr) {
        tel.metrics->status_publish_failures_total->inc();
    }
    if (tel.logger.has_value()) {
        tel.logger->warning("event=phm_status_degraded detail={}", detail);
    } else {
        std::fprintf(stderr, "OBS-BOOT nexigen-phmd: event=phm_status_degraded detail=%.*s\n",
                     static_cast<int>(detail.size()), detail.data());
    }
}

void initialize_status_publication(Session& session, const phm::PhmManifest& manifest,
                                   const phm::Supervisor& supervisor,
                                   const phm::ClaimRegistry& registry, const Options& options,
                                   TelemetryRuntime& tel) {
    configure_status_snapshot(session, manifest, supervisor, registry, options);
    const std::string service = channel_name(session, "PHM/Status");
    const auto name = com::ServiceName::create(service.c_str());
    if (!name.has_value() || !session.node.has_value()) {
        session.status_field_failed = true;
        log_status_degraded(session, tel, "field_service_name_invalid");
        session.last_status_publish = std::chrono::steady_clock::now();
        return;
    }
    auto field =
        com::Field<phm::PhmStatusSnapshot>::create(*session.node, *name, session.status_snapshot);
    if (!field.has_value()) {
        session.status_field_failed = true;
        log_status_degraded(session, tel, "field_create_failed");
        session.last_status_publish = std::chrono::steady_clock::now();
        return;
    }
    session.status_field.emplace(std::move(*field));
    session.last_status_publish = std::chrono::steady_clock::now();
}

void refresh_row_supervision(Session& session, phm::PhmProcessStatus& row,
                             const phm::Supervisor& supervisor, std::size_t i) noexcept {
    const phm::SupervisionStatus new_status = supervisor.status(i);
    if (row.supervision == new_status) {
        return;
    }
    row.supervision = new_status;
    session.status_dirty = true;
    if (new_status == phm::SupervisionStatus::Failed ||
        new_status == phm::SupervisionStatus::Expired) {
        row.flags |= phm::kPhmProcessFlagHasFault;
        row.last_fault = supervisor.last_fault(i);
        row.last_fault_mono_ns = monotonic_raw_now_ns();
    }
}

void refresh_row_claim(Session& session, phm::PhmProcessStatus& row,
                       const phm::ClaimRegistry& registry, std::size_t i) noexcept {
    const bool required = registry.requires_claim(i);
    const bool verified = required && registry.accepts(i);
    if (row.claim_required == (required ? 1U : 0U) && row.claim_verified == (verified ? 1U : 0U)) {
        return;
    }
    row.claim_required = required ? 1U : 0U;
    row.claim_verified = verified ? 1U : 0U;
    session.status_dirty = true;
}

void refresh_row_lifecycle(Session& session, phm::PhmProcessStatus& row,
                           const phm::Supervisor& supervisor, std::size_t i) noexcept {
    const phm::EmLifecycleState lifecycle = supervisor.em_lifecycle(i);
    const bool suspended = lifecycle == phm::EmLifecycleState::Terminating ||
                           lifecycle == phm::EmLifecycleState::Terminated;
    if (row.suspended != (suspended ? 1U : 0U)) {
        row.suspended = suspended ? 1U : 0U;
        session.status_dirty = true;
    }
    const phm::EmLifecycleState previous = session.status_lifecycle[i];
    if (lifecycle == previous) {
        return;
    }
    if (lifecycle == phm::EmLifecycleState::Running && previous != phm::EmLifecycleState::Running) {
        row.has_checkpoint = 0U;
        row.last_checkpoint_id = 0U;
        row.last_checkpoint_mono_ns = 0U;
        row.suspended = 0U;
        session.status_dirty = true;
    }
    session.status_lifecycle[i] = lifecycle;
}

void refresh_watchdog_status(Session& session) noexcept {
    auto& snapshot = session.status_snapshot;
    if (!session.watchdog) {
        if (snapshot.watchdog_state != phm::WatchdogState::Disabled) {
            snapshot.watchdog_state = phm::WatchdogState::Disabled;
            session.status_dirty = true;
        }
        return;
    }
    const phm::WatchdogState state = session.watchdog->state();
    if (snapshot.watchdog_state != state) {
        snapshot.watchdog_state = state;
        session.status_dirty = true;
    }
    const std::uint64_t feeds = session.watchdog->feeds();
    if (snapshot.watchdog_feeds_total != feeds) {
        snapshot.watchdog_feeds_total = feeds;
        snapshot.last_watchdog_mono_ns = monotonic_raw_now_ns();
        session.status_dirty = true;
    }
}

void refresh_status_transitions(Session& session, const phm::PhmManifest& manifest,
                                const phm::Supervisor& supervisor,
                                const phm::ClaimRegistry& registry, TelemetryRuntime& tel) {
    (void)tel;
    if (session.status_lifecycle.size() < manifest.processes.size()) {
        session.status_lifecycle.resize(manifest.processes.size(), phm::EmLifecycleState::Unknown);
    }
    const std::size_t count = session.status_snapshot.process_count;
    for (std::size_t i = 0; i < count; ++i) {
        phm::PhmProcessStatus& row = session.status_snapshot.processes[i];
        refresh_row_supervision(session, row, supervisor, i);
        refresh_row_claim(session, row, registry, i);
        refresh_row_lifecycle(session, row, supervisor, i);
    }
    refresh_watchdog_status(session);
}

void publish_status_snapshot(Session& session, bool heartbeat_due, TelemetryRuntime& tel) {
    if (!session.status_dirty && !heartbeat_due) {
        return;
    }
    if (!session.status_field.has_value()) {
        const std::string service = channel_name(session, "PHM/Status");
        const auto name = com::ServiceName::create(service.c_str());
        if (name.has_value() && session.node.has_value()) {
            auto field = com::Field<phm::PhmStatusSnapshot>::create(*session.node, *name,
                                                                    session.status_snapshot);
            if (field.has_value()) {
                session.status_field.emplace(std::move(*field));
                session.status_field_failed = false;
            }
        }
        if (!session.status_field.has_value()) {
            log_status_degraded(session, tel, "field_unavailable");
            session.status_dirty = false;
            session.last_status_publish = std::chrono::steady_clock::now();
            return;
        }
    }
    ++session.status_snapshot.heartbeat_seq;
    session.status_snapshot.mono_ns = monotonic_raw_now_ns();
    const com::Status published = session.status_field->set(session.status_snapshot);
    session.status_dirty = false;
    session.last_status_publish = std::chrono::steady_clock::now();
    if (!published.has_value()) {
        log_status_degraded(session, tel, "field_set_failed");
    }
}

void drain_health_one(Session& session, std::size_t process_index, TelemetryRuntime& tel) {
    for (MonitoredProcess& process : session.monitored) {
        if (process.index != process_index || !process.health_listener.has_value()) {
            continue;
        }
        bool received = false;
        phm::HealthState latest = phm::HealthState::Ok;
        if (process_index < session.status_snapshot.process_count) {
            latest = session.status_snapshot.processes[process_index].health;
        }
        const auto drained = process.health_listener->try_wait([&](com::EventId id) {
            const std::uint64_t value = id.as_value();
            if (value <= static_cast<std::uint64_t>(phm::HealthState::Critical)) {
                latest = static_cast<phm::HealthState>(value);
                received = true;
            }
        });
        if (!drained.has_value() || !received ||
            process_index >= session.status_snapshot.process_count) {
            continue;
        }
        phm::PhmProcessStatus& row = session.status_snapshot.processes[process_index];
        const phm::HealthState previous = row.health;
        const bool was_reported = row.health_reported != 0U;
        row.health = latest;
        row.health_reported = 1U;
        if (!was_reported || previous != latest) {
            session.status_dirty = true;
            if (tel.logger.has_value()) {
                tel.logger->log(latest >= phm::HealthState::Error ? core::LogLevel::Warning
                                                                  : core::LogLevel::Info,
                                "event=health_state_changed process={} previous={} health={}",
                                process_index < session.status_snapshot.process_count
                                    ? session.status_snapshot.processes[process_index].name_text()
                                    : std::string_view{},
                                phm::to_string(previous), phm::to_string(latest));
            }
        }
        return;
    }
}

void drain_health(Session& session, TelemetryRuntime& tel) {
    for (MonitoredProcess& process : session.monitored) {
        if (process.health_listener.has_value()) {
            drain_health_one(session, process.index, tel);
        }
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
                   std::uint64_t count = 1U) noexcept {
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
    metrics::ValidatedIceoryx2MetricSinkConfig::Builder sink_builder;
    sink_builder.set_app_id(options.app_id_value);
    if (!metric_settings.sinks().iceoryx2().service_name.empty()) {
        sink_builder.set_service_name(metric_settings.sinks().iceoryx2().service_name);
    }
    sink_builder.set_subscriber_max_buffer_size(
        metric_settings.sinks().iceoryx2().subscriber_max_buffer_size);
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
        metrics::ValidatedIceoryx2MetricSinkConfig::Builder fallback_builder;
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
    logging::ValidatedIceoryx2LoggerConfig::Builder log_builder;
    log_builder.set_app_id(options.app_id_value);
    if (!log_settings.sinks().iceoryx2().service_name.empty()) {
        log_builder.set_service_name(log_settings.sinks().iceoryx2().service_name);
    }
    log_builder.set_policy(std::move(*policy));
    log_builder.set_throttle(log_settings.sinks().iceoryx2().throttle);
    nexigen::runtime::ThreadSpec log_thread{};
    log_thread.set_cpus(background_cpus);
    log_builder.set_worker_thread(std::move(log_thread));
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

/// Attach one listener per supervised process and track the shortest cycle.
[[nodiscard]] bool attach_processes(Session& session, const phm::PhmManifest& manifest,
                                    std::uint64_t& min_cycle_ms, TelemetryRuntime* tel = nullptr) {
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
        const std::string health_service = phm::resolve_health_service(manifest.processes[i]);
        const auto health_name = com::ServiceName::create(health_service.c_str());
        bool health_ok = false;
        if (health_name.has_value()) {
            auto health_listener = com::EventListener::create(*session.node, *health_name);
            if (health_listener.has_value()) {
                auto health_guard = session.waitset->attach_notification(*health_listener);
                if (health_guard.has_value()) {
                    entry.health_listener.emplace(std::move(*health_listener));
                    entry.health_guard.emplace(std::move(*health_guard));
                    health_ok = true;
                }
            }
        }
        if (!health_ok && tel != nullptr) {
            if (tel->metrics.has_value() &&
                tel->metrics->health_listener_degraded_total != nullptr) {
                tel->metrics->health_listener_degraded_total->inc();
            }
            if (tel->logger.has_value()) {
                tel->logger->warning("event=health_listener_degraded process={} service={}",
                                     std::string_view(manifest.processes[i].name),
                                     std::string_view(health_service));
            } else {
                std::fprintf(stderr,
                             "OBS-BOOT nexigen-phmd: event=health_listener_degraded process=%s "
                             "service=%s\n",
                             manifest.processes[i].name.c_str(), health_service.c_str());
            }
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

/// Optional recovery channel toward the SM; a failed creation leaves it absent.
void open_recovery(Session& session) {
    const std::string recovery_service = channel_name(session, "PHM/Recovery");
    const std::string sm_service = channel_name(session, "SM/Recovery");
    const std::string sm_event_service = channel_name(session, "SM/RecoveryEvent");
    const auto recovery_name = com::ServiceName::create(recovery_service.c_str());
    const auto sm_notification_name = com::ServiceName::create(sm_service.c_str());
    const auto sm_event_name = com::ServiceName::create(sm_event_service.c_str());
    if (!recovery_name || !sm_notification_name || !sm_event_name) {
        return;
    }
    auto recovery = phm::RecoveryClient::create(*session.node, *recovery_name,
                                                *sm_notification_name, *sm_event_name);
    if (recovery) {
        session.recovery.emplace(std::move(*recovery));
    }
}

/// Open the State Manager acknowledgement channel; absence disables ack
/// matching, so every escalation times out into the watchdog path.
void open_ack(Session& session) {
    const std::string sample_service = channel_name(session, "SM/RecoveryAck");
    const std::string event_service = channel_name(session, "SM/RecoveryAckEvent");
    const auto sample_name = com::ServiceName::create(sample_service.c_str());
    const auto event_name = com::ServiceName::create(event_service.c_str());
    if (!sample_name || !event_name) {
        return;
    }
    auto subscriber = com::Subscriber<nexigen::contracts::RecoveryAck>::create(
        *session.node, *sample_name, 64, 64);
    auto listener = com::EventListener::create(*session.node, *event_name);
    if (!subscriber || !listener) {
        return;
    }
    auto guard = session.waitset->attach_notification(*listener);
    if (!guard) {
        return;
    }
    session.ack_subscriber.emplace(std::move(*subscriber));
    session.ack_listener.emplace(std::move(*listener));
    session.ack_guard.emplace(std::move(*guard));
}

/// Open the recorder status subscription used to drive spool readiness.
void open_recorder_status(Session& session) {
    const std::string name_text = channel_name(session, "RecorderStatus");
    const auto name = com::ServiceName::create(name_text.c_str());
    if (!name) {
        std::fprintf(stderr, "nexigen-phmd: invalid RecorderStatus service name\n");
        return;
    }
    com::PublishSubscribeOptions options{};
    options.max_subscribers = 16U;
    options.history_size = 1U;
    options.subscriber_history_request = 1U;
    auto subscriber =
        com::Subscriber<nexigen::recorder::RecorderStatus>::create(*session.node, *name, options);
    if (!subscriber) {
        std::fprintf(stderr, "nexigen-phmd: RecorderStatus channel unavailable\n");
        return;
    }
    session.recorder_status_subscriber.emplace(std::move(*subscriber));
}

/// Drain recorder status heartbeats and drive the spool readiness gate (2 s TTL).
void drain_recorder_status(Session& session, TelemetryRuntime& tel, RecorderWatch& watch,
                           std::chrono::steady_clock::time_point now) noexcept {
    if (session.recorder_status_subscriber.has_value()) {
        for (;;) {
            auto received = session.recorder_status_subscriber->receive();
            if (!received || !received->has_value()) {
                break;
            }
            const nexigen::recorder::RecorderStatus& status = (*received)->payload();
            watch.seen = true;
            watch.last_seen = now;
            watch.ready = status.state == nexigen::recorder::RecorderState::Recording ||
                          status.state == nexigen::recorder::RecorderState::Degraded;
        }
    }
    if (!watch.seen || now - watch.last_seen > std::chrono::seconds(2)) {
        watch.ready = false;
    }
    tel.spool.set_recorder_ready(watch.ready);
}

/// Drain acknowledgements and stop feeding when one reports a refusal.
void drain_acks(Session& session, phm::RecoveryAckTracker& pending, bool& watchdog_reaction,
                TelemetryRuntime& tel) {
    if (!session.ack_subscriber) {
        return;
    }
    for (;;) {
        auto received = session.ack_subscriber->receive();
        if (!received || !received->has_value()) {
            return;
        }
        const nexigen::contracts::RecoveryAck& ack = (*received)->payload();
        const auto decision = pending.on_ack(ack);
        if (!decision.matched) {
            continue; // Stale acknowledgement for a recovery we no longer track.
        }
        if (decision.watchdog_reaction) {
            if (tel.metrics.has_value()) {
                tel.metrics->recovery_rejected_total->inc();
            }
            if (tel.logger.has_value()) {
                tel.logger->warning("event=recovery_rejected request_id={} reason={}",
                                    ack.request_id, nexigen::contracts::to_string(ack.reason));
            }
            std::fprintf(stderr, "nexigen-phmd: recovery rejected (%s) -> watchdog\n",
                         std::string(nexigen::contracts::to_string(ack.reason)).c_str());
            mark_watchdog(watchdog_reaction, tel, "recovery_rejected");
        }
    }
}

/// Expire every acknowledgement whose budget elapsed.
void expire_recoveries(phm::RecoveryAckTracker& pending, phm::Supervisor::Clock::time_point now,
                       bool& watchdog_reaction, TelemetryRuntime& tel) {
    const std::size_t expired = pending.expire_count(now);
    if (expired == 0U) {
        return;
    }
    if (tel.metrics.has_value()) {
        tel.metrics->recovery_ack_timeouts_total->add(expired);
    }
    if (tel.logger.has_value()) {
        tel.logger->warning("event=recovery_ack_timeout count={}", expired);
    }
    std::fprintf(stderr, "nexigen-phmd: recovery not acknowledged -> watchdog\n");
    mark_watchdog(watchdog_reaction, tel, "recovery_ack_timeout", expired);
}

/// Optional EM lifecycle channel; absent when the transport cannot open it.
void open_lifecycle(Session& session) {
    const std::string sample_service = channel_name(session, "PHM/ExecutionState");
    const std::string event_service = channel_name(session, "PHM/ExecutionStateEvent");
    const auto sample_name = com::ServiceName::create(sample_service.c_str());
    const auto event_name = com::ServiceName::create(event_service.c_str());
    if (!sample_name || !event_name) {
        return;
    }
    auto subscriber = com::Subscriber<nexigen::exec::ProcessLifecycleEvent>::create(
        *session.node, *sample_name, 64, 64);
    auto listener = com::EventListener::create(*session.node, *event_name);
    if (!subscriber || !listener) {
        return;
    }
    auto guard = session.waitset->attach_notification(*listener);
    if (!guard) {
        return;
    }
    session.lifecycle_subscriber.emplace(std::move(*subscriber));
    session.lifecycle_listener.emplace(std::move(*listener));
    session.lifecycle_guard.emplace(std::move(*guard));
}

/// Map the EM vocabulary onto the supervisor vocabulary.
[[nodiscard]] phm::EmLifecycleState
to_phm_lifecycle(nexigen::exec::ProcessLifecycleState state) noexcept {
    using nexigen::exec::ProcessLifecycleState;
    switch (state) {
        case ProcessLifecycleState::Running:     return phm::EmLifecycleState::Running;
        case ProcessLifecycleState::Terminating: return phm::EmLifecycleState::Terminating;
        case ProcessLifecycleState::Terminated:  return phm::EmLifecycleState::Terminated;
        case ProcessLifecycleState::Failed:      return phm::EmLifecycleState::Failed;
    }
    return phm::EmLifecycleState::Unknown;
}

/// Drain every pending lifecycle sample and apply it by process name.
///
/// A `Failed` sample means the Execution Manager spent the restart budget: the
/// process becomes `Exhausted` and is escalated once, so no further restart is
/// requested for it.
void handle_exhausted_process(Session& session, phm::Supervisor& supervisor,
                              const phm::PhmManifest& manifest, std::size_t i,
                              phm::FaultStorage& faults, phm::RecoveryAckTracker& pending,
                              bool& watchdog_reaction, TelemetryRuntime& tel) {
    const auto now = phm::Supervisor::Clock::now();
    const auto timestamp = static_cast<std::uint64_t>(now.time_since_epoch().count());
    mark_row_fault(session, i, supervisor.last_fault(i));
    record_fault(
        tel, faults,
        phm::FaultRecord{supervisor.last_fault(i), static_cast<std::uint32_t>(i), 0U, timestamp});
    if (supervisor.function_group(i).empty()) {
        record_fault(tel, faults,
                     phm::FaultRecord{phm::FaultKind::UnknownGroup, static_cast<std::uint32_t>(i),
                                      0U, timestamp});
        std::fprintf(stderr,
                     "nexigen-phmd: '%s' exhausted with unknown function group -> watchdog\n",
                     manifest.processes[i].name.c_str());
        mark_watchdog(watchdog_reaction, tel, "unknown_group");
        return;
    }
    if (!session.recovery) {
        mark_watchdog(watchdog_reaction, tel, "recovery_unavailable");
        return;
    }
    if (tel.metrics.has_value()) {
        tel.metrics->recovery_dispatches_total->inc();
    }
    const com::Status escalated =
        session.recovery->notify_sm_recovery(supervisor.function_group(i));
    std::fprintf(stderr, "nexigen-phmd: '%s' exhausted -> escalation\n",
                 manifest.processes[i].name.c_str());
    if (!escalated.has_value()) {
        if (tel.metrics.has_value()) {
            tel.metrics->recovery_failures_total->inc();
        }
        if (tel.logger.has_value()) {
            tel.logger->warning("event=recovery_failed process={} process_index={}",
                                std::string_view(manifest.processes[i].name), i);
        }
        mark_watchdog(watchdog_reaction, tel, "escalation_failed");
        return;
    }
    if (tel.logger.has_value()) {
        tel.logger->info("event=recovery_dispatched process={} process_index={}",
                         std::string_view(manifest.processes[i].name), i);
    }
    const auto deadline = now + std::chrono::milliseconds(manifest.recovery_timeout_ms);
    static_cast<void>(pending.expect(session.recovery->last_request_id(),
                                     supervisor.function_group(i), deadline));
}

void drain_lifecycle(Session& session, phm::Supervisor& supervisor,
                     const phm::PhmManifest& manifest, phm::ClaimRegistry& registry,
                     phm::FaultStorage& faults, phm::RecoveryAckTracker& pending,
                     bool& watchdog_reaction, TelemetryRuntime& tel) {
    if (!session.lifecycle_subscriber) {
        return;
    }
    for (;;) {
        auto received = session.lifecycle_subscriber->receive();
        if (!received || !received->has_value()) {
            return;
        }
        const nexigen::exec::ProcessLifecycleEvent& event = (*received)->payload();
        const std::string_view app = phm::bounded_name(event.app, sizeof(event.app));
        const std::string_view group =
            phm::bounded_name(event.function_group, sizeof(event.function_group));
        for (std::size_t i = 0; i < manifest.processes.size(); ++i) {
            if (manifest.processes[i].name != app) {
                continue;
            }
            const phm::EmLifecycleState previous_lifecycle = supervisor.em_lifecycle(i);
            supervisor.on_execution_state(i, to_phm_lifecycle(event.state), group);
            if (i < session.status_snapshot.process_count) {
                phm::PhmProcessStatus& row = session.status_snapshot.processes[i];
                if (event.state == nexigen::exec::ProcessLifecycleState::Terminating ||
                    event.state == nexigen::exec::ProcessLifecycleState::Terminated) {
                    row.suspended = 1U;
                    session.status_dirty = true;
                } else if (event.state == nexigen::exec::ProcessLifecycleState::Running &&
                           previous_lifecycle != phm::EmLifecycleState::Running) {
                    row.suspended = 0U;
                    row.has_checkpoint = 0U;
                    row.last_checkpoint_id = 0U;
                    row.last_checkpoint_mono_ns = 0U;
                    session.status_dirty = true;
                }
            }
            if (event.state != nexigen::exec::ProcessLifecycleState::Running) {
                // A stopping process ends its incarnation: the next one must
                // present a fresh claim before its checkpoints are trusted.
                registry.reset(i);
            }
            if (event.state == nexigen::exec::ProcessLifecycleState::Failed) {
                handle_exhausted_process(session, supervisor, manifest, i, faults, pending,
                                         watchdog_reaction, tel);
            }
            break;
        }
    }
}

/// Open the identity-claim channel (the security event producer lives in the
/// telemetry runtime on the run-scoped Events service).
void open_claims(Session& session) {
    const std::string claim_service = channel_name(session, "PHM/Claim");
    const std::string claim_event_service = channel_name(session, "PHM/ClaimEvent");
    const auto claim_name = com::ServiceName::create(claim_service.c_str());
    const auto claim_event_name = com::ServiceName::create(claim_event_service.c_str());
    if (!claim_name || !claim_event_name) {
        return;
    }
    // The publisher keeps the transport default service maximum (2), so the
    // subscriber must not request a larger buffer: the transport rejects a
    // service whose settings disagree. Claims are rare, so the default depth
    // is enough.
    auto subscriber = com::Subscriber<phm::CheckpointClaim>::create(*session.node, *claim_name);
    auto listener = com::EventListener::create(*session.node, *claim_event_name);
    if (!subscriber || !listener) {
        std::fprintf(stderr, "nexigen-phmd: identity claim channel unavailable\n");
        return;
    }
    auto guard = session.waitset->attach_notification(*listener);
    if (!guard) {
        std::fprintf(stderr, "nexigen-phmd: cannot attach the identity claim event\n");
        return;
    }
    session.claim_subscriber.emplace(std::move(*subscriber));
    session.claim_listener.emplace(std::move(*listener));
    session.claim_guard.emplace(std::move(*guard));
}

/// Publish one security finding on the typed event channel, mirror it to the
/// logging contour and count the outcome.
void publish_security_event(TelemetryRuntime& tel, phm::SecurityEventKind kind,
                            std::string_view name, std::uint32_t pid, std::uint32_t uid) {
    if (tel.metrics.has_value()) {
        tel.metrics->security_events_total->inc();
    }
    phm::SecurityEvent sample{};
    sample.kind = kind;
    std::snprintf(sample.process, sizeof(sample.process), "%.*s", static_cast<int>(name.size()),
                  name.data());
    sample.pid = pid;
    sample.uid = uid;
    if (tel.logger.has_value()) {
        tel.logger->warning("event=security_event kind={} process={} pid={} uid={}",
                            phm::to_string(kind), name, pid, uid);
    }
    bool failed = !tel.security_producer.has_value();
    if (!failed) {
        // The error arm is reserved for send failure; NotifyFailed means the
        // sample was published but the wake notification was not delivered.
        const auto published = tel.security_producer->publish_now(sample, phm::security_event_code);
        failed = !published.has_value();
    }
    if (failed) {
        if (tel.metrics.has_value()) {
            tel.metrics->security_event_publish_failures_total->inc();
        }
        if (tel.logger.has_value()) {
            tel.logger->warning("event=security_event_publish_failed kind={} process={}",
                                phm::to_string(kind), name);
        }
    }
}

/// Drain pending claims and verify them against the manifest expectations.
void drain_claims(Session& session, phm::ClaimRegistry& registry, TelemetryRuntime& tel) {
    if (!session.claim_subscriber) {
        return;
    }
    for (;;) {
        auto received = session.claim_subscriber->receive();
        if (!received) {
            return;
        }
        if (!received->has_value()) {
            return;
        }
        const phm::CheckpointClaim& claim = (*received)->payload();
        if (const auto rejection = registry.apply(claim); rejection.has_value()) {
            publish_security_event(tel, *rejection,
                                   phm::bounded_name(claim.name, sizeof(claim.name)), claim.pid,
                                   claim.uid);
        }
    }
}

/// Dispatch one WaitSet notification: lifecycle, alive tick, or per-process
/// checkpoints.
void handle_checkpoint_attachments(Session& session, phm::Supervisor& supervisor,
                                   phm::ClaimRegistry& registry, TelemetryRuntime& tel,
                                   const com::WaitSetAttachmentId& attachment,
                                   phm::Supervisor::Clock::time_point now) {
    for (MonitoredProcess& process : session.monitored) {
        if (!attachment.has_event_from(process.guard)) {
            continue;
        }
        if (!registry.accepts(process.index)) {
            // Identity is not proven yet: drain and drop, without feeding the
            // supervisor (spec phm/identity, "Checkpoint gating").
            static_cast<void>(process.listener.try_wait([&](com::EventId) {
                if (tel.metrics.has_value()) {
                    tel.metrics->checkpoint_rejections_total->inc();
                }
            }));
            continue;
        }
        const std::uint64_t now_raw = monotonic_raw_now_ns();
        const auto drained = process.listener.try_wait([&](com::EventId id) {
            const auto checkpoint_id = static_cast<std::uint32_t>(id.as_value());
            supervisor.on_checkpoint(process.index, checkpoint_id, now);
            update_row_checkpoint(session, process.index, checkpoint_id, now_raw);
            if (tel.metrics.has_value()) {
                tel.metrics->checkpoints_accepted_total->inc();
            }
        });
        (void)drained;
    }
}

void handle_tick_attachment(Session& session, phm::Supervisor& supervisor, TelemetryRuntime& tel,
                            phm::Supervisor::Clock::time_point now, bool& alive_ticked) {
    alive_ticked = true;
    if (tel.metrics.has_value()) {
        tel.metrics->supervision_ticks_total->inc();
    }
    for (std::size_t i = 0; i < session.monitored.size(); ++i) {
        supervisor.on_alive_tick(i, now);
    }
}

/// Dispatch one WaitSet notification: lifecycle, alive tick, or per-process
/// checkpoints.
void handle_attachment(Session& session, phm::Supervisor& supervisor,
                       const phm::PhmManifest& manifest, const com::WaitSetAttachmentId& attachment,
                       phm::ClaimRegistry& registry, phm::FaultStorage& faults,
                       phm::RecoveryAckTracker& pending, bool& watchdog_reaction,
                       TelemetryRuntime& tel, bool& alive_ticked) {
    const auto now = phm::Supervisor::Clock::now();
    if (session.ack_guard && attachment.has_event_from(*session.ack_guard)) {
        drain_acks(session, pending, watchdog_reaction, tel);
    }
    if (session.claim_guard && attachment.has_event_from(*session.claim_guard)) {
        drain_claims(session, registry, tel);
    }
    if (session.lifecycle_guard && attachment.has_event_from(*session.lifecycle_guard)) {
        drain_lifecycle(session, supervisor, manifest, registry, faults, pending, watchdog_reaction,
                        tel);
    }
    if (session.tick_guard && attachment.has_event_from(*session.tick_guard)) {
        handle_tick_attachment(session, supervisor, tel, now, alive_ticked);
    }
    for (const MonitoredProcess& process : session.monitored) {
        if (process.health_guard.has_value() && attachment.has_event_from(*process.health_guard)) {
            drain_health_one(session, process.index, tel);
        }
    }
    handle_checkpoint_attachments(session, supervisor, registry, tel, attachment, now);
}

/// React to a fresh transition into Expired: journal the fault and apply the
/// configured recovery rule.
void apply_recovery(Session& session, phm::Supervisor& supervisor, phm::FaultStorage& faults,
                    const phm::PhmManifest& manifest, std::vector<phm::SupervisionStatus>& seen,
                    phm::RecoveryAckTracker& pending, bool& watchdog_reaction,
                    TelemetryRuntime& tel) {
    for (std::size_t i = 0; i < manifest.processes.size(); ++i) {
        const phm::SupervisionStatus status = supervisor.status(i);
        if (status == phm::SupervisionStatus::Expired && seen[i] != status) {
            const auto now = phm::Supervisor::Clock::now();
            const auto timestamp = static_cast<std::uint64_t>(now.time_since_epoch().count());
            if (tel.logger.has_value()) {
                tel.logger->warning("event=process_expired process={} process_index={} fault={}",
                                    std::string_view(manifest.processes[i].name), i,
                                    phm::to_string(supervisor.last_fault(i)));
            }
            mark_row_fault(session, i, supervisor.last_fault(i));
            record_fault(tel, faults,
                         phm::FaultRecord{supervisor.last_fault(i), static_cast<std::uint32_t>(i),
                                          0U, timestamp});
            const std::string_view group = supervisor.function_group(i);
            if (group.empty()) {
                // Escalating to a process name would be dropped silently by the
                // State Manager, so the fault is journaled and the watchdog path
                // takes over instead.
                record_fault(tel, faults,
                             phm::FaultRecord{phm::FaultKind::UnknownGroup,
                                              static_cast<std::uint32_t>(i), 0U, timestamp});
                std::fprintf(stderr,
                             "nexigen-phmd: '%s' expired with unknown function group -> "
                             "watchdog\n",
                             manifest.processes[i].name.c_str());
                mark_watchdog(watchdog_reaction, tel, "unknown_group");
            } else if (session.recovery) {
                const auto stop_feeding = [&session] {
                    if (session.watchdog) {
                        session.watchdog->stop_feeding();
                    }
                };
                if (tel.metrics.has_value()) {
                    tel.metrics->recovery_dispatches_total->inc();
                }
                const auto dispatched = session.recovery->apply_rule(
                    manifest.processes[i], group, std::chrono::milliseconds(500), stop_feeding);
                std::fprintf(stderr, "nexigen-phmd: '%s' expired -> recovery dispatched\n",
                             manifest.processes[i].name.c_str());
                if (dispatched) {
                    const auto action = session.recovery->last_action();
                    mark_row_recovery(session, i, action);
                    if (tel.logger.has_value()) {
                        tel.logger->info("event=recovery_dispatched process={} process_index={} "
                                         "action={}",
                                         std::string_view(manifest.processes[i].name), i,
                                         nexigen::contracts::to_string(action));
                    }
                    if (action == nexigen::contracts::RecoveryAction::SwitchFunctionGroupState) {
                        const auto deadline =
                            now + std::chrono::milliseconds(manifest.recovery_timeout_ms);
                        static_cast<void>(
                            pending.expect(session.recovery->last_request_id(), group, deadline));
                    } else if (action == nexigen::contracts::RecoveryAction::TriggerWatchdogReset) {
                        mark_watchdog(watchdog_reaction, tel, "trigger_watchdog_reset");
                    }
                } else {
                    if (tel.metrics.has_value()) {
                        tel.metrics->recovery_failures_total->inc();
                    }
                    if (tel.logger.has_value()) {
                        tel.logger->warning("event=recovery_failed process={} process_index={}",
                                            std::string_view(manifest.processes[i].name), i);
                    }
                }
            } else {
                mark_watchdog(watchdog_reaction, tel, "recovery_unavailable");
            }
        }
        seen[i] = status;
    }
}

void check_fault_open(phm::FaultStorage& faults, TelemetryRuntime& tel, FaultWatch& watch,
                      std::string_view path) {
    if (watch.open_reported || !faults.open_failed()) {
        return;
    }
    watch.open_reported = true;
    if (tel.metrics.has_value()) {
        tel.metrics->fault_log_write_failures_total->inc();
    }
    if (tel.logger.has_value()) {
        tel.logger->warning("event=fault_log_open_failed path={}", path);
    }
    std::fprintf(stderr, "nexigen-phmd: warning: event=fault_log_open_failed path=%.*s\n",
                 static_cast<int>(path.size()), path.data());
}

void poll_fault_storage(phm::FaultStorage& faults, TelemetryRuntime& tel, FaultWatch& watch) {
    const std::uint64_t dropped = faults.dropped();
    if (dropped > watch.dropped) {
        const std::uint64_t delta = dropped - watch.dropped;
        watch.dropped = dropped;
        if (tel.metrics.has_value()) {
            tel.metrics->faults_dropped_total->add(delta);
        }
        if (tel.logger.has_value()) {
            tel.logger->warning("event=faults_dropped count={}", delta);
        }
    }
    const std::uint64_t failures = faults.write_failures();
    if (failures > watch.write_failures) {
        const std::uint64_t delta = failures - watch.write_failures;
        watch.write_failures = failures;
        if (tel.metrics.has_value()) {
            tel.metrics->fault_log_write_failures_total->add(delta);
        }
        if (tel.logger.has_value()) {
            tel.logger->warning("event=fault_log_write_failed count={}", delta);
        }
    }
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

[[nodiscard]] bool any_expired_status(const phm::Supervisor& supervisor,
                                      const phm::PhmManifest& manifest) noexcept {
    for (std::size_t i = 0; i < manifest.processes.size(); ++i) {
        if (supervisor.status(i) == phm::SupervisionStatus::Expired) {
            return true;
        }
    }
    return false;
}

void feed_watchdog(Session& session, TelemetryRuntime& tel, const phm::Supervisor& supervisor,
                   const phm::PhmManifest& manifest) {
    const bool any_expired = any_expired_status(supervisor, manifest);
    if (!session.watchdog) {
        return;
    }
    const std::uint64_t feeds_before = session.watchdog->feeds();
    session.watchdog->tick(phm::Watchdog::Clock::now(), any_expired);
    const std::uint64_t feeds_after = session.watchdog->feeds();
    if (feeds_after > feeds_before && tel.metrics.has_value()) {
        tel.metrics->watchdog_feeds_total->add(feeds_after - feeds_before);
    }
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

} // namespace

auto main(int argc, char* argv[]) -> int {
    Options options;
    const std::optional<int> parsed = parse_args(argc, argv, options);
    if (parsed.has_value()) {
        return *parsed;
    }
    return run_phmd(options);
}
