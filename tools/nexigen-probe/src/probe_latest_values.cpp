// nexigen::tools::probe — bounded lock-free latest-values cache.
#include "nexigen/tools/probe/probe_latest_values.hpp"

#include <cstring>

namespace nexigen::tools::probe {

namespace {

bool same_text(const char* left, const char* right, std::size_t size) noexcept {
    return std::memcmp(left, right, size) == 0;
}

bool same_labels(const protocol::ProbeSeriesLabels& a,
                 const protocol::ProbeSeriesLabels& b) noexcept {
    return a.source == b.source && same_text(a.entity, b.entity, sizeof(a.entity)) &&
           same_text(a.cgroup, b.cgroup, sizeof(a.cgroup)) &&
           same_text(a.device, b.device, sizeof(a.device)) &&
           same_text(a.metric, b.metric, sizeof(a.metric));
}

bool text_matches(const char* value, const char* filter, std::size_t size) noexcept {
    if (filter == nullptr || filter[0] == '\0') return true;
    return std::strncmp(value, filter, size) == 0;
}

std::uint64_t double_to_bits(double value) noexcept {
    std::uint64_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

double bits_to_double(std::uint64_t bits) noexcept {
    double value = 0.0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

} // namespace

std::size_t
ProbeLatestValues::find_index(const protocol::ProbeSeriesLabels& labels) const noexcept {
    const std::size_t count = count_.load(std::memory_order_relaxed);
    for (std::size_t i = 0; i < count; ++i) {
        if (same_labels(entries_[i].labels, labels)) {
            return i;
        }
    }
    return capacity_;
}

ProbeLatestValues::Entry* ProbeLatestValues::begin_entry(const protocol::ProbeSeriesLabels& labels,
                                                         bool& fresh) noexcept {
    const std::size_t existing = find_index(labels);
    if (existing < capacity_) {
        fresh = false;
        entries_[existing].version.fetch_add(1U, std::memory_order_acq_rel);
        return &entries_[existing];
    }
    const std::size_t count = count_.load(std::memory_order_relaxed);
    if (count >= capacity_) {
        dropped_.fetch_add(1U, std::memory_order_relaxed);
        return nullptr;
    }
    Entry& entry = entries_[count];
    entry.labels = labels;
    entry.version.store(1U, std::memory_order_release);
    count_.store(count + 1U, std::memory_order_release);
    fresh = true;
    return &entry;
}

void ProbeLatestValues::finish_entry(Entry& entry) noexcept {
    entry.version.fetch_add(1U, std::memory_order_acq_rel);
}

bool ProbeLatestValues::load_entry(const Entry& entry,
                                   protocol::ProbeMetricValue& out) const noexcept {
    for (;;) {
        const std::uint64_t first = entry.version.load(std::memory_order_acquire);
        if ((first & 1U) != 0U) continue;
        protocol::ProbeMetricValue tmp{};
        tmp.labels = entry.labels;
        tmp.t_mono_ns = entry.t_mono_ns.load(std::memory_order_relaxed);
        tmp.t_utc_ns = entry.t_utc_ns.load(std::memory_order_relaxed);
        tmp.value = bits_to_double(entry.value_bits.load(std::memory_order_relaxed));
        tmp.flags = entry.flags.load(std::memory_order_relaxed);
        tmp.gap_reason =
            static_cast<protocol::ProbeGapReason>(entry.gap_reason.load(std::memory_order_relaxed));
        const std::uint64_t second = entry.version.load(std::memory_order_acquire);
        if (first == second) {
            out = tmp;
            return true;
        }
    }
}

void ProbeLatestValues::update_sample(const ProbeSampleEvent& event) noexcept {
    bool fresh = false;
    Entry* entry = begin_entry(event.labels, fresh);
    if (entry == nullptr) return;
    entry->t_mono_ns.store(event.t_mono_ns, std::memory_order_relaxed);
    entry->t_utc_ns.store(event.t_utc_ns, std::memory_order_relaxed);
    entry->value_bits.store(double_to_bits(event.value), std::memory_order_relaxed);
    std::uint8_t flags = 0;
    const bool is_gap = (event.flags & probe_sample_flag_gap) != 0;
    if (!is_gap) {
        flags |= 1U; // valid
    } else {
        flags |= 4U; // gap
    }
    if ((event.flags & probe_sample_flag_utc_valid) != 0) {
        flags |= 2U; // utc_valid
    }
    entry->flags.store(flags, std::memory_order_relaxed);
    const std::uint8_t reason =
        !is_gap ? static_cast<std::uint8_t>(protocol::ProbeGapReason::BufferOverflow)
                : static_cast<std::uint8_t>((event.flags & probe_sample_flag_counter_reset) != 0
                                                ? protocol::ProbeGapReason::CounterReset
                                                : protocol::ProbeGapReason::SourceUnavailable);
    entry->gap_reason.store(reason, std::memory_order_relaxed);
    finish_entry(*entry);
}

void ProbeLatestValues::update_gap(const protocol::ProbeSeriesLabels& labels,
                                   std::int64_t t_mono_ns,
                                   protocol::ProbeGapReason reason) noexcept {
    bool fresh = false;
    Entry* entry = begin_entry(labels, fresh);
    if (entry == nullptr) return;
    entry->t_mono_ns.store(t_mono_ns, std::memory_order_relaxed);
    entry->flags.store(4U, std::memory_order_relaxed);
    entry->gap_reason.store(static_cast<std::uint8_t>(reason), std::memory_order_relaxed);
    finish_entry(*entry);
}

void ProbeLatestValues::mark_source_gap(protocol::ProbeSourceKind source, std::int64_t t_mono_ns,
                                        protocol::ProbeGapReason reason) noexcept {
    const std::size_t count = count_.load(std::memory_order_relaxed);
    for (std::size_t i = 0; i < count; ++i) {
        Entry& entry = entries_[i];
        if (entry.labels.source != source) continue;
        entry.version.fetch_add(1U, std::memory_order_acq_rel);
        entry.t_mono_ns.store(t_mono_ns, std::memory_order_relaxed);
        entry.flags.store(4U, std::memory_order_relaxed);
        entry.gap_reason.store(static_cast<std::uint8_t>(reason), std::memory_order_relaxed);
        finish_entry(entry);
    }
}

bool ProbeLatestValues::matches_filters(const protocol::ProbeMetricValue& value,
                                        const ProbeLatestValuesFilter& filter) const noexcept {
    if (filter.source_mask != 0U &&
        (filter.source_mask & (1U << static_cast<unsigned>(value.labels.source))) == 0U) {
        return false;
    }
    return text_matches(value.labels.entity, filter.entity, sizeof(value.labels.entity)) &&
           text_matches(value.labels.cgroup, filter.cgroup, sizeof(value.labels.cgroup)) &&
           text_matches(value.labels.device, filter.device, sizeof(value.labels.device)) &&
           text_matches(value.labels.metric, filter.metric, sizeof(value.labels.metric));
}

bool ProbeLatestValues::query(std::uint64_t cursor, std::uint32_t limit,
                              const ProbeLatestValuesFilter& filter,
                              protocol::ProbeValueSnapshot& out) const noexcept {
    const std::uint32_t page_limit = limit == 0U ? 64U : limit;
    if (page_limit > 64U) return false;
    const std::size_t count = count_.load(std::memory_order_acquire);
    std::size_t start = 0;
    if (cursor != 0U) {
        if (cursor - 1ULL > count) return false;
        start = static_cast<std::size_t>(cursor - 1ULL);
    }
    out = protocol::ProbeValueSnapshot{};
    out.schema_version = 1;
    std::uint64_t total_matched = 0;
    std::uint64_t next_cursor = 0;
    for (std::size_t i = 0; i < count; ++i) {
        protocol::ProbeMetricValue value{};
        if (!load_entry(entries_[i], value)) continue;
        if (!matches_filters(value, filter)) continue;
        ++total_matched;
        if (i < start) continue;
        if (out.count < page_limit) {
            out.entries[out.count++] = value;
        } else if (next_cursor == 0U) {
            next_cursor = static_cast<std::uint64_t>(i) + 1U;
        }
    }
    out.total_matched = total_matched;
    out.next_cursor = out.count == page_limit ? next_cursor : 0U;
    return true;
}

} // namespace nexigen::tools::probe
