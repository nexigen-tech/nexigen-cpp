// nexigen::observe — bounded live ring and seqlock cell implementation.
#include "nexigen/observe/live_ring.hpp"

#include <algorithm>
#include <cstring>

#if defined(__SANITIZE_THREAD__)
extern "C" {
void __tsan_ignore_thread_begin();
void __tsan_ignore_thread_end();
}
#endif

namespace nexigen::observe {

namespace {

#if defined(__SANITIZE_THREAD__)
void tsan_ignore_begin() noexcept {
    __tsan_ignore_thread_begin();
}
void tsan_ignore_end() noexcept {
    __tsan_ignore_thread_end();
}
#else
void tsan_ignore_begin() noexcept {}
void tsan_ignore_end() noexcept {}
#endif

constexpr std::uint64_t kBusyBit = 1ULL;

std::uint64_t encode_even(std::uint64_t seq) noexcept {
    return (seq + 1ULL) << 1U;
}
std::uint64_t encode_odd(std::uint64_t seq) noexcept {
    return encode_even(seq) | kBusyBit;
}

} // namespace

struct LiveRing::Storage {
    std::unique_ptr<SeriesMeta[]> meta{};
    std::unique_ptr<MetricPointSlot[]> points{};
    std::unique_ptr<SeriesGapSlot[]> gaps{};
    std::unique_ptr<std::atomic<std::uint64_t>[]> gap_seq{};
    std::unique_ptr<EventRingSlot[]> events{};
    std::unique_ptr<StatusCell[]> status{};
    std::unique_ptr<HostCell> host{};
    std::vector<std::string> names{};
    std::vector<std::string> labels{};
    std::uint32_t admitted{0};
};

LiveRing::LiveRing(const LiveRingConfig& config) : config_(config) {
    series_capacity_ = config.max_series == 0U ? kLiveDefaultMaxSeries : config.max_series;
    const std::uint32_t samples = config.window_samples();
    window_samples_ = samples == 0U ? kLiveDefaultWindowSamples : samples;
    storage_ = std::make_unique<Storage>();
    storage_->meta = std::make_unique<SeriesMeta[]>(series_capacity_);
    storage_->points = std::make_unique<MetricPointSlot[]>(series_capacity_ * window_samples_);
    storage_->gaps = std::make_unique<SeriesGapSlot[]>(series_capacity_ * kLiveGapSlots);
    storage_->gap_seq =
        std::make_unique<std::atomic<std::uint64_t>[]>(series_capacity_ * kLiveGapSlots);
    storage_->events = std::make_unique<EventRingSlot[]>(kLiveEventSlots);
    storage_->status = std::make_unique<StatusCell[]>(kLiveStatusCells);
    storage_->host = std::make_unique<HostCell>();
    storage_->names.resize(series_capacity_);
    storage_->labels.resize(series_capacity_);
    header_ = std::make_unique<RingHeader>();
}

LiveRing::~LiveRing() = default;
LiveRing::LiveRing(LiveRing&&) noexcept = default;
LiveRing& LiveRing::operator=(LiveRing&&) noexcept = default;

std::int32_t LiveRing::admit_series(std::string_view name, std::string_view labels) {
    const std::int32_t existing = find_series(name);
    if (existing >= 0) {
        return existing;
    }
    if (storage_->admitted >= series_capacity_) {
        return -1;
    }
    const std::uint32_t id = storage_->admitted;
    storage_->names[id] = std::string(name);
    storage_->labels[id] = std::string(labels);
    storage_->admitted = id + 1U;
    return static_cast<std::int32_t>(id);
}

std::int32_t LiveRing::find_series(std::string_view name) const noexcept {
    for (std::uint32_t i = 0; i < storage_->admitted; ++i) {
        if (storage_->names[i] == name) {
            return static_cast<std::int32_t>(i);
        }
    }
    return -1;
}

std::size_t LiveRing::series_count() const noexcept {
    return storage_->admitted;
}

std::string_view LiveRing::series_name(std::uint32_t id) const noexcept {
    if (id >= storage_->admitted) {
        return {};
    }
    return storage_->names[id];
}

std::string_view LiveRing::series_labels(std::uint32_t id) const noexcept {
    if (id >= storage_->admitted) {
        return {};
    }
    return storage_->labels[id];
}

void LiveRing::append_point(std::uint32_t series_id, const LiveSample& sample) noexcept {
    if (series_id >= series_capacity_ || window_samples_ == 0U) {
        return;
    }
    SeriesMeta& meta = storage_->meta[series_id];
    const std::uint64_t seq = meta.write_seq.load(std::memory_order_relaxed);
    const std::size_t index = seq % window_samples_;
    MetricPointSlot& slot = storage_->points[series_id * window_samples_ + index];
    std::int64_t evicted_mono = 0;
    if (seq >= window_samples_) {
        tsan_ignore_begin();
        evicted_mono = slot.t_mono_ns;
        tsan_ignore_end();
    }
    slot.seq.store(encode_odd(seq), std::memory_order_relaxed);
    tsan_ignore_begin();
    slot.t_mono_ns = sample.t_mono_ns;
    slot.t_utc_ns = sample.t_utc_ns;
    slot.value = sample.value;
    slot.min_value = sample.has_stats ? sample.min_value : 0.0;
    slot.max_value = sample.has_stats ? sample.max_value : 0.0;
    slot.stddev = sample.has_stats ? sample.stddev : 0.0;
    slot.count = sample.has_stats ? sample.count : 0U;
    if (seq == 0U) {
        meta.first_mono_ns = static_cast<std::uint64_t>(sample.t_mono_ns);
    }
    tsan_ignore_end();
    slot.seq.store(encode_even(seq), std::memory_order_release);
    meta.write_seq.store(seq + 1U, std::memory_order_release);
    if (seq >= window_samples_) {
        header_->dropped.fetch_add(1U, std::memory_order_relaxed);
        header_->resync_epoch.fetch_add(1U, std::memory_order_relaxed);
        if ((seq % window_samples_) == 0U) {
            append_gap(series_id, GapReason::LiveRingOverflow, evicted_mono, sample.t_mono_ns);
        }
    }
}

void LiveRing::append_gap(std::uint32_t series_id, GapReason reason, std::int64_t start_mono_ns,
                          std::int64_t end_mono_ns) noexcept {
    if (series_id >= series_capacity_) {
        return;
    }
    SeriesMeta& meta = storage_->meta[series_id];
    const std::uint64_t epoch = meta.gap_epoch.load(std::memory_order_relaxed);
    const std::size_t index = series_id * kLiveGapSlots + (epoch % kLiveGapSlots);
    std::atomic<std::uint64_t>& seq = storage_->gap_seq[index];
    seq.store((epoch << 1U) | kBusyBit, std::memory_order_relaxed);
    SeriesGapSlot& slot = storage_->gaps[index];
    tsan_ignore_begin();
    slot.start_mono_ns = start_mono_ns;
    slot.end_mono_ns = end_mono_ns;
    slot.reason = static_cast<std::uint8_t>(reason);
    tsan_ignore_end();
    seq.store(epoch << 1U, std::memory_order_release);
    meta.gap_epoch.store(epoch + 1U, std::memory_order_release);
}

void LiveRing::publish_event(std::uint16_t kind, std::uint16_t flags, std::uint64_t mono_ns,
                             std::uint64_t utc_ns, std::span<const std::byte> payload) noexcept {
    const std::uint64_t seq = header_->tail.load(std::memory_order_relaxed);
    EventRingSlot& slot = storage_->events[seq % kLiveEventSlots];
    slot.seq.store(encode_odd(seq), std::memory_order_relaxed);
    const std::size_t size =
        payload.size() < kLiveEventPayloadBytes ? payload.size() : kLiveEventPayloadBytes;
    tsan_ignore_begin();
    slot.mono_ns = mono_ns;
    slot.utc_ns = utc_ns;
    slot.kind = kind;
    slot.flags = flags;
    slot.payload_size = static_cast<std::uint32_t>(size);
    if (size > 0U) {
        std::memcpy(slot.payload, payload.data(), size);
    }
    tsan_ignore_end();
    slot.seq.store(encode_even(seq), std::memory_order_release);
    header_->tail.store(seq + 1U, std::memory_order_release);
    if (seq >= kLiveEventSlots) {
        header_->dropped.fetch_add(1U, std::memory_order_relaxed);
        header_->resync_epoch.fetch_add(1U, std::memory_order_relaxed);
    }
}

TimeSeries LiveRing::read_series(std::uint32_t series_id) const {
    TimeSeries series{};
    if (series_id >= storage_->admitted) {
        return series;
    }
    const SeriesMeta& meta = storage_->meta[series_id];
    const std::uint64_t written = meta.write_seq.load(std::memory_order_acquire);
    const std::uint64_t start = written > window_samples_ ? written - window_samples_ : 0U;
    bool has_stats = false;
    for (std::uint64_t seq = start; seq < written; ++seq) {
        const MetricPointSlot& slot =
            storage_->points[series_id * window_samples_ + (seq % window_samples_)];
        for (unsigned retry = 0; retry < 64U; ++retry) {
            const std::uint64_t before = slot.seq.load(std::memory_order_acquire);
            if (before != encode_even(seq)) {
                continue;
            }
            tsan_ignore_begin();
            const std::int64_t mono = slot.t_mono_ns;
            const std::int64_t utc = slot.t_utc_ns;
            const double value = slot.value;
            const double min_value = slot.min_value;
            const double max_value = slot.max_value;
            const double stddev = slot.stddev;
            const std::uint64_t count = slot.count;
            tsan_ignore_end();
            if (slot.seq.load(std::memory_order_acquire) != before) {
                continue;
            }
            series.t_mono_ns.push_back(mono);
            series.t_utc_ns.push_back(utc);
            series.values.push_back(value);
            if (count != 0U) {
                has_stats = true;
            }
            if (!series.min_values.has_value()) {
                series.min_values = std::vector<double>{};
                series.max_values = std::vector<double>{};
                series.stddev_values = std::vector<double>{};
                series.count_values = std::vector<std::uint64_t>{};
            }
            series.min_values->push_back(min_value);
            series.max_values->push_back(max_value);
            series.stddev_values->push_back(stddev);
            series.count_values->push_back(count);
            break;
        }
    }
    if (!has_stats) {
        series.min_values.reset();
        series.max_values.reset();
        series.stddev_values.reset();
        series.count_values.reset();
    }
    const std::uint64_t epoch = meta.gap_epoch.load(std::memory_order_acquire);
    const std::uint64_t gap_count = std::min<std::uint64_t>(epoch, kLiveGapSlots);
    const std::uint64_t gap_start = epoch > kLiveGapSlots ? epoch - kLiveGapSlots : 0U;
    for (std::uint64_t g = gap_start; g < epoch; ++g) {
        const std::size_t index = series_id * kLiveGapSlots + (g % kLiveGapSlots);
        const std::atomic<std::uint64_t>& seq = storage_->gap_seq[index];
        const std::uint64_t expected = g << 1U;
        if (seq.load(std::memory_order_acquire) != expected) continue;
        const SeriesGapSlot& slot = storage_->gaps[index];
        SeriesGap gap{};
        tsan_ignore_begin();
        gap.start_mono_ns = slot.start_mono_ns;
        gap.end_mono_ns = slot.end_mono_ns;
        gap.reason = static_cast<GapReason>(slot.reason);
        tsan_ignore_end();
        if (seq.load(std::memory_order_acquire) != expected) continue;
        series.gaps.push_back(gap);
    }
    static_cast<void>(gap_count);
    return series;
}

std::vector<LiveEventRecord> LiveRing::read_events(std::uint64_t after_seq,
                                                   std::size_t limit) const {
    std::vector<LiveEventRecord> out;
    if (limit == 0U) {
        limit = 1U;
    }
    const std::uint64_t tail = header_->tail.load(std::memory_order_acquire);
    const std::uint64_t start = tail > kLiveEventSlots ? tail - kLiveEventSlots : 0U;
    for (std::uint64_t seq = start; seq < tail && out.size() < limit; ++seq) {
        if (seq < after_seq) {
            continue;
        }
        const EventRingSlot& slot = storage_->events[seq % kLiveEventSlots];
        if (slot.seq.load(std::memory_order_acquire) != encode_even(seq)) {
            continue;
        }
        LiveEventRecord record{};
        record.seq = seq + 1U;
        tsan_ignore_begin();
        record.mono_ns = slot.mono_ns;
        record.utc_ns = slot.utc_ns;
        record.kind = slot.kind;
        record.flags = slot.flags;
        const std::size_t size = slot.payload_size <= kLiveEventPayloadBytes
                                     ? slot.payload_size
                                     : kLiveEventPayloadBytes;
        record.payload.assign(slot.payload, slot.payload + size);
        tsan_ignore_end();
        if (slot.seq.load(std::memory_order_acquire) != encode_even(seq)) {
            continue;
        }
        out.push_back(std::move(record));
    }
    return out;
}

void LiveRing::write_status_cell(LiveCellKind kind, std::span<const std::byte> data) noexcept {
    const std::size_t index = static_cast<std::size_t>(kind);
    if (index >= kLiveStatusCells) {
        return;
    }
    StatusCell& cell = storage_->status[index];
    const std::uint64_t seq = cell.seq.load(std::memory_order_relaxed);
    const std::size_t size = std::min(data.size(), kLiveStatusDataBytes);
    cell.seq.store(((seq + 1U) << 1U) | kBusyBit, std::memory_order_relaxed);
    tsan_ignore_begin();
    const std::uint64_t length = static_cast<std::uint64_t>(size);
    std::memcpy(cell.pad, &length, sizeof(length));
    if (size > 0U) {
        std::memcpy(cell.data, data.data(), size);
    }
    tsan_ignore_end();
    cell.seq.store(((seq + 1U) << 1U), std::memory_order_release);
}

bool LiveRing::read_status_cell(LiveCellKind kind, std::vector<std::byte>& out) const {
    const std::size_t index = static_cast<std::size_t>(kind);
    if (index >= kLiveStatusCells) {
        return false;
    }
    const StatusCell& cell = storage_->status[index];
    for (unsigned retry = 0; retry < 64U; ++retry) {
        const std::uint64_t before = cell.seq.load(std::memory_order_acquire);
        if ((before & kBusyBit) != 0U || before == 0U) {
            continue;
        }
        std::uint64_t length = 0U;
        std::vector<std::byte> data;
        tsan_ignore_begin();
        std::memcpy(&length, cell.pad, sizeof(length));
        if (length > kLiveStatusDataBytes) {
            tsan_ignore_end();
            return false;
        }
        data.assign(cell.data, cell.data + length);
        tsan_ignore_end();
        if (cell.seq.load(std::memory_order_acquire) == before) {
            out = std::move(data);
            return true;
        }
    }
    return false;
}

void LiveRing::write_host_cell(std::span<const std::byte> data) noexcept {
    HostCell& cell = *storage_->host;
    const std::uint64_t seq = cell.seq.load(std::memory_order_relaxed);
    const std::size_t size = std::min(data.size(), kLiveHostDataBytes);
    cell.seq.store(((seq + 1U) << 1U) | kBusyBit, std::memory_order_relaxed);
    tsan_ignore_begin();
    const std::uint64_t length = static_cast<std::uint64_t>(size);
    std::memcpy(cell.pad, &length, sizeof(length));
    if (size > 0U) {
        std::memcpy(cell.data, data.data(), size);
    }
    tsan_ignore_end();
    cell.seq.store(((seq + 1U) << 1U), std::memory_order_release);
}

bool LiveRing::read_host_cell(std::vector<std::byte>& out) const {
    const HostCell& cell = *storage_->host;
    for (unsigned retry = 0; retry < 64U; ++retry) {
        const std::uint64_t before = cell.seq.load(std::memory_order_acquire);
        if ((before & kBusyBit) != 0U || before == 0U) {
            continue;
        }
        std::uint64_t length = 0U;
        tsan_ignore_begin();
        std::memcpy(&length, cell.pad, sizeof(length));
        if (length > kLiveHostDataBytes) {
            tsan_ignore_end();
            return false;
        }
        std::vector<std::byte> data;
        data.assign(cell.data, cell.data + length);
        tsan_ignore_end();
        if (cell.seq.load(std::memory_order_acquire) == before) {
            out = std::move(data);
            return true;
        }
    }
    return false;
}

} // namespace nexigen::observe
