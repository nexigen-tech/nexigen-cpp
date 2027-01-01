// nexigen-recd — private transport, drains, wakeups, status and run entry.
#pragma once

#include "recd_options.hpp"
#include "recd_recorder.hpp"

namespace nexigen::tools::recd {

extern volatile std::sig_atomic_t g_stop;

void drain_logs(LogSub& sub, Recorder& rec);
void drain_metrics(MetricSub& sub, Recorder& rec);
void drain_traces(TraceSub& sub, Recorder& rec);
void drain_schemas(SchemaSub& sub, Recorder& rec, std::optional<recorder::VideoDrain>& video_drain);
void drain_events(std::vector<com::RawSubscriber>& subs, Recorder& rec);
std::vector<com::RawSubscriber> open_event_subscribers(const Options& options);

/// @brief WaitSet, wake-up listeners, and attachment guards in destruction order.
///
/// Guards are destroyed first, then listeners, then the wait set, so no
/// attachment outlives its listener or the wait set.
struct WakeupSources {
    std::optional<com::WaitSet> waitset{};
    std::vector<com::EventListener> listeners{};
    std::vector<com::WaitSetGuard> guards{};

    [[nodiscard]] bool add(com::Node& node, const std::string& service) {
        const auto name = com::ServiceName::create(service.c_str());
        if (!name) {
            return false;
        }
        auto listener = com::EventListener::create(node, *name);
        if (!listener) {
            return false;
        }
        listeners.push_back(std::move(*listener));
        auto guard = waitset->attach_notification(listeners.back());
        if (!guard) {
            return false;
        }
        guards.push_back(std::move(*guard));
        return true;
    }

    void drain_notifications() noexcept {
        for (auto& listener : listeners) {
            static_cast<void>(listener.try_wait([](com::EventId) noexcept {}));
        }
    }
};

[[nodiscard]] bool add_event_wakeups(WakeupSources& out, com::Node& node, const Options& options);
[[nodiscard]] std::optional<WakeupSources> open_wakeup_sources(const Options& options,
                                                               com::Node& node);
void drain_streams(const Options& options, LogSub& log_sub, MetricSub& metric_sub,
                   TraceSub& trace_sub, std::optional<SchemaSub>& schema_sub,
                   std::vector<com::RawSubscriber>& event_subs, Recorder& rec,
                   std::optional<recorder::VideoDrain>& video_drain);

/// @brief Open the three frame-stream subscribers in one step.
struct FrameServices {
    LogSub log;
    MetricSub metric;
    TraceSub trace;
};

[[nodiscard]] std::optional<FrameServices> open_frame_services(const Options& options,
                                                               com::Node& node);

struct StatusChannel {
    std::optional<com::Publisher<recorder::RecorderStatus>> publisher;
    std::optional<com::EventNotifier> notifier;
    std::uint64_t stream_mask{0U};
    std::uint64_t started_mono_ns{0U};
    std::uint64_t heartbeat_seq{0U};
    std::chrono::steady_clock::time_point last_heartbeat{};

    void publish(Recorder& rec, recorder::RecorderState state) {
        recorder::RecorderStatus status{};
        status.version = recorder::kRecorderStatusVersion;
        status.state = state;
        status.set_session_id(rec.writer().manifest().session_id);
        status.heartbeat_seq = ++heartbeat_seq;
        status.started_mono_ns = started_mono_ns;
        status.stream_mask = stream_mask;
        status.records_written = rec.records_written();
        status.duplicates_skipped = rec.duplicates_skipped();
        status.gaps_written = rec.gaps_written();
        status.io_errors = rec.io_errors();
        status.time_base_attached = rec.time_base_attached();
        if (publisher.has_value() && !publisher->send_copy(status).has_value()) {
            rec.log_error("status_publish_failed");
        }
        if (notifier.has_value()) {
            static_cast<void>(notifier->notify());
        }
        last_heartbeat = std::chrono::steady_clock::now();
    }

    void publish_if_due(Recorder& rec) {
        if (std::chrono::steady_clock::now() - last_heartbeat >= std::chrono::milliseconds(500)) {
            publish(rec, rec.io_errors() > 0U ? recorder::RecorderState::Degraded
                                              : recorder::RecorderState::Recording);
        }
    }
};

[[nodiscard]] bool open_status_channel(const Options& options, com::Node& node,
                                       StatusChannel& channel);
[[nodiscard]] std::uint64_t compute_stream_mask(const Options& options) noexcept;
[[nodiscard]] bool
open_readiness_reporter(const Options& options, com::Node& node,
                        std::optional<nexigen::sm::ApplicationStateReporter>& reporter);
[[nodiscard]] bool apply_recorder_placement(const Options& options,
                                            runtime::ThreadApplyReport& report, bool& mlock_applied,
                                            bool& background_env_invalid);
[[nodiscard]] bool
open_recorder_status_and_ready(const Options& options, com::Node& node, StatusChannel& status,
                               std::optional<nexigen::sm::ApplicationStateReporter>& reporter);
void log_recorder_runtime(Recorder& rec, const runtime::ThreadApplyReport& report,
                          bool mlock_applied, bool background_env_invalid);
int run(const Options& options);

} // namespace nexigen::tools::recd
