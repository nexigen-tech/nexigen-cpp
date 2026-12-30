// nexigen::tools::bridge — full bridge runtime
// (change nexigen-metrics-bridge; design D3/D4b/D4c/D4d/D5/D7).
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
#include <nexigen/logging/iceoryx2_logger.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink.hpp>
#include <nexigen/metrics/iceoryx2_metric_sink_config.hpp>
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

namespace {

namespace proto = tools::probe::protocol;
using BridgeLogger = logging::Iceoryx2Logger<128, 128, 32, metrics::Meter>;

volatile std::sig_atomic_t g_stop_requested = 0;

void handle_signal(int) noexcept {
    g_stop_requested = 1;
}

template <std::size_t N>
[[nodiscard]] std::string_view fixed_text(const std::array<char, N>& text) noexcept {
    std::size_t n = 0;
    while (n < N && text[n] != '\0') {
        ++n;
    }
    return std::string_view(text.data(), n);
}

void startup_failure(std::string_view detail) {
    std::fprintf(stderr, "nexigen-metrics-bridge: event=startup_failed detail=%.*s\n",
                 static_cast<int>(detail.size()), detail.data());
}

void startup_warning(std::string_view detail) {
    std::fprintf(stderr, "nexigen-metrics-bridge: event=startup_warning detail=%.*s\n",
                 static_cast<int>(detail.size()), detail.data());
}

[[nodiscard]] std::uint64_t inherited_rlimit_as() noexcept {
    struct rlimit limit{};
    if (::getrlimit(RLIMIT_AS, &limit) != 0 || limit.rlim_cur == RLIM_INFINITY) {
        return 0U;
    }
    return static_cast<std::uint64_t>(limit.rlim_cur);
}

[[nodiscard]] std::uint64_t read_cgroup_memory_max() noexcept {
    const int fd = ::open("/sys/fs/cgroup/memory.max", O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return 0U;
    }
    std::array<char, 64> buffer{};
    const ssize_t got = ::read(fd, buffer.data(), buffer.size() - 1U);
    static_cast<void>(::close(fd));
    if (got <= 0) {
        return 0U;
    }
    if (std::string_view(buffer.data(), static_cast<std::size_t>(got)).starts_with("max")) {
        return 0U;
    }
    char* end = nullptr;
    const unsigned long long value = std::strtoull(buffer.data(), &end, 10);
    if (end == buffer.data() || value == 0ULL) {
        return 0U;
    }
    return static_cast<std::uint64_t>(value);
}

core::Status publish_frames_thunk(void* context,
                                  std::span<const metrics::MetricFrame> frames) noexcept {
    auto* const sink = static_cast<metrics::Iceoryx2MetricSink*>(context);
    return sink->publish_batch(frames);
}

struct CollectorState {
    struct Body {
        CollectorState* self{nullptr};
        void run(std::stop_token stop) noexcept { self->run(stop); }
    };

    CollectorState(const BridgeConfig& cfg, BridgePublisher& pub, metrics::MetricProvider& prov,
                   metrics::Iceoryx2MetricSink& metric_sink, BridgeLogger* log,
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
    metrics::Iceoryx2MetricSink& sink;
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

    void log(core::LogLevel level, std::string_view message) noexcept {
        if (logger != nullptr) {
            logger->log(level, "{}", message);
        } else {
            std::fprintf(stderr, "nexigen-metrics-bridge: %.*s\n", static_cast<int>(message.size()),
                         message.data());
        }
    }

    void mark_time_base_warned() noexcept { time_base_warned = true; }
    void note_thread_spec_failed(std::uint64_t count) noexcept {
        publisher.catalog().set_self(SelfCounterId::ThreadSpecFailed, count);
    }
    void note_em_failures(std::uint64_t count) noexcept {
        publisher.catalog().set_self(SelfCounterId::EmReportFailures, count);
    }
    [[nodiscard]] phm::HealthState compute_health(std::uint64_t now_ns) noexcept {
        BridgeHealthInputs inputs{};
        inputs.time_base_configured = time_base_configured;
        inputs.time_base_attached = time_base_attached;
        inputs.time_base_utc_resolved =
            !time_base_configured || !time_base_attached || now_ns == 0U ||
            chrono::TimeBaseClock::utc_from_canonical(static_cast<std::int64_t>(now_ns))
                .has_value();
        inputs.probe_configured = probe_configured;
        inputs.probe_connected = probe.connected();
        inputs.probe_degraded = probe.availability() == L2Availability::Degraded;
        inputs.l1_degraded = l1_degraded;
        inputs.spool_configured = spool_configured;
        inputs.spool_open = spool_open;
        inputs.spool_worker_failed = spool_worker_failed;
        inputs.spool_degraded = spool != nullptr && spool->degraded();
        inputs.publish_error_episode = publish_error_episode;
        inputs.thread_spec_failed =
            publisher.catalog().self_value(SelfCounterId::ThreadSpecFailed) > 0U;
        inputs.em_report_failures =
            publisher.catalog().self_value(SelfCounterId::EmReportFailures) > 0U;
        return bridge_health_state(inputs);
    }

    void report_health(bool force, std::uint64_t now_ns) noexcept {
        phm::HealthState state = compute_health(now_ns);
        publisher.catalog().set_phm_health_state(phm::to_string(state));
        if (phm == nullptr) {
            return;
        }
        if (!force && health_ever_reported && state == last_health) {
            return;
        }
        if (!report_bridge_health(*phm, state, publisher.catalog())) {
            log(core::LogLevel::Warning, "event=phm_health_report_failed");
            return;
        }
        if (!health_ever_reported || state != last_health) {
            log(state == phm::HealthState::Ok ? core::LogLevel::Info : core::LogLevel::Warning,
                "event=bridge_health_changed state=" + std::string(phm::to_string(state)));
        }
        last_health = state;
        health_ever_reported = true;
    }

    void report_checkpoint() noexcept {
        if (phm == nullptr) {
            return;
        }
        if (!report_bridge_checkpoint(*phm, 1U, publisher.catalog())) {
            log(core::LogLevel::Warning, "event=phm_checkpoint_failed id=1");
        }
    }

    void drain_recorder_samples(std::uint64_t now_ns) noexcept {
        if (recorder_status == nullptr || !recorder_status->has_value()) {
            return;
        }
        for (;;) {
            auto got = recorder_status->value().receive();
            if (!got.has_value() || !got->has_value()) {
                break;
            }
            const recorder::RecorderStatus& status = (*got)->payload();
            if (status.version == recorder::kRecorderStatusVersion &&
                status.state == recorder::RecorderState::Recording) {
                last_recorder_beat_ns = now_ns;
                spool_have_beat = true;
            }
        }
    }

    void update_recorder_readiness(std::uint64_t now_ns) noexcept {
        bool ready = false;
        if (spool_have_beat && now_ns >= last_recorder_beat_ns) {
            ready = now_ns - last_recorder_beat_ns <= 2'000'000'000ULL;
        }
        if (spool != nullptr) {
            spool->set_recorder_ready(ready);
        }
        if (ready == spool_was_ready) {
            return;
        }
        if (ready) {
            log(core::LogLevel::Info, "event=recorder_heartbeat_restored");
            spool_warned_lost = false;
        } else if (!spool_warned_lost) {
            log(core::LogLevel::Warning, "event=recorder_heartbeat_lost");
            spool_warned_lost = true;
        }
        spool_was_ready = ready;
    }

    void poll_spool_state() noexcept {
        if (spool == nullptr) {
            return;
        }
        const std::uint64_t appended = spool->appended();
        const std::uint64_t replayed = spool->replayed();
        const std::uint64_t dropped = spool->dropped();
        if (appended != spool_appended_seen) {
            spool_appended_seen = appended;
            publisher.catalog().set_self(SelfCounterId::SpoolAppended, appended);
        }
        if (replayed != spool_replayed_seen) {
            spool_replayed_seen = replayed;
            publisher.catalog().set_self(SelfCounterId::SpoolReplayed, replayed);
        }
        if (dropped != spool_dropped_seen) {
            spool_dropped_seen = dropped;
            publisher.catalog().set_self(SelfCounterId::SpoolDropped, dropped);
        }
        if (spool->degraded() && !spool_degraded_logged) {
            spool_degraded_logged = true;
            ++spool_errors;
            publisher.catalog().set_self(SelfCounterId::SpoolErrors, spool_errors);
            log(core::LogLevel::Warning, "event=spool_degraded");
        }
        if (spool->worker_spec_failed() && !spool_worker_failed) {
            spool_worker_failed = true;
            publisher.catalog().add_self(SelfCounterId::ThreadSpecFailed);
        }
    }

    void poll_recorder_status(std::uint64_t now_ns) noexcept {
        drain_recorder_samples(now_ns);
        update_recorder_readiness(now_ns);
        poll_spool_state();
    }

    void poll_probe(std::uint64_t now_ns) noexcept {
        if (!probe_configured) {
            return;
        }
        if (!probe.connected()) {
            if (now_ns < next_probe_attempt_ns) {
                return;
            }
            const core::Status connected = probe.connect_and_subscribe();
            if (!connected) {
                const L2Availability availability = probe.availability();
                if (!probe_status_logged || availability != probe_last_availability) {
                    log(core::LogLevel::Warning,
                        "event=probe_l2_unavailable availability=" +
                            std::string(ProbeL2Client::availability_name(availability)));
                    probe_status_logged = true;
                    probe_last_availability = availability;
                }
                publisher.catalog().set_self(SelfCounterId::L2Connected, 0U);
                const std::uint32_t backoff = ProbeL2Client::reconnect_backoff_ms(probe_attempt);
                ++probe_attempt;
                next_probe_attempt_ns = now_ns + static_cast<std::uint64_t>(backoff) * 1'000'000ULL;
                return;
            }
            probe_attempt = 0U;
            probe_status_logged = true;
            probe_last_availability = probe.availability();
            log(core::LogLevel::Info, "event=probe_l2_connected");
            publisher.catalog().set_self(SelfCounterId::L2Connected, 1U);
        }
        for (unsigned processed = 0U; processed < 16U; ++processed) {
            ProbeEvent event{};
            const core::Status received = probe.receive(0U, event);
            if (!received) {
                log(core::LogLevel::Warning,
                    "event=probe_l2_disconnected availability=" +
                        std::string(ProbeL2Client::availability_name(probe.availability())));
                probe.disconnect();
                probe_last_availability = probe.availability();
                const std::uint32_t backoff = ProbeL2Client::reconnect_backoff_ms(probe_attempt);
                ++probe_attempt;
                next_probe_attempt_ns = now_ns + static_cast<std::uint64_t>(backoff) * 1'000'000ULL;
                publisher.catalog().set_self(SelfCounterId::L2Connected, 0U);
                return;
            }
            if (event.kind == ProbeEvent::Kind::None) {
                break;
            }
            if (event.kind == ProbeEvent::Kind::Batch) {
                publisher.catalog().record_probe_batch(event.batch);
            } else if (event.kind == ProbeEvent::Kind::Health) {
                publisher.catalog().record_probe_health(event.health);
                probe_last_availability = probe.availability();
            } else if (event.kind == ProbeEvent::Kind::Gap) {
                publisher.catalog().record_probe_gap(event.gap);
            }
        }
        publisher.catalog().set_self(SelfCounterId::L2Connected, probe.connected() ? 1U : 0U);
    }

    void retry_time_base(std::uint64_t now_ns) noexcept {
        if (!time_base_configured || time_base_attached) {
            return;
        }
        if (now_ns < next_timebase_retry_ns) {
            return;
        }
        const core::Status attached = chrono::TimeBaseClock::attach(config.time_base_segment);
        if (attached) {
            time_base_attached = true;
            publisher.catalog().set_self(SelfCounterId::TimeBaseAttached, 1U);
            log(core::LogLevel::Info, "event=time_base_attached");
        } else {
            ++time_base_errors;
            publisher.catalog().set_self(SelfCounterId::TimeBaseErrors, time_base_errors);
            if (!time_base_warned) {
                time_base_warned = true;
                log(core::LogLevel::Warning, "event=time_base_unavailable segment_configured=true");
            }
        }
        next_timebase_retry_ns = now_ns + 1'000'000'000ULL;
    }

    void sample_l1() noexcept {
        L1SampleBatch batch = l1.sample();
        if (batch.errors > 0U) {
            publisher.catalog().add_self(SelfCounterId::L1Errors, batch.errors);
        }
        const std::uint8_t required = static_cast<std::uint8_t>(
            l1_source_bit(L1Source::Cpu) | l1_source_bit(L1Source::Memory) |
            l1_source_bit(L1Source::Disk) | l1_source_bit(L1Source::Net) |
            l1_source_bit(L1Source::Thermal) | l1_source_bit(L1Source::Power));
        l1_degraded = batch.errors > 0U || batch.malformed_mask != 0U ||
                      (batch.available_mask & required) != required;
        for (std::size_t i = 0U; i < batch.count; ++i) {
            const L1MetricSample& sample = batch.samples[i];
            static_cast<void>(publisher.catalog().record_l1(
                fixed_text(sample.source), fixed_text(sample.entity), fixed_text(sample.device),
                fixed_text(sample.metric), sample.value));
        }
    }

    void tick(std::uint64_t now_ns) noexcept {
        if (!chrono::TimeBaseClock::attached() && !time_base_configured) {
            // no-op: empty segment never attaches
        } else if (time_base_configured && !time_base_attached) {
            retry_time_base(now_ns);
        }
        poll_recorder_status(now_ns);
        poll_probe(now_ns);
        if (now_ns >= next_sample_ns) {
            sample_l1();
            const std::uint64_t sample_ns =
                static_cast<std::uint64_t>(config.sample_interval_ms) * 1'000'000ULL;
            next_sample_ns += sample_ns;
            if (next_sample_ns <= now_ns) {
                next_sample_ns = now_ns + sample_ns;
            }
        }
        if (now_ns >= next_checkpoint_ns) {
            report_checkpoint();
            next_checkpoint_ns += 1'000'000'000ULL;
            if (next_checkpoint_ns <= now_ns) {
                next_checkpoint_ns = now_ns + 1'000'000'000ULL;
            }
        }
        // Health transitions are reported immediately; the publish tick
        // refreshes the same state unconditionally.
        report_health(false, now_ns);
        if (now_ns >= next_publish_ns) {
            report_health(true, now_ns);
            const core::Status published = publisher.publish_tick(provider, &frame_sink);
            const std::uint64_t dropped =
                publisher.catalog().self_value(SelfCounterId::PublishDropped);
            publish_error_episode = !published || dropped > publish_dropped_seen;
            publish_dropped_seen = dropped;
            if (!published) {
                log(core::LogLevel::Warning, "event=publish_tick_failed");
            }
            const std::uint64_t publish_ns =
                static_cast<std::uint64_t>(config.publish_interval_ms) * 1'000'000ULL;
            next_publish_ns += publish_ns;
            if (next_publish_ns <= now_ns) {
                next_publish_ns = now_ns + publish_ns;
            }
        }
    }

    void run(std::stop_token stop) noexcept {
        static_cast<void>(stamp_source.calibrate());
        const std::uint64_t start_ns = stamp_source.sample().nanoseconds();
        next_sample_ns = start_ns;
        next_publish_ns =
            start_ns + static_cast<std::uint64_t>(config.publish_interval_ms) * 1'000'000ULL;
        next_checkpoint_ns = start_ns + 1'000'000'000ULL;
        next_timebase_retry_ns = start_ns + 1'000'000'000ULL;
        next_probe_attempt_ns = start_ns;
        while (!start_allowed.load(std::memory_order_acquire) && !stop.stop_requested()) {
            std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
        if (stop.stop_requested()) {
            return;
        }
        publisher.catalog().set_self(SelfCounterId::Up, 1U);
        tick(start_ns);
        if (stop.stop_requested()) {
            return;
        }
        auto waitset = com::WaitSet::create_without_signal_handling();
        if (waitset.has_value()) {
            const std::uint32_t wake_ms =
                std::min({config.sample_interval_ms, config.publish_interval_ms, 1000U});
            auto timer = waitset->attach_interval(std::chrono::milliseconds(wake_ms));
            if (timer.has_value()) {
                while (!stop.stop_requested()) {
                    const auto status =
                        waitset->wait_and_process([this, &stop](com::WaitSetAttachmentId) {
                            tick(stamp_source.sample().nanoseconds());
                            return stop.stop_requested() ? com::CallbackProgression::Stop
                                                         : com::CallbackProgression::Continue;
                        });
                    if (!status.has_value()) {
                        break;
                    }
                }
                return;
            }
        }
        while (!stop.stop_requested()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            tick(stamp_source.sample().nanoseconds());
        }
    }
};

} // namespace

namespace {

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
    std::optional<metrics::Iceoryx2MetricSink> sink_;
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
    metrics::ValidatedIceoryx2MetricSinkConfig::Builder sink_builder;
    sink_builder.set_app_id(config_.app_id);
    sink_builder.set_service_name(config_.metrics_service);
    sink_builder.set_subscriber_max_buffer_size(
        metrics_settings.sinks().iceoryx2().subscriber_max_buffer_size == 0U
            ? 256U
            : metrics_settings.sinks().iceoryx2().subscriber_max_buffer_size);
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
    logging::ValidatedIceoryx2LoggerConfig::Builder builder;
    builder.set_service_name(config_.log_service);
    builder.set_app_id(config_.app_id);
    builder.set_policy(std::move(*policy));
    builder.set_throttle(log_settings.sinks().iceoryx2().throttle);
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

void BridgeSession::wait_for_stop() noexcept {
    std::signal(SIGTERM, &handle_signal);
    std::signal(SIGINT, &handle_signal);
    while (g_stop_requested == 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

void BridgeSession::shutdown() noexcept {
    em_phase(contracts::ApplicationPhase::Terminating, "shutdown");
    if (logger_) {
        logger_->log(core::LogLevel::Info, "event=bridge_stopping");
    }
    if (collector_worker_) {
        collector_worker_->request_stop();
        collector_worker_->join();
        collector_worker_.reset();
    }
    collector_.reset();
    if (logger_) {
        static_cast<void>(logger_->flush());
        static_cast<void>(logger_->quiesce());
        logger_.reset();
    }
    publisher_.reset();
    provider_.reset();
    if (sink_) {
        sink_->stop();
        sink_.reset();
    }
    if (spool_) {
        spool_->close();
        spool_.reset();
    }
    phm_.reset();
    phm_open_ = false;
    em_phase(contracts::ApplicationPhase::Terminated, "stopped");
    reporter_.reset();
    node_.reset();
    if (time_base_attached_) {
        chrono::TimeBaseClock::detach();
        time_base_attached_ = false;
    }
}

int BridgeSession::run() {
    if (const int initialized = initialize(); initialized != 0) {
        return initialized;
    }
    wait_for_stop();
    shutdown();
    return 0;
}

} // namespace

int run_bridge_process(const BridgeConfig& config, std::string_view telemetry_settings_override) {
    std::string settings_path = telemetry_settings_override.empty()
                                    ? config.telemetry_settings_path
                                    : std::string(telemetry_settings_override);
    BridgeSession session(config, std::move(settings_path));
    return session.run();
}

} // namespace nexigen::tools::bridge
