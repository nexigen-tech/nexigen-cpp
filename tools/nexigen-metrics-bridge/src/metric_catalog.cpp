// nexigen::tools::bridge — fixed catalog, conversion, and self observability.
#include "nexigen/tools/bridge/metric_catalog.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <utility>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/tools/probe/protocol/probe_gap_marker.hpp>
#include <nexigen/metrics/detail/meter_impl.hpp>

namespace nexigen::tools::bridge {

namespace protocol = tools::probe::protocol;

namespace {

template <std::size_t N>
[[nodiscard]] std::string_view fixed_view(const std::array<char, N>& text) noexcept {
    std::size_t n = 0;
    while (n < N && text[n] != '\0') {
        ++n;
    }
    return std::string_view(text.data(), n);
}

template <std::size_t N>
[[nodiscard]] bool copy_fixed(const std::string_view text, std::array<char, N>& out) noexcept {
    if (text.size() >= N) {
        return false;
    }
    out.fill('\0');
    if (!text.empty()) {
        std::memcpy(out.data(), text.data(), text.size());
    }
    return true;
}

template <std::size_t N>
[[nodiscard]] std::string_view protocol_text(const char (&text)[N]) noexcept {
    std::size_t n = 0;
    while (n < N && text[n] != '\0') {
        ++n;
    }
    return std::string_view(text, n);
}

[[nodiscard]] bool copy_metric_name(const std::string_view name, char (&dst)[64]) noexcept {
    if (name.size() > 63U) {
        return false;
    }
    std::memset(dst, 0, sizeof(dst));
    if (!name.empty()) {
        std::memcpy(dst, name.data(), name.size());
    }
    return true;
}

constexpr std::array<CatalogMetricDescriptor, 37> kL1Catalog{{
    {"cpu.usage_percent", "percent", BridgeMetricKind::Statistics, false},
    {"cpu.load1", "1", BridgeMetricKind::Statistics, false},
    {"cpu.load5", "1", BridgeMetricKind::Statistics, false},
    {"cpu.load15", "1", BridgeMetricKind::Statistics, false},
    {"memory.total_bytes", "bytes", BridgeMetricKind::Statistics, false},
    {"memory.available_bytes", "bytes", BridgeMetricKind::Statistics, false},
    {"memory.used_bytes", "bytes", BridgeMetricKind::Statistics, false},
    {"memory.cached_bytes", "bytes", BridgeMetricKind::Statistics, false},
    {"memory.buffers_bytes", "bytes", BridgeMetricKind::Statistics, false},
    {"memory.swap_used_bytes", "bytes", BridgeMetricKind::Statistics, false},
    {"disk.read_bytes", "bytes", BridgeMetricKind::ObservableCounterU64, false},
    {"disk.write_bytes", "bytes", BridgeMetricKind::ObservableCounterU64, false},
    {"net.rx_bytes", "bytes", BridgeMetricKind::ObservableCounterU64, false},
    {"net.tx_bytes", "bytes", BridgeMetricKind::ObservableCounterU64, false},
    {"net.rx_errors", "count", BridgeMetricKind::ObservableCounterU64, false},
    {"net.tx_errors", "count", BridgeMetricKind::ObservableCounterU64, false},
    {"net.rx_dropped", "count", BridgeMetricKind::ObservableCounterU64, false},
    {"net.tx_dropped", "count", BridgeMetricKind::ObservableCounterU64, false},
    {"thermal.max_celsius", "C", BridgeMetricKind::Statistics, false},
    {"power.package_watts", "W", BridgeMetricKind::Statistics, false},
    {"power.battery_percent", "percent", BridgeMetricKind::Statistics, false},
    {"cpu.user_percent", "percent", BridgeMetricKind::Statistics, true},
    {"cpu.system_percent", "percent", BridgeMetricKind::Statistics, true},
    {"cpu.iowait_percent", "percent", BridgeMetricKind::Statistics, true},
    {"cpu.steal_percent", "percent", BridgeMetricKind::Statistics, true},
    {"cpu.time_seconds", "seconds", BridgeMetricKind::ObservableCounterDouble, true},
    {"thermal.temp_celsius", "C", BridgeMetricKind::Statistics, true},
    {"irq.interrupts_total", "count", BridgeMetricKind::ObservableCounterU64, true},
    {"softirq.count_total", "count", BridgeMetricKind::ObservableCounterU64, true},
    {"disk.io_millis", "ms", BridgeMetricKind::Statistics, true},
    {"power.hwmon_watts", "W", BridgeMetricKind::Statistics, true},
    {"power.rapl_energy_uj", "uJ", BridgeMetricKind::ObservableCounterU64, true},
    {"inventory.cpu_count", "1", BridgeMetricKind::Statistics, true},
    {"inventory.disk_count", "1", BridgeMetricKind::Statistics, true},
    {"inventory.net_interface_count", "1", BridgeMetricKind::Statistics, true},
    {"inventory.thermal_zone_count", "1", BridgeMetricKind::Statistics, true},
    {"inventory.power_sensor_count", "1", BridgeMetricKind::Statistics, true},
}};

constexpr const char* kSelfNames[] = {
    "bridge.up",
    "bridge.l1.errors_total",
    "bridge.l1.series_dropped_total",
    "bridge.series.overflow_total",
    "bridge.l2.connected",
    "bridge.l2.gaps_total",
    "bridge.l2.unknown_series_total",
    "bridge.publish.coalesced_total",
    "bridge.publish.dropped_total",
    "bridge.thread_spec_failed_total",
    "bridge.time_base_attached",
    "bridge.time_base_errors_total",
    "bridge.spool.errors_total",
    "bridge.em_report_failures_total",
    "bridge.phm.health_report_errors_total",
    "bridge.phm.checkpoint_errors_total",
    "bridge.spool.appended_total",
    "bridge.spool.replayed_total",
    "bridge.spool.dropped_total",
};
constexpr const char* kSelfSuffixes[] = {
    "up",
    "l1.errors_total",
    "l1.series_dropped_total",
    "series.overflow_total",
    "l2.connected",
    "l2.gaps_total",
    "l2.unknown_series_total",
    "publish.coalesced_total",
    "publish.dropped_total",
    "thread_spec_failed_total",
    "time_base_attached",
    "time_base_errors_total",
    "spool.errors_total",
    "em_report_failures_total",
    "phm.health_report_errors_total",
    "phm.checkpoint_errors_total",
    "spool.appended_total",
    "spool.replayed_total",
    "spool.dropped_total",
};
static_assert(std::size(kSelfNames) == static_cast<std::size_t>(SelfCounterId::Count));
static_assert(std::size(kSelfSuffixes) == static_cast<std::size_t>(SelfCounterId::Count));

} // namespace

std::span<const CatalogMetricDescriptor> l1_catalog() noexcept {
    return kL1Catalog;
}

bool SeriesKey::make(std::string_view source, std::string_view entity, std::string_view cgroup,
                     std::string_view device, std::string_view metric, std::string_view unit,
                     BridgeMetricKind kind, SeriesKey& out) noexcept {
    if (source.empty() || metric.empty()) {
        return false;
    }
    SeriesKey parsed{};
    if (!copy_fixed(source, parsed.source) || !copy_fixed(entity, parsed.entity) ||
        !copy_fixed(cgroup, parsed.cgroup) || !copy_fixed(device, parsed.device) ||
        !copy_fixed(metric, parsed.metric) || !copy_fixed(unit, parsed.unit)) {
        return false;
    }
    parsed.kind = kind;
    out = parsed;
    return true;
}

std::string_view SeriesKey::source_view() const noexcept {
    return fixed_view(source);
}
std::string_view SeriesKey::entity_view() const noexcept {
    return fixed_view(entity);
}
std::string_view SeriesKey::cgroup_view() const noexcept {
    return fixed_view(cgroup);
}
std::string_view SeriesKey::device_view() const noexcept {
    return fixed_view(device);
}
std::string_view SeriesKey::metric_view() const noexcept {
    return fixed_view(metric);
}
std::string_view SeriesKey::unit_view() const noexcept {
    return fixed_view(unit);
}

std::string SeriesKey::to_string() const {
    return "SeriesKey(source=" + std::string(source_view()) +
           ", entity=" + std::string(entity_view()) + ", cgroup=" + std::string(cgroup_view()) +
           ", device=" + std::string(device_view()) + ", metric=" + std::string(metric_view()) +
           ", unit=" + std::string(unit_view()) + ")";
}

bool BridgeSeries::valid(BridgeMetricKind kind) const noexcept {
    switch (kind) {
        case BridgeMetricKind::Statistics:              return statistics != nullptr;
        case BridgeMetricKind::ObservableCounterU64:    return counter_u64 != nullptr;
        case BridgeMetricKind::ObservableCounterDouble: return counter_double != nullptr;
        case BridgeMetricKind::State:                   return state != nullptr;
    }
    return false;
}

std::string_view self_counter_name(SelfCounterId id) noexcept {
    const auto index = static_cast<std::size_t>(id);
    if (index >= std::size(kSelfNames)) {
        return {};
    }
    return kSelfNames[index];
}

std::string_view probe_source_lowercase(protocol::ProbeSourceKind source) noexcept {
    switch (source) {
        case protocol::ProbeSourceKind::Pmu:     return "pmu";
        case protocol::ProbeSourceKind::Resctrl: return "resctrl";
        case protocol::ProbeSourceKind::Ebpf:    return "ebpf";
        case protocol::ProbeSourceKind::Nvme:    return "nvme";
        case protocol::ProbeSourceKind::Gpu:     return "gpu";
    }
    return "pmu";
}

metrics::MetricGapReason map_probe_gap_reason(protocol::ProbeGapReason reason) noexcept {
    switch (reason) {
        case protocol::ProbeGapReason::BufferOverflow:
            return metrics::MetricGapReason::BufferOverflow;
        case protocol::ProbeGapReason::SourceUnavailable:
            return metrics::MetricGapReason::SourceUnavailable;
        case protocol::ProbeGapReason::CounterReset: return metrics::MetricGapReason::CounterReset;
        case protocol::ProbeGapReason::Backpressure: return metrics::MetricGapReason::Backpressure;
        case protocol::ProbeGapReason::Resync:       return metrics::MetricGapReason::Resync;
    }
    return metrics::MetricGapReason::SourceUnavailable;
}

std::optional<ProbeMetricClass>
classify_probe_metric(const protocol::ProbeSeriesLabels& labels) noexcept {
    const std::string_view metric = protocol_text(labels.metric);
    struct Known {
        std::string_view metric;
        BridgeMetricKind kind;
        std::string_view unit;
    };
    static constexpr Known kKnown[] = {
        {"pmu.cycles", BridgeMetricKind::ObservableCounterDouble, "count"},
        {"pmu.instructions", BridgeMetricKind::ObservableCounterDouble, "count"},
        {"pmu.cache_misses", BridgeMetricKind::ObservableCounterDouble, "count"},
        {"pmu.cache_references", BridgeMetricKind::ObservableCounterDouble, "count"},
        {"pmu.branches", BridgeMetricKind::ObservableCounterDouble, "count"},
        {"pmu.branch_misses", BridgeMetricKind::ObservableCounterDouble, "count"},
        {"pmu.bus_cycles", BridgeMetricKind::ObservableCounterDouble, "count"},
        {"pmu.stalled_cycles_frontend", BridgeMetricKind::ObservableCounterDouble, "count"},
        {"pmu.stalled_cycles_backend", BridgeMetricKind::ObservableCounterDouble, "count"},
        {"resctrl.mbm_total_bytes", BridgeMetricKind::ObservableCounterDouble, "bytes"},
        {"resctrl.mbm_local_bytes", BridgeMetricKind::ObservableCounterDouble, "bytes"},
        {"resctrl.llc_occupancy_bytes", BridgeMetricKind::Statistics, "bytes"},
        {"resctrl.mba_percent", BridgeMetricKind::Statistics, "percent"},
        {"ebpf.cpu_seconds", BridgeMetricKind::ObservableCounterDouble, "seconds"},
        {"ebpf.network_bytes", BridgeMetricKind::ObservableCounterDouble, "bytes"},
        {"ebpf.block_bytes", BridgeMetricKind::ObservableCounterDouble, "bytes"},
        {"ebpf.offcpu_seconds", BridgeMetricKind::ObservableCounterDouble, "seconds"},
        {"ebpf.count", BridgeMetricKind::ObservableCounterDouble, "count"},
        {"nvme.read_bytes", BridgeMetricKind::ObservableCounterDouble, "bytes"},
        {"nvme.write_bytes", BridgeMetricKind::ObservableCounterDouble, "bytes"},
        {"nvme.read_commands", BridgeMetricKind::ObservableCounterDouble, "count"},
        {"nvme.write_commands", BridgeMetricKind::ObservableCounterDouble, "count"},
        {"nvme.temperature_celsius", BridgeMetricKind::Statistics, "C"},
        {"nvme.percentage_used", BridgeMetricKind::Statistics, "percent"},
        {"nvme.media_errors", BridgeMetricKind::ObservableCounterDouble, "count"},
        {"nvme.power_on_hours", BridgeMetricKind::ObservableCounterDouble, "hours"},
        {"gpu.utilization_percent", BridgeMetricKind::Statistics, "percent"},
        {"gpu.memory_used_bytes", BridgeMetricKind::Statistics, "bytes"},
        {"gpu.memory_total_bytes", BridgeMetricKind::Statistics, "bytes"},
        {"gpu.temperature_celsius", BridgeMetricKind::Statistics, "C"},
        {"gpu.power_watts", BridgeMetricKind::Statistics, "W"},
        {"gpu.clock_mhz", BridgeMetricKind::Statistics, "MHz"},
    };
    for (const Known& known : kKnown) {
        if (known.metric == metric) {
            return ProbeMetricClass{known.kind, known.unit};
        }
    }
    return std::nullopt;
}

MetricCatalog::MetricCatalog(metrics::Meter* host_meter, metrics::Meter* self_meter,
                             std::uint32_t max_series, bool lifetime_stats, bool detail,
                             std::string self_prefix) noexcept
    : host_meter_(host_meter), self_meter_(self_meter),
      max_series_(std::clamp(max_series, 1U, static_cast<std::uint32_t>(kMaxSeriesCeiling))),
      lifetime_stats_(lifetime_stats), detail_(detail), self_prefix_(std::move(self_prefix)) {
    health_state_text_.fill('\0');
    std::memcpy(health_state_text_.data(), "Ok", 2);
}

core::Status MetricCatalog::register_self_instruments() noexcept {
    if (self_meter_ == nullptr) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    for (std::size_t i = 0; i < std::size(kSelfSuffixes); ++i) {
        const std::string self_name = self_prefix_ + kSelfSuffixes[i];
        auto created =
            self_meter_->create_observable_counter<std::uint64_t,
                                                   metrics::ConcurrencyPolicy::SingleThreaded,
                                                   metrics::AccessPolicy::Readable>(self_name, "1");
        if (!created) {
            return std::unexpected(created.error());
        }
        self_counters_[i] = *created;
        self_values_[i] = 0U;
    }
    const std::string health_state_name = self_prefix_ + "phm.health_state";
    auto state =
        self_meter_
            ->create_state<metrics::ConcurrencyPolicy::SingleThreaded,
                           metrics::AccessPolicy::Readable, metrics::ResetPolicy::Cumulative>(
                health_state_name.c_str(), "1");
    if (!state) {
        return std::unexpected(state.error());
    }
    health_state_ = *state;
    static_cast<void>(health_state_->set("Ok"));
    return {};
}

void MetricCatalog::add_self(SelfCounterId id, std::uint64_t delta) noexcept {
    const auto index = static_cast<std::size_t>(id);
    if (index >= self_values_.size()) {
        return;
    }
    const std::uint64_t current = self_values_[index];
    const std::uint64_t next = (std::numeric_limits<std::uint64_t>::max() - current < delta)
                                   ? std::numeric_limits<std::uint64_t>::max()
                                   : current + delta;
    set_self(id, next);
}

void MetricCatalog::set_self(SelfCounterId id, std::uint64_t value) noexcept {
    const auto index = static_cast<std::size_t>(id);
    if (index >= self_values_.size()) {
        return;
    }
    self_values_[index] = value;
    if (self_counters_[index] != nullptr) {
        self_counters_[index]->observe(value);
    }
}

std::uint64_t MetricCatalog::self_value(SelfCounterId id) const noexcept {
    const auto index = static_cast<std::size_t>(id);
    return index < self_values_.size() ? self_values_[index] : 0U;
}

void MetricCatalog::set_phm_health_state(std::string_view state) noexcept {
    if (state.empty() || state.size() > 31U) {
        return;
    }
    health_state_text_.fill('\0');
    std::memcpy(health_state_text_.data(), state.data(), state.size());
    if (health_state_ != nullptr) {
        static_cast<void>(health_state_->set(state));
    }
}

std::string_view MetricCatalog::phm_health_state() const noexcept {
    return fixed_view(health_state_text_);
}

std::optional<CatalogMetricDescriptor>
MetricCatalog::classify_l1(std::string_view metric) const noexcept {
    for (const CatalogMetricDescriptor& descriptor : kL1Catalog) {
        if (descriptor.metric == metric) {
            if (descriptor.detail_only && !detail_) {
                return std::nullopt;
            }
            return descriptor;
        }
    }
    return std::nullopt;
}

bool MetricCatalog::make_labels(const SeriesKey& key, contracts::MetricLabels& out) const noexcept {
    std::array<contracts::MetricLabels::Entry, 4> entries{};
    std::size_t count = 0;
    if (!key.cgroup_view().empty()) {
        entries[count++] = {"cgroup", key.cgroup_view()};
    }
    if (!key.device_view().empty()) {
        entries[count++] = {"device", key.device_view()};
    }
    if (!key.entity_view().empty()) {
        entries[count++] = {"entity", key.entity_view()};
    }
    entries[count++] = {"source", key.source_view()};
    return contracts::MetricLabels::build(
               std::span<const contracts::MetricLabels::Entry>(entries.data(), count), out)
        .has_value();
}

MetricCatalog::Entry* MetricCatalog::find_entry(const SeriesKey& key) noexcept {
    for (std::uint32_t i = 0; i < entry_count_; ++i) {
        if (entries_[i].key == key) {
            return &entries_[i];
        }
    }
    return nullptr;
}

const MetricCatalog::Entry* MetricCatalog::find_entry(const SeriesKey& key) const noexcept {
    for (std::uint32_t i = 0; i < entry_count_; ++i) {
        if (entries_[i].key == key) {
            return &entries_[i];
        }
    }
    return nullptr;
}

const BridgeSeries* MetricCatalog::find_series(const SeriesKey& key) const noexcept {
    const Entry* entry = find_entry(key);
    return entry == nullptr ? nullptr : &entry->series;
}

bool MetricCatalog::create_lifetime_statistics(const SeriesKey& key,
                                               const contracts::MetricLabels& labels,
                                               BridgeSeries& series) noexcept {
    const std::string_view metric = key.metric_view();
    if (metric.size() + 9U > 63U) {
        add_self(SelfCounterId::L1SeriesDropped);
        return false;
    }
    std::array<char, 64> lifetime_name{};
    std::memcpy(lifetime_name.data(), metric.data(), metric.size());
    std::memcpy(lifetime_name.data() + metric.size(), ".lifetime", 9U);
    auto lifetime = host_meter_->create_statistics<metrics::ConcurrencyPolicy::SingleThreaded,
                                                   metrics::AccessPolicy::Readable,
                                                   metrics::ResetPolicy::Cumulative>(
        std::string_view(lifetime_name.data(), metric.size() + 9U), key.unit_view(), labels);
    if (!lifetime) {
        add_self(SelfCounterId::SeriesOverflow);
        return false;
    }
    series.lifetime = *lifetime;
    return true;
}

bool MetricCatalog::create_series_instruments(const SeriesKey& key,
                                              const contracts::MetricLabels& labels,
                                              BridgeSeries& series) noexcept {
    const std::string_view metric = key.metric_view();
    const std::string_view unit = key.unit_view();
    switch (key.kind) {
        case BridgeMetricKind::Statistics: {
            auto created =
                host_meter_->create_statistics<metrics::ConcurrencyPolicy::SingleThreaded,
                                               metrics::AccessPolicy::Readable,
                                               metrics::ResetPolicy::ResetOnRead>(metric, unit,
                                                                                  labels);
            if (!created) {
                add_self(SelfCounterId::SeriesOverflow);
                return false;
            }
            series.statistics = *created;
            if (lifetime_stats_ && !create_lifetime_statistics(key, labels, series)) {
                return false;
            }
            return true;
        }
        case BridgeMetricKind::ObservableCounterU64: {
            auto created =
                host_meter_->create_observable_counter<std::uint64_t,
                                                       metrics::ConcurrencyPolicy::SingleThreaded,
                                                       metrics::AccessPolicy::Readable>(
                    metric, unit, labels);
            if (!created) {
                add_self(SelfCounterId::SeriesOverflow);
                return false;
            }
            series.counter_u64 = *created;
            return true;
        }
        case BridgeMetricKind::ObservableCounterDouble: {
            auto created =
                host_meter_
                    ->create_observable_counter<double, metrics::ConcurrencyPolicy::SingleThreaded,
                                                metrics::AccessPolicy::Readable>(metric, unit,
                                                                                 labels);
            if (!created) {
                add_self(SelfCounterId::SeriesOverflow);
                return false;
            }
            series.counter_double = *created;
            return true;
        }
        case BridgeMetricKind::State: {
            auto created =
                host_meter_->create_state<metrics::ConcurrencyPolicy::SingleThreaded,
                                          metrics::AccessPolicy::Readable,
                                          metrics::ResetPolicy::Cumulative>(metric, unit, labels);
            if (!created) {
                add_self(SelfCounterId::SeriesOverflow);
                return false;
            }
            series.state = *created;
            return true;
        }
    }
    return false;
}

BridgeSeries* MetricCatalog::ensure_series(const SeriesKey& key) noexcept {
    if (Entry* existing = find_entry(key); existing != nullptr) {
        return &existing->series;
    }
    if (host_meter_ == nullptr || key.metric_view().empty() || key.metric_view().size() > 63U) {
        return nullptr;
    }
    const std::uint32_t needed =
        1U + ((lifetime_stats_ && key.kind == BridgeMetricKind::Statistics) ? 1U : 0U);
    if (entry_count_ >= kMaxSeriesCeiling || series_slots_used_ + needed > max_series_) {
        add_self(SelfCounterId::SeriesOverflow);
        return nullptr;
    }
    contracts::MetricLabels labels{};
    if (!make_labels(key, labels)) {
        return nullptr;
    }
    BridgeSeries series{};
    if (!create_series_instruments(key, labels, series)) {
        return nullptr;
    }
    Entry& entry = entries_[entry_count_++];
    entry.key = key;
    entry.series = series;
    entry.recorded_this_window = false;
    series_slots_used_ += needed;
    return &entry.series;
}

void MetricCatalog::reset_publish_window() noexcept {
    for (std::uint32_t i = 0; i < entry_count_; ++i) {
        entries_[i].recorded_this_window = false;
    }
}

bool MetricCatalog::record_l1(std::string_view source, std::string_view entity,
                              std::string_view device, std::string_view metric,
                              double value) noexcept {
    const std::optional<CatalogMetricDescriptor> descriptor = classify_l1(metric);
    if (!descriptor.has_value()) {
        add_self(SelfCounterId::L1SeriesDropped);
        return false;
    }
    if (!std::isfinite(value)) {
        add_self(SelfCounterId::L1SeriesDropped);
        return false;
    }
    SeriesKey key{};
    if (!SeriesKey::make(source, entity, {}, device, descriptor->metric, descriptor->unit,
                         descriptor->kind, key)) {
        add_self(SelfCounterId::L1SeriesDropped);
        return false;
    }
    if (ensure_series(key) == nullptr) {
        add_self(SelfCounterId::L1SeriesDropped);
        return false;
    }
    Entry* entry = find_entry(key);
    if (entry == nullptr) {
        add_self(SelfCounterId::L1SeriesDropped);
        return false;
    }
    if (entry->recorded_this_window) {
        add_self(SelfCounterId::PublishCoalesced);
    }
    entry->recorded_this_window = true;
    switch (key.kind) {
        case BridgeMetricKind::Statistics:
            entry->series.statistics->record(value);
            if (entry->series.lifetime != nullptr) {
                entry->series.lifetime->record(value);
            }
            break;
        case BridgeMetricKind::ObservableCounterU64: {
            if (value < 0.0 ||
                value > static_cast<double>(std::numeric_limits<std::uint64_t>::max())) {
                add_self(SelfCounterId::PublishDropped);
                return false;
            }
            entry->series.counter_u64->observe(static_cast<std::uint64_t>(value));
            break;
        }
        case BridgeMetricKind::ObservableCounterDouble:
            entry->series.counter_double->observe(value);
            break;
        case BridgeMetricKind::State: return false;
    }
    return true;
}

void MetricCatalog::queue_gap(const SeriesKey& key, metrics::MetricValidity validity,
                              metrics::MetricGapReason reason, std::uint64_t start_ns,
                              std::uint64_t end_ns, std::uint64_t lost_count) noexcept {
    if (pending_gap_count_ >= kMaxPendingGaps) {
        add_self(SelfCounterId::PublishDropped);
        return;
    }
    PendingGap gap{};
    gap.key = key;
    gap.validity = validity;
    gap.reason = reason;
    gap.lost_count = lost_count;
    const bool valid_bounds = end_ns != 0U && start_ns <= end_ns;
    if (valid_bounds) {
        gap.has_bounds = true;
        gap.start_ns = start_ns;
        gap.end_ns = end_ns;
    } else {
        gap.has_bounds = false;
        gap.start_ns = 0U;
        gap.end_ns = 0U;
        gap.reason = reason == metrics::MetricGapReason::SourceUnavailable ||
                             validity == metrics::MetricValidity::Unavailable
                         ? metrics::MetricGapReason::SourceUnavailable
                         : metrics::MetricGapReason::InvalidSample;
    }
    pending_gaps_[pending_gap_count_++] = gap;
}

void MetricCatalog::record_probe_gap(const protocol::ProbeGapMarker& gap) noexcept {
    add_self(SelfCounterId::L2Gaps);
    SeriesKey key{};
    if (!SeriesKey::make("probe", "host", {}, {}, "probe.lifecycle", "state",
                         BridgeMetricKind::State, key)) {
        return;
    }
    const std::uint64_t start =
        gap.start_mono_ns < 0 ? 0U : static_cast<std::uint64_t>(gap.start_mono_ns);
    const std::uint64_t end =
        gap.end_mono_ns < 0 ? 0U : static_cast<std::uint64_t>(gap.end_mono_ns);
    queue_gap(key, metrics::MetricValidity::Gap, map_probe_gap_reason(gap.reason), start, end,
              gap.lost_count);
}

void MetricCatalog::record_probe_health(const protocol::ProbeHealthStatus& health) noexcept {
    auto record_state = [&](std::string_view source, std::string_view metric,
                            std::string_view state) noexcept {
        SeriesKey key{};
        if (!SeriesKey::make(source, "host", {}, {}, metric, "state", BridgeMetricKind::State,
                             key)) {
            return;
        }
        BridgeSeries* series = ensure_series(key);
        if (series == nullptr || series->state == nullptr) {
            return;
        }
        static_cast<void>(series->state->set(state));
        if (Entry* entry = find_entry(key); entry != nullptr) {
            entry->recorded_this_window = true;
        }
    };
    record_state("probe", "probe.lifecycle", protocol::to_string(health.lifecycle));
    for (std::size_t i = 0; i < 5U; ++i) {
        const auto source = static_cast<protocol::ProbeSourceKind>(i);
        record_state(probe_source_lowercase(source), "probe.source.state",
                     protocol::to_string(health.sources[i].state));
    }
}

void MetricCatalog::record_probe_points(Entry& entry, const SeriesKey& key,
                                        const protocol::ProbeSeriesEnvelope& envelope) noexcept {
    const std::uint16_t point_count =
        std::min<std::uint16_t>(envelope.point_count, static_cast<std::uint16_t>(64U));
    for (std::uint16_t point = 0; point < point_count; ++point) {
        const double value = envelope.values[point];
        if (!std::isfinite(value)) {
            add_self(SelfCounterId::PublishDropped);
            continue;
        }
        if (entry.recorded_this_window) {
            add_self(SelfCounterId::PublishCoalesced);
        }
        entry.recorded_this_window = true;
        switch (key.kind) {
            case BridgeMetricKind::Statistics:
                entry.series.statistics->record(value);
                if (entry.series.lifetime != nullptr) {
                    entry.series.lifetime->record(value);
                }
                break;
            case BridgeMetricKind::ObservableCounterDouble:
                entry.series.counter_double->observe(value);
                break;
            case BridgeMetricKind::ObservableCounterU64:
                if (value < 0.0 ||
                    value > static_cast<double>(std::numeric_limits<std::uint64_t>::max())) {
                    add_self(SelfCounterId::PublishDropped);
                } else {
                    entry.series.counter_u64->observe(static_cast<std::uint64_t>(value));
                }
                break;
            case BridgeMetricKind::State: add_self(SelfCounterId::PublishDropped); break;
        }
    }
}

void MetricCatalog::record_probe_gaps(const SeriesKey& key,
                                      const protocol::ProbeSeriesEnvelope& envelope) noexcept {
    const std::uint16_t gap_count =
        std::min<std::uint16_t>(envelope.gap_count, static_cast<std::uint16_t>(8U));
    for (std::uint16_t gap_index = 0; gap_index < gap_count; ++gap_index) {
        const protocol::ProbeGapMarker& marker = envelope.gaps[gap_index];
        add_self(SelfCounterId::L2Gaps);
        const std::uint64_t start =
            marker.start_mono_ns < 0 ? 0U : static_cast<std::uint64_t>(marker.start_mono_ns);
        const std::uint64_t end =
            marker.end_mono_ns < 0 ? 0U : static_cast<std::uint64_t>(marker.end_mono_ns);
        queue_gap(key, metrics::MetricValidity::Gap, map_probe_gap_reason(marker.reason), start,
                  end, marker.lost_count);
    }
}

void MetricCatalog::record_probe_series(const protocol::ProbeSeriesEnvelope& envelope) noexcept {
    const std::optional<ProbeMetricClass> classification = classify_probe_metric(envelope.labels);
    if (!classification.has_value()) {
        add_self(SelfCounterId::L2UnknownSeries);
        return;
    }
    const std::string_view metric = protocol_text(envelope.labels.metric);
    const std::string_view unit_input = protocol_text(envelope.labels.unit);
    const std::string_view unit = unit_input.empty() ? classification->default_unit : unit_input;
    SeriesKey key{};
    if (!SeriesKey::make(
            probe_source_lowercase(envelope.labels.source), protocol_text(envelope.labels.entity),
            protocol_text(envelope.labels.cgroup), protocol_text(envelope.labels.device), metric,
            unit, classification->kind, key)) {
        add_self(SelfCounterId::PublishDropped);
        return;
    }
    if (ensure_series(key) == nullptr) {
        return;
    }
    Entry* const entry = find_entry(key);
    if (entry == nullptr) {
        return;
    }
    record_probe_points(*entry, key, envelope);
    record_probe_gaps(key, envelope);
}

void MetricCatalog::record_probe_batch(const protocol::ProbeBatch& batch) noexcept {
    const std::uint16_t series_count =
        std::min<std::uint16_t>(batch.series_count, static_cast<std::uint16_t>(8U));
    for (std::uint16_t index = 0; index < series_count; ++index) {
        record_probe_series(batch.series[index]);
    }
}

bool MetricCatalog::build_gap_frame(const PendingGap& gap, std::uint64_t fallback_start_ns,
                                    std::uint64_t fallback_end_ns,
                                    metrics::MetricFrame& out) const noexcept {
    contracts::MetricLabels labels{};
    if (!make_labels(gap.key, labels)) {
        return false;
    }
    metrics::MetricRecord record{};
    if (!copy_metric_name("host", record.identity.meter_name) ||
        !copy_metric_name("1", record.identity.meter_version) ||
        !copy_metric_name(gap.key.metric_view(), record.identity.metric_name) ||
        !copy_metric_name(gap.key.unit_view(), record.identity.unit)) {
        return false;
    }
    record.identity.labels = labels;
    record.concurrency = metrics::ConcurrencyPolicy::SingleThreaded;
    record.access = metrics::AccessPolicy::Readable;
    record.reset = gap.key.kind == BridgeMetricKind::Statistics ? metrics::ResetPolicy::ResetOnRead
                                                                : metrics::ResetPolicy::Cumulative;
    switch (gap.key.kind) {
        case BridgeMetricKind::Statistics:
            record.kind = metrics::MetricKind::DescriptiveStatistics;
            break;
        case BridgeMetricKind::ObservableCounterU64:
        case BridgeMetricKind::ObservableCounterDouble:
            record.kind = metrics::MetricKind::ObservableCounter;
            break;
        case BridgeMetricKind::State: record.kind = metrics::MetricKind::State; break;
    }
    record.validity = gap.validity;
    record.gap_reason = gap.reason;
    record.gap_start_ns = gap.has_bounds ? gap.start_ns : fallback_start_ns;
    record.gap_end_ns = gap.has_bounds ? gap.end_ns : fallback_end_ns;
    record.lost_count = gap.lost_count;
    out = metrics::MetricFrame{};
    const std::uint64_t timestamp = record.gap_end_ns == 0U ? fallback_end_ns : record.gap_end_ns;
    out.timestamp_ns = static_cast<std::int64_t>(
        std::min<std::uint64_t>(timestamp, static_cast<std::uint64_t>(INT64_MAX)));
    out.record = record;
    return true;
}

std::string MetricCatalog::to_string() const {
    return "MetricCatalog(entries=" + std::to_string(entry_count_) +
           ", series_slots=" + std::to_string(series_slots_used_) +
           ", max_series=" + std::to_string(max_series_) +
           ", detail=" + (detail_ ? "true" : "false") +
           ", lifetime_stats=" + (lifetime_stats_ ? "true" : "false") + ")";
}

} // namespace nexigen::tools::bridge
