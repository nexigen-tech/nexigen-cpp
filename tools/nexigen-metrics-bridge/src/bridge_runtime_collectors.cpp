// nexigen::tools::bridge — startup helpers and collector runtime state.
#include "bridge_runtime_internal.hpp"

namespace nexigen::tools::bridge {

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
    auto* const sink = static_cast<metrics::ComMetricSink*>(context);
    return sink->publish_batch(frames);
}

void CollectorState::log(core::LogLevel level, std::string_view message) noexcept {
    if (logger != nullptr) {
        logger->log(level, "{}", message);
    } else {
        std::fprintf(stderr, "nexigen-metrics-bridge: %.*s\n", static_cast<int>(message.size()),
                     message.data());
    }
}

void CollectorState::mark_time_base_warned() noexcept {
    time_base_warned = true;
}

void CollectorState::note_thread_spec_failed(std::uint64_t count) noexcept {
    publisher.catalog().set_self(SelfCounterId::ThreadSpecFailed, count);
}

void CollectorState::note_em_failures(std::uint64_t count) noexcept {
    publisher.catalog().set_self(SelfCounterId::EmReportFailures, count);
}

[[nodiscard]] phm::HealthState CollectorState::compute_health(std::uint64_t now_ns) noexcept {
    BridgeHealthInputs inputs{};
    inputs.time_base_configured = time_base_configured;
    inputs.time_base_attached = time_base_attached;
    inputs.time_base_utc_resolved =
        !time_base_configured || !time_base_attached || now_ns == 0U ||
        chrono::TimeBaseClock::utc_from_canonical(static_cast<std::int64_t>(now_ns)).has_value();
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

void CollectorState::report_health(bool force, std::uint64_t now_ns) noexcept {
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

void CollectorState::report_checkpoint() noexcept {
    if (phm == nullptr) {
        return;
    }
    if (!report_bridge_checkpoint(*phm, 1U, publisher.catalog())) {
        log(core::LogLevel::Warning, "event=phm_checkpoint_failed id=1");
    }
}

void CollectorState::drain_recorder_samples(std::uint64_t now_ns) noexcept {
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

void CollectorState::update_recorder_readiness(std::uint64_t now_ns) noexcept {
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

void CollectorState::poll_spool_state() noexcept {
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

void CollectorState::poll_recorder_status(std::uint64_t now_ns) noexcept {
    drain_recorder_samples(now_ns);
    update_recorder_readiness(now_ns);
    poll_spool_state();
}

void CollectorState::schedule_probe_retry(std::uint64_t now_ns) noexcept {
    const std::uint32_t backoff = ProbeL2Client::reconnect_backoff_ms(probe_attempt);
    ++probe_attempt;
    next_probe_attempt_ns = now_ns + static_cast<std::uint64_t>(backoff) * 1'000'000ULL;
}

bool CollectorState::ensure_probe_connected(std::uint64_t now_ns) noexcept {
    if (probe.connected()) {
        return true;
    }
    if (now_ns < next_probe_attempt_ns) {
        return false;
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
        schedule_probe_retry(now_ns);
        return false;
    }
    probe_attempt = 0U;
    probe_status_logged = true;
    probe_last_availability = probe.availability();
    log(core::LogLevel::Info, "event=probe_l2_connected");
    publisher.catalog().set_self(SelfCounterId::L2Connected, 1U);
    return true;
}

void CollectorState::process_probe_events(std::uint64_t now_ns) noexcept {
    for (unsigned processed = 0U; processed < 16U; ++processed) {
        ProbeEvent event{};
        const core::Status received = probe.receive(0U, event);
        if (!received) {
            log(core::LogLevel::Warning,
                "event=probe_l2_disconnected availability=" +
                    std::string(ProbeL2Client::availability_name(probe.availability())));
            probe.disconnect();
            probe_last_availability = probe.availability();
            schedule_probe_retry(now_ns);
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
}

void CollectorState::poll_probe(std::uint64_t now_ns) noexcept {
    if (!probe_configured) {
        return;
    }
    if (!ensure_probe_connected(now_ns)) {
        return;
    }
    process_probe_events(now_ns);
    publisher.catalog().set_self(SelfCounterId::L2Connected, probe.connected() ? 1U : 0U);
}

void CollectorState::retry_time_base(std::uint64_t now_ns) noexcept {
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

void CollectorState::sample_l1() noexcept {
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

void CollectorState::maybe_sample_l1(std::uint64_t now_ns) noexcept {
    if (now_ns < next_sample_ns) {
        return;
    }
    sample_l1();
    const std::uint64_t sample_ns =
        static_cast<std::uint64_t>(config.sample_interval_ms) * 1'000'000ULL;
    next_sample_ns += sample_ns;
    if (next_sample_ns <= now_ns) {
        next_sample_ns = now_ns + sample_ns;
    }
}

void CollectorState::maybe_checkpoint(std::uint64_t now_ns) noexcept {
    if (now_ns < next_checkpoint_ns) {
        return;
    }
    report_checkpoint();
    next_checkpoint_ns += 1'000'000'000ULL;
    if (next_checkpoint_ns <= now_ns) {
        next_checkpoint_ns = now_ns + 1'000'000'000ULL;
    }
}

void CollectorState::maybe_publish(std::uint64_t now_ns) noexcept {
    if (now_ns < next_publish_ns) {
        return;
    }
    report_health(true, now_ns);
    const core::Status published = publisher.publish_tick(provider, &frame_sink);
    const std::uint64_t dropped = publisher.catalog().self_value(SelfCounterId::PublishDropped);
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

void CollectorState::tick(std::uint64_t now_ns) noexcept {
    if (!chrono::TimeBaseClock::attached() && !time_base_configured) {
        // no-op: empty segment never attaches
    } else if (time_base_configured && !time_base_attached) {
        retry_time_base(now_ns);
    }
    poll_recorder_status(now_ns);
    poll_probe(now_ns);
    maybe_sample_l1(now_ns);
    maybe_checkpoint(now_ns);
    // Health transitions are reported immediately; the publish tick
    // refreshes the same state unconditionally.
    report_health(false, now_ns);
    maybe_publish(now_ns);
}

void CollectorState::run(std::stop_token stop) noexcept {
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

} // namespace nexigen::tools::bridge
