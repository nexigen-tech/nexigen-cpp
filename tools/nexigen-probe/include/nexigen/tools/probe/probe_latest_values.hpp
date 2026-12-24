// nexigen::tools::probe — dispatcher-owned bounded latest-values cache.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

#include <nexigen/tools/probe/protocol/probe_gap_reason.hpp>
#include <nexigen/tools/probe/protocol/probe_metric_value.hpp>
#include <nexigen/tools/probe/protocol/probe_series_labels.hpp>
#include <nexigen/tools/probe/protocol/probe_value_snapshot.hpp>

#include "nexigen/tools/probe/probe_sample_event.hpp"

namespace nexigen::tools::probe {

/// @brief Optional filters for latest-values queries.
struct ProbeLatestValuesFilter {
    std::uint16_t source_mask = 0; ///< Source bitmask; 0 means all sources.
    const char* entity = nullptr;  ///< Optional exact entity filter.
    const char* cgroup = nullptr;  ///< Optional exact cgroup filter.
    const char* device = nullptr;  ///< Optional exact device filter.
    const char* metric = nullptr;  ///< Optional exact metric filter.
};

/// @brief Bounded latest-values table with fixed capacity and explicit overflow.
class ProbeLatestValues {
public:
    /// @brief Hard table capacity.
    static constexpr std::size_t hard_cap = 8192;

    /// @brief Preallocate exactly `capacity` entries (clamped to hard cap).
    /// @param capacity Requested entry capacity.
    /// @return `true` on success.
    [[nodiscard]] bool initialize(std::size_t capacity) {
        capacity_ = capacity > hard_cap ? hard_cap : capacity;
        if (capacity_ == 0U) capacity_ = 1U;
        entries_ = std::make_unique<Entry[]>(capacity_);
        count_.store(0U, std::memory_order_relaxed);
        dropped_.store(0U, std::memory_order_relaxed);
        return true;
    }

    /// @brief Update cache from one sample event (no allocation).
    /// @param event Sample or gap event.
    void update_sample(const ProbeSampleEvent& event) noexcept;

    /// @brief Update cache with a gap marker for labels (no allocation).
    /// @param labels Series labels.
    /// @param t_mono_ns Gap timestamp.
    /// @param reason Gap reason.
    void update_gap(const protocol::ProbeSeriesLabels& labels, std::int64_t t_mono_ns,
                    protocol::ProbeGapReason reason) noexcept;

    /// @brief Mark all cached series of one source with a gap (no allocation).
    /// @param source Source whose cached entries lost samples.
    /// @param t_mono_ns Gap timestamp.
    /// @param reason Gap reason.
    void mark_source_gap(protocol::ProbeSourceKind source, std::int64_t t_mono_ns,
                         protocol::ProbeGapReason reason) noexcept;

    /// @brief Copy a filtered stable page into `out` without locks.
    /// @param cursor Input cursor (0 = start, else index+1).
    /// @param limit Requested limit (0 = 64, must be <=64).
    /// @param filter Source/entity/cgroup/device/metric filters.
    /// @param out Snapshot filled with entries and cursor metadata.
    /// @return `false` for invalid cursor/limit.
    [[nodiscard]] bool query(std::uint64_t cursor, std::uint32_t limit,
                             const ProbeLatestValuesFilter& filter,
                             protocol::ProbeValueSnapshot& out) const noexcept;

    /// @brief Backwards-compatible source/metric-only query overload.
    /// @param cursor Input cursor (0 = start, else index+1).
    /// @param limit Requested limit (0 = 64, must be <=64).
    /// @param source_mask Source filter (0 = all).
    /// @param metric Optional metric filter.
    /// @param out Snapshot filled with entries and cursor metadata.
    /// @return `false` for invalid cursor/limit.
    [[nodiscard]] bool query(std::uint64_t cursor, std::uint32_t limit, std::uint16_t source_mask,
                             const char* metric, protocol::ProbeValueSnapshot& out) const noexcept {
        ProbeLatestValuesFilter filter{};
        filter.source_mask = source_mask;
        filter.metric = metric;
        return query(cursor, limit, filter, out);
    }

    /// @brief Entry count currently stored.
    [[nodiscard]] std::size_t entry_count() const noexcept {
        return count_.load(std::memory_order_acquire);
    }
    /// @brief Configured capacity.
    [[nodiscard]] std::size_t capacity() const noexcept { return capacity_; }
    /// @brief Overflow total (series dropped because table full).
    [[nodiscard]] std::uint64_t dropped_total() const noexcept {
        return dropped_.load(std::memory_order_acquire);
    }

private:
    struct Entry {
        protocol::ProbeSeriesLabels labels{};
        std::atomic<std::uint64_t> version{0};
        std::atomic<std::int64_t> t_mono_ns{0};
        std::atomic<std::uint64_t> t_utc_ns{0};
        std::atomic<std::uint64_t> value_bits{0};
        std::atomic<std::uint8_t> flags{0};
        std::atomic<std::uint8_t> gap_reason{0};
    };

    bool matches_filters(const protocol::ProbeMetricValue& value,
                         const ProbeLatestValuesFilter& filter) const noexcept;
    std::size_t find_index(const protocol::ProbeSeriesLabels& labels) const noexcept;
    Entry* begin_entry(const protocol::ProbeSeriesLabels& labels, bool& fresh) noexcept;
    void finish_entry(Entry& entry) noexcept;
    bool load_entry(const Entry& entry, protocol::ProbeMetricValue& out) const noexcept;

    std::unique_ptr<Entry[]> entries_{};
    std::size_t capacity_ = 0;
    std::atomic<std::size_t> count_{0};
    std::atomic<std::uint64_t> dropped_{0};
};

} // namespace nexigen::tools::probe
