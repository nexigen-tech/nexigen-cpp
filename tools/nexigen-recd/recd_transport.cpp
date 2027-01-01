// nexigen-recd — private transport, drains, wakeups, status and run entry.
#include "recd_transport.hpp"

#include <nexigen/sm/application_state_reporter.hpp>

namespace nexigen::tools::recd {

volatile std::sig_atomic_t g_stop = 0;

void drain_logs(LogSub& sub, Recorder& rec) {
    while (true) {
        const auto got = sub.receive();
        if (!got.has_value() || !got->has_value()) {
            return;
        }
        const auto& frame = (*got)->payload();
        if (frame.version != logging::LogFrame::format_version) {
            continue;
        }
        const auto& header = (*got)->user_header();
        const auto ts = static_cast<std::uint64_t>(frame.timestamp_ns);
        const std::uint32_t channel = rec.channel_for("log", frame.app_id_text());
        if (channel == 0U) {
            return;
        }
        std::uint64_t first_lost = 0;
        std::uint64_t lost_count = 0;
        if (!rec.accept_frame_sequence(com::TelemetryStreamKind::Log, header.publisher_id,
                                       header.sequence, first_lost, lost_count)) {
            continue;
        }
        if (lost_count > 0U) {
            static_cast<void>(rec.gap(channel, first_lost, lost_count,
                                      recorder::GapReason::IoxRingOverflow, ts, header.sequence));
        }
        if (frame.dropped_counter > 0U) {
            static_cast<void>(rec.gap(channel, 0U, frame.dropped_counter,
                                      recorder::GapReason::StreamDiscontinuity, ts,
                                      header.sequence));
        }
        static_cast<void>(rec.frame(recorder::RecordType::LogFrame, channel,
                                    std::as_bytes(std::span{&frame, 1U}), ts, header.sequence,
                                    header.publisher_id));
    }
}

void drain_metrics(MetricSub& sub, Recorder& rec) {
    while (true) {
        const auto got = sub.receive();
        if (!got.has_value() || !got->has_value()) {
            return;
        }
        const auto& frame = (*got)->payload();
        const auto& header = (*got)->user_header();
        const auto ts = static_cast<std::uint64_t>(frame.timestamp_ns);
        const std::uint32_t channel = rec.channel_for("metric", frame.app_id_text());
        if (channel == 0U) {
            return;
        }
        std::uint64_t first_lost = 0;
        std::uint64_t lost_count = 0;
        if (!rec.accept_frame_sequence(com::TelemetryStreamKind::Metric, header.publisher_id,
                                       header.sequence, first_lost, lost_count)) {
            continue;
        }
        if (lost_count > 0U) {
            static_cast<void>(rec.gap(channel, first_lost, lost_count,
                                      recorder::GapReason::IoxRingOverflow, ts, header.sequence));
        }
        static_cast<void>(rec.frame(recorder::RecordType::MetricFrame, channel,
                                    std::as_bytes(std::span{&frame, 1U}), ts, header.sequence,
                                    header.publisher_id));
    }
}

void drain_traces(TraceSub& sub, Recorder& rec) {
    while (true) {
        const auto got = sub.receive();
        if (!got.has_value() || !got->has_value()) {
            return;
        }
        const auto& frame = (*got)->payload();
        if (frame.version != tracing::SpanFrame::format_version) {
            continue;
        }
        const auto& header = (*got)->user_header();
        const auto ts = static_cast<std::uint64_t>(frame.start_ns);
        const std::uint32_t channel = rec.channel_for("trace", frame.app_id_text());
        if (channel == 0U) {
            return;
        }
        std::uint64_t first_lost = 0;
        std::uint64_t lost_count = 0;
        if (!rec.accept_frame_sequence(com::TelemetryStreamKind::Trace, header.publisher_id,
                                       header.sequence, first_lost, lost_count)) {
            continue;
        }
        if (lost_count > 0U) {
            static_cast<void>(rec.gap(channel, first_lost, lost_count,
                                      recorder::GapReason::IoxRingOverflow, ts, header.sequence));
        }
        static_cast<void>(rec.frame(recorder::RecordType::SpanFrame, channel,
                                    std::as_bytes(std::span{&frame, 1U}), ts, header.sequence,
                                    header.publisher_id));
    }
}

/// @brief Drain producer-announced payload schemas into the session.
///
/// Each descriptor becomes a `SchemaDeclare` plus a per-type channel, so later
/// events of that type are schema-decodable (no opaque envelope).
void drain_schemas(SchemaSub& sub, Recorder& rec,
                   std::optional<recorder::VideoDrain>& video_drain) {
    while (true) {
        const auto got = sub.receive();
        if (!got.has_value() || !got->has_value()) {
            return;
        }
        const auto& descriptor = (*got)->payload();
        if (video_drain.has_value() && video_drain->adopt_schema(descriptor)) {
            continue;
        }
        static_cast<void>(rec.announce_event_schema(descriptor));
    }
}

void drain_events(std::vector<com::RawSubscriber>& subs, Recorder& rec) {
    for (std::size_t index = 0; index < subs.size(); ++index) {
        auto& raw = subs[index];
        while (true) {
            const auto got = raw.receive();
            if (!got.has_value() || !got->has_value()) {
                break;
            }
            const auto& sample = **got;
            if (sample.user_header.size() < sizeof(com::EventHeader)) {
                continue; // malformed short header: skip and keep draining
            }
            com::EventHeader header{};
            std::memcpy(&header, sample.user_header.data(), sizeof(header));
            std::string suffix = sanitize_topic(raw.service_name());
            const auto app = header.app_id_text();
            if (!app.empty()) {
                suffix = sanitize_topic(app);
            }
            std::uint64_t first_lost = 0;
            std::uint64_t lost_count = 0;
            if (rec.accept_event_sequence(raw.service_name(), app, header.producer_epoch,
                                          header.sequence_id, first_lost,
                                          lost_count) == Recorder::EventSequenceResult::Duplicate) {
                continue;
            }
            std::uint32_t channel = rec.event_channel_for(sample.payload_type);
            std::vector<std::byte> envelope{};
            std::span<const std::byte> recorded_payload = sample.payload;
            if (channel == 0U) {
                rec.warn_unannounced_event(sample.payload_type);
                channel = rec.channel_for("event", suffix, rec.event_schema(sample.payload.size()));
                envelope.resize(sizeof(header) + sample.payload.size());
                std::memcpy(envelope.data(), &header, sizeof(header));
                std::memcpy(envelope.data() + sizeof(header), sample.payload.data(),
                            sample.payload.size());
                recorded_payload = std::span<const std::byte>(envelope);
            }
            const std::uint64_t event_ns = header.has_canonical_projection()
                                               ? header.timestamp_ns
                                               : header.ingest_timestamp_ns;
            if (lost_count > 0U) {
                static_cast<void>(rec.gap(channel, first_lost, lost_count,
                                          recorder::GapReason::IoxRingOverflow, event_ns,
                                          header.sequence_id));
            }
            static_cast<void>(rec.frame(recorder::RecordType::ComPayload, channel, recorded_payload,
                                        event_ns, header.sequence_id, header.producer_epoch));
        }
    }
}

std::vector<com::RawSubscriber> open_event_subscribers(const Options& options) {
    std::vector<com::RawSubscriber> subs;
    std::vector<std::string> services;
    if (!options.run_id.empty()) {
        services.push_back(scoped_service(options, "Events", ""));
    } else {
        services = options.event_services;
    }
    for (const auto& service : services) {
        const auto name = com::ServiceName::create(service.c_str());
        if (!name) {
            continue;
        }
        auto raw = com::RawSubscriber::create(*name);
        if (raw.has_value()) {
            subs.push_back(std::move(*raw));
        } else {
            std::fprintf(stderr, "nexigen-recd: event service %s not available\n", service.c_str());
        }
    }
    return subs;
}

/// @brief WaitSet, wake-up listeners, and attachment guards in destruction order.
///
/// Guards are destroyed first, then listeners, then the wait set, so no
/// attachment outlives its listener or the wait set.

/// @brief Attach the event wake-up listeners for the run's event service(s).
[[nodiscard]] bool add_event_wakeups(WakeupSources& out, com::Node& node, const Options& options) {
    if (!options.events) {
        return true;
    }
    if (!options.run_id.empty()) {
        return out.add(node, scoped_service(options, "Events", ""));
    }
    for (const auto& service : options.event_services) {
        if (!out.add(node, service)) {
            return false;
        }
    }
    return true;
}

namespace {

std::size_t wakeup_reserve_count(const Options& options) {
    std::size_t expected = 1U + (options.run_id.empty() ? options.event_services.size() : 1U);
    expected += options.logs ? 1U : 0U;
    expected += options.metrics ? 1U : 0U;
    expected += options.traces ? 1U : 0U;
    return expected;
}

std::string boot_uuid_text(const chrono::BootIdentity& identity) {
    return identity.uuid[0] != '\0' ? std::string(identity.uuid.data()) : std::string{};
}

bool initialize_recorder(Recorder& rec) {
    if (!rec.initialize() || !rec.time_sync()) {
        std::fprintf(stderr, "nexigen-recd: cannot initialize session\n");
        return false;
    }
    return true;
}

bool open_transport_prefix(const Options& options, com::Node& node, Recorder& rec,
                           std::vector<com::RawSubscriber>& event_subs,
                           std::optional<SchemaSub>& schema_sub,
                           std::optional<recorder::VideoDrain>& video_drain,
                           std::optional<FrameServices>& frames) {
    auto created_frames = open_frame_services(options, node);
    if (!created_frames.has_value()) {
        std::fprintf(stderr, "nexigen-recd: cannot open frame services\n");
        return false;
    }
    frames.emplace(std::move(*created_frames));
    event_subs = open_event_subscribers(options);
    schema_sub = open_schema_subscriber(options, node);
    if (!open_video_drain(options, node, rec.writer(), video_drain)) {
        std::fprintf(stderr, "nexigen-recd: cannot open video topics\n");
        return false;
    }
    return true;
}

} // namespace

[[nodiscard]] std::optional<WakeupSources> open_wakeup_sources(const Options& options,
                                                               com::Node& node) {
    WakeupSources out;
    auto created = com::WaitSet::create_without_signal_handling();
    if (!created) {
        return std::nullopt;
    }
    out.waitset.emplace(std::move(*created));

    const std::size_t expected = wakeup_reserve_count(options);
    out.listeners.reserve(expected);
    out.guards.reserve(expected);

    if (options.logs &&
        !out.add(node, scoped_service(options, "Log", options.service_log) + "Event")) {
        return std::nullopt;
    }
    if (options.metrics &&
        !out.add(node, scoped_service(options, "Metrics", options.service_metrics) + "Event")) {
        return std::nullopt;
    }
    if (options.traces &&
        !out.add(node, scoped_service(options, "Tracing", options.service_traces) + "Event")) {
        return std::nullopt;
    }
    if (!add_event_wakeups(out, node, options)) {
        return std::nullopt;
    }
    auto timer = out.waitset->attach_interval(std::chrono::milliseconds(100));
    if (!timer) {
        return std::nullopt;
    }
    out.guards.push_back(std::move(*timer));
    return out;
}

void drain_streams(const Options& options, LogSub& log_sub, MetricSub& metric_sub,
                   TraceSub& trace_sub, std::optional<SchemaSub>& schema_sub,
                   std::vector<com::RawSubscriber>& event_subs, Recorder& rec,
                   std::optional<recorder::VideoDrain>& video_drain) {
    if (options.logs) drain_logs(log_sub, rec);
    if (options.metrics) drain_metrics(metric_sub, rec);
    if (options.traces) drain_traces(trace_sub, rec);
    if (schema_sub.has_value()) drain_schemas(*schema_sub, rec, video_drain);
    if (options.events) drain_events(event_subs, rec);
    if (video_drain.has_value()) static_cast<void>(video_drain->drain());
}

[[nodiscard]] std::optional<FrameServices> open_frame_services(const Options& options,
                                                               com::Node& node) {
    const auto log_name =
        com::ServiceName::create(scoped_service(options, "Log", options.service_log).c_str());
    const auto metric_name = com::ServiceName::create(
        scoped_service(options, "Metrics", options.service_metrics).c_str());
    const auto trace_name = com::ServiceName::create(
        scoped_service(options, "Tracing", options.service_traces).c_str());
    if (!log_name || !metric_name || !trace_name) {
        return std::nullopt;
    }
    auto log_sub = LogSub::create(node, *log_name, logging::log_service_options());
    auto metric_sub = MetricSub::create(node, *metric_name);
    auto trace_sub = TraceSub::create(node, *trace_name);
    if (!log_sub || !metric_sub || !trace_sub) {
        return std::nullopt;
    }
    return FrameServices{std::move(*log_sub), std::move(*metric_sub), std::move(*trace_sub)};
}

[[nodiscard]] bool open_status_channel(const Options& options, com::Node& node,
                                       StatusChannel& channel) {
    // RecorderStatus publisher + companion notifier (run-scoped or fallback).
    const std::string status_name_text =
        scoped_service(options, "RecorderStatus", "Nexigen/RecorderStatus");
    const std::string status_event_text = status_name_text + "Event";
    const auto status_name = com::ServiceName::create(status_name_text.c_str());
    if (!status_name) {
        std::fprintf(stderr, "nexigen-recd: invalid status service name\n");
        return false;
    }
    com::PublishSubscribeOptions status_options{};
    status_options.max_subscribers = 16U;
    status_options.history_size = 1U;
    auto created =
        com::Publisher<recorder::RecorderStatus>::create(node, *status_name, status_options);
    if (!created) {
        std::fprintf(stderr, "nexigen-recd: cannot open status service\n");
        return false;
    }
    channel.publisher.emplace(std::move(*created));
    const auto event_name = com::ServiceName::create(status_event_text.c_str());
    if (!event_name) {
        std::fprintf(stderr, "nexigen-recd: invalid status event service name\n");
        return false;
    }
    auto notifier = com::EventNotifier::create(node, *event_name);
    if (!notifier) {
        std::fprintf(stderr, "nexigen-recd: cannot open status event service\n");
        return false;
    }
    channel.notifier.emplace(std::move(*notifier));
    return true;
}

[[nodiscard]] std::uint64_t compute_stream_mask(const Options& options) noexcept {
    std::uint64_t stream_mask = 0U;
    if (options.logs) stream_mask |= 1U;
    if (options.metrics) stream_mask |= 2U;
    if (options.traces) stream_mask |= 4U;
    if (options.events) stream_mask |= 8U;
    if (options.video || !options.video_services.empty() || !options.video_raw_services.empty()) {
        stream_mask |= 16U;
    }
    return stream_mask;
}

[[nodiscard]] bool
open_readiness_reporter(const Options& options, com::Node& node,
                        std::optional<nexigen::sm::ApplicationStateReporter>& reporter) {
    // Readiness is reported only after the session, every enabled stream
    // subscription, and the wait set are ready. Without an application name
    // readiness reporting is disabled.
    if (options.app_name.empty()) {
        return true;
    }
    auto created =
        options.run_id.empty()
            ? nexigen::sm::ApplicationStateReporter::create_standalone(
                  node, options.app_name, "Nexigen/EM/State/" + std::string(options.app_name))
            : nexigen::sm::ApplicationStateReporter::create_for_run(node, options.run_id,
                                                                    options.app_name);
    if (!created.has_value()) {
        std::fprintf(stderr, "nexigen-recd: cannot create readiness reporter\n");
        return false;
    }
    if (!created->report(nexigen::contracts::AppState::Running).has_value()) {
        std::fprintf(stderr, "nexigen-recd: cannot report readiness\n");
        return false;
    }
    reporter.emplace(std::move(*created));
    return true;
}

[[nodiscard]] bool apply_recorder_placement(const Options& options,
                                            runtime::ThreadApplyReport& report, bool& mlock_applied,
                                            bool& background_env_invalid) {
    runtime::CpuSet resolved_background_cpus{};
    background_env_invalid = false;
    const runtime::ThreadSpec resolved_background_spec =
        tools::daemon_placement::resolve_background_spec(options.bg_thread, options.main_thread,
                                                         resolved_background_cpus,
                                                         background_env_invalid);
    static_cast<void>(resolved_background_spec);
    if (background_env_invalid) {
        std::fprintf(stderr, "OBS-BOOT nexigen-recd: event=background_cpus_invalid\n");
    }
    const core::Status thread_status = runtime::apply_thread_spec_self(options.main_thread, report);
    if (!thread_status) {
        std::fprintf(stderr, "OBS-BOOT nexigen-recd: %s\n",
                     tools::daemon_placement::thread_spec_failed_line(report).c_str());
        return false;
    }
    if (report.failed() != 0U || report.rollback_failed() != 0U) {
        std::fprintf(stderr, "OBS-BOOT nexigen-recd: %s\n",
                     tools::daemon_placement::thread_spec_warning_line(report).c_str());
    }
    mlock_applied = false;
    if (options.lock_memory) {
        mlock_applied = tools::daemon_placement::try_mlock_memory();
        if (!mlock_applied) {
            std::fprintf(stderr, "OBS-BOOT nexigen-recd: event=mlockall_failed\n");
        }
    }
    return true;
}

[[nodiscard]] bool
open_recorder_status_and_ready(const Options& options, com::Node& node, StatusChannel& status,
                               std::optional<nexigen::sm::ApplicationStateReporter>& reporter) {
    if (!open_status_channel(options, node, status)) {
        return false;
    }
    return open_readiness_reporter(options, node, reporter);
}

void log_recorder_runtime(Recorder& rec, const runtime::ThreadApplyReport& report,
                          bool mlock_applied, bool background_env_invalid) {
    if (background_env_invalid) {
        rec.log_event("background_cpus_invalid");
    }
    rec.log_runtime_placement(report, mlock_applied);
    std::fprintf(stderr, "OBS-BOOT nexigen-recd: %s\n",
                 tools::daemon_placement::runtime_placement_line(report, mlock_applied).c_str());
}

int run(const Options& options) {
    // Resolve/validate configuration and apply main-thread placement before
    // creating any session or reporting readiness.
    runtime::ThreadApplyReport report{};
    bool mlock_applied = false;
    bool background_env_invalid = false;
    if (!apply_recorder_placement(options, report, mlock_applied, background_env_invalid)) {
        return 1;
    }

    auto writer = open_session(options);
    if (!writer.has_value()) {
        std::fprintf(stderr, "OBS-BOOT nexigen-recd: cannot create session\n");
        return 1;
    }
    const chrono::BootIdentity boot_identity = chrono::read_boot_identity();
    Recorder rec(std::move(*writer), boot_identity.token, boot_uuid_text(boot_identity));
    if (!initialize_recorder(rec)) {
        return 1;
    }
    log_recorder_runtime(rec, report, mlock_applied, background_env_invalid);

    auto node = com::Node::create();
    if (!node.has_value()) {
        std::fprintf(stderr, "nexigen-recd: cannot create transport node\n");
        return 1;
    }
    std::vector<com::RawSubscriber> event_subs;
    std::optional<SchemaSub> schema_sub;
    std::optional<recorder::VideoDrain> video_drain;
    std::optional<FrameServices> frames;
    if (!open_transport_prefix(options, *node, rec, event_subs, schema_sub, video_drain, frames)) {
        return 1;
    }
    auto wakeups = open_wakeup_sources(options, *node);
    if (!wakeups.has_value()) {
        std::fprintf(stderr, "nexigen-recd: cannot open waitset attachments\n");
        return 1;
    }

    StatusChannel status;
    std::optional<nexigen::sm::ApplicationStateReporter> reporter;
    if (!open_recorder_status_and_ready(options, *node, status, reporter)) {
        return 1;
    }

    status.stream_mask = compute_stream_mask(options);
    status.started_mono_ns =
        static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                       std::chrono::steady_clock::now().time_since_epoch())
                                       .count());
    status.last_heartbeat = std::chrono::steady_clock::now();

    // First Recording follows session creation, stream subscriptions, WaitSet
    // readiness and initial TimeSync.
    status.publish(rec, recorder::RecorderState::Recording);

    auto last_sync = std::chrono::steady_clock::now();
    bool clean = true;
    while (g_stop == 0) {
        const auto waited = wakeups->waitset->wait_and_process([&](com::WaitSetAttachmentId) {
            wakeups->drain_notifications();
            drain_streams(options, frames->log, frames->metric, frames->trace, schema_sub,
                          event_subs, rec, video_drain);
            sync_if_due(rec, last_sync);
            rec.try_attach_time_base(options.time_base_segment);
            status.publish_if_due(rec);
            return com::CallbackProgression::Continue;
        });
        if (!waited.has_value()) {
            std::fprintf(stderr, "nexigen-recd: waitset failed\n");
            rec.log_error("waitset_failed");
            clean = false;
            break;
        }
    }
    drain_streams(options, frames->log, frames->metric, frames->trace, schema_sub, event_subs, rec,
                  video_drain);
    status.publish(rec, recorder::RecorderState::Stopped);
    rec.log_event("session_stopped");
    if (!rec.writer().close().has_value()) {
        clean = false;
        rec.log_error("session_close_failed");
    }
    return clean ? 0 : 1;
}

} // namespace nexigen::tools::recd
