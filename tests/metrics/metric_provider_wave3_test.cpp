// Split from metrics_test.cpp: nexigen::metrics provider wave-3 contract suites.
#include "metric_provider_test_support.hpp"
#include "../support/metrics_config_drafts.hpp"

namespace {

template <class R> [[nodiscard]] bool failed_with(const R& result, ErrorCode code) noexcept {
    return !result.has_value() && result.error() == code;
}

class FullCapturingSink {
public:
    static constexpr std::uint32_t capacity = 8;
    metrics::MetricRecord records[capacity]{};
    std::uint32_t record_count{0};
    std::uint32_t omitted_count{0};
    std::uint32_t batches{0};
    std::uint32_t flushes{0};
    std::thread::id last_thread{};
    core::Status batch_status{};
    core::Status flush_status{};

    core::Status on_event(const metrics::MetricBatchSnapshot& batch) noexcept {
        ++batches;
        record_count = batch.record_count;
        omitted_count = batch.omitted_count;
        const std::uint32_t n = batch.record_count < capacity ? batch.record_count : capacity;
        for (std::uint32_t i = 0; i < n; ++i) {
            if (batch.records != nullptr) {
                records[i] = batch.records[i];
            }
        }
        last_thread = std::this_thread::get_id();
        return batch_status;
    }

    core::Status flush() noexcept {
        ++flushes;
        return flush_status;
    }

    [[nodiscard]] const metrics::MetricRecord* find(std::string_view name) const noexcept {
        const std::uint32_t n = record_count < capacity ? record_count : capacity;
        for (std::uint32_t i = 0; i < n; ++i) {
            if (metrics::detail::view_name(records[i].identity.metric_name) == name) {
                return &records[i];
            }
        }
        return nullptr;
    }
};

class SignalingSink {
public:
    std::atomic<std::uint32_t> batches{0};
    std::atomic<std::uint32_t> flushes{0};
    std::uint32_t last_record_count{0};
    std::thread::id last_thread{};
    cpu_set_t observed_affinity{};
    bool affinity_valid{false};
    core::Status batch_status{};
    core::Status flush_status{};

    core::Status on_event(const metrics::MetricBatchSnapshot& batch) noexcept {
        last_record_count = batch.record_count;
        last_thread = std::this_thread::get_id();
        CPU_ZERO(&observed_affinity);
        affinity_valid = ::sched_getaffinity(0, sizeof(observed_affinity), &observed_affinity) == 0;
        batches.fetch_add(1U, std::memory_order_release);
        cv_.notify_all();
        return batch_status;
    }

    core::Status flush() noexcept {
        flushes.fetch_add(1U, std::memory_order_relaxed);
        return flush_status;
    }

    [[nodiscard]] bool wait_batches(std::uint32_t target) {
        std::unique_lock<std::mutex> lock(mutex_);
        return cv_.wait_for(lock, std::chrono::seconds{5},
                            [&] { return batches.load(std::memory_order_acquire) >= target; });
    }

private:
    std::mutex mutex_{};
    std::condition_variable cv_{};
};

[[nodiscard]] bool same_cpu_set(const cpu_set_t& left, const cpu_set_t& right) noexcept {
    for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
        const auto index = static_cast<std::size_t>(cpu);
        if (CPU_ISSET(index, &left) != CPU_ISSET(index, &right)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::string repo_source_path(const char* relative) {
    const std::string file = __FILE__;
    const auto slash = file.find_last_of('/');
    const std::string directory =
        slash == std::string::npos ? std::string(".") : file.substr(0, slash);
    return directory + "/../.." + relative;
}

[[nodiscard]] std::string read_repo_file(const char* relative) {
    std::ifstream input(repo_source_path(relative), std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

void test_provider_instrument_harvest_contract() {
    FullCapturingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    const auto meter = provider.get_meter("engine", "1.2.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const double bounds[] = {1.0, 2.0};
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("requests", "ms");
    const auto gauge = (*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("level");
    const auto state = (*meter)->create_state<ST, Readable, Cumulative>("phase", "state");
    const auto explicit_h = (*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
        "size", std::span<const double>{bounds}, "bytes");
    const auto exp_h =
        (*meter)->create_exponential_histogram<ST, Readable, Cumulative>("exp", 4, "s");
    NX_CHECK(counter.has_value());
    NX_CHECK(gauge.has_value());
    NX_CHECK(state.has_value());
    NX_CHECK(explicit_h.has_value());
    NX_CHECK(exp_h.has_value());
    if (!counter || !gauge || !state || !explicit_h || !exp_h) {
        return;
    }
    (*counter)->add(3U);
    (*gauge)->set(7);
    static_cast<void>((*state)->set("running"));
    (*explicit_h)->record(2.5);
    (*exp_h)->record(1.5);
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.batches == 1U);
    NX_CHECK(sink.record_count == 5U);

    const metrics::MetricRecord* counter_record = sink.find("requests");
    const metrics::MetricRecord* gauge_record = sink.find("level");
    const metrics::MetricRecord* state_record = sink.find("phase");
    const metrics::MetricRecord* explicit_record = sink.find("size");
    const metrics::MetricRecord* exp_record = sink.find("exp");
    NX_CHECK(counter_record != nullptr);
    NX_CHECK(gauge_record != nullptr);
    NX_CHECK(state_record != nullptr);
    NX_CHECK(explicit_record != nullptr);
    NX_CHECK(exp_record != nullptr);
    if (!counter_record || !gauge_record || !state_record || !explicit_record || !exp_record) {
        return;
    }
    // @scenario metrics/metric-provider#Meter identity is retained
    NX_CHECK(metrics::detail::view_name(counter_record->identity.meter_name) == "engine");
    NX_CHECK(metrics::detail::view_name(counter_record->identity.meter_version) == "1.2.0");
    // @scenario metrics/metric-provider#Counter and gauge creation
    NX_CHECK(counter_record->kind == metrics::MetricKind::Counter);
    NX_CHECK(counter_record->scalar_value().counter == 3U);
    NX_CHECK(gauge_record->kind == metrics::MetricKind::Gauge);
    NX_CHECK(gauge_record->scalar_value().gauge_int == 7);
    // @scenario metrics/metric-provider#State gauge creation
    NX_CHECK(state_record->kind == metrics::MetricKind::State);
    NX_CHECK(metrics::detail::view_name(state_record->state_value().value) == "running");
    // @scenario metrics/metric-provider#Histogram creation parameters
    NX_CHECK(explicit_record->kind == metrics::MetricKind::ExplicitHistogram);
    NX_CHECK(explicit_record->histogram.bucket_count == 3U);
    NX_CHECK(exp_record->kind == metrics::MetricKind::ExponentialHistogram);
    NX_CHECK(exp_record->histogram.configured_scale == 4);
    // @scenario metrics/metric-provider#Unit is declared and stored
    NX_CHECK(metrics::detail::view_name(counter_record->identity.unit) == "ms");
    NX_CHECK(metrics::detail::view_name(gauge_record->identity.unit).empty());
    NX_CHECK(metrics::detail::view_name(state_record->identity.unit) == "state");
}

void test_provider_snapshot_consistency_contract() {
    FullCapturingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    const auto meter = provider.get_meter("snap", "9.9");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("a");
    const auto gauge =
        (*meter)->create_gauge<std::int64_t, MT, metrics::AccessPolicy::WriteOnly, ResetOnRead>(
            "b");
    const auto state = (*meter)->create_state<ST, Readable, ResetOnRead>("c");
    const auto stats = (*meter)->create_statistics<ST, Readable, Cumulative>("d");
    NX_CHECK(counter.has_value());
    NX_CHECK(gauge.has_value());
    NX_CHECK(state.has_value());
    NX_CHECK(stats.has_value());
    if (!counter || !gauge || !state || !stats) {
        return;
    }
    (*counter)->add(5U);
    (*gauge)->set(-4);
    static_cast<void>((*state)->set("ok"));
    (*stats)->record(3.0);
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.batches == 1U);
    NX_CHECK(sink.record_count == 4U);

    const metrics::MetricRecord* a = sink.find("a");
    const metrics::MetricRecord* b = sink.find("b");
    const metrics::MetricRecord* c = sink.find("c");
    const metrics::MetricRecord* d = sink.find("d");
    NX_CHECK(a != nullptr);
    NX_CHECK(b != nullptr);
    NX_CHECK(c != nullptr);
    NX_CHECK(d != nullptr);
    if (!a || !b || !c || !d) {
        return;
    }
    // @scenario metrics/metric-provider#Harvest snapshots are consistent
    NX_CHECK(metrics::detail::view_name(a->identity.meter_name) == "snap");
    NX_CHECK(metrics::detail::view_name(a->identity.meter_version) == "9.9");
    NX_CHECK(metrics::detail::view_name(a->identity.metric_name) == "a");
    NX_CHECK(a->kind == metrics::MetricKind::Counter);
    NX_CHECK(a->concurrency == ST);
    NX_CHECK(a->access == Readable);
    NX_CHECK(a->reset == Cumulative);
    NX_CHECK(a->scalar_value().counter == 5U);
    NX_CHECK(metrics::detail::view_name(b->identity.metric_name) == "b");
    // @scenario metrics/metric-concepts#Write-only recording still succeeds
    NX_CHECK(b->kind == metrics::MetricKind::Gauge);
    NX_CHECK(b->concurrency == MT);
    NX_CHECK(b->access == metrics::AccessPolicy::WriteOnly);
    NX_CHECK(b->reset == ResetOnRead);
    NX_CHECK(b->scalar_value().gauge_int == -4);
    NX_CHECK(metrics::detail::view_name(c->identity.metric_name) == "c");
    NX_CHECK(c->kind == metrics::MetricKind::State);
    NX_CHECK(c->concurrency == ST);
    NX_CHECK(c->access == Readable);
    NX_CHECK(c->reset == ResetOnRead);
    NX_CHECK(metrics::detail::view_name(c->state_value().value) == "ok");
    NX_CHECK(metrics::detail::view_name(d->identity.metric_name) == "d");
    NX_CHECK(d->kind == metrics::MetricKind::DescriptiveStatistics);
    NX_CHECK(d->concurrency == ST);
    NX_CHECK(d->access == Readable);
    NX_CHECK(d->reset == Cumulative);
    NX_CHECK(d->statistics.count == 1U);
    NX_CHECK(d->statistics.mean == 3.0);
}

void test_provider_capacity_exhaustion_contract() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.capacity.max_meters = 1;
    config.capacity.max_counters = 1;
    config.capacity.max_gauges = 1;
    config.capacity.max_states = 1;
    config.capacity.max_statistics = 1;
    config.capacity.max_explicit_histograms = 1;
    config.capacity.max_exponential_histograms = 1;
    metrics::MetricProvider provider{config, sink};
    const auto meter = provider.get_meter("cap", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const double bounds[] = {1.0, 2.0};
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("c");
    const auto gauge = (*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("g");
    const auto state = (*meter)->create_state<ST, Readable, Cumulative>("s");
    const auto stats = (*meter)->create_statistics<ST, Readable, Cumulative>("st");
    const auto explicit_h = (*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
        "eh", std::span<const double>{bounds});
    const auto exp_h = (*meter)->create_exponential_histogram<ST, Readable, Cumulative>("xh", 4);
    NX_CHECK(counter.has_value());
    NX_CHECK(gauge.has_value());
    NX_CHECK(state.has_value());
    NX_CHECK(stats.has_value());
    NX_CHECK(explicit_h.has_value());
    NX_CHECK(exp_h.has_value());
    if (!counter || !gauge || !state || !stats || !explicit_h || !exp_h) {
        return;
    }
    (*counter)->add(42U);
    (*gauge)->set(7);
    static_cast<void>((*state)->set("up"));

    // @scenario metrics/metric-provider#Capacity exhaustion is reported
    NX_CHECK(failed_with((*meter)->create_counter<ST, Readable, Cumulative>("c2"),
                         ErrorCode::BufferFull));
    NX_CHECK(failed_with((*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("g2"),
                         ErrorCode::BufferFull));
    NX_CHECK(
        failed_with((*meter)->create_state<ST, Readable, Cumulative>("s2"), ErrorCode::BufferFull));
    NX_CHECK(failed_with((*meter)->create_statistics<ST, Readable, Cumulative>("st2"),
                         ErrorCode::BufferFull));
    NX_CHECK(failed_with((*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
                             "eh2", std::span<const double>{bounds}),
                         ErrorCode::BufferFull));
    NX_CHECK(failed_with((*meter)->create_exponential_histogram<ST, Readable, Cumulative>("xh2", 4),
                         ErrorCode::BufferFull));
    const auto found_counter = provider.find_metric("c");
    NX_CHECK(found_counter.has_value());
    NX_CHECK(found_counter.has_value() && found_counter->scalar_value().counter == 42U);
    const auto found_gauge = provider.find_metric("g");
    NX_CHECK(found_gauge.has_value());
    NX_CHECK(found_gauge.has_value() && found_gauge->scalar_value().gauge_int == 7);
    const auto found_state = provider.find_metric("s");
    NX_CHECK(found_state.has_value());
    NX_CHECK(found_state.has_value() &&
             metrics::detail::view_name(found_state->state_value().value) == "up");
}

void test_provider_invalid_names_contract() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.capacity.max_meters = 1;
    config.capacity.max_counters = 1;
    metrics::MetricProvider provider{config, sink};
    const std::string long_name(metrics::max_name_length + 1U, 'x');
    // @scenario metrics/metric-provider#Invalid names are rejected
    NX_CHECK(failed_with(provider.get_meter("", "1.0"), ErrorCode::InvalidArgument));
    NX_CHECK(failed_with(provider.get_meter(long_name, "1.0"), ErrorCode::InvalidArgument));
    const auto meter = provider.get_meter("m", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    NX_CHECK(failed_with((*meter)->create_counter<ST, Readable, Cumulative>(""),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_counter<ST, Readable, Cumulative>(long_name),
                         ErrorCode::InvalidArgument));
    NX_CHECK((*meter)->create_counter<ST, Readable, Cumulative>("ok").has_value());
    NX_CHECK(failed_with((*meter)->create_counter<ST, Readable, Cumulative>("ok"),
                         ErrorCode::InvalidArgument));
    NX_CHECK(provider.find_metric("ok").has_value());
}

void test_provider_factory_error_contract() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.capacity.max_counters = 1;
    metrics::MetricProvider provider{config, sink};
    const auto meter = provider.get_meter("factory", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const std::string long_name(metrics::max_name_length + 1U, 'x');
    // @scenario metrics/metric-provider#Factory errors match the concept contract
    NX_CHECK(failed_with((*meter)->create_counter<ST, Readable, Cumulative>(""),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_counter<ST, Readable, Cumulative>(long_name),
                         ErrorCode::InvalidArgument));
    NX_CHECK((*meter)->create_counter<ST, Readable, Cumulative>("ok").has_value());
    NX_CHECK(failed_with((*meter)->create_counter<ST, Readable, Cumulative>("ok"),
                         ErrorCode::InvalidArgument));
    NX_CHECK(!provider.find_metric("").has_value());
    NX_CHECK(!provider.find_metric(long_name).has_value());
    NX_CHECK(provider.find_metric("ok").has_value());
}

void test_provider_invalid_histogram_parameters_contract() {
    FullCapturingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    const auto meter = provider.get_meter("hist", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const double unsorted[] = {2.0, 1.0};
    const double duplicated[] = {1.0, 1.0};
    const double infinite[] = {std::numeric_limits<double>::infinity()};
    const double nan_bounds[] = {std::numeric_limits<double>::quiet_NaN()};
    std::array<double, metrics::detail::max_explicit_bounds + 1U> too_many{};
    for (std::size_t i = 0; i < too_many.size(); ++i) {
        too_many[i] = static_cast<double>(i + 1U);
    }
    // @scenario metrics/metric-provider#Invalid histogram parameters
    NX_CHECK(failed_with((*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
                             "empty", std::span<const double>{}),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
                             "unsorted", std::span<const double>{unsorted}),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
                             "duplicated", std::span<const double>{duplicated}),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
                             "infinite", std::span<const double>{infinite}),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
                             "nan", std::span<const double>{nan_bounds}),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
                             "too-many", std::span<const double>{too_many}),
                         ErrorCode::InvalidArgument));
    NX_CHECK(failed_with((*meter)->create_exponential_histogram<ST, Readable, Cumulative>(
                             "scale-low", std::int32_t{-1}),
                         ErrorCode::InvalidArgument));
    NX_CHECK(
        failed_with((*meter)->create_exponential_histogram<ST, Readable, Cumulative>(
                        "scale-high", metrics::detail::max_exponential_scale + std::int32_t{1}),
                    ErrorCode::InvalidArgument));
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.record_count == 0U);
}

void test_provider_manual_collection_contract() {
    FullCapturingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    const auto meter = provider.get_meter("manual", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("c");
    const auto gauge = (*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("g");
    NX_CHECK(counter.has_value() && gauge.has_value());
    if (!counter || !gauge) {
        return;
    }
    (*counter)->add(4U);
    (*gauge)->set(6);
    const std::thread::id caller = std::this_thread::get_id();
    // @scenario metrics/metric-provider#Manual collection is deterministic
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.batches == 1U);
    NX_CHECK(sink.record_count == 2U);
    NX_CHECK(sink.last_thread == caller);
    const metrics::MetricRecord* c = sink.find("c");
    const metrics::MetricRecord* g = sink.find("g");
    NX_CHECK(c != nullptr && c->scalar_value().counter == 4U);
    NX_CHECK(g != nullptr && g->scalar_value().gauge_int == 6);
}

void test_provider_config_roundtrip_contract() {
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{10'000'000};
    NX_CHECK(config.background_cpus.add(2).has_value());
    NX_CHECK(config.background_cpus.add(70).has_value());
    config.capacity.max_meters = 7;
    config.capacity.max_counters = 9;
    config.publish_unchanged = false;
    const nlohmann::json json = config;
    NX_CHECK(json["collect_interval_ns"] == 10'000'000);
    NX_CHECK(json["background_cpus"].size() == 2U);
    metrics::MetricProviderDraft back{};
    metrics::from_json(json, back);
    // @scenario metrics/metric-provider#Configuration JSON round-trip
    NX_CHECK(back.collect_interval == config.collect_interval);
    NX_CHECK(back.background_cpus == config.background_cpus);
    NX_CHECK(back.capacity.max_meters == config.capacity.max_meters &&
             back.capacity.max_counters == config.capacity.max_counters);
    NX_CHECK(!back.publish_unchanged);
    NX_CHECK(back.to_string() == config.to_string());
}

void test_provider_cpu_above_63_contract() {
    SignalingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{1'000'000};
    NX_CHECK(config.background_cpus.add(70).has_value());
    NX_CHECK(config.background_cpus.contains(70U));
    metrics::MetricProvider provider{config, sink};
    NX_CHECK(sink.wait_batches(1U));
    cpu_set_t allowed{};
    CPU_ZERO(&allowed);
    const bool query_ok = ::sched_getaffinity(0, sizeof(allowed), &allowed) == 0;
    const bool permitted = query_ok && CPU_ISSET(static_cast<std::size_t>(70), &allowed) != 0;
    const auto& report = provider.worker_thread_report();
    // @scenario metrics/metric-provider#CPU above 63 is supported
    NX_CHECK((report.requested() & nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    NX_CHECK((report.applied() & nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U ||
             (report.failed() & nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    if (permitted) {
        NX_CHECK((report.applied() & nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    } else {
        NX_CHECK((report.failed() & nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    }
}

void test_provider_empty_cpu_set_contract() {
    cpu_set_t process_affinity{};
    CPU_ZERO(&process_affinity);
    NX_CHECK(::sched_getaffinity(0, sizeof(process_affinity), &process_affinity) == 0);
    SignalingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{1'000'000};
    metrics::MetricProvider provider{config, sink};
    NX_CHECK(sink.wait_batches(1U));
    // @scenario metrics/metric-provider#Startup status reports success by default
    NX_CHECK(provider.startup_status().has_value());
    // @scenario metrics/metric-provider#Zero mask leaves affinity alone
    const auto& report = provider.worker_thread_report();
    NX_CHECK((report.requested() & nexigen::runtime::ThreadApplyReport::affinity_mask) == 0U);
    NX_CHECK((report.applied() & nexigen::runtime::ThreadApplyReport::affinity_mask) == 0U);
    NX_CHECK(sink.affinity_valid);
    NX_CHECK(same_cpu_set(process_affinity, sink.observed_affinity));
}

void test_provider_disabled_harvesting_contract() {
    SignalingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.background_cpus = nexigen::runtime::CpuSet::from_core_mask(1ULL);
    metrics::MetricProvider provider{config, sink};
    // @scenario metrics/metric-provider#Disabled harvesting applies nothing
    NX_CHECK(provider.startup_status().has_value());
    NX_CHECK(provider.worker_thread_report().requested() == 0U);
    NX_CHECK(provider.worker_thread_report().applied() == 0U);
    NX_CHECK(provider.bind_diagnostics(nexigen::core::DiagnosticBinding{}).has_value());
    NX_CHECK(sink.batches.load(std::memory_order_acquire) == 0U);
}

void test_provider_harvest_status_contract() {
    SignalingSink sink;
    sink.batch_status = std::unexpected(ErrorCode::SystemError);
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{1'000'000};
    metrics::MetricProvider provider{config, sink};
    NX_CHECK(sink.wait_batches(1U));
    const core::Status quiesced = provider.quiesce();
    NX_CHECK(!quiesced.has_value() && quiesced.error() == ErrorCode::SystemError);
    const std::uint32_t batches_sealed = sink.batches.load(std::memory_order_acquire);
    const std::uint32_t flushes_sealed = sink.flushes.load(std::memory_order_acquire);
    // @scenario metrics/metric-provider#Harvest status reflects the last collection
    const core::Status status = provider.harvest_status();
    NX_CHECK(!status.has_value() && status.error() == ErrorCode::SystemError);
    NX_CHECK(sink.batches.load(std::memory_order_acquire) == batches_sealed);
    NX_CHECK(sink.flushes.load(std::memory_order_acquire) == flushes_sealed);
    const core::Status again = provider.harvest_status();
    NX_CHECK(!again.has_value() && again.error() == ErrorCode::SystemError);
    NX_CHECK(sink.batches.load(std::memory_order_acquire) == batches_sealed);
    NX_CHECK(sink.flushes.load(std::memory_order_acquire) == flushes_sealed);
}

void test_provider_status_poll_contract() {
    RecordingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    NX_CHECK(provider.collect_now().has_value());
    const std::uint32_t batches_before = sink.batches();
    const std::uint32_t flushes_before = sink.flushes();
    // @scenario metrics/metric-provider#Status is pollable without I/O
    NX_CHECK(provider.harvest_status().has_value());
    NX_CHECK(sink.batches() == batches_before);
    NX_CHECK(sink.flushes() == flushes_before);
    NX_CHECK(provider.harvest_status().has_value());
    NX_CHECK(sink.batches() == batches_before);
    NX_CHECK(sink.flushes() == flushes_before);
    sink.fail_batches(std::unexpected(ErrorCode::InvalidArgument));
    NX_CHECK(!provider.collect_now().has_value());
    const std::uint32_t failed_batches = sink.batches();
    NX_CHECK(failed_batches == batches_before + 1U);
    const core::Status status = provider.harvest_status();
    NX_CHECK(!status.has_value() && status.error() == ErrorCode::InvalidArgument);
    NX_CHECK(sink.batches() == failed_batches);
    NX_CHECK(sink.flushes() == 0U);
}

void test_provider_unbound_silence_contract() {
    RecordingSink sink;
    sink.fail_batches(std::unexpected(ErrorCode::SystemError));
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    NX_CHECK(!provider.collect_now().has_value());
    // @scenario metrics/metric-provider#Unbound provider stays silent
    NX_CHECK(!provider.harvest_status().has_value());
    NX_CHECK(provider.harvest_status().error() == ErrorCode::SystemError);
    NX_CHECK(sink.batches() == 1U);
}

void test_provider_recovery_contract() {
    using nexigen::core::DiagnosticEvent;
    using nexigen::core::DiagnosticKind;
    RecordingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    ProviderDiagCollector collector{};
    const nexigen::core::DiagnosticBinding binding{
        &collector, [](void* self, const DiagnosticEvent& event) noexcept {
            auto* c = static_cast<ProviderDiagCollector*>(self);
            ++c->count;
            c->last = event;
        }};
    metrics::MetricProvider provider{config, sink, binding};
    NX_CHECK(collector.count == 1);
    sink.fail_batches(std::unexpected(ErrorCode::SystemError));
    NX_CHECK(!provider.collect_now().has_value());
    NX_CHECK(collector.count == 2 && collector.last.kind == DiagnosticKind::Degraded);
    sink.fail_batches(core::Status{});
    // @scenario metrics/metric-provider#Recovery is reported
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(collector.count == 3 && collector.last.kind == DiagnosticKind::Recovered);
    NX_CHECK(provider.harvest_status().has_value());
    sink.fail_batches(std::unexpected(ErrorCode::InvalidArgument));
    NX_CHECK(!provider.collect_now().has_value());
    NX_CHECK(collector.count == 4 && collector.last.kind == DiagnosticKind::Degraded);
    NX_CHECK(collector.last.error == ErrorCode::InvalidArgument);
}

void test_provider_destruction_drain_contract() {
    FullCapturingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{3'600'000'000'000LL};
    std::optional<metrics::MetricProvider> provider;
    provider.emplace(config, sink);
    const auto meter = provider->get_meter("shutdown", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("pending");
    NX_CHECK(counter.has_value());
    if (!counter) {
        return;
    }
    (*counter)->add(5U);
    NX_CHECK(sink.batches == 0U);
    // @scenario metrics/metric-provider#Clean shutdown drains the sink
    provider.reset();
    NX_CHECK(sink.batches == 1U);
    NX_CHECK(sink.flushes == 1U);
    const metrics::MetricRecord* pending = sink.find("pending");
    NX_CHECK(pending != nullptr && pending->scalar_value().counter == 5U);
}

void test_provider_quiesce_destruction_allocation_contract() {
    RecordingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    std::optional<metrics::MetricProvider> provider;
    provider.emplace(config, sink);
    NX_CHECK(provider->quiesce().has_value());
    const std::uint32_t batches = sink.batches();
    const std::uint32_t flushes = sink.flushes();
    const std::size_t armed = g_alloc_used;
    const std::size_t heap_armed = heap_in_use();
    // @scenario metrics/metric-provider#Destruction does not drain twice
    provider.reset();
    NX_CHECK(sink.batches() == batches);
    NX_CHECK(sink.flushes() == flushes);
    NX_CHECK(g_alloc_used == armed);
    NX_CHECK(heap_in_use() <= heap_armed);
}

metrics::Meter* get_meter_after_signal(metrics::MetricProvider& provider, std::atomic<int>& ready,
                                       std::atomic<bool>& go, std::string_view name,
                                       std::string_view version) {
    ready.fetch_add(1, std::memory_order_relaxed);
    while (!go.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    const auto meter = provider.get_meter(name, version);
    return meter.has_value() ? *meter : nullptr;
}

void request_conflict_after_signal(metrics::MetricProvider& provider, std::atomic<int>& ready,
                                   std::atomic<bool>& go, bool& had_value, ErrorCode& error) {
    ready.fetch_add(1, std::memory_order_relaxed);
    while (!go.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    const auto meter = provider.get_meter("shared", "2.0");
    had_value = meter.has_value();
    if (!meter.has_value()) {
        error = meter.error();
    }
}

void test_provider_concurrent_identical_get_meter_contract() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.capacity.max_meters = 1;
    metrics::MetricProvider provider{config, sink};
    std::atomic<int> ready{0};
    std::atomic<bool> go{false};
    metrics::Meter* first = nullptr;
    metrics::Meter* second = nullptr;
    std::jthread one([&] { first = get_meter_after_signal(provider, ready, go, "shared", "1.0"); });
    std::jthread two(
        [&] { second = get_meter_after_signal(provider, ready, go, "shared", "1.0"); });
    while (ready.load() != 2) {
        std::this_thread::yield();
    }
    go.store(true, std::memory_order_release);
    one.join();
    two.join();

    std::atomic<int> ready2{0};
    std::atomic<bool> go2{false};
    bool conflict_had_value = true;
    ErrorCode conflict_error = ErrorCode::Ok;
    metrics::Meter* third = nullptr;
    std::jthread conflict([&] {
        request_conflict_after_signal(provider, ready2, go2, conflict_had_value, conflict_error);
    });
    std::jthread same_again(
        [&] { third = get_meter_after_signal(provider, ready2, go2, "shared", "1.0"); });
    while (ready2.load() != 2) {
        std::this_thread::yield();
    }
    go2.store(true, std::memory_order_release);
    conflict.join();
    same_again.join();

    // @scenario metrics/metric-provider#Concurrent identical get_meter hands out one meter
    NX_CHECK(first != nullptr);
    NX_CHECK(second != nullptr);
    NX_CHECK(first == second);
    NX_CHECK(!conflict_had_value);
    NX_CHECK(conflict_error == ErrorCode::InvalidArgument);
    NX_CHECK(third == first);
    const auto other = provider.get_meter("other", "1.0");
    NX_CHECK(failed_with(other, ErrorCode::BufferFull));
}

void test_change_detection_counts_contract() {
    FullCapturingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.publish_unchanged = false;
    metrics::MetricProvider provider{config, sink};
    const auto meter = provider.get_meter("counts", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const auto a = (*meter)->create_counter<ST, Readable, Cumulative>("a");
    const auto b = (*meter)->create_counter<ST, Readable, Cumulative>("b");
    NX_CHECK(a.has_value() && b.has_value());
    if (!a || !b) {
        return;
    }
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.record_count == 2U && sink.omitted_count == 0U);
    (*a)->add(1U);
    // @scenario metrics/metric-provider#Published and omitted counts are reported
    NX_CHECK(provider.collect_now().has_value());
    NX_CHECK(sink.record_count == 1U);
    NX_CHECK(sink.omitted_count == 1U);
    const metrics::MetricRecord* published = sink.find("a");
    NX_CHECK(published != nullptr && published->scalar_value().counter == 1U);
    NX_CHECK(sink.find("b") == nullptr);
}

void test_provider_link_packaging_contract() {
    const std::string metrics_cmake = read_repo_file("/src/metrics/CMakeLists.txt");
    NX_CHECK(!metrics_cmake.empty());
    const std::string link_marker = "target_link_libraries(nexigen_metrics";
    const auto link_pos = metrics_cmake.find(link_marker);
    NX_CHECK(link_pos != std::string::npos);
    if (link_pos != std::string::npos) {
        const auto link_end = metrics_cmake.find(')', link_pos);
        NX_CHECK(link_end != std::string::npos);
        const std::string link_text = metrics_cmake.substr(
            link_pos, link_end == std::string::npos ? std::string::npos : link_end - link_pos);
        // @scenario metrics/metric-provider#Metrics has no telemetry dependency
        NX_CHECK(link_text.find("nexigen_core") != std::string::npos);
        NX_CHECK(link_text.find("nexigen_chrono") != std::string::npos);
        NX_CHECK(link_text.find("nexigen_logging") == std::string::npos);
        NX_CHECK(link_text.find("nexigen_tracing") == std::string::npos);
        NX_CHECK(link_text.find("nexigen_com") == std::string::npos);
        NX_CHECK(link_text.find("nexigen_app") == std::string::npos);
    }
    const std::string manifest = read_repo_file("/cmake/definitions-support.tsv");
    const auto row_pos = manifest.find("nexigen/metrics/detail/meter_impl.hpp");
    // @scenario metrics/metric-provider#Support header is packaged in both COM modes
    NX_CHECK(row_pos != std::string::npos);
    if (row_pos != std::string::npos) {
        const auto line_end = manifest.find('\n', row_pos);
        const std::string row = manifest.substr(
            row_pos, line_end == std::string::npos ? std::string::npos : line_end - row_pos);
        NX_CHECK(row.find("\tboth\t") != std::string::npos);
    }
    const auto private_pos = metrics_cmake.find("target_sources(nexigen_metrics\n    PRIVATE");
    const auto support_pos = metrics_cmake.find("detail/meter_impl.hpp");
    NX_CHECK(private_pos != std::string::npos && support_pos != std::string::npos &&
             support_pos > private_pos);
}

void test_provider_allocation_shutdown_contract() {
    FullCapturingSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.capacity.max_meters = 1;
    config.capacity.max_counters = 1;
    config.capacity.max_gauges = 1;
    config.capacity.max_states = 1;
    config.capacity.max_statistics = 1;
    config.capacity.max_explicit_histograms = 1;
    config.capacity.max_exponential_histograms = 1;
    std::optional<metrics::MetricProvider> provider;
    provider.emplace(config, sink);
    const std::size_t armed = g_alloc_used;
    const std::size_t heap_armed = heap_in_use();
    const auto meter = provider->get_meter("alloc", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const double bounds[] = {1.0, 2.0};
    const auto counter = (*meter)->create_counter<ST, Readable, Cumulative>("counter");
    const auto gauge = (*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("gauge");
    const auto state = (*meter)->create_state<ST, Readable, Cumulative>("state");
    const auto stats = (*meter)->create_statistics<ST, Readable, Cumulative>("stats");
    const auto explicit_h = (*meter)->create_explicit_histogram<ST, Readable, Cumulative>(
        "explicit", std::span<const double>{bounds});
    const auto exp_h =
        (*meter)->create_exponential_histogram<ST, Readable, Cumulative>("exponential", 4);
    NX_CHECK(counter.has_value());
    NX_CHECK(gauge.has_value());
    NX_CHECK(state.has_value());
    NX_CHECK(stats.has_value());
    NX_CHECK(explicit_h.has_value());
    NX_CHECK(exp_h.has_value());
    if (!counter || !gauge || !state || !stats || !explicit_h || !exp_h) {
        return;
    }
    (*counter)->add(1U);
    (*gauge)->set(2);
    static_cast<void>((*state)->set("ok"));
    (*stats)->record(1.0);
    (*explicit_h)->record(2.0);
    (*exp_h)->record(1.0);
    // @scenario metrics/metric-provider#Provider behavior and allocation contract stay unchanged
    NX_CHECK(provider->collect_now().has_value());
    NX_CHECK(provider->find_metric("counter").has_value());
    NX_CHECK(provider->quiesce().has_value());
    provider.reset();
    NX_CHECK(g_alloc_used == armed);
    NX_CHECK(heap_in_use() <= heap_armed);
}

void test_provider_wave3_contract() {
    test_provider_instrument_harvest_contract();
    test_provider_snapshot_consistency_contract();
    test_provider_capacity_exhaustion_contract();
    test_provider_invalid_names_contract();
    test_provider_factory_error_contract();
    test_provider_invalid_histogram_parameters_contract();
    test_provider_manual_collection_contract();
    test_provider_config_roundtrip_contract();
    test_provider_cpu_above_63_contract();
    test_provider_empty_cpu_set_contract();
    test_provider_disabled_harvesting_contract();
    test_provider_harvest_status_contract();
    test_provider_status_poll_contract();
    test_provider_unbound_silence_contract();
    test_provider_recovery_contract();
    test_provider_destruction_drain_contract();
    test_provider_quiesce_destruction_allocation_contract();
    test_provider_concurrent_identical_get_meter_contract();
    test_change_detection_counts_contract();
    test_provider_link_packaging_contract();
    test_provider_allocation_shutdown_contract();
}
} // namespace

void suite_provider_wave3_contract() {
    run_suite("provider_wave3_contract", test_provider_wave3_contract);
}
