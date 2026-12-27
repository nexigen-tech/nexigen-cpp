// nexigen::exec — resource admission control (change resource-admission-control).
#include <nexigen/exec/resource/host_capacity.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>

#include <array>
#include <cstdint>

namespace nexigen::exec {

namespace {

constexpr std::uint64_t k_bytes_per_mib = 1024ULL * 1024ULL;

[[nodiscard]] bool has_cpu_budget(const ResourceGroupConfig& group) noexcept {
    return group.cpu_quota_us > 0U;
}

/// @brief Declared CPU bandwidth as a fraction of one CPU.
[[nodiscard]] long double cpu_bandwidth(const ResourceGroupConfig& group) noexcept {
    return static_cast<long double>(group.cpu_quota_us) /
           static_cast<long double>(group.cpu_period_us);
}

/// @brief Reject when any CPU index carries more than one CPU of bandwidth.
///
/// Unpinned groups are charged to every CPU, so their total applies to every
/// index. Pinned groups add to the index they name; a pinned group never adds
/// to an index it does not name. The shared unpinned total is therefore checked
/// once, and each pinned index is checked as `unpinned + pinned[index]`.
///
/// @note Spec `exec/admission-control`, scenario "An unpinned group is charged
///       to every CPU".
[[nodiscard]] bool cpu_budgets_fit(const SuiteManifest& manifest,
                                   const HostCapacity& capacity) noexcept {
    long double unpinned = 0.0L;
    std::array<long double, nexigen::runtime::CpuSet::max_cpu_id + 1U> pinned{};
    bool has_cpu_budget_any = false;
    for (const ResourceGroupConfig& group : manifest.resource_groups) {
        if (!has_cpu_budget(group)) {
            continue;
        }
        has_cpu_budget_any = true;
        if (group.cpus.empty()) {
            unpinned += cpu_bandwidth(group);
            continue;
        }
        for (std::uint32_t cpu = 0; cpu <= nexigen::runtime::CpuSet::max_cpu_id; ++cpu) {
            if (group.cpus.contains(cpu)) {
                pinned[cpu] += cpu_bandwidth(group);
            }
        }
    }
    if (has_cpu_budget_any && capacity.cpu_count == 0U) {
        return false;
    }
    if (unpinned > 1.0L) {
        return false;
    }
    std::uint32_t first_pinned = nexigen::runtime::CpuSet::max_cpu_id + 1U;
    for (std::uint32_t cpu = 0; cpu <= nexigen::runtime::CpuSet::max_cpu_id; ++cpu) {
        if (pinned[cpu] > 0.0L) {
            first_pinned = cpu;
            break;
        }
    }
    if (first_pinned == nexigen::runtime::CpuSet::max_cpu_id + 1U) {
        return true; // no pinned budget at all
    }
    for (std::uint32_t cpu = first_pinned; cpu <= nexigen::runtime::CpuSet::max_cpu_id; ++cpu) {
        if (pinned[cpu] > 0.0L && unpinned + pinned[cpu] > 1.0L) {
            return false;
        }
    }
    return true;
}

/// @brief Reject when the declared resident-memory budgets exceed capacity.
///
/// @note Spec `exec/admission-control`, requirement "Memory budgets are
///       admitted against host memory".
[[nodiscard]] bool memory_budgets_fit(const SuiteManifest& manifest,
                                      const HostCapacity& capacity) noexcept {
    std::uint64_t total_bytes = 0U;
    for (const ResourceGroupConfig& group : manifest.resource_groups) {
        if (group.memory_max_mb == 0U) {
            continue;
        }
        if (group.memory_max_mb > (UINT64_MAX - total_bytes) / k_bytes_per_mib) {
            return false;
        }
        total_bytes += group.memory_max_mb * k_bytes_per_mib;
        if (total_bytes > capacity.memory_bytes) {
            return false;
        }
    }
    return true;
}

} // namespace

core::Status validate_admission(const SuiteManifest& manifest,
                                const HostCapacity& capacity) noexcept {
    if (!cpu_budgets_fit(manifest, capacity)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!memory_budgets_fit(manifest, capacity)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

} // namespace nexigen::exec
