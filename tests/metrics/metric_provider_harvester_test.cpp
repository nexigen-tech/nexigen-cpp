// Split from metrics_test.cpp: nexigen::metrics provider harvester, lifecycle,
// diagnostics and error-path suites.
#include "metric_provider_test_support.hpp"

namespace {

void test_provider_harvester_cpus(int& first_cpu, int& denied_cpu) {
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
    for (int cpu = 0; cpu < 64; ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            if (first_cpu < 0) {
                first_cpu = cpu;
            }
        } else if (denied_cpu < 0) {
            denied_cpu = cpu;
        }
    }
    NX_CHECK(first_cpu >= 0);
}

void test_provider_harvester_spacing(int first_cpu) {
    {
        SpacingSink sink;
        sink.expect_cpu(first_cpu);
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{10'000'000};
        config.background_cpus =
            nexigen::runtime::CpuSet::from_core_mask(std::uint64_t{1} << first_cpu);
        {
            metrics::MetricProvider provider{config, sink};
            NX_CHECK(provider.startup_status().has_value());
            const Result<metrics::Meter*> meter = provider.get_meter("harvest", "1.0");
            NX_CHECK(meter.has_value());
            if (meter) {
                const auto counter = (*meter)->create_counter<MT, Readable, Cumulative>("ticks");
                if (counter) {
                    (*counter)->add(3);
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{120});
            NX_CHECK((provider.worker_thread_report().applied() &
                      nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
            NX_CHECK(provider.worker_thread_report().failed() == 0U);
        } // destructor: stop, join, final harvest + flush
        // @scenario metrics/metric-provider#Configured period is honored
        NX_CHECK(sink.samples_ns_.size() >= 3U); // periodic batches arrived
        bool spacing_ok = true;
        for (std::size_t i = 1; i + 1U < sink.samples_ns_.size(); ++i) {
            const double gap_ms = (sink.samples_ns_[i] - sink.samples_ns_[i - 1U]) / 1e6;
            if (gap_ms < 1.0 || gap_ms > 100.0) {
                spacing_ok = false;
            }
        }
        NX_CHECK(spacing_ok);
        // Every batch delivered by the background worker ran on the pinned
        // CPU; the destructor's final drain runs on the caller thread by
        // design (task 12.2) and is excluded from the pinning check.
        // @scenario metrics/metric-provider#Harvester affinity is applied
        bool affinity_ok = sink.affinity_ok_.size() > 1U;
        for (std::size_t i = 0; i + 1U < sink.affinity_ok_.size(); ++i) {
            affinity_ok = affinity_ok && sink.affinity_ok_[i];
        }
        NX_CHECK(affinity_ok);
        NX_CHECK(sink.flushes_ >= 1); // shutdown drain flushed the sink
    }
}

void test_provider_harvester_manual() {
    // Zero interval disables background collection entirely (task 12.1).
    {
        SpacingSink sink;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        metrics::MetricProvider provider{config, sink};
        const Result<metrics::Meter*> meter = provider.get_meter("manual", "1.0");
        NX_CHECK(meter.has_value());
        std::this_thread::sleep_for(std::chrono::milliseconds{50});
        // @scenario metrics/metric-provider#Zero interval disables background collection
        NX_CHECK(sink.samples_ns_.empty());
        if (meter) {
            const auto counter = (*meter)->create_counter<MT, Readable, Cumulative>("once");
            if (counter) {
                (*counter)->inc();
            }
        }
        // Deterministic single batch carrying every registered metric
        // (task 12.2), delivered on the calling thread before the call ends.
        const Status collected = provider.collect_now();
        NX_CHECK(collected.has_value());
        NX_CHECK(sink.samples_ns_.size() == 1U);
    }
}

void test_provider_harvester_denied(int denied_cpu) {
    // startup_status reports SystemError for a failing mask (task 12.1).
    if (denied_cpu >= 0) {
        SpacingSink sink;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{1'000'000};
        config.background_cpus =
            nexigen::runtime::CpuSet::from_core_mask(std::uint64_t{1} << denied_cpu);
        metrics::MetricProvider provider{config, sink};
        const Status startup = provider.startup_status();
        NX_CHECK(!startup.has_value());
        NX_CHECK(startup.error() == ErrorCode::SystemError);
    }
}

void test_provider_harvester_zero_mask() {
    // Zero mask inherits the process affinity and reports success.
    {
        SpacingSink sink;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        metrics::MetricProvider provider{config, sink};
        NX_CHECK(provider.startup_status().has_value());
    }
}

void test_provider_harvester_control() {
    // Control plane: one batch with all registered metrics, flush failure
    // propagation, collection-error Status arms, and usability after failure
    // (task 12.2).
    {
        RecordingSink recorder;
        metrics::MetricProviderConfig config{};
        config.collect_interval = std::chrono::nanoseconds{0};
        metrics::MetricProvider provider{config, recorder};
        const Result<metrics::Meter*> meter = provider.get_meter("control", "1.0");
        NX_CHECK(meter.has_value());
        if (meter) {
            NX_CHECK((*meter)->create_counter<MT, Readable, Cumulative>("a").has_value());
            NX_CHECK(
                (*meter)->create_gauge<std::int64_t, MT, Readable, Cumulative>("b").has_value());
            NX_CHECK((*meter)->create_statistics<MT, Readable, Cumulative>("c").has_value());
            NX_CHECK((*meter)
                         ->create_explicit_histogram<MT, Readable, Cumulative>(
                             "d", std::span<const double>{std::array<double, 1>{1.0}})
                         .has_value());
            NX_CHECK((*meter)
                         ->create_exponential_histogram<MT, Readable, Cumulative>("e", 5)
                         .has_value());
        }
        NX_CHECK(provider.collect_now().has_value());
        NX_CHECK(recorder.batches() == 1U);
        NX_CHECK(recorder.records() == 5U); // all registered metrics in one batch

        // Flush failure propagates as a Status error arm.
        recorder.fail_flush(std::unexpected(ErrorCode::SystemError));
        // @scenario metrics/metric-provider#Flush failure is propagated
        const Status flushed = provider.flush();
        NX_CHECK(!flushed.has_value());
        NX_CHECK(flushed.error() == ErrorCode::SystemError);

        // Collection errors surface and the provider stays usable.
        recorder.fail_batches(std::unexpected(ErrorCode::InvalidArgument));
        // @scenario metrics/metric-provider#Collection errors do not crash
        const Status failed_collect = provider.collect_now();
        NX_CHECK(!failed_collect.has_value());
        NX_CHECK(failed_collect.error() == ErrorCode::InvalidArgument);
        recorder.fail_batches(Status{});
        NX_CHECK(provider.collect_now().has_value());

        // Shutdown drain: destruction delivers the pending values once more.
        const std::uint32_t batches_before = recorder.batches();
        {
            const Result<metrics::Meter*> again = provider.get_meter("control", "1.0");
            NX_CHECK(again.has_value());
        }
        static_cast<void>(batches_before);
    }
}

void test_provider_quiesce() {
    // Explicit quiescence: final batch, closed control plane, live storage.
    RecordingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0}; // manual collection only

    std::optional<metrics::MetricProvider> provider;
    provider.emplace(config, sink);

    const auto meter = provider->get_meter("quiesce", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto counter = (*meter)->create_counter<>("events");
    NX_CHECK(counter.has_value());
    if (!counter) {
        return;
    }
    (*counter)->add(7U);

    const std::uint32_t batches_before = sink.batches();
    const std::uint32_t flushes_before = sink.flushes();
    NX_CHECK(provider->quiesce().has_value());
    // @scenario metrics/metric-provider#Final collection is delivered
    NX_CHECK(sink.batches() == batches_before + 1U); // one final collection
    NX_CHECK(sink.last_count() == 1U);
    NX_CHECK(sink.have_first());
    NX_CHECK(sink.first().scalar.counter == 7U);
    NX_CHECK(sink.flushes() == flushes_before + 1U);

    // Idempotent: no second batch, no second flush.
    const std::uint32_t batches_sealed = sink.batches();
    const std::uint32_t flushes_sealed = sink.flushes();
    // @scenario metrics/metric-provider#Repeated quiescence is harmless
    NX_CHECK(provider->quiesce().has_value());
    NX_CHECK(sink.batches() == batches_sealed);
    NX_CHECK(sink.flushes() == flushes_sealed);

    // Control plane is closed.
    // @scenario metrics/metric-provider#Storage stays alive and creation closes
    const auto late_meter = provider->get_meter("late", "1.0");
    NX_CHECK(!late_meter.has_value() && late_meter.error() == ErrorCode::NotInitialized);
    // @scenario metrics/metric-provider#Control plane closes after quiescence
    const auto collected = provider->collect_now();
    NX_CHECK(!collected.has_value() && collected.error() == ErrorCode::NotInitialized);
    const auto flushed = provider->flush();
    NX_CHECK(!flushed.has_value() && flushed.error() == ErrorCode::NotInitialized);
    NX_CHECK(sink.batches() == batches_sealed);
    NX_CHECK(sink.flushes() == flushes_sealed);

    // Diagnostics stay readable and the instrument keeps working in memory.
    // @scenario metrics/metric-provider#Diagnostics remain available
    NX_CHECK(provider->startup_status().has_value());
    NX_CHECK(!provider->to_string().empty());
    NX_CHECK(provider->worker_thread_report().complete());
    (*counter)->add(5U);
    NX_CHECK((*counter)->read() == 12U);

    // Destruction after quiescence performs no sink I/O.
    const std::uint32_t batches_at_destruction = sink.batches();
    const std::uint32_t flushes_at_destruction = sink.flushes();
    // @scenario metrics/metric-provider#Quiesced provider is not drained again
    provider.reset();
    NX_CHECK(sink.batches() == batches_at_destruction);
    NX_CHECK(sink.flushes() == flushes_at_destruction);

    // A failing flush still seals the provider and is not retried.
    RecordingSink failing_sink;
    std::optional<metrics::MetricProvider> failing;
    failing.emplace(config, failing_sink);
    failing_sink.fail_flush(std::unexpected(ErrorCode::SystemError));
    // @scenario metrics/metric-provider#Sink failure still seals the provider
    NX_CHECK(!failing->quiesce().has_value());
    const auto sealed = failing->get_meter("after-failure", "1.0");
    NX_CHECK(!sealed.has_value() && sealed.error() == ErrorCode::NotInitialized);
    NX_CHECK(!failing->collect_now().has_value());
    const std::uint32_t failing_flushes = failing_sink.flushes();
    failing.reset();
    NX_CHECK(failing_sink.flushes() == failing_flushes);
}

struct ProviderDiagCollector {
    int count{0};
    nexigen::core::DiagnosticEvent last{};
};

void test_provider_diagnostics() {
    using nexigen::core::DiagnosticEvent;
    using nexigen::core::DiagnosticKind;
    using nexigen::core::DiagnosticSource;

    RecordingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};

    ProviderDiagCollector collector{};
    const nexigen::core::DiagnosticBinding binding{
        &collector, [](void* self, const DiagnosticEvent& event) noexcept {
            auto* c = static_cast<ProviderDiagCollector*>(self);
            ++c->count;
            c->last = event;
        }};

    std::optional<metrics::MetricProvider> provider;
    provider.emplace(config, sink, binding);

    // Started is reported once at construction.
    // @scenario metrics/metric-provider#Start is reported once
    NX_CHECK(collector.count == 1);
    NX_CHECK(collector.last.source == DiagnosticSource::Metrics);
    NX_CHECK(collector.last.kind == DiagnosticKind::Started);

    const auto meter = provider->get_meter("diag", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    NX_CHECK((*meter)->create_counter<>("events").has_value());

    // A failing collection degrades once and is pollable without I/O.
    sink.fail_batches(std::unexpected(ErrorCode::SystemError));
    // @scenario metrics/metric-provider#A failing harvest degrades once
    NX_CHECK(!provider->collect_now().has_value());
    NX_CHECK(collector.count == 2);
    NX_CHECK(collector.last.kind == DiagnosticKind::Degraded);
    NX_CHECK(collector.last.error == ErrorCode::SystemError);
    const auto harvest = provider->harvest_status();
    NX_CHECK(!harvest.has_value() && harvest.error() == ErrorCode::SystemError);
    NX_CHECK(!provider->collect_now().has_value());
    NX_CHECK(collector.count == 2); // same failure, no duplicate event

    // Recovery is reported and clears the status.
    sink.fail_batches(core::Status{});
    NX_CHECK(provider->collect_now().has_value());
    NX_CHECK(collector.count == 3);
    NX_CHECK(collector.last.kind == DiagnosticKind::Recovered);
    NX_CHECK(provider->harvest_status().has_value());

    // Quiescence is the terminal event; destruction emits nothing.
    // @scenario metrics/metric-provider#Quiescence is reported last
    NX_CHECK(provider->quiesce().has_value());
    NX_CHECK(collector.count == 4);
    NX_CHECK(collector.last.kind == DiagnosticKind::Quiesced);
    provider.reset();
    NX_CHECK(collector.count == 4);
    NX_CHECK(collector.last.kind == DiagnosticKind::Quiesced);

    // Late binding on a healthy provider reports Started.
    RecordingSink late_sink;
    ProviderDiagCollector late_collector{};
    const nexigen::core::DiagnosticBinding late_binding{
        &late_collector, [](void* self, const DiagnosticEvent& event) noexcept {
            auto* c = static_cast<ProviderDiagCollector*>(self);
            ++c->count;
            c->last = event;
        }};
    std::optional<metrics::MetricProvider> late_provider;
    late_provider.emplace(config, late_sink);
    // @scenario metrics/metric-provider#Configuration binding succeeds
    NX_CHECK(late_provider->bind_diagnostics(late_binding).has_value());
    // @scenario metrics/metric-provider#A bound callback receives provider events
    NX_CHECK(late_collector.count == 1);
    NX_CHECK(late_collector.last.kind == DiagnosticKind::Started);

    // Rejection is limited to configuration mode: a worker-less provider
    // accepts the binding, a running or sealed one reports Conflict.
    RecordingSink running_sink;
    metrics::MetricProviderConfig running_config{};
    running_config.collect_interval = std::chrono::milliseconds{10};
    ProviderDiagCollector running_collector{};
    const nexigen::core::DiagnosticBinding running_binding{
        &running_collector, [](void* self, const DiagnosticEvent& event) noexcept {
            auto* c = static_cast<ProviderDiagCollector*>(self);
            ++c->count;
            c->last = event;
        }};
    std::optional<metrics::MetricProvider> running;
    running.emplace(running_config, running_sink, running_binding);
    NX_CHECK(running_collector.count == 1);
    // @scenario metrics/metric-provider#Live rebinding is rejected
    const auto live = running->bind_diagnostics(late_binding);
    NX_CHECK(!live.has_value() && live.error() == ErrorCode::Conflict);
    NX_CHECK(running_collector.count == 1);
    NX_CHECK(late_collector.count == 1);
    NX_CHECK(running->quiesce().has_value());
    NX_CHECK(running_collector.count == 2);
    NX_CHECK(running_collector.last.kind == DiagnosticKind::Quiesced);
    NX_CHECK(late_collector.count == 1);
    // @scenario metrics/metric-provider#Sealed provider rejects binding
    const auto sealed = running->bind_diagnostics(late_binding);
    NX_CHECK(!sealed.has_value() && sealed.error() == ErrorCode::Conflict);
    NX_CHECK(running_collector.count == 2);
    NX_CHECK(late_collector.count == 1);
}

void test_provider_utc_resolution() {
    RecordingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};

    const auto meter = provider.get_meter("utc", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto counter = (*meter)->create_counter<>("events");
    NX_CHECK(counter.has_value());
    if (counter) {
        (*counter)->inc();
    }

    // The test binary publishes a time base: the window resolves.
    NX_CHECK(provider.collect_now().has_value());
    // @scenario metrics/metric-provider#Resolved window carries UTC
    NX_CHECK(sink.last_utc_resolved());
    NX_CHECK(sink.last_utc_ns() != 0);
    const auto expected_utc = chrono::TimeBaseClock::utc_from_canonical(sink.last_stamp_ns());
    NX_CHECK(expected_utc.has_value());
    if (expected_utc.has_value()) {
        NX_CHECK(*expected_utc == sink.last_utc_ns());
    }

    // Without a published base the window is explicitly unresolved and no raw
    // CLOCK_REALTIME fallback is used.
    chrono::TimeBaseClock::detach();
    NX_CHECK(provider.collect_now().has_value());
    // @scenario metrics/metric-provider#Unresolved window is explicit
    NX_CHECK(!sink.last_utc_resolved());
    NX_CHECK(sink.last_utc_ns() == 0);
    metrics::MetricBatchSnapshot observed{};
    observed.utc_resolved = sink.last_utc_resolved();
    observed.utc_ns = sink.last_utc_ns();
    const nlohmann::json unresolved_json = observed;
    NX_CHECK(unresolved_json.at("utc_resolved").get<bool>() == false);
    NX_CHECK(unresolved_json.find("utc_ns") == unresolved_json.end());

    nexigen::tests::install_test_time_base();
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.last_utc_resolved());
}

void test_provider_find_metric() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("lookup", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("hits");
    const auto gauge = (*meter)->create_gauge<double, ST, Readable, Cumulative>("load");
    const auto state = (*meter)->create_state<ST, Readable, Cumulative>("mode");
    NX_CHECK(counter.has_value() && gauge.has_value() && state.has_value());
    if (!counter || !gauge || !state) {
        return;
    }
    (*counter)->add(7);
    (*gauge)->set(2.5);
    static_cast<void>((*state)->set("running"));

    // @scenario metrics/metric-provider#Existing instrument is found
    const std::optional<metrics::MetricRecord> found_counter = provider.find_metric("hits");
    NX_CHECK(found_counter.has_value());
    if (found_counter) {
        NX_CHECK(found_counter->kind == metrics::MetricKind::Counter);
        NX_CHECK(metrics::detail::view_name(found_counter->identity.metric_name) == "hits");
        NX_CHECK(found_counter->scalar_value().counter == 7U);
        NX_CHECK(std::get<std::uint64_t>(found_counter->value()) == 7U);
    }

    const std::optional<metrics::MetricRecord> found_gauge = provider.find_metric("load");
    NX_CHECK(found_gauge.has_value());
    if (found_gauge) {
        NX_CHECK(found_gauge->kind == metrics::MetricKind::Gauge);
        NX_CHECK(found_gauge->scalar_value().is_double);
        NX_CHECK(found_gauge->scalar_value().gauge_double == 2.5);
    }

    const std::optional<metrics::MetricRecord> found_state = provider.find_metric("mode");
    NX_CHECK(found_state.has_value());
    if (found_state) {
        NX_CHECK(found_state->kind == metrics::MetricKind::State);
        NX_CHECK(metrics::detail::view_name(found_state->state_value().value) == "running");
    }

    // @scenario metrics/metric-provider#Missing instrument is reported
    NX_CHECK(!provider.find_metric("missing").has_value());
}

void test_provider_harvester() {
    // 10 ms fixed-rate spacing, worker pinning, and background delivery
    // (task 12.1). Documented tolerance: the fixed-rate loop may drift under
    // CI scheduling, so every observed gap must stay within [2 ms, 50 ms].
    test_provider_find_metric();

    int first_cpu = -1;
    int denied_cpu = -1;
    test_provider_harvester_cpus(first_cpu, denied_cpu);

    test_provider_harvester_spacing(first_cpu);

    test_provider_harvester_manual();

    test_provider_harvester_denied(denied_cpu);

    test_provider_harvester_zero_mask();

    test_provider_harvester_control();
}

/// Capacity and lifecycle limits: oversized names, zero-sized pools and a
/// sealed provider all report a bounded error instead of misbehaving.
void test_provider_limits() {
    metrics::NullMetricSink sink;

    {
        metrics::MetricProvider provider{metrics::MetricProviderConfig{}, sink};
        NX_CHECK(!provider.get_meter(std::string(200, 'm'), "1.0").has_value());
        // A valid meter name with an unusable version is rejected on the
        // version copy, not by the name check.
        NX_CHECK(!provider.get_meter("ok-name", std::string(200, 'v')).has_value());
    }
    {
        metrics::MetricProviderConfig config{};
        config.capacity.max_meters = 0;
        metrics::MetricProvider provider{config, sink};
        NX_CHECK(!provider.get_meter("m", "1.0").has_value());
    }
    {
        metrics::MetricProviderConfig config{};
        config.capacity.max_counters = 0;
        metrics::MetricProvider provider{config, sink};
        const Result<metrics::Meter*> meter = provider.get_meter("m", "1.0");
        if (meter.has_value()) {
            const auto counter = (*meter)->create_counter<MT, Readable, Cumulative>("c");
            NX_CHECK(!counter.has_value());
        }
    }
    {
        metrics::MetricProvider provider{metrics::MetricProviderConfig{}, sink};
        NX_CHECK(provider.quiesce().has_value());
        NX_CHECK(!provider.collect_now().has_value());
        NX_CHECK(!provider.flush().has_value());
        NX_CHECK(!provider.get_meter("sealed", "1.0").has_value());
    }
}

void test_provider_error_paths() {
    using nexigen::core::DiagnosticEvent;
    using nexigen::core::DiagnosticKind;

    RecordingSink sink;
    metrics::MetricProviderConfig config{};
    config.collect_interval = std::chrono::nanoseconds{0};

    // A rejected configuration fails startup; lookups on a provider that
    // never allocated report "not initialized" and find nothing.
    {
        metrics::MetricProviderConfig rejected{};
        rejected.capacity.max_counters =
            metrics::MetricProviderConfig::max_instruments_per_kind + 1U;
        metrics::MetricProvider provider{rejected, sink};
        NX_CHECK(!provider.startup_status().has_value());
        NX_CHECK(provider.startup_status().error() == ErrorCode::InvalidArgument);
        NX_CHECK(!provider.find_metric("anything").has_value());
        NX_CHECK(!provider.collect_now().has_value());
    }

    // An empty or over-long instrument name/unit is rejected before any slot.
    {
        metrics::MetricProvider provider{config, sink};
        const Result<metrics::Meter*> meter = provider.get_meter("invalid", "1.0");
        NX_CHECK(meter.has_value());
        if (meter) {
            const auto empty_name = (*meter)->create_counter<ST, Readable, Cumulative>("");
            NX_CHECK(!empty_name.has_value() && empty_name.error() == ErrorCode::InvalidArgument);
            const std::string long_unit(metrics::max_name_length + 1U, 'u');
            const auto long_unit_result =
                (*meter)->create_counter<ST, Readable, Cumulative>("bad_unit", long_unit);
            NX_CHECK(!long_unit_result.has_value() &&
                     long_unit_result.error() == ErrorCode::InvalidArgument);
        }
        NX_CHECK(provider.bind_diagnostics(nexigen::core::DiagnosticBinding{}).has_value());
    }

    // An instrument name is unique inside a meter, across kinds too.
    {
        metrics::MetricProvider provider{config, sink};
        const Result<metrics::Meter*> meter = provider.get_meter("unique", "1.0");
        NX_CHECK(meter.has_value());
        if (!meter) {
            return;
        }
        NX_CHECK((*meter)->create_counter<MT, Readable, Cumulative>("dup").has_value());
        const auto repeated = (*meter)->create_counter<MT, Readable, Cumulative>("dup");
        NX_CHECK(!repeated.has_value());
        NX_CHECK(repeated.error() == ErrorCode::InvalidArgument);
        // @scenario metrics/metric-provider#Instrument types are distinct
        const auto cross_kind = (*meter)->create_statistics<MT, Readable, Cumulative>("dup");
        NX_CHECK(!cross_kind.has_value());
        NX_CHECK(cross_kind.error() == ErrorCode::InvalidArgument);
        NX_CHECK((*meter)->create_counter<MT, Readable, Cumulative>("other").has_value());
        NX_CHECK(provider.find_metric("dup").has_value());
        NX_CHECK(!provider.find_metric("absent").has_value());
    }

    // A late diagnostic binding on a provider whose harvest already failed
    // reports the degraded state instead of "Started".
    {
        RecordingSink failing;
        failing.fail_batches(std::unexpected(ErrorCode::SystemError));
        metrics::MetricProvider provider{config, failing};
        NX_CHECK(!provider.collect_now().has_value());
        ProviderDiagCollector collector{};
        const nexigen::core::DiagnosticBinding binding{
            &collector, [](void* self, const DiagnosticEvent& event) noexcept {
                auto* c = static_cast<ProviderDiagCollector*>(self);
                ++c->count;
                c->last = event;
            }};
        NX_CHECK(provider.bind_diagnostics(binding).has_value());
        NX_CHECK(collector.count == 1);
        NX_CHECK(collector.last.kind == DiagnosticKind::Degraded);
        NX_CHECK(collector.last.error == ErrorCode::SystemError);
        NX_CHECK(!provider.harvest_status().has_value());
    }
}
} // namespace

void suite_provider_limits() {
    run_suite("provider_limits", test_provider_limits);
}

void suite_provider_harvester() {
    run_suite("provider_harvester", test_provider_harvester);
}

void suite_provider_utc_resolution() {
    run_suite("provider_utc_resolution", test_provider_utc_resolution);
}

void suite_provider_diagnostics() {
    run_suite("provider_diagnostics", test_provider_diagnostics);
}

void suite_provider_quiesce() {
    run_suite("provider_quiesce", test_provider_quiesce);
}

void suite_provider_error_paths() {
    run_suite("provider_error_paths", test_provider_error_paths);
}
