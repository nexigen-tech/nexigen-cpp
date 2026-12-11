// nexigen::exec — per-group throttled-state tracking
// (change execution-time-budgets; spec exec/execution-time-supervision).
#include <nexigen/exec/resource/detail/throttle_tracker.hpp>

namespace nexigen::exec::detail {

ThrottleTracker ThrottleTracker::from_manifest(const SuiteManifest& manifest) {
    ThrottleTracker tracker{};
    tracker.entries_.reserve(manifest.resource_groups.size());
    for (const ResourceGroupConfig& group : manifest.resource_groups) {
        if (group.cpu_quota_us == 0U) {
            continue;
        }
        tracker.entries_.push_back(Entry{group.name, CpuStat{}, false, false});
    }
    return tracker;
}

ThrottleTracker::Entry* ThrottleTracker::find(std::string_view group) noexcept {
    for (Entry& entry : entries_) {
        if (entry.group == group) {
            return &entry;
        }
    }
    return nullptr;
}

const ThrottleTracker::Entry* ThrottleTracker::find(std::string_view group) const noexcept {
    for (const Entry& entry : entries_) {
        if (entry.group == group) {
            return &entry;
        }
    }
    return nullptr;
}

bool ThrottleTracker::tracks(std::string_view group) const noexcept {
    return find(group) != nullptr;
}

ThrottleTracker::Delta ThrottleTracker::observe(std::string_view group,
                                                const CpuStat& current) noexcept {
    Entry* const entry = find(group);
    if (entry == nullptr) {
        return Delta{};
    }

    Delta delta{};
    delta.tracked = true;
    if (!entry->observed) {
        entry->previous = current;
        entry->observed = true;
        return delta;
    }

    delta.advanced = current.nr_throttled > entry->previous.nr_throttled ||
                     current.throttled_usec > entry->previous.throttled_usec;
    if (current.throttled_usec >= entry->previous.throttled_usec) {
        delta.advance_usec = current.throttled_usec - entry->previous.throttled_usec;
    }

    const bool was_throttled = entry->throttled;
    entry->throttled = delta.advanced;
    delta.entered = delta.advanced && !was_throttled;
    delta.recovered = !delta.advanced && was_throttled;
    entry->previous = current;
    return delta;
}

bool ThrottleTracker::throttled(std::string_view group) const noexcept {
    const Entry* const entry = find(group);
    return entry != nullptr && entry->throttled;
}

} // namespace nexigen::exec::detail
