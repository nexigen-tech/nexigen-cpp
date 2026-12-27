// nexigen::exec — host capacity model (change resource-admission-control;
// spec exec/admission-control).
//
// COLD PATH ONLY. Admission resolves the capacity once, before any process
// starts; no producer or worker hot path reads this type.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <nexigen/core/result.hpp>

namespace nexigen::exec {

/// @brief CPU count and total memory available on one machine.
///
/// Admission compares a manifest's declared budgets against this value.
/// `HostCapacity::query()` resolves the online CPU count and physical memory
/// from the host; a Machine Manifest may override either field per machine.
///
/// @note Spec `exec/admission-control`, requirement "Host capacity is
///       resolved from the host or the manifest".
struct HostCapacity {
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
    [[nodiscard]] static HostCapacity query() noexcept;

    /// @brief Cold-path diagnostic rendering.
    ///
    /// @return Human-readable text naming the CPU count and memory bytes.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free helper (project mandate 9).
[[nodiscard]] inline std::string to_string(const HostCapacity& value) {
    return value.to_string();
}

} // namespace nexigen::exec

template <> struct std::formatter<nexigen::exec::HostCapacity> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::exec::HostCapacity& value, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(value.to_string(), ctx);
    }
};

namespace nexigen::exec {
struct SuiteManifest;
}

// nexigen::exec — resource admission control (change resource-admission-control;
// spec exec/admission-control).
//
// COLD PATH ONLY. Admission runs once at manifest validation, before any
// process starts, and never allocates or blocks on a producer or worker hot
// path.

namespace nexigen::exec {

/// @brief Reject a suite whose declared budgets exceed host capacity.
///
/// The manifest's resource-group budgets are admitted against `capacity`:
///
/// - **CPU**: for every CPU index, the sum of `cpu_quota_us / cpu_period_us`
///   over budgeted groups whose CPU set is empty or contains that index must
///   not exceed `1.0`. A group with an empty CPU set is charged to every CPU;
///   a pinned group is charged to each CPU it names.
/// - **Memory**: the sum of `memory_max_mb` over budgeted groups, in bytes,
///   must not exceed `capacity.memory_bytes`.
///
/// Syntax validation stays in `validate_suite_manifest`; admission is an
/// additive gate over the already-validated resource groups.
///
/// @param manifest Suite manifest with syntactically valid resource groups.
/// @param capacity Effective host capacity (host or manifest override).
/// @return Success when every budget fits, otherwise `InvalidArgument`.
/// @note Cold path only; no allocation on a hot path and no I/O.
/// @note Spec `exec/admission-control`, requirement "CPU budgets are admitted
///       per CPU".
/// @note Spec `exec/admission-control`, requirement "Memory budgets are
///       admitted against host memory".
[[nodiscard]] core::Status validate_admission(const SuiteManifest& manifest,
                                              const HostCapacity& capacity) noexcept;

} // namespace nexigen::exec
