// nexigen::tools::host — shared bounded host-facts collector
// (change host-facts-layer; design D1/D3).
#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include <nexigen/runtime/thread_management.hpp>

#include "nexigen/tools/host/host_fact_types.hpp"
#include "nexigen/tools/host/host_facts_warnings.hpp"

namespace nexigen::tools::host {

/// @brief Injectable options for the shared host-facts collector.
struct HostFactsOptions {
    std::string proc_root{"/proc"};
    std::string sys_root{"/sys"};
    double irq_per_cpu_rate{20000.0};
    double irq_total_rate{50000.0};
    double softirq_per_cpu_rate{50000.0};
    double imbalance_factor{4.0};
    double imbalance_min_rate{100.0};
    runtime::CpuSet rt_cpus{};
    std::uint64_t cpu_cache_interval_ns{1000000000ULL};
    std::uint64_t sensor_cache_interval_ns{5000000000ULL};
    std::uint64_t inventory_cache_interval_ns{60000000000ULL};
    bool enable_observe_rich{true};
    bool evaluate_warnings{true};

    [[nodiscard]] HostWarningThresholds warning_thresholds() const noexcept {
        return HostWarningThresholds{
            .irq_per_cpu_rate = irq_per_cpu_rate,
            .irq_total_rate = irq_total_rate,
            .softirq_per_cpu_rate = softirq_per_cpu_rate,
            .imbalance_factor = imbalance_factor,
            .imbalance_min_rate = imbalance_min_rate,
            .rt_cpus = rt_cpus,
        };
    }
};

/// @brief Shared read-only host/hardware collector with bounded caches.
class HostFactsCollector {
public:
    explicit HostFactsCollector(HostFactsOptions options = {});
    ~HostFactsCollector();
    HostFactsCollector(const HostFactsCollector&) = delete;
    HostFactsCollector& operator=(const HostFactsCollector&) = delete;
    HostFactsCollector(HostFactsCollector&&) noexcept;
    HostFactsCollector& operator=(HostFactsCollector&&) noexcept;

    /// @brief Collect or refresh bounded host facts; returns an owned reference.
    [[nodiscard]] const HostFactsSnapshot& collect(std::uint64_t now_mono_ns = 0U) noexcept;

    /// @brief Current options.
    [[nodiscard]] const HostFactsOptions& options() const noexcept;

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace nexigen::tools::host
