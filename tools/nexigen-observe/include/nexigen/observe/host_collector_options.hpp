// nexigen::observe — injectable L1 host collector options.
#pragma once

#include <string>

#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::observe {

struct HostCollectorOptions {
    std::string proc_root{"/proc"};       ///< Read-only proc root (fixtures override).
    std::string sys_root{"/sys"};         ///< Read-only sys root (fixtures override).
    double irq_per_cpu_rate{20000.0};     ///< High IRQ rate per CPU threshold.
    double irq_total_rate{50000.0};       ///< High total IRQ rate threshold.
    double softirq_per_cpu_rate{50000.0}; ///< High softirq rate per CPU threshold.
    double imbalance_factor{4.0};         ///< Busiest/median imbalance factor.
    double imbalance_min_rate{100.0};     ///< Minimum busiest rate for imbalance.
    runtime::CpuSet rt_cpus{};            ///< Desired RT-pinned CPUs.
};

} // namespace nexigen::observe
