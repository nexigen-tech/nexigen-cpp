// nexigen::tools::host — shared warning thresholds and evaluator
// (change host-facts-layer; design D3).
#pragma once

#include <cstdint>

#include <nexigen/runtime/thread_management.hpp>

#include "nexigen/tools/host/host_fact_types.hpp"

namespace nexigen::tools::host {

/// @brief Shared thresholds for IRQ/softirq/imbalance and RT overlap warnings.
struct HostWarningThresholds {
    double irq_per_cpu_rate{20000.0};
    double irq_total_rate{50000.0};
    double softirq_per_cpu_rate{50000.0};
    double imbalance_factor{4.0};
    double imbalance_min_rate{100.0};
    runtime::CpuSet rt_cpus{};
};

/// @brief Emit IRQ/softirq rate and imbalance warnings in legacy order.
void evaluate_interrupt_warnings(HostFactsSnapshot& snapshot,
                                 const HostWarningThresholds& thresholds,
                                 std::uint64_t now_mono_ns) noexcept;

/// @brief Emit RT-core overlap warnings for collected IRQ affinity rows.
void evaluate_rt_overlap_warnings(HostFactsSnapshot& snapshot, const int* rt_cpus,
                                  std::size_t rt_cpu_count, std::uint64_t now_mono_ns) noexcept;

/// @brief Emit thermal/hwmon/EDAC/PCIe-AER sensor threshold warnings.
void evaluate_sensor_warnings(HostFactsSnapshot& snapshot, HostWarning* out,
                              std::uint16_t& out_count, std::uint16_t capacity,
                              std::uint64_t now_mono_ns) noexcept;

} // namespace nexigen::tools::host
