// nexigen::exec — cgroup v2 CPU/memory/I/O/PSI accounting readers (change
// platform-status-snapshots; spec exec/accounting-cgroups).
//
// COLD PATH ONLY. Reads the per-application leaf files exposed by the
// run-scoped accounting hierarchy. Missing optional files are reported as
// unavailable rather than failing the application or fabricating zeroes.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>

namespace nexigen::exec::detail {

/// @brief Task class for the CFS-only `cpu.max` semantics.
/// @note Spec `exec/accounting-cgroups`, requirement "cpu.max is CFS-only and
///       real-time tasks stay accounted".
enum class CpuTaskClass : std::uint8_t {
    Cfs,      ///< CFS task subject to `cpu.max` bandwidth.
    Realtime, ///< `SCHED_FIFO`/`SCHED_RR` task never throttled by `cpu.max`.
};

/// @brief Whether `cpu.max` can throttle a task of the given class.
/// @param task Task scheduler class.
/// @return `true` only for CFS tasks.
[[nodiscard]] constexpr bool cpu_max_throttles(CpuTaskClass task) noexcept {
    return task == CpuTaskClass::Cfs;
}

/// @brief One per-leaf cgroup v2 accounting sample.
///
/// Every optional datum carries its availability flag; a missing file leaves
/// the flag false and the value zero without failing the read.
struct CgroupAccounting {
    bool cpu_stat_available{false};        ///< `cpu.stat` present/parsed.
    std::uint64_t cpu_usage_usec{0};       ///< `cpu.stat` usage_usec.
    std::uint64_t cpu_user_usec{0};        ///< `cpu.stat` user_usec.
    std::uint64_t cpu_system_usec{0};      ///< `cpu.stat` system_usec.
    std::uint64_t nr_periods{0};           ///< `cpu.stat` nr_periods.
    std::uint64_t nr_throttled{0};         ///< `cpu.stat` nr_throttled.
    std::uint64_t throttled_usec{0};       ///< `cpu.stat` throttled_usec.
    bool memory_current_available{false};  ///< `memory.current` present/parsed.
    std::uint64_t memory_current{0};       ///< Current memory bytes.
    bool memory_stat_available{false};     ///< `memory.stat` present.
    std::string memory_stat{};             ///< Raw `memory.stat` text.
    bool io_stat_available{false};         ///< `io.stat` present.
    std::string io_stat{};                 ///< Raw `io.stat` text.
    bool cpu_pressure_available{false};    ///< `cpu.pressure` present.
    std::string cpu_pressure{};            ///< Raw PSI text.
    bool memory_pressure_available{false}; ///< `memory.pressure` present.
    std::string memory_pressure{};         ///< Raw PSI text.
    bool io_pressure_available{false};     ///< `io.pressure` present.
    std::string io_pressure{};             ///< Raw PSI text.

    /// @brief Cold-path diagnostic rendering.
    /// @return Text naming available datums and key counters.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Read all available cgroup v2 accounting files of one leaf.
/// @param cgroup_path Leaf cgroup directory.
/// @return Sample with availability flags; only `InvalidArgument` for an empty
///         path. Missing files remain unavailable.
/// @note Spec `exec/accounting-cgroups`, scenario "Missing optional pressure
///       file is explicit".
[[nodiscard]] core::Result<CgroupAccounting>
read_cgroup_accounting(std::string_view cgroup_path) noexcept;

/// @brief Free helper mirroring `CgroupAccounting::to_string`.
[[nodiscard]] inline std::string to_string(const CgroupAccounting& value) {
    return value.to_string();
}

/// @brief Serialize an accounting sample to diagnostic JSON.
void to_json(nlohmann::json& j, const CgroupAccounting& value);

/// @brief Parse an accounting sample from JSON without throwing.
void from_json(const nlohmann::json& j, CgroupAccounting& value) noexcept;

} // namespace nexigen::exec::detail

/// @brief `std::formatter` for `CgroupAccounting` (mandate 11).
template <>
struct std::formatter<nexigen::exec::detail::CgroupAccounting> : std::formatter<std::string_view> {
    /// @brief Format the sample through its diagnostic member.
    template <class Ctx>
    auto format(const nexigen::exec::detail::CgroupAccounting& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
