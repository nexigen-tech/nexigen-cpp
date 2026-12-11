// nexigen::exec — per-group throttled-state tracking
// (change execution-time-budgets; spec exec/execution-time-supervision).
//
// COLD PATH ONLY. One entry per budgeted resource group holds the previous
// `cpu.stat` sample and the not-throttled → throttled edge flag; a tick diffs
// the new sample against it. Groups without a CPU quota have no entry and are
// never read.
#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/exec/resource/detail/cpu_stat.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>

namespace nexigen::exec::detail {

/// @brief Budgeted-group throttled-state tracker.
///
/// Keys state by resource-group name. The entry set is fixed from the manifest
/// at construction: only groups with a non-zero `cpu_quota_us` are tracked, so
/// a group without a CPU budget has no state and its `cpu.stat` is never
/// requested.
///
/// @note Spec `exec/execution-time-supervision`, requirement "Throttling is
///       detected from the group cgroup".
class ThrottleTracker {
public:
    /// @brief Outcome of comparing one `cpu.stat` sample with the previous one.
    ///
    /// `entered` is the actionable edge: the group was not throttled on the
    /// previous tick and is throttled now. `recovered` is the opposite
    /// transition and re-arms `entered` for a later violation.
    ///
    /// @note Spec `exec/execution-time-supervision`, requirement "A violation
    ///       is reported as a metric and a log".
    struct Delta {
        bool tracked{false};           ///< The group has a CPU budget and state.
        bool advanced{false};          ///< A throttled counter advanced since the last sample.
        bool entered{false};           ///< Not throttled → throttled transition.
        bool recovered{false};         ///< Throttled → not throttled transition.
        std::uint64_t advance_usec{0}; ///< `throttled_usec` difference (0 when it did not grow).

        /// @brief Cold-path diagnostic rendering (project mandate 9).
        ///
        /// @return `Delta(tracked=..., advanced=..., entered=..., recovered=...,
        ///         advance_usec=...)`.
        [[nodiscard]] std::string to_string() const {
            return std::format(
                "Delta(tracked={}, advanced={}, entered={}, recovered={}, advance_usec={})",
                tracked, advanced, entered, recovered, advance_usec);
        }
    };

    /// @brief Build the tracker from the manifest's budgeted groups.
    ///
    /// Only groups with `cpu_quota_us > 0` receive an entry.
    ///
    /// @param manifest Suite manifest owning the resource groups.
    /// @return Tracker with one fresh entry per budgeted group.
    /// @note Spec `exec/execution-time-supervision`, scenario "A non-budgeted
    ///       group is not read".
    [[nodiscard]] static ThrottleTracker from_manifest(const SuiteManifest& manifest);

    /// @brief Whether the group has throttled-state tracking.
    ///
    /// @param group Resource-group name.
    /// @return `true` only for a group with a non-zero CPU quota.
    [[nodiscard]] bool tracks(std::string_view group) const noexcept;

    /// @brief Compare one sample with the stored state and advance it.
    ///
    /// The first sample of a group is a baseline and never reports an advance:
    /// the counters are cumulative, so their initial value is not a violation
    /// observed by this supervisor. An untracked group returns a default
    /// `Delta` and never allocates or inserts state.
    ///
    /// @param group Resource-group name.
    /// @param current Fresh `cpu.stat` sample.
    /// @return Transition outcome for the tick; `tracked` is `false` when the
    ///         group has no CPU budget.
    /// @note Spec `exec/execution-time-supervision`, requirement "Throttling is
    ///       detected from the group cgroup".
    /// @note Spec `exec/execution-time-supervision`, requirement "A violation
    ///       is reported as a metric and a log" (edge semantics).
    [[nodiscard]] Delta observe(std::string_view group, const CpuStat& current) noexcept;

    /// @brief Whether the group was throttled on its last observed tick.
    ///
    /// @param group Resource-group name.
    /// @return `true` between an advancing sample and the next non-advancing
    ///         one; `false` for an unknown or non-budgeted group.
    [[nodiscard]] bool throttled(std::string_view group) const noexcept;

    /// @brief Number of tracked (budgeted) groups.
    ///
    /// @return Entry count fixed at construction.
    [[nodiscard]] std::size_t tracked_group_count() const noexcept { return entries_.size(); }

    /// @brief Cold-path diagnostic rendering of the tracker (project mandate 9).
    ///
    /// @return `ThrottleTracker(groups=<n>)`.
    [[nodiscard]] std::string to_string() const {
        return std::format("ThrottleTracker(groups={})", entries_.size());
    }

private:
    /// @brief Previous sample and edge flag of one budgeted group.
    struct Entry {
        std::string group{};   ///< Resource-group name.
        CpuStat previous{};    ///< Previous sample; valid only after `observed`.
        bool observed{false};  ///< A baseline sample has been stored.
        bool throttled{false}; ///< Last sample advanced a throttled counter.
    };

    /// @brief Find one entry by name.
    ///
    /// @param group Resource-group name.
    /// @return Entry pointer, or `nullptr` for a non-budgeted group.
    [[nodiscard]] Entry* find(std::string_view group) noexcept;
    /// @brief Find one entry by name (const overload).
    ///
    /// @param group Resource-group name.
    /// @return Entry pointer, or `nullptr` for a non-budgeted group.
    [[nodiscard]] const Entry* find(std::string_view group) const noexcept;

    std::vector<Entry> entries_{}; ///< One entry per budgeted group.
};

/// @brief Free `to_string` overload mirroring the member (project mandate 9).
///
/// @param tracker Tracker to render.
/// @return The same text as `ThrottleTracker::to_string`.
[[nodiscard]] inline std::string to_string(const ThrottleTracker& tracker) {
    return tracker.to_string();
}

} // namespace nexigen::exec::detail

/// @brief `std::formatter` for `ThrottleTracker` (project mandate 11).
template <>
struct std::formatter<nexigen::exec::detail::ThrottleTracker> : std::formatter<std::string_view> {
    /// @brief Format the tracker through its diagnostic text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param value Tracker to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::exec::detail::ThrottleTracker& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

/// @brief `std::formatter` for a `ThrottleTracker::Delta` (project mandate 11).
template <>
struct std::formatter<nexigen::exec::detail::ThrottleTracker::Delta>
    : std::formatter<std::string_view> {
    /// @brief Format the delta through its diagnostic text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param value Delta to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::exec::detail::ThrottleTracker::Delta& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
