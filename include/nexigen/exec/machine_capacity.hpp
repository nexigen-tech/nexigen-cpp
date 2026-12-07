// nexigen::exec — machine capacity model (change resource-admission-control;
// spec exec/admission-control).
//
// COLD PATH ONLY. Admission resolves the capacity once, before any process
// starts; no producer or worker hot path reads this type.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace nexigen::exec {

/// @brief CPU count and total memory available on one machine.
///
/// Admission compares a manifest's declared budgets against this value.
/// `MachineCapacity::host()` resolves the online CPU count and physical memory
/// from the host; a Machine Manifest may override either field per machine.
///
/// @note Spec `exec/admission-control`, requirement "Machine capacity is
///       resolved from the host or the manifest".
struct MachineCapacity {
    std::uint32_t cpu_count{0};    ///< Online CPUs; 0 means the host query failed.
    std::uint64_t memory_bytes{0}; ///< Physical memory in bytes; 0 means unknown.

    /// @brief Resolve the capacity of the current host.
    ///
    /// Queries `sysconf(_SC_NPROCESSORS_ONLN)` for the CPU count and
    /// `sysconf(_SC_PHYS_PAGES) * sysconf(_SC_PAGESIZE)` for memory. A failed
    /// query leaves the corresponding field at 0, which admission treats as
    /// "unknown" and never as unlimited.
    ///
    /// @return Host capacity, with 0 in a field the host could not report.
    /// @note Cold path only; calls `sysconf`.
    /// @note Spec `exec/admission-control`, scenario "Host capacity is the
    ///       default".
    [[nodiscard]] static MachineCapacity host() noexcept;

    /// @brief Cold-path diagnostic rendering.
    ///
    /// @return Human-readable text naming the CPU count and memory bytes.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free helper (project mandate 9).
[[nodiscard]] inline std::string to_string(const MachineCapacity& value) {
    return value.to_string();
}

} // namespace nexigen::exec

template <>
struct std::formatter<nexigen::exec::MachineCapacity> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::exec::MachineCapacity& value, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(value.to_string(), ctx);
    }
};
