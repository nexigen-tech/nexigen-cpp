// nexigen::tools::probe — PMU collection via perf_event_open.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include <nexigen/tools/probe/protocol/probe_degradation_reason.hpp>
#include <nexigen/tools/probe/protocol/probe_source_state.hpp>

#include "nexigen/tools/probe/probe_config.hpp"
#include "nexigen/tools/probe/probe_identity.hpp"
#include "nexigen/tools/probe/probe_l2_source.hpp"
#include "nexigen/tools/probe/probe_platform.hpp"
#include "nexigen/tools/probe/pmu_metric.hpp"
#include "nexigen/tools/probe/pmu_scope.hpp"

namespace nexigen::tools::probe {

/// @brief Maximum supported PMU scopes (256 CPUs + selectors bounded further).
inline constexpr std::size_t probe_pmu_max_scopes = 384;
/// @brief Maximum PMU events per event group.
inline constexpr std::size_t probe_pmu_max_events = 8;

/// @brief One opened PMU event group.
struct ProbePmuScopeState {
    PmuScope scope = PmuScope::Cpu; ///< Scope class.
    std::uint16_t cpu = 0;          ///< Target CPU.
    std::uint32_t pid = 0;          ///< Target pid (process scope).
    std::uint64_t start_ticks = 0;  ///< Process identity guard (process scope).
    int cgroup_fd = -1;             ///< Owned cgroup fd (cgroup scope).
    int fds[probe_pmu_max_events] = {-1, -1, -1, -1, -1, -1, -1, -1}; ///< Event fds.
    std::uint8_t opened_metrics[probe_pmu_max_events]{}; ///< Metric ids in group order.
    std::uint8_t opened_count = 0;                       ///< Number of opened events.
    std::uint8_t failed_metric_mask = 0;                 ///< Metrics failed to open.
    std::uint64_t previous_raw[probe_pmu_max_events]{};  ///< Raw previous values.
    std::uint8_t has_previous_mask = 0;                  ///< Baselines present.
    char cgroup_path[128]{};                             ///< Cgroup v2 label.
    char entity[64]{};                                   ///< Entity label.
    char device_label[64]{};                             ///< Device label for CPU scopes.
    bool alive = false;                                  ///< Leader group opened.
};

/// @brief PMU collector state (preallocated at startup, zero hot-path allocation).
struct ProbePmuCollector {
    ProbePmuScopeState scopes[probe_pmu_max_scopes]{};
    std::size_t scope_count = 0;
    std::array<std::uint16_t, 256> online_cpus{};
    std::size_t online_cpu_count = 0;
    bool cpus_truncated = false;
    protocol::ProbeSourceState state = protocol::ProbeSourceState::Disabled;
    protocol::ProbeDegradationReason reason = protocol::ProbeDegradationReason::DisabledByConfig;
    std::string diagnostic{};
};

/// @brief Open allowed PMU event groups (no ioctl mutations).
/// @param collector Collector state to initialize.
/// @param platform Read-only syscall facade.
/// @param config Probe configuration.
/// @param selectors Resolved selector tables.
/// @return `Ok` or `InvalidArgument`; open failures degrade scopes independently.
[[nodiscard]] nexigen::core::Status
pmu_collector_initialize(ProbePmuCollector& collector, ProbePlatform& platform,
                         const ProbeConfig& config, const ProbeResolvedSelectors& selectors);

/// @brief Read event groups and emit cumulative/scaled/gapped samples.
/// @param collector Collector state.
/// @param platform Read-only syscall facade.
/// @param t_mono_ns Monotonic timestamp.
/// @param t_utc_ns UTC timestamp.
/// @param utc_valid Whether UTC is valid.
/// @param sequence Per-source sequence counter.
/// @param emit Sample emitter.
/// @param emit_context Emitter context.
/// @return `Ok` on tick completion.
[[nodiscard]] nexigen::core::Status
pmu_collector_sample(ProbePmuCollector& collector, ProbePlatform& platform, std::int64_t t_mono_ns,
                     std::uint64_t t_utc_ns, bool utc_valid, std::uint64_t& sequence,
                     ProbeSampleEmitter emit, void* emit_context) noexcept;

/// @brief Close owned PMU and cgroup descriptors.
/// @param collector Collector state.
/// @param platform Read-only syscall facade.
void pmu_collector_shutdown(ProbePmuCollector& collector, ProbePlatform& platform) noexcept;

} // namespace nexigen::tools::probe
