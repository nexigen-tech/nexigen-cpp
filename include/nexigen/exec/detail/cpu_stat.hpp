// nexigen::exec — cgroup v2 `cpu.stat` reader
// (change execution-time-budgets; spec exec/execution-time-supervision).
//
// COLD PATH ONLY. The suite supervisor reads the throttled counters of a
// budgeted resource group once per tick; nothing here is called from an
// application producer, worker, snapshot, or sink callback.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nexigen/core/error_code.hpp>

namespace nexigen::exec::detail {

/// @brief Throttled counters of one cgroup v2 CPU controller.
///
/// Both fields are monotonic and cumulative since the cgroup was created, so a
/// budget violation is detected from the sample-to-sample difference rather
/// than from an absolute threshold.
///
/// @note Spec `exec/execution-time-supervision`, requirement "Throttling is
///       detected from the group cgroup".
struct CpuStat {
    std::uint64_t nr_throttled{0};   ///< Periods in which the group was throttled.
    std::uint64_t throttled_usec{0}; ///< Cumulative throttled time in microseconds.

    /// @brief Cold-path diagnostic rendering (project mandate 9).
    ///
    /// @return `CpuStat(nr_throttled=<n>, throttled_usec=<n>)`.
    [[nodiscard]] std::string to_string() const {
        return std::format("CpuStat(nr_throttled={}, throttled_usec={})", nr_throttled,
                           throttled_usec);
    }
};

/// @brief Free `to_string` overload mirroring the member (project mandate 9).
///
/// @param stat Counters to render.
/// @return The same text as `CpuStat::to_string`.
[[nodiscard]] inline std::string to_string(const CpuStat& stat) {
    return stat.to_string();
}

/// @brief Parse a `cpu.stat` document.
///
/// Reads `nr_throttled` and `throttled_usec`; every other line (usage, user,
/// system, periods) is ignored. Both recognized keys are required, and their
/// values must be complete unsigned decimal numbers.
///
/// @param text File contents, one `key value` pair per line.
/// @param out Receives both counters only on success.
/// @return Empty status on success; `SystemError` when a required key is
///         missing or malformed.
/// @note Spec `exec/execution-time-supervision`, requirement "Throttling is
///       detected from the group cgroup".
[[nodiscard]] core::Status parse_cpu_stat(std::string_view text, CpuStat& out) noexcept;

/// @brief Read `<cgroup_path>/cpu.stat` and parse its throttled counters.
///
/// @param cgroup_path Directory of the resource group's cgroup.
/// @param out Receives both counters only on success.
/// @return Empty status on success, or `SystemError` when the file cannot be
///         opened, read, or parsed.
/// @note Spec `exec/execution-time-supervision`, requirement "Throttling is
///       detected from the group cgroup".
[[nodiscard]] core::Status read_cpu_stat(std::string_view cgroup_path, CpuStat& out) noexcept;

} // namespace nexigen::exec::detail

/// @brief `std::formatter` for `CpuStat` (project mandate 11).
template <>
struct std::formatter<nexigen::exec::detail::CpuStat> : std::formatter<std::string_view> {
    /// @brief Format the counters through their diagnostic text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param value Counters to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx> auto format(const nexigen::exec::detail::CpuStat& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
