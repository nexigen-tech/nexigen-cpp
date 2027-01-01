// nexigen::tools::bridge — catalog conversion, publish window, gap frames,
// capacity, and self-observability tests.
#include <array>
#include "../../../tests/support/tracing_config_drafts.hpp"
#include "../../../tests/support/com_config_drafts.hpp"
#include "../../../tests/support/logging_config_drafts.hpp"
#include "../../../tests/support/metrics_config_drafts.hpp"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/chrono/boot_identity.hpp>
#include <nexigen/chrono/domain_coefficient.hpp>
#include <nexigen/chrono/lock_state.hpp>
#include <nexigen/chrono/time_base_access.hpp>
#include <nexigen/chrono/time_base_block.hpp>
#include <nexigen/chrono/time_base_clock.hpp>
#include <nexigen/chrono/time_base_status.hpp>
#include <nexigen/chrono/time_domain.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/com/telemetry_spool.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/logging/com_logger.hpp>
#include <nexigen/logging/logger_cold_path.hpp>
#include <nexigen/logging/settings.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>
#include <nexigen/metrics/com_metric_sink_config.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#include <nexigen/phm/health_state.hpp>
#include <nexigen/phm/phm_manifest.hpp>
#include <nexigen/runtime/thread_management_json.hpp>

#include "allocation_trap.hpp"
#include "nexigen/tools/bridge/bridge_cli.hpp"
#include "nexigen/tools/bridge/bridge_config.hpp"
#include "nexigen/tools/bridge/bridge_health.hpp"
#include "nexigen/tools/bridge/bridge_publisher.hpp"
#include "nexigen/tools/bridge/bridge_runtime.hpp"
#include "nexigen/tools/bridge/metric_catalog.hpp"
#include "../src/bridge_runtime_internal.hpp"

namespace nexigen::tools::bridge::test_support {

std::atomic<bool> g_allocation_trap{false};
std::atomic<std::size_t> g_allocation_count{0};

void note_test_allocation() noexcept {
    if (g_allocation_trap.load(std::memory_order_relaxed)) {
        g_allocation_count.fetch_add(1U, std::memory_order_relaxed);
    }
}

void* test_allocate_or_abort(std::size_t size) noexcept {
    void* pointer = std::malloc(size == 0U ? 1U : size);
    if (pointer == nullptr) {
        std::abort();
    }
    return pointer;
}

void arm_allocation_trap() noexcept {
    g_allocation_count.store(0U, std::memory_order_relaxed);
    g_allocation_trap.store(true, std::memory_order_relaxed);
}

std::size_t disarm_allocation_trap() noexcept {
    g_allocation_trap.store(false, std::memory_order_relaxed);
    return g_allocation_count.load(std::memory_order_relaxed);
}

std::size_t allocation_count() noexcept {
    return g_allocation_count.load(std::memory_order_relaxed);
}

} // namespace nexigen::tools::bridge::test_support

void* operator new(std::size_t size) {
    nexigen::tools::bridge::test_support::note_test_allocation();
    return nexigen::tools::bridge::test_support::test_allocate_or_abort(size);
}

void* operator new[](std::size_t size) {
    nexigen::tools::bridge::test_support::note_test_allocation();
    return nexigen::tools::bridge::test_support::test_allocate_or_abort(size);
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    nexigen::tools::bridge::test_support::note_test_allocation();
    return std::malloc(size == 0U ? 1U : size);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    nexigen::tools::bridge::test_support::note_test_allocation();
    return std::malloc(size == 0U ? 1U : size);
}

void* operator new(std::size_t size, std::align_val_t alignment) {
    nexigen::tools::bridge::test_support::note_test_allocation();
    const std::size_t align = static_cast<std::size_t>(alignment);
    void* pointer = nullptr;
    if (::posix_memalign(&pointer, align < sizeof(void*) ? sizeof(void*) : align,
                         size == 0U ? 1U : size) != 0) {
        std::abort();
    }
    return pointer;
}

void* operator new[](std::size_t size, std::align_val_t alignment) {
    return ::operator new(size, alignment);
}

void operator delete(void* pointer) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer) noexcept {
    std::free(pointer);
}
void operator delete(void* pointer, std::size_t) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::size_t) noexcept {
    std::free(pointer);
}
void operator delete(void* pointer, std::align_val_t) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::align_val_t) noexcept {
    std::free(pointer);
}
void operator delete(void* pointer, std::size_t, std::align_val_t) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::size_t, std::align_val_t) noexcept {
    std::free(pointer);
}

namespace bridge = nexigen::tools::bridge;
namespace metrics = nexigen::metrics;
namespace core = nexigen::core;
namespace proto = nexigen::tools::probe::protocol;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
            ++g_failures;                                                                          \
        }                                                                                          \
    } while (false)

class CaptureSink {
public:
    static constexpr std::size_t kCapacity = 4096U;
    std::unique_ptr<metrics::MetricRecord[]> records{
        std::make_unique<metrics::MetricRecord[]>(kCapacity)};
    std::uint32_t count{0U};
    std::uint64_t stamp_ns{0U};
    std::int64_t utc_ns{0};
    bool utc_resolved{false};
    bool fail{false};
    int events{0};

    core::Status on_event(const metrics::MetricBatchSnapshot& batch) noexcept {
        ++events;
        if (fail) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        stamp_ns = batch.stamp.nanoseconds();
        utc_ns = batch.utc_ns;
        utc_resolved = batch.utc_resolved;
        count = 0U;
        if (batch.records == nullptr) {
            return {};
        }
        const std::uint32_t copy = batch.record_count < kCapacity
                                       ? batch.record_count
                                       : static_cast<std::uint32_t>(kCapacity);
        for (std::uint32_t i = 0U; i < copy; ++i) {
            records[i] = batch.records[i];
        }
        count = copy;
        return {};
    }
    core::Status flush() noexcept { return {}; }

    [[nodiscard]] const metrics::MetricRecord* find(std::string_view metric,
                                                    std::string_view source = {}) const {
        for (std::uint32_t i = 0U; i < count; ++i) {
            const metrics::MetricRecord& record = records[i];
            if (std::string_view(record.identity.metric_name) != metric) {
                continue;
            }
            if (source.empty() || label(record.identity.labels, "source") == source) {
                return &record;
            }
        }
        return nullptr;
    }

    [[nodiscard]] static std::string_view label(const nexigen::contracts::MetricLabels& labels,
                                                std::string_view key) {
        for (std::uint8_t i = 0U; i < labels.count; ++i) {
            if (labels.key(i) == key) {
                return labels.value(i);
            }
        }
        return {};
    }
};

struct GapCapture {
    std::array<metrics::MetricFrame, 64U> frames{};
    std::size_t count{0U};
    bool fail{false};
    core::Status publish_batch(std::span<const metrics::MetricFrame> input) noexcept {
        for (const metrics::MetricFrame& frame : input) {
            if (count < frames.size()) {
                frames[count++] = frame;
            }
        }
        if (fail) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        return {};
    }
    static core::Status thunk(void* context, std::span<const metrics::MetricFrame> input) noexcept {
        return static_cast<GapCapture*>(context)->publish_batch(input);
    }
};

bridge::BridgeConfig make_config(std::uint32_t max_series) {
    bridge::BridgeConfig config{};
    config.max_series = max_series;
    config.logger_counters = true;
    config.spool_path.clear();
    return config;
}

template <class Sink> struct ProviderFixture {
    Sink sink{};
    metrics::MetricProvider provider;
    metrics::Meter* host{nullptr};
    metrics::Meter* self{nullptr};
    std::unique_ptr<bridge::BridgePublisher> publisher;

    ProviderFixture(std::uint32_t max_series, std::uint32_t publish_interval_ms, bool lifetime,
                    bool detail, bool register_self = true, std::string self_prefix = "bridge.")
        : provider(*bridge::derive_provider_config(make_config(max_series)), sink) {
        auto host_meter = provider.get_meter("host", "1");
        auto self_meter = provider.get_meter("bridge", "1");
        if (host_meter.has_value() && self_meter.has_value()) {
            host = *host_meter;
            self = *self_meter;
            publisher = std::make_unique<bridge::BridgePublisher>(host, self, max_series,
                                                                  publish_interval_ms, lifetime,
                                                                  detail, std::move(self_prefix));
            if (register_self) {
                static_cast<void>(publisher->register_self_instruments());
            }
        }
    }
};

void publish_ready_time_base(nexigen::chrono::time_base_access::TimeBaseSegment& segment) {
    const auto now = nexigen::chrono::Timestamp::now();
    NX_CHECK(now.has_value());
    if (!now.has_value()) {
        return;
    }
    const std::uint64_t mono = now->nanoseconds();
    nexigen::chrono::TimeBaseBlock block{};
    block.status = nexigen::chrono::TimeBaseStatus::Ready;
    block.boot_token = nexigen::chrono::current_boot_token();
    block.domain_count = 3U;
    block.utc_offset_ns = 0;
    block.rows[0].domain_id = nexigen::chrono::k_monotonic_raw_domain_id;
    block.rows[0].domain_class = nexigen::chrono::TimeDomainClass::SystemClock;
    block.rows[0].lock = nexigen::chrono::LockState::Locked;
    block.rows[0].scale_fwd_q32 = 1ULL << 32U;
    block.rows[0].native_anchor = mono;
    block.rows[0].canonical_anchor_ns = static_cast<std::int64_t>(mono);
    block.rows[0].valid_from_native = mono;
    block.rows[0].valid_to_native = mono + 60'000'000'000ULL;
    block.rows[0].valid_from_canonical = mono;
    block.rows[0].valid_to_canonical = mono + 60'000'000'000ULL;
    block.rows[1].domain_id = nexigen::chrono::k_host_counter_domain_id;
    block.rows[1].domain_class = nexigen::chrono::TimeDomainClass::CycleCounter;
    block.rows[1].lock = nexigen::chrono::LockState::Locked;
    block.rows[1].epoch = 1U;
    block.rows[1].scale_fwd_q32 = 1ULL << 32U;
    block.rows[1].scale_rev_q32 = 1ULL << 32U;
    block.rows[1].flags = nexigen::chrono::DomainCoefficient::has_reverse_bit;
    block.rows[1].native_anchor = mono;
    block.rows[1].canonical_anchor_ns = static_cast<std::int64_t>(mono);
    block.rows[1].valid_from_native = mono;
    block.rows[1].valid_to_native = mono + 60'000'000'000ULL;
    block.rows[1].valid_from_canonical = mono;
    block.rows[1].valid_to_canonical = mono + 60'000'000'000ULL;
    block.rows[2].domain_id = nexigen::chrono::k_realtime_domain_id;
    block.rows[2].domain_class = nexigen::chrono::TimeDomainClass::SystemClock;
    block.rows[2].lock = nexigen::chrono::LockState::Locked;
    block.rows[2].epoch = 1U;
    block.rows[2].native_anchor = mono;
    block.rows[2].canonical_anchor_ns = static_cast<std::int64_t>(mono);
    block.rows[2].scale_fwd_q32 = 1ULL << 32U;
    block.rows[2].scale_rev_q32 = 1ULL << 32U;
    block.rows[2].flags = nexigen::chrono::DomainCoefficient::has_reverse_bit;
    block.rows[2].valid_from_native = mono;
    block.rows[2].valid_to_native = mono + 60'000'000'000ULL;
    block.rows[2].valid_from_canonical = mono;
    block.rows[2].valid_to_canonical = mono + 60'000'000'000ULL;
    nexigen::chrono::time_base_access::TimeBaseWriter{*segment.block()}.publish(block, mono);
}

void test_gauge_window_stats() {
    // clang-format off
    // @scenario tools/nexigen-metrics-bridge#Gauge metric carries current value and window statistics
    // clang-format on
    ProviderFixture<CaptureSink> fixture(16U, 5000U, false, false);
    NX_CHECK(fixture.publisher != nullptr);
    if (fixture.publisher == nullptr) {
        return;
    }
    const std::array<double, 5> samples{10.0, 20.0, 30.0, 40.0, 50.0};
    for (const double value : samples) {
        NX_CHECK(
            fixture.publisher->catalog().record_l1("cpu", "host", {}, "cpu.usage_percent", value));
    }
    NX_CHECK(fixture.publisher->catalog().self_value(bridge::SelfCounterId::PublishCoalesced) ==
             4U);
    NX_CHECK(fixture.publisher->publish_tick(fixture.provider).has_value());
    const metrics::MetricRecord* record = fixture.sink.find("cpu.usage_percent", "cpu");
    NX_CHECK(record != nullptr);
    if (record != nullptr) {
        NX_CHECK(record->kind == metrics::MetricKind::DescriptiveStatistics);
        NX_CHECK(record->reset == metrics::ResetPolicy::ResetOnRead);
        NX_CHECK(std::string_view(record->identity.meter_name) == "host");
        NX_CHECK(std::string_view(record->identity.meter_version) == "1");
        NX_CHECK(std::string_view(record->identity.unit) == "percent");
        NX_CHECK(CaptureSink::label(record->identity.labels, "entity") == "host");
        const auto& stats = record->statistics_value();
        NX_CHECK(stats.count == 5U);
        NX_CHECK(std::fabs(stats.min - 10.0) < 1e-9);
        NX_CHECK(std::fabs(stats.max - 50.0) < 1e-9);
        NX_CHECK(std::fabs(stats.mean - 30.0) < 1e-9);
        NX_CHECK(std::fabs(stats.stddev - std::sqrt(200.0)) < 1e-6);
        NX_CHECK(std::fabs(stats.last_value - 50.0) < 1e-9);
        NX_CHECK(fixture.sink.stamp_ns != 0U);
        NX_CHECK(!fixture.sink.utc_resolved);
    }
    const metrics::MetricRecord* self_state = fixture.sink.find("bridge.phm.health_state");
    NX_CHECK(self_state != nullptr && self_state->kind == metrics::MetricKind::State &&
             std::string_view(self_state->state_value().value) == "Ok");
    NX_CHECK(fixture.sink.find("bridge.up") != nullptr);
    NX_CHECK(fixture.sink.find("bridge.series.overflow_total") != nullptr);
    NX_CHECK(fixture.sink.find("bridge.time_base_errors_total") != nullptr);
    NX_CHECK(fixture.sink.find("bridge.em_report_failures_total") != nullptr);
    NX_CHECK(fixture.sink.find("bridge.phm.health_report_errors_total") != nullptr);
    NX_CHECK(fixture.sink.find("bridge.phm.checkpoint_errors_total") != nullptr);

    // The next window was reset by the harvest.
    NX_CHECK(fixture.publisher->catalog().record_l1("cpu", "host", {}, "cpu.usage_percent", 100.0));
    NX_CHECK(fixture.publisher->catalog().record_l1("cpu", "host", {}, "cpu.usage_percent", 110.0));
    NX_CHECK(fixture.publisher->publish_tick(fixture.provider).has_value());
    const metrics::MetricRecord* next = fixture.sink.find("cpu.usage_percent", "cpu");
    NX_CHECK(next != nullptr && next->statistics_value().count == 2U &&
             std::fabs(next->statistics_value().last_value - 110.0) < 1e-9);
}

void test_lifetime_summary() {
    ProviderFixture<CaptureSink> fixture(16U, 5000U, true, false);
    NX_CHECK(fixture.publisher != nullptr);
    if (fixture.publisher == nullptr) {
        return;
    }
    for (const double value : {1.0, 2.0, 3.0}) {
        NX_CHECK(
            fixture.publisher->catalog().record_l1("cpu", "host", {}, "cpu.usage_percent", value));
    }
    NX_CHECK(fixture.publisher->publish_tick(fixture.provider).has_value());
    const metrics::MetricRecord* window = fixture.sink.find("cpu.usage_percent");
    const metrics::MetricRecord* lifetime = fixture.sink.find("cpu.usage_percent.lifetime");
    NX_CHECK(window != nullptr && lifetime != nullptr);
    if (window != nullptr && lifetime != nullptr) {
        NX_CHECK(window->statistics_value().count == 3U);
        NX_CHECK(lifetime->statistics_value().count == 3U);
        NX_CHECK(lifetime->reset == metrics::ResetPolicy::Cumulative);
        NX_CHECK(std::fabs(lifetime->statistics_value().mean - 2.0) < 1e-9);
    }
    NX_CHECK(fixture.publisher->catalog().record_l1("cpu", "host", {}, "cpu.usage_percent", 5.0));
    NX_CHECK(fixture.publisher->publish_tick(fixture.provider).has_value());
    const metrics::MetricRecord* window2 = fixture.sink.find("cpu.usage_percent");
    const metrics::MetricRecord* lifetime2 = fixture.sink.find("cpu.usage_percent.lifetime");
    NX_CHECK(window2 != nullptr && window2->statistics_value().count == 1U &&
             std::fabs(window2->statistics_value().last_value - 5.0) < 1e-9);
    NX_CHECK(lifetime2 != nullptr && lifetime2->statistics_value().count == 4U &&
             std::fabs(lifetime2->statistics_value().last_value - 5.0) < 1e-9);
    NX_CHECK(fixture.publisher->catalog().series_count() == 2U);
}

void test_budget_overflow() {
    // @scenario tools/nexigen-metrics-bridge#Series budget overflow is bounded
    ProviderFixture<CaptureSink> fixture(2U, 5000U, false, false);
    NX_CHECK(fixture.publisher != nullptr);
    if (fixture.publisher == nullptr) {
        return;
    }
    NX_CHECK(fixture.publisher->catalog().record_l1("cpu", "host", {}, "cpu.usage_percent", 1.0));
    NX_CHECK(
        fixture.publisher->catalog().record_l1("memory", "host", {}, "memory.total_bytes", 2.0));
    NX_CHECK(!fixture.publisher->catalog().record_l1("cpu", "host", {}, "cpu.load1", 3.0));
    NX_CHECK(fixture.publisher->catalog().entry_count() == 2U);
    NX_CHECK(fixture.publisher->catalog().self_value(bridge::SelfCounterId::SeriesOverflow) == 1U);
    // Existing valid series remain intact and recordable.
    NX_CHECK(fixture.publisher->catalog().record_l1("cpu", "host", {}, "cpu.usage_percent", 4.0));
    // Unknown/opt-in detail/overlong keys drop without growing the catalog.
    NX_CHECK(!fixture.publisher->catalog().record_l1("cpu", "host", {}, "unknown.metric", 1.0));
    NX_CHECK(!fixture.publisher->catalog().record_l1("thermal", "host", {}, "thermal.temp_celsius",
                                                     1.0));
    const std::string long_entity(80U, 'e');
    NX_CHECK(
        !fixture.publisher->catalog().record_l1("cpu", long_entity, {}, "cpu.usage_percent", 1.0));
    NX_CHECK(fixture.publisher->catalog().entry_count() == 2U);
    NX_CHECK(fixture.publisher->catalog().self_value(bridge::SelfCounterId::L1SeriesDropped) >= 3U);
    NX_CHECK(fixture.publisher->publish_tick(fixture.provider).has_value());
    NX_CHECK(fixture.sink.find("cpu.usage_percent", "cpu") != nullptr);
}

void validate_probe_counter(const metrics::MetricRecord* counter) {
    NX_CHECK(counter != nullptr);
    if (counter == nullptr) {
        return;
    }
    NX_CHECK(counter->kind == metrics::MetricKind::ObservableCounter);
    NX_CHECK(counter->scalar_value().is_double);
    NX_CHECK(std::fabs(counter->scalar_value().gauge_double - 30.0) < 1e-9);
    NX_CHECK(std::string_view(counter->identity.unit) == "count");
    NX_CHECK(CaptureSink::label(counter->identity.labels, "entity") == "cpu0");
    NX_CHECK(CaptureSink::label(counter->identity.labels, "cgroup") == "cg1");
    NX_CHECK(CaptureSink::label(counter->identity.labels, "device") == "dev0");
}

void check_resync_gap(const GapCapture& gap_capture) {
    NX_CHECK(gap_capture.count == 1U);
    if (gap_capture.count != 1U) {
        return;
    }
    const metrics::MetricFrame& frame = gap_capture.frames[0];
    NX_CHECK(frame.record.validity == metrics::MetricValidity::Gap);
    NX_CHECK(frame.record.gap_reason == metrics::MetricGapReason::Resync);
    NX_CHECK(frame.record.gap_start_ns == 50U && frame.record.gap_end_ns == 150U);
    NX_CHECK(frame.record.lost_count == 4U);
    NX_CHECK(std::string_view(frame.record.identity.metric_name) == "probe.lifecycle");
    NX_CHECK(CaptureSink::label(frame.record.identity.labels, "source") == "probe");
}

void test_probe_conversion_gaps_and_health() {
    // @scenario tools/nexigen-metrics-bridge#Probe batch gaps and unknown metrics are explicit
    // @scenario tools/nexigen-metrics-bridge#Window and gap frames publish on the collector thread
    ProviderFixture<CaptureSink> fixture(16U, 5000U, false, false);
    NX_CHECK(fixture.publisher != nullptr);
    if (fixture.publisher == nullptr) {
        return;
    }
    proto::ProbeBatch batch{};
    batch.schema_version = 1U;
    batch.series_count = 2U;
    batch.batch_seq = 3U;
    proto::ProbeSeriesEnvelope& envelope = batch.series[0];
    envelope.schema_version = 1U;
    envelope.point_count = 3U;
    envelope.gap_count = 1U;
    envelope.labels.source = proto::ProbeSourceKind::Pmu;
    std::strcpy(envelope.labels.entity, "cpu0");
    std::strcpy(envelope.labels.cgroup, "cg1");
    std::strcpy(envelope.labels.device, "dev0");
    std::strcpy(envelope.labels.metric, "pmu.cycles");
    envelope.t_mono_ns[0] = 100;
    envelope.t_mono_ns[1] = 200;
    envelope.t_mono_ns[2] = 300;
    envelope.t_utc_ns[0] = 9'999'999ULL;
    envelope.utc_valid_bits = 7U;
    envelope.values[0] = 10.0;
    envelope.values[1] = 20.0;
    envelope.values[2] = 30.0;
    envelope.gaps[0].start_mono_ns = 150;
    envelope.gaps[0].end_mono_ns = 300;
    envelope.gaps[0].lost_count = 2U;
    envelope.gaps[0].reason = proto::ProbeGapReason::BufferOverflow;
    batch.series[1].schema_version = 1U;
    batch.series[1].point_count = 1U;
    batch.series[1].labels.source = proto::ProbeSourceKind::Gpu;
    std::strcpy(batch.series[1].labels.metric, "unknown.metric");
    batch.series[1].values[0] = 42.0;

    fixture.publisher->catalog().record_probe_batch(batch);
    NX_CHECK(fixture.publisher->catalog().self_value(bridge::SelfCounterId::L2UnknownSeries) == 1U);
    NX_CHECK(fixture.publisher->catalog().self_value(bridge::SelfCounterId::L2Gaps) == 1U);
    NX_CHECK(fixture.publisher->catalog().self_value(bridge::SelfCounterId::PublishCoalesced) ==
             2U);
    NX_CHECK(fixture.publisher->catalog().entry_count() == 1U);

    GapCapture gap_capture{};
    bridge::FrameSink gap_sink{&gap_capture, &GapCapture::thunk};
    NX_CHECK(fixture.publisher->publish_tick(fixture.provider, &gap_sink).has_value());
    validate_probe_counter(fixture.sink.find("pmu.cycles", "pmu"));
    NX_CHECK(gap_capture.count == 1U);
    if (gap_capture.count == 1U) {
        const metrics::MetricFrame& frame = gap_capture.frames[0];
        NX_CHECK(frame.timestamp_ns == 300);
        NX_CHECK(frame.record.validity == metrics::MetricValidity::Gap);
        NX_CHECK(frame.record.gap_reason == metrics::MetricGapReason::BufferOverflow);
        NX_CHECK(frame.record.gap_start_ns == 150U && frame.record.gap_end_ns == 300U);
        NX_CHECK(frame.record.lost_count == 2U);
        NX_CHECK(std::string_view(frame.record.identity.metric_name) == "pmu.cycles");
        NX_CHECK(std::string_view(frame.record.identity.meter_name) == "host");
    }

    // Invalid gap bounds degrade to an explicit bounded gap reason, never wall time.
    proto::ProbeBatch invalid{};
    invalid.series_count = 1U;
    invalid.series[0].point_count = 1U;
    invalid.series[0].gap_count = 1U;
    invalid.series[0].labels.source = proto::ProbeSourceKind::Pmu;
    std::strcpy(invalid.series[0].labels.metric, "pmu.cycles");
    invalid.series[0].values[0] = 31.0;
    invalid.series[0].gaps[0].start_mono_ns = 500;
    invalid.series[0].gaps[0].end_mono_ns = 100;
    invalid.series[0].gaps[0].lost_count = 1U;
    invalid.series[0].gaps[0].reason = proto::ProbeGapReason::BufferOverflow;
    fixture.publisher->catalog().record_probe_batch(invalid);
    gap_capture.count = 0U;
    NX_CHECK(fixture.publisher->publish_tick(fixture.provider, &gap_sink).has_value());
    NX_CHECK(gap_capture.count == 1U);
    if (gap_capture.count == 1U) {
        const metrics::MetricFrame& frame = gap_capture.frames[0];
        NX_CHECK(frame.record.gap_reason == metrics::MetricGapReason::InvalidSample);
        NX_CHECK(frame.record.gap_start_ns <= frame.record.gap_end_ns);
        NX_CHECK(frame.timestamp_ns > 0);
    }

    // Standalone protocol gap markers are surfaced as explicit probe lifecycle gaps.
    proto::ProbeGapMarker standalone{};
    standalone.start_mono_ns = 50;
    standalone.end_mono_ns = 150;
    standalone.lost_count = 4U;
    standalone.reason = proto::ProbeGapReason::Resync;
    fixture.publisher->catalog().record_probe_gap(standalone);
    gap_capture.count = 0U;
    NX_CHECK(fixture.publisher->publish_tick(fixture.provider, &gap_sink).has_value());
    NX_CHECK(gap_capture.count == 1U);
    check_resync_gap(gap_capture);

    // With no gap sink configured, pending gaps are accounted as dropped.
    proto::ProbeGapMarker dropped_gap{};
    dropped_gap.start_mono_ns = 60;
    dropped_gap.end_mono_ns = 160;
    dropped_gap.lost_count = 2U;
    dropped_gap.reason = proto::ProbeGapReason::Resync;
    fixture.publisher->catalog().record_probe_gap(dropped_gap);
    const std::uint64_t dropped_before =
        fixture.publisher->catalog().self_value(bridge::SelfCounterId::PublishDropped);
    NX_CHECK(fixture.publisher->publish_tick(fixture.provider).has_value());
    NX_CHECK(fixture.publisher->catalog().self_value(bridge::SelfCounterId::PublishDropped) >
             dropped_before);

    proto::ProbeHealthStatus health{};
    health.lifecycle = proto::ProbeLifecycleState::Running;
    for (std::size_t i = 0U; i < 5U; ++i) {
        health.sources[i].source = static_cast<proto::ProbeSourceKind>(i);
        health.sources[i].state =
            i == 0U ? proto::ProbeSourceState::Available : proto::ProbeSourceState::Unavailable;
    }
    fixture.publisher->catalog().record_probe_health(health);
    NX_CHECK(fixture.publisher->publish_tick(fixture.provider).has_value());
    const metrics::MetricRecord* lifecycle = fixture.sink.find("probe.lifecycle");
    NX_CHECK(lifecycle != nullptr && lifecycle->kind == metrics::MetricKind::State &&
             std::string_view(lifecycle->state_value().value) == "Running");
    const metrics::MetricRecord* source_state = fixture.sink.find("probe.source.state", "pmu");
    NX_CHECK(source_state != nullptr &&
             std::string_view(source_state->state_value().value) == "Available");
    const metrics::MetricRecord* source_down = fixture.sink.find("probe.source.state", "resctrl");
    NX_CHECK(source_down != nullptr &&
             std::string_view(source_down->state_value().value) == "Unavailable");
}

void test_capacity_and_failure_visibility() {
    // clang-format off
    // @scenario tools/nexigen-metrics-bridge#Exhausted capacity or invalid provider config fails fast
    // @scenario tools/nexigen-metrics-bridge#Sink or provider failures fail startup before publication
    // clang-format on
    {
        const auto base_config = bridge::derive_provider_config(make_config(4U));
        NX_CHECK(base_config.has_value());
        if (!base_config) {
            return;
        }
        metrics::MetricProviderDraft config{};
        config.collect_interval = base_config->collect_interval();
        config.background_cpus = base_config->background_cpus();
        config.capacity = base_config->capacity();
        config.capacity.max_states = 0U;
        config.publish_unchanged = base_config->publish_unchanged();
        CaptureSink sink;
        metrics::MetricProvider provider(*config.build(), sink);
        auto host = provider.get_meter("host", "1");
        auto self = provider.get_meter("bridge", "1");
        NX_CHECK(host.has_value() && self.has_value());
        if (host.has_value() && self.has_value()) {
            bridge::BridgePublisher publisher(*host, *self, 4U, 5000U, false, false);
            const auto registered = publisher.register_self_instruments();
            NX_CHECK(!registered.has_value());
            NX_CHECK(!registered.has_value() && registered.error() == core::ErrorCode::BufferFull);
        }
    }
    {
        bridge::BridgeConfig invalid_config = make_config(4U);
        invalid_config.max_series = 70'000U;
        NX_CHECK(!bridge::derive_provider_config(invalid_config).has_value());
        NX_CHECK(!bridge::validate_provider_config(invalid_config).has_value());
    }
    // @scenario tools/nexigen-metrics-bridge#Harvest or frame publication failure stays visible
    {
        ProviderFixture<CaptureSink> fixture(4U, 5000U, false, false);
        NX_CHECK(fixture.publisher != nullptr);
        if (fixture.publisher == nullptr) {
            return;
        }
        NX_CHECK(
            fixture.publisher->catalog().record_l1("cpu", "host", {}, "cpu.usage_percent", 1.0));
        fixture.sink.fail = true;
        NX_CHECK(!fixture.publisher->publish_tick(fixture.provider).has_value());
        NX_CHECK(fixture.publisher->catalog().self_value(bridge::SelfCounterId::PublishDropped) >=
                 1U);
        fixture.sink.fail = false;
        NX_CHECK(fixture.publisher->publish_tick(fixture.provider).has_value());
        NX_CHECK(fixture.sink.find("bridge.publish.dropped_total") != nullptr);

        proto::ProbeBatch batch{};
        batch.series_count = 1U;
        batch.series[0].point_count = 1U;
        batch.series[0].gap_count = 1U;
        batch.series[0].labels.source = proto::ProbeSourceKind::Pmu;
        std::strcpy(batch.series[0].labels.metric, "pmu.cycles");
        batch.series[0].values[0] = 1.0;
        batch.series[0].gaps[0].start_mono_ns = 10;
        batch.series[0].gaps[0].end_mono_ns = 20;
        batch.series[0].gaps[0].lost_count = 1U;
        fixture.publisher->catalog().record_probe_batch(batch);
        GapCapture capture{};
        bridge::FrameSink sink{&capture, &GapCapture::thunk};
        capture.fail = true;
        NX_CHECK(!fixture.publisher->publish_tick(fixture.provider, &sink).has_value());
        NX_CHECK(fixture.publisher->catalog().self_value(bridge::SelfCounterId::PublishDropped) >=
                 2U);
    }
    // clang-format off
    // @scenario tools/nexigen-metrics-bridge#Provider and sink initialize in order before publication
    // clang-format on
    {
        ProviderFixture<CaptureSink> fixture(8U, 5000U, false, false);
        NX_CHECK(fixture.publisher != nullptr && fixture.host != nullptr &&
                 fixture.self != nullptr);
        if (fixture.publisher != nullptr) {
            NX_CHECK(fixture.publisher->to_string().find("MetricCatalog") != std::string::npos);
            NX_CHECK(fixture.provider.collect_now().has_value());
        }
    }
}

void test_telemetry_config_worker_specs() {
    // @scenario tools/nexigen-metrics-bridge#Default and per-role placement inherit and apply
    // @scenario com/telemetry-spool#Spool config serialization includes worker spec
    nexigen::com::SpoolDraft spool_cfg{};
    spool_cfg.path = "/tmp/nexigen-bridge-spool-test";
    spool_cfg.max_bytes = 4096U;
    NX_CHECK(spool_cfg.worker_thread.set_name("bridge-spool").has_value());
    spool_cfg.worker_thread.set_cpus(nexigen::runtime::CpuSet{});
    const auto cpus = nexigen::runtime::CpuSet::from_cpus(std::array<std::uint32_t, 1>{3U});
    NX_CHECK(cpus.has_value());
    if (cpus.has_value()) {
        spool_cfg.worker_thread.set_cpus(*cpus);
    }
    NX_CHECK(spool_cfg.worker_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::RR, 5)
                 .has_value());
    spool_cfg.worker_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    NX_CHECK(spool_cfg.validate().has_value());
    nlohmann::json spool_json;
    nexigen::com::to_json(spool_json, spool_cfg);
    NX_CHECK(spool_json.contains("worker_thread"));
    nexigen::com::SpoolDraft spool_back{};
    nexigen::com::from_json(spool_json, spool_back);
    NX_CHECK(spool_back.worker_thread == spool_cfg.worker_thread);
    NX_CHECK(spool_back.to_string().find("bridge-spool") != std::string::npos);
    NX_CHECK(std::format("{}", spool_back) == spool_back.to_string());
    nexigen::com::SpoolDraft hostile = spool_cfg;
    nexigen::com::from_json(nlohmann::json{{"worker_thread", nlohmann::json{{"policy", "bad"}}}},
                            hostile);
    NX_CHECK(hostile.worker_thread == spool_cfg.worker_thread);
    NX_CHECK(hostile.path == spool_cfg.path);

    // @scenario logging/com-logger#Logger config serialization includes worker spec
    nexigen::logging::ComLogDraft log_cfg{};
    log_cfg.service_name = "Nexigen/Test/BridgeLoggerCfg";
    NX_CHECK(log_cfg.worker_thread.set_name("bridge-log").has_value());
    NX_CHECK(log_cfg.worker_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 10)
                 .has_value());
    log_cfg.worker_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::BestEffort);
    NX_CHECK(log_cfg.validate().has_value());
    const nlohmann::json log_json = log_cfg;
    NX_CHECK(log_json.contains("worker_thread"));
    nexigen::logging::ComLogDraft log_back{};
    nexigen::logging::from_json(log_json, log_back);
    NX_CHECK(log_back.worker_thread == log_cfg.worker_thread);
    NX_CHECK(log_back.to_string().find("bridge-log") != std::string::npos);
    NX_CHECK(std::format("{}", log_back) == log_back.to_string());
    nexigen::logging::ComLogDraft hostile_log = log_cfg;
    nexigen::logging::from_json(
        nlohmann::json{{"worker_thread", nlohmann::json{{"policy", "bogus"}}}}, hostile_log);
    NX_CHECK(hostile_log.worker_thread == log_cfg.worker_thread);
    NX_CHECK(hostile_log.service_name == log_cfg.service_name);

    // @scenario logging/com-logger#Background pool fills missing worker CPUs
    nexigen::runtime::CpuSet background{};
    static_cast<void>(background.add(2));
    nexigen::logging::ComLogDraft legacy_bg{};
    nexigen::logging::from_json(nlohmann::json{{"worker_thread", {{"name", "bridge-log"}}},
                                               {"background_cpus", nlohmann::json::array({2U})}},
                                legacy_bg);
    NX_CHECK(legacy_bg.worker_thread.name() == "bridge-log");
    NX_CHECK(legacy_bg.worker_thread.cpus() == background);
    nexigen::logging::ComLogDraft explicit_cpu{};
    nexigen::logging::from_json(
        nlohmann::json{
            {"worker_thread", {{"name", "bridge-log"}, {"cpus", nlohmann::json::array({3U})}}},
            {"background_cpus", nlohmann::json::array({2U})}},
        explicit_cpu);
    NX_CHECK(explicit_cpu.worker_thread.cpus() == *cpus);
    const nlohmann::json canonical = explicit_cpu;
    NX_CHECK(canonical.contains("worker_thread"));
    NX_CHECK(!canonical.contains("background_cpus"));

    // @scenario com/telemetry-spool#Worker spec applies before drain and replay
    // @scenario com/telemetry-spool#Empty worker spec preserves inherited behavior
    const std::string spool_path =
        "/tmp/nexigen-bridge-spool-" + std::to_string(static_cast<long>(::getpid()));
    ::unlink(spool_path.c_str());
    nexigen::com::TelemetrySpool spool;
    nexigen::com::SpoolDraft open_cfg{};
    open_cfg.path = spool_path;
    open_cfg.max_bytes = 8192U;
    NX_CHECK(open_cfg.worker_thread.set_name("bridge-spool").has_value());
    const auto open_validated = nexigen::com::make_validated_telemetry_spool_config(open_cfg);
    NX_CHECK(open_validated.has_value());
    if (open_validated.has_value()) {
        // @scenario com/spool-config-api#Internal spool callers migrate compatibly
        NX_CHECK(spool.open(*open_validated).has_value());
    }
    NX_CHECK(spool.is_open());
    NX_CHECK(!spool.worker_spec_failed());
    spool.close();
    ::unlink(spool_path.c_str());

    // @scenario com/telemetry-spool#Invalid or failed worker spec is bounded
    // @scenario logging/com-logger#Invalid or failed worker spec is bounded
    nexigen::runtime::CpuSet impossible{};
    static_cast<void>(impossible.add(1023));
    nexigen::com::SpoolDraft bad_spool{};
    bad_spool.path = spool_path;
    bad_spool.max_bytes = 8192U;
    static_cast<void>(bad_spool.worker_thread.set_name("bridge-spool"));
    bad_spool.worker_thread.set_cpus(impossible);
    bad_spool.worker_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    nexigen::com::TelemetrySpool required_spool;
    NX_CHECK(!required_spool.open(bad_spool).has_value());
    NX_CHECK(!required_spool.is_open());
    bad_spool.worker_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::BestEffort);
    nexigen::com::TelemetrySpool best_spool;
    NX_CHECK(best_spool.open(bad_spool).has_value());
    NX_CHECK(best_spool.is_open());
    NX_CHECK(best_spool.worker_spec_failed());
    best_spool.close();
    ::unlink(spool_path.c_str());

    nexigen::logging::ComLogDraft logger_bad{};
    logger_bad.service_name =
        "Nexigen/Test/BridgeLoggerBad" + std::to_string(static_cast<long>(::getpid()));
    static_cast<void>(logger_bad.worker_thread.set_name("bridge-log"));
    logger_bad.worker_thread.set_cpus(impossible);
    logger_bad.worker_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    nexigen::logging::ComLogger<> required_logger;
    NX_CHECK(!required_logger.initialize(logger_bad).has_value());
    NX_CHECK(!required_logger.writer_started());
    logger_bad.worker_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::BestEffort);
    nexigen::logging::ComLogger<> best_logger;
    NX_CHECK(best_logger.initialize(logger_bad).has_value());
    for (int i = 0; i < 1000 && !best_logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(best_logger.writer_started());
    NX_CHECK((best_logger.writer_thread_report().requested() &
              nexigen::runtime::ThreadApplyReport::affinity_mask) != 0U);
    NX_CHECK(best_logger.writer_thread_report().failed() != 0U);
    static_cast<void>(best_logger.quiesce());

    // @scenario logging/com-logger#Worker spec applies to the logger worker
    nexigen::logging::ComLogDraft logger_good{};
    logger_good.service_name =
        "Nexigen/Test/BridgeLoggerGood" + std::to_string(static_cast<long>(::getpid()));
    static_cast<void>(logger_good.worker_thread.set_name("bridge-log"));
    nexigen::logging::ComLogger<> good_logger;
    NX_CHECK(good_logger.initialize(logger_good).has_value());
    for (int i = 0; i < 1000 && !good_logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(good_logger.writer_started());
    NX_CHECK((good_logger.writer_thread_report().requested() &
              nexigen::runtime::ThreadApplyReport::name_mask) != 0U);
    NX_CHECK((good_logger.writer_thread_report().applied() &
              nexigen::runtime::ThreadApplyReport::name_mask) != 0U);
    static_cast<void>(good_logger.quiesce());
}

void test_time_base_attach_contract() {
    // @scenario tools/nexigen-metrics-bridge#Time base attaches and resolves UTC when available
    // @scenario tools/nexigen-metrics-bridge#Missing or corrupt time base stays monotonic-only
    // @scenario tools/nexigen-metrics-bridge#Provider window stamps use the same time contract
    nexigen::chrono::TimeBaseClock::detach();
    NX_CHECK(!nexigen::chrono::TimeBaseClock::attached());
    const std::string missing =
        "/nexigen-bridge-missing-" + std::to_string(static_cast<long>(::getpid()));
    const core::Status missing_status = nexigen::chrono::TimeBaseClock::attach(missing);
    NX_CHECK(!missing_status.has_value());
    NX_CHECK(!nexigen::chrono::TimeBaseClock::attached());
    const core::Status corrupt_status =
        nexigen::chrono::TimeBaseClock::attach("/nexigen-bridge-corrupt-missing");
    NX_CHECK(!corrupt_status.has_value());
    NX_CHECK(!nexigen::chrono::TimeBaseClock::attached());
    NX_CHECK(!nexigen::chrono::TimeBaseClock::utc_from_canonical(1234).has_value());
    bridge::BridgeConfig empty{};
    empty.time_base_segment.clear();
    NX_CHECK(empty.time_base_segment.empty());
    NX_CHECK(!nexigen::chrono::TimeBaseClock::attached());

    const std::string ready_name =
        "/nexigen-bridge-ready-" + std::to_string(static_cast<long>(::getpid()));
    auto segment = nexigen::chrono::time_base_access::TimeBaseSegment::create(ready_name, 1U);
    NX_CHECK(segment.has_value());
    if (segment.has_value()) {
        publish_ready_time_base(*segment);
        NX_CHECK(nexigen::chrono::TimeBaseClock::attach(ready_name).has_value());
        NX_CHECK(nexigen::chrono::TimeBaseClock::attached());
        const auto now = nexigen::chrono::Timestamp::now();
        NX_CHECK(now.has_value());
        if (now.has_value()) {
            const auto utc = nexigen::chrono::TimeBaseClock::utc_from_canonical(
                static_cast<std::int64_t>(now->nanoseconds()));
            NX_CHECK(utc.has_value());
        }
        {
            ProviderFixture<CaptureSink> utc_fixture(16U, 5000U, false, false);
            NX_CHECK(utc_fixture.publisher != nullptr);
            if (utc_fixture.publisher != nullptr) {
                NX_CHECK(utc_fixture.publisher->catalog().record_l1("cpu", "host", {},
                                                                    "cpu.usage_percent", 12.5));
                NX_CHECK(utc_fixture.publisher->publish_tick(utc_fixture.provider).has_value());
                NX_CHECK(utc_fixture.sink.utc_resolved);
                NX_CHECK(utc_fixture.sink.utc_ns != 0);
            }
        }
        // Reattaching while attached is idempotent and preserves the binding.
        NX_CHECK(nexigen::chrono::TimeBaseClock::attach(ready_name).has_value());
        NX_CHECK(nexigen::chrono::TimeBaseClock::segment_name() == ready_name);
        nexigen::chrono::TimeBaseClock::detach();
        NX_CHECK(!nexigen::chrono::TimeBaseClock::attached());
    }
    nexigen::chrono::TimeBaseClock::detach();
}

void test_phm_health_report_isolation_contract() {
    // @scenario tools/nexigen-metrics-bridge#PHM report failures are isolated
    // @scenario tools/nexigen-metrics-bridge#Degradation and recovery map to health states
    NX_CHECK(nexigen::phm::to_string(nexigen::phm::HealthState::Ok) == "Ok");
    NX_CHECK(nexigen::phm::to_string(nexigen::phm::HealthState::Warning) == "Warning");
    NX_CHECK(nexigen::phm::to_string(nexigen::phm::HealthState::Error) == "Error");
    // Critical exists in the PHM vocabulary but the bridge v1 mapping emitted by
    // the catalog health state is bounded to Ok/Warning/Error.
    bridge::MetricCatalog catalog(nullptr, nullptr, 128U, false, false);
    catalog.set_phm_health_state("Warning");
    NX_CHECK(catalog.phm_health_state() == "Warning");
    catalog.set_phm_health_state("Ok");
    NX_CHECK(catalog.phm_health_state() == "Ok");
    catalog.set_phm_health_state("Error");
    NX_CHECK(catalog.phm_health_state() == "Error");

    // Cumulative error counters must not latch health; live inputs recover to Ok.
    bridge::BridgeHealthInputs inputs{};
    NX_CHECK(bridge::bridge_health_state(inputs) == nexigen::phm::HealthState::Ok);
    inputs.time_base_configured = true;
    inputs.time_base_attached = true;
    inputs.time_base_utc_resolved = true;
    inputs.probe_configured = true;
    inputs.probe_connected = true;
    inputs.spool_configured = true;
    inputs.spool_open = true;
    NX_CHECK(bridge::bridge_health_state(inputs) == nexigen::phm::HealthState::Ok);
    inputs.spool_degraded = true;
    NX_CHECK(bridge::bridge_health_state(inputs) == nexigen::phm::HealthState::Warning);
    inputs.spool_degraded = false;
    NX_CHECK(bridge::bridge_health_state(inputs) == nexigen::phm::HealthState::Ok);
    inputs.publish_error_episode = true;
    NX_CHECK(bridge::bridge_health_state(inputs) == nexigen::phm::HealthState::Warning);
    inputs.publish_error_episode = false;
    NX_CHECK(bridge::bridge_health_state(inputs) == nexigen::phm::HealthState::Ok);
    inputs.l1_degraded = true;
    NX_CHECK(bridge::bridge_health_state(inputs) == nexigen::phm::HealthState::Warning);
    inputs.l1_degraded = false;
    inputs.probe_configured = true;
    inputs.probe_connected = false;
    NX_CHECK(bridge::bridge_health_state(inputs) == nexigen::phm::HealthState::Warning);
    inputs.probe_connected = true;
    inputs.thread_spec_failed = true;
    NX_CHECK(bridge::bridge_health_state(inputs) == nexigen::phm::HealthState::Warning);
    inputs.thread_spec_failed = false;
    inputs.em_report_failures = true;
    NX_CHECK(bridge::bridge_health_state(inputs) == nexigen::phm::HealthState::Warning);
    inputs.em_report_failures = false;
    inputs.time_base_utc_resolved = false;
    NX_CHECK(bridge::bridge_health_state(inputs) == nexigen::phm::HealthState::Warning);
    inputs.time_base_utc_resolved = true;
    NX_CHECK(bridge::bridge_health_state(inputs) == nexigen::phm::HealthState::Ok);

    struct FakePhm {
        bool fail_health{false};
        bool fail_checkpoint{false};
        int health_calls{0};
        int checkpoint_calls{0};
        bool report_health(nexigen::phm::HealthState) noexcept {
            ++health_calls;
            return !fail_health;
        }
        bool report_checkpoint(std::uint32_t) noexcept {
            ++checkpoint_calls;
            return !fail_checkpoint;
        }
    } reporter{};
    bridge::MetricCatalog failure_catalog(nullptr, nullptr, 128U, false, false);
    reporter.fail_health = true;
    NX_CHECK(!bridge::report_bridge_health(reporter, nexigen::phm::HealthState::Warning,
                                           failure_catalog));
    NX_CHECK(reporter.health_calls == 1);
    NX_CHECK(failure_catalog.self_value(bridge::SelfCounterId::PhmHealthReportErrors) == 1U);
    reporter.fail_health = false;
    NX_CHECK(bridge::report_bridge_health(reporter, nexigen::phm::HealthState::Warning,
                                          failure_catalog));
    NX_CHECK(reporter.health_calls == 2);
    NX_CHECK(failure_catalog.self_value(bridge::SelfCounterId::PhmHealthReportErrors) == 1U);
    reporter.fail_checkpoint = true;
    NX_CHECK(!bridge::report_bridge_checkpoint(reporter, 1U, failure_catalog));
    NX_CHECK(reporter.checkpoint_calls == 1);
    NX_CHECK(failure_catalog.self_value(bridge::SelfCounterId::PhmCheckpointErrors) == 1U);
    reporter.fail_checkpoint = false;
    NX_CHECK(bridge::report_bridge_checkpoint(reporter, 1U, failure_catalog));
    NX_CHECK(reporter.checkpoint_calls == 2);
    NX_CHECK(failure_catalog.self_value(bridge::SelfCounterId::PhmCheckpointErrors) == 1U);
}

void test_logging_profile_mapping() {
    // @scenario tools/nexigen-metrics-bridge#Logging profile feeds ComLogger configuration
    const std::string root =
        "/tmp/opencode/nexigen_bridge_profile_" + std::to_string(static_cast<long>(::getpid()));
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::logging::Settings custom_log{};
    custom_log = custom_log.with_options(
        custom_log.options()
            .with_initial_log_level(core::LogLevel::Debug)
            .with_worker_poll_interval_us(250U)
            .with_spam_protection(custom_log.options()
                                      .spam_protection()
                                      .with_enable_repeat_suppression(true)
                                      .with_repeat_suppression_window_ms(500U)
                                      .with_max_messages_per_sec_per_shard(1234U)
                                      .with_bypass_min_level(core::LogLevel::Error)));
    {
        const auto throttle = nexigen::logging::ThrottleConfig::Builder{}
                                  .set_enabled(true)
                                  .set_max_records_per_window(17U)
                                  .set_window_ns(2'000'000ULL)
                                  .build();
        NX_CHECK(throttle.has_value());
        if (!throttle) {
            return;
        }
        auto iceoryx2 = custom_log.sinks().com();
        iceoryx2.throttle = *throttle;
        custom_log = custom_log.with_sinks(custom_log.sinks().with_com(std::move(iceoryx2)));
    }
    nlohmann::json log_doc;
    nexigen::logging::to_json(log_doc, custom_log);
    {
        std::ofstream out(root + "/logging.json", std::ios::binary | std::ios::trunc);
        out << log_doc.dump();
    }
    nexigen::metrics::Settings custom_metrics{};
    {
        auto iceoryx2 = custom_metrics.sinks().com();
        iceoryx2.subscriber_max_buffer_size = 64U;
        custom_metrics =
            custom_metrics.with_sinks(custom_metrics.sinks().with_com(std::move(iceoryx2)));
    }
    nlohmann::json metrics_doc;
    nexigen::metrics::to_json(metrics_doc, custom_metrics);
    {
        std::ofstream out(root + "/metrics.json", std::ios::binary | std::ios::trunc);
        out << metrics_doc.dump();
    }
    nexigen::logging::Settings loaded_log{};
    nexigen::metrics::Settings loaded_metrics{};
    NX_CHECK(nexigen::logging::load_logging_settings(core::SettingsPath{root + "/logging.json"},
                                                     loaded_log)
                 .has_value());
    NX_CHECK(nexigen::metrics::load_metrics_settings(core::SettingsPath{root + "/metrics.json"},
                                                     loaded_metrics)
                 .has_value());
    nexigen::logging::ComLogDraft logger_config{};
    static_cast<void>(nexigen::logging::apply_to(loaded_log, logger_config));
    logger_config.service_name = "Nexigen/Test/BridgeProfileLogger";
    logger_config.app_id = core::AppId::from_literal("BRDG");
    NX_CHECK(logger_config.policy.initial_level == core::LogLevel::Debug);
    NX_CHECK(logger_config.policy.worker_poll_interval_us == 250U);
    NX_CHECK(logger_config.policy.spam_protection.enable_repeat_suppression);
    NX_CHECK(logger_config.policy.spam_protection.repeat_suppression_window_ms == 500U);
    NX_CHECK(logger_config.policy.spam_protection.max_messages_per_sec_per_shard == 1234U);
    NX_CHECK(logger_config.policy.spam_protection.bypass_min_level == core::LogLevel::Error);
    NX_CHECK(logger_config.throttle.enabled);
    NX_CHECK(logger_config.throttle.max_records_per_window == 17U);
    NX_CHECK(logger_config.throttle.window_ns == 2'000'000ULL);
    NX_CHECK(loaded_metrics.sinks().com().subscriber_max_buffer_size == 64U);
    // Malformed JSON leaves diagnostics but still yields a loadable config.
    {
        std::ofstream out(root + "/logging.json", std::ios::binary | std::ios::trunc);
        out << "[]";
    }
    nexigen::logging::Settings diagnosed{};
    NX_CHECK(!nexigen::logging::load_logging_settings(core::SettingsPath{root + "/logging.json"},
                                                      diagnosed)
                  .has_value());
    NX_CHECK(!diagnosed.diagnostics().empty());
    std::filesystem::remove_all(root, error);
}

void test_publish_tick_allocation_free() {
    ProviderFixture<CaptureSink> fixture(16U, 5000U, false, false);
    NX_CHECK(fixture.publisher != nullptr);
    if (fixture.publisher == nullptr) {
        return;
    }
    NX_CHECK(fixture.publisher->catalog().record_l1("cpu", "host", {}, "cpu.usage_percent", 12.5));
    bridge::test_support::arm_allocation_trap();
    const core::Status published = fixture.publisher->publish_tick(fixture.provider);
    const std::size_t allocations = bridge::test_support::disarm_allocation_trap();
    NX_CHECK(published.has_value());
    NX_CHECK(allocations == 0U);
    NX_CHECK(fixture.sink.find("cpu.usage_percent", "cpu") != nullptr);
}

void test_phm_manifest_example() {
    const nlohmann::json document = nlohmann::json::parse(R"json(
    {
      "processes": [
        {
          "name": "metrics_bridge",
          "service_name": "Nexigen/run-1/PHM/BRIDGE",
          "health_service": "Nexigen/run-1/PHM/BRIDGE/health",
          "checkpoints": [1],
          "alive_min_margin_ms": 0,
          "alive_expected_indications": 1,
          "safety_critical": false,
          "recovery_rules": [
            {"action": "RestartProcess", "function_group": ""}
          ]
        }
      ]
    }
    )json",
                                                          nullptr, false);
    NX_CHECK(!document.is_discarded());
    nexigen::phm::PhmManifest manifest{};
    nexigen::phm::from_json(document, manifest);
    std::string error;
    NX_CHECK(nexigen::phm::validate_phm_manifest(manifest, error, "run-1").has_value());
    NX_CHECK(manifest.processes.size() == 1U);
    if (manifest.processes.size() == 1U) {
        const nexigen::phm::SupervisedProcess& process = manifest.processes.front();
        NX_CHECK(process.name == "metrics_bridge");
        NX_CHECK(process.health_service == "Nexigen/run-1/PHM/BRIDGE/health");
        NX_CHECK(!process.expected_uid.has_value());
        NX_CHECK(!process.safety_critical);
        NX_CHECK(process.checkpoints.size() == 1U && process.checkpoints[0] == 1U);
        NX_CHECK(process.alive_expected_indications == 1);
        NX_CHECK(process.recovery_rules.size() == 1U);
        NX_CHECK(process.recovery_rules.size() == 1U &&
                 process.recovery_rules[0].action ==
                     nexigen::contracts::RecoveryAction::RestartProcess);
    }
}

void test_invalid_provider_config_fails_before_startup() {
    bridge::BridgeConfig invalid{};
    invalid.max_series = 70'000U;
    NX_CHECK(bridge::run_bridge_process(invalid, {}) == 1);
}

void test_detail_catalog_wiring() {
    ProviderFixture<CaptureSink> custom_prefix(16U, 5000U, false, false, true, "custom.");
    NX_CHECK(custom_prefix.publisher != nullptr);
    if (custom_prefix.publisher != nullptr) {
        NX_CHECK(custom_prefix.publisher->publish_tick(custom_prefix.provider).has_value());
        NX_CHECK(custom_prefix.sink.find("custom.up") != nullptr);
        NX_CHECK(custom_prefix.sink.find("custom.phm.health_state") != nullptr);
        NX_CHECK(custom_prefix.sink.find("bridge.up") == nullptr);
    }
    ProviderFixture<CaptureSink> fixture(16U, 5000U, false, true);
    NX_CHECK(fixture.publisher != nullptr);
    if (fixture.publisher == nullptr) {
        return;
    }
    NX_CHECK(fixture.publisher->catalog().record_l1("cpu", "cpu0", {}, "cpu.user_percent", 7.5));
    NX_CHECK(fixture.publisher->catalog().record_l1("cpu", "cpu0", {}, "cpu.time_seconds", 12.0));
    NX_CHECK(
        fixture.publisher->catalog().record_l1("cpu", "host", {}, "irq.interrupts_total", 100.0));
    NX_CHECK(fixture.publisher->catalog().record_l1("disk", "host", "sda", "disk.io_millis", 35.0));
    NX_CHECK(fixture.publisher->catalog().record_l1("power", "host", "intel-rapl:0",
                                                    "power.rapl_energy_uj", 123456.0));
    NX_CHECK(fixture.publisher->catalog().record_l1("inventory", "host", {}, "inventory.cpu_count",
                                                    8.0));
    NX_CHECK(fixture.publisher->publish_tick(fixture.provider).has_value());
    const metrics::MetricRecord* user = fixture.sink.find("cpu.user_percent", "cpu");
    NX_CHECK(user != nullptr && user->kind == metrics::MetricKind::DescriptiveStatistics);
    const metrics::MetricRecord* time = fixture.sink.find("cpu.time_seconds", "cpu");
    NX_CHECK(time != nullptr && time->kind == metrics::MetricKind::ObservableCounter);
    const metrics::MetricRecord* irq = fixture.sink.find("irq.interrupts_total", "cpu");
    NX_CHECK(irq != nullptr && irq->kind == metrics::MetricKind::ObservableCounter);
    const metrics::MetricRecord* io = fixture.sink.find("disk.io_millis", "disk");
    NX_CHECK(io != nullptr && io->kind == metrics::MetricKind::DescriptiveStatistics);
    const metrics::MetricRecord* rapl = fixture.sink.find("power.rapl_energy_uj", "power");
    NX_CHECK(rapl != nullptr && rapl->kind == metrics::MetricKind::ObservableCounter);
    const metrics::MetricRecord* inventory = fixture.sink.find("inventory.cpu_count", "inventory");
    NX_CHECK(inventory != nullptr && inventory->kind == metrics::MetricKind::DescriptiveStatistics);
}

void test_bridge_cli_error_paths() {
    const std::string root =
        "/tmp/opencode/nexigen_bridge_cli_" + std::to_string(static_cast<long>(::getpid()));
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    auto run = [](std::initializer_list<const char*> args) {
        std::vector<char*> argv;
        for (const char* arg : args)
            argv.push_back(const_cast<char*>(arg));
        return bridge::run_bridge_cli(static_cast<int>(argv.size()), argv.data());
    };
    NX_CHECK(run({"nexigen-metrics-bridge", "--help"}) == 0);
    NX_CHECK(run({"nexigen-metrics-bridge"}) == 2);
    NX_CHECK(run({"nexigen-metrics-bridge", "--config"}) == 2);
    NX_CHECK(run({"nexigen-metrics-bridge", "--app-id"}) == 2);
    NX_CHECK(run({"nexigen-metrics-bridge", "--telemetry-settings"}) == 2);
    NX_CHECK(run({"nexigen-metrics-bridge", "--bogus"}) == 2);
    NX_CHECK(run({"nexigen-metrics-bridge", "--config", (root + "/missing.json").c_str()}) == 1);
    const std::string invalid = root + "/invalid.json";
    {
        std::ofstream out(invalid);
        out << "{}";
    }
    NX_CHECK(run({"nexigen-metrics-bridge", "--config", invalid.c_str()}) == 1);
    const std::string valid = root + "/bridge.json";
    {
        const nlohmann::json document{{"version", 1},
                                      {"process", "metrics_bridge"},
                                      {"run_id", "run-1"},
                                      {"app_name", "metrics_bridge"},
                                      {"app_id", "BRIDGE"},
                                      {"metrics_service", "Nexigen/run-1/Metrics"},
                                      {"log_service", "Nexigen/run-1/Log"},
                                      {"em_state_service", "Nexigen/run-1/EM/State/metrics_bridge"},
                                      {"phm_checkpoint_service", "Nexigen/run-1/PHM/BRIDGE"},
                                      {"phm_health_service", "Nexigen/run-1/PHM/BRIDGE/health"},
                                      {"probe_socket", ""},
                                      {"probe_token_file", ""},
                                      {"max_series", 128U},
                                      {"sample_interval_ms", 1000U},
                                      {"publish_interval_ms", 4000U},
                                      {"detail", false},
                                      {"lifetime_stats", false},
                                      {"base_families", nlohmann::json::array({"cpu", "memory"})},
                                      {"spool_path", ""},
                                      {"spool_max_bytes", 128ULL},
                                      {"bridge_meter", "bridge"},
                                      {"bridge_meter_version", "1"},
                                      {"bridge_self_series_prefix", "bridge."},
                                      {"logger_counters", true},
                                      {"threads", nlohmann::json::object()},
                                      {"background_cpus", nlohmann::json::array()},
                                      {"cpus", nlohmann::json::array()},
                                      {"allow_rt_priority", false},
                                      {"cpu_quota_us", 0U},
                                      {"cpu_period_us", 0U},
                                      {"memory_limit_mb", 0U},
                                      {"memory_max_mb", 0U},
                                      {"working_dir", ""},
                                      {"time_base_segment", ""},
                                      {"telemetry_settings_path", ""}};
        std::ofstream out(valid);
        out << document.dump();
    }
    NX_CHECK(run({"nexigen-metrics-bridge", "--config", valid.c_str(), "--app-id", "OTHER"}) == 1);
    std::filesystem::remove_all(root, error);
}

void test_runtime_helper_edges() {
    bridge::startup_failure("fixture");
    bridge::startup_warning("fixture");
    bridge::handle_signal(0);
    NX_CHECK(bridge::g_stop_requested != 0);
    static_cast<void>(bridge::inherited_rlimit_as());
    static_cast<void>(bridge::read_cgroup_memory_max());
    bridge::g_stop_requested = 0;
}

} // namespace

int main() {
    test_gauge_window_stats();
    test_lifetime_summary();
    test_budget_overflow();
    test_probe_conversion_gaps_and_health();
    test_capacity_and_failure_visibility();
    test_telemetry_config_worker_specs();
    test_time_base_attach_contract();
    test_phm_health_report_isolation_contract();
    test_logging_profile_mapping();
    test_detail_catalog_wiring();
    test_publish_tick_allocation_free();
    test_phm_manifest_example();
    test_bridge_cli_error_paths();
    test_invalid_provider_config_fails_before_startup();
    test_runtime_helper_edges();
    std::printf("bridge_publisher_test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
