// nexigen::tools::bridge — private shared runtime state and declarations.
#pragma once

#include "nexigen/tools/bridge/bridge_runtime.hpp"
#include "nexigen/tools/bridge/bridge_health.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <sys/resource.h>
#include <unistd.h>

#include <nexigen/app/application_lifecycle_reporter.hpp>
#include <nexigen/chrono/stamp_source.hpp>
#include <nexigen/chrono/time_base_clock.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/com/pubsub/callback_progression.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/waitset.hpp>
#include <nexigen/com/telemetry_spool.hpp>
#include <nexigen/com/telemetry_spool_config.hpp>
#include <nexigen/contracts/application_phase.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/logging/com_logger.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/metrics/com_metric_sink.hpp>
#include <nexigen/metrics/com_metric_sink_config.hpp>
#include <nexigen/metrics/meter.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#include <nexigen/phm/health_state.hpp>
#include <nexigen/phm/supervised_entity.hpp>
#include <nexigen/recorder/recorder_status.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/worker_thread.hpp>

#include "nexigen/tools/bridge/l1_collector.hpp"
#include "nexigen/tools/bridge/metric_catalog.hpp"
#include "nexigen/tools/bridge/bridge_publisher.hpp"
#include "nexigen/tools/bridge/probe_l2_client.hpp"

namespace nexigen::tools::bridge {

namespace proto = tools::probe::protocol;
using BridgeLogger = logging::ComLogger<128, 128, 32, metrics::Meter>;

extern volatile std::sig_atomic_t g_stop_requested;
void handle_signal(int) noexcept;

template <std::size_t N>
[[nodiscard]] std::string_view fixed_text(const std::array<char, N>& text) noexcept {
    std::size_t n = 0;
    while (n < N && text[n] != '\0') {
        ++n;
    }
    return std::string_view(text.data(), n);
}

void startup_failure(std::string_view detail);
void startup_warning(std::string_view detail);
[[nodiscard]] std::uint64_t inherited_rlimit_as() noexcept;
[[nodiscard]] std::uint64_t read_cgroup_memory_max() noexcept;
core::Status publish_frames_thunk(void* context,
                                  std::span<const metrics::MetricFrame> frames) noexcept;

struct CollectorState {
    struct Body {
        CollectorState* self{nullptr};
        void run(std::stop_token stop) noexcept { self->run(stop); }
    };

    CollectorState(const BridgeConfig& cfg, BridgePublisher& pub, metrics::MetricProvider& prov,
                   metrics::ComMetricSink& metric_sink, BridgeLogger* log,
                   phm::SupervisedEntity* entity, com::TelemetrySpool* spool_ptr,
                   std::optional<com::Subscriber<recorder::RecorderStatus>>* rec_status,
                   FrameSink gap_sink, bool time_base_cfg, bool time_base_attach,
                   std::uint64_t time_base_err, bool spool_cfg, bool spool_is_open,
                   bool spool_worker_fail, std::uint64_t spool_error_count) noexcept
        : config(cfg), publisher(pub), provider(prov), sink(metric_sink), logger(log), phm(entity),
          spool(spool_ptr), recorder_status(rec_status), frame_sink(gap_sink),
          probe(cfg.probe_socket, cfg.probe_token_file), l1("/proc", "/sys", cfg.detail),
          time_base_configured(time_base_cfg), time_base_attached(time_base_attach),
          time_base_errors(time_base_err), spool_configured(spool_cfg), spool_open(spool_is_open),
          spool_worker_failed(spool_worker_fail), spool_errors(spool_error_count) {}

    const BridgeConfig& config;
    BridgePublisher& publisher;
    metrics::MetricProvider& provider;
    metrics::ComMetricSink& sink;
    BridgeLogger* logger{nullptr};
    phm::SupervisedEntity* phm{nullptr};
    com::TelemetrySpool* spool{nullptr};
    std::optional<com::Subscriber<recorder::RecorderStatus>>* recorder_status{nullptr};
    FrameSink frame_sink{};
    ProbeL2Client probe;
    L1Collector l1;
    chrono::StampSource stamp_source{};
    bool time_base_configured{false};
    bool time_base_attached{false};
    bool time_base_warned{false};
    std::uint64_t time_base_errors{0};
    bool spool_configured{false};
    bool spool_open{false};
    bool spool_worker_failed{false};
    bool spool_degraded_logged{false};
    std::uint64_t spool_errors{0};
    bool spool_have_beat{false};
    std::uint64_t last_recorder_beat_ns{0};
    bool spool_was_ready{false};
    bool spool_warned_lost{false};
    bool l1_degraded{false};
    bool probe_configured{false};
    std::uint32_t probe_attempt{0};
    std::uint64_t next_probe_attempt_ns{0};
    L2Availability probe_last_availability{L2Availability::Disabled};
    bool probe_status_logged{false};
    bool publish_error_episode{false};
    std::uint64_t publish_dropped_seen{0};
    bool health_ever_reported{false};
    phm::HealthState last_health{phm::HealthState::Ok};
    std::uint64_t spool_appended_seen{0};
    std::uint64_t spool_replayed_seen{0};
    std::uint64_t spool_dropped_seen{0};
    std::uint64_t next_sample_ns{0};
    std::uint64_t next_publish_ns{0};
    std::uint64_t next_checkpoint_ns{0};
    std::uint64_t next_timebase_retry_ns{0};
    std::atomic<bool> start_allowed{false};
    void log(core::LogLevel level, std::string_view message) noexcept;
    void mark_time_base_warned() noexcept;
    void note_thread_spec_failed(std::uint64_t count) noexcept;
    void note_em_failures(std::uint64_t count) noexcept;
    void schedule_probe_retry(std::uint64_t now_ns) noexcept;
    bool ensure_probe_connected(std::uint64_t now_ns) noexcept;
    void process_probe_events(std::uint64_t now_ns) noexcept;
    void maybe_sample_l1(std::uint64_t now_ns) noexcept;
    void maybe_checkpoint(std::uint64_t now_ns) noexcept;
    void maybe_publish(std::uint64_t now_ns) noexcept;
    [[nodiscard]] phm::HealthState compute_health(std::uint64_t now_ns) noexcept;

    void report_health(bool force, std::uint64_t now_ns) noexcept;

    void report_checkpoint() noexcept;

    void drain_recorder_samples(std::uint64_t now_ns) noexcept;

    void update_recorder_readiness(std::uint64_t now_ns) noexcept;

    void poll_spool_state() noexcept;

    void poll_recorder_status(std::uint64_t now_ns) noexcept;

    void poll_probe(std::uint64_t now_ns) noexcept;

    void retry_time_base(std::uint64_t now_ns) noexcept;

    void sample_l1() noexcept;

    void tick(std::uint64_t now_ns) noexcept;

    void run(std::stop_token stop) noexcept;
};

class BridgeSession {
public:
    BridgeSession(const BridgeConfig& config, std::string telemetry_settings_path) noexcept
        : config_(config), telemetry_settings_path_(std::move(telemetry_settings_path)) {}

    ~BridgeSession() {
        if (time_base_attached_) {
            chrono::TimeBaseClock::detach();
            time_base_attached_ = false;
        }
    }

    [[nodiscard]] int run();

private:
    void em_phase(contracts::ApplicationPhase phase, std::string_view detail = {}) noexcept;
    void report_em_failure(std::string_view detail) noexcept;
    void queue_log(core::LogLevel level, std::string message);
    void flush_pending_logs() noexcept;
    void sync_self_counters() noexcept;
    [[nodiscard]] int fail_after_phm(std::string_view detail) noexcept;
    [[nodiscard]] bool startup_preconditions_ok() noexcept;
    [[nodiscard]] bool create_node_and_reporter() noexcept;
    [[nodiscard]] bool apply_main_thread() noexcept;
    void load_profiles(logging::Settings& log_settings,
                       metrics::Settings& metrics_settings) noexcept;
    void setup_time_base() noexcept;
    [[nodiscard]] int open_phm() noexcept;
    [[nodiscard]] int open_spool() noexcept;
    void open_recorder_subscription() noexcept;
    [[nodiscard]] int start_sink(const metrics::Settings& metrics_settings) noexcept;
    [[nodiscard]] int
    start_provider(const metrics::ValidatedMetricProviderConfig& provider_config) noexcept;
    [[nodiscard]] int start_logger(const logging::Settings& log_settings) noexcept;
    [[nodiscard]] int start_collector() noexcept;
    [[nodiscard]] int initialize() noexcept;
    void wait_for_stop() noexcept;
    void shutdown() noexcept;

    const BridgeConfig& config_;
    std::string telemetry_settings_path_;
    std::unique_ptr<com::Node> node_;
    std::optional<app::ApplicationLifecycleReporter> reporter_;
    std::optional<phm::SupervisedEntity> phm_;
    std::unique_ptr<com::TelemetrySpool> spool_;
    std::optional<com::Subscriber<recorder::RecorderStatus>> recorder_status_;
    std::optional<metrics::ComMetricSink> sink_;
    std::unique_ptr<metrics::MetricProvider> provider_;
    metrics::Meter* host_meter_{nullptr};
    metrics::Meter* bridge_meter_{nullptr};
    std::unique_ptr<BridgePublisher> publisher_;
    std::unique_ptr<BridgeLogger> logger_;
    std::unique_ptr<CollectorState> collector_;
    std::unique_ptr<runtime::WorkerThread<CollectorState::Body>> collector_worker_;
    std::vector<std::pair<core::LogLevel, std::string>> pending_logs_;
    std::uint64_t em_failures_{0};
    std::uint64_t thread_spec_failed_{0};
    std::uint64_t time_base_errors_{0};
    std::uint64_t spool_errors_{0};
    bool time_base_configured_{false};
    bool time_base_attached_{false};
    bool phm_open_{false};
};

} // namespace nexigen::tools::bridge
