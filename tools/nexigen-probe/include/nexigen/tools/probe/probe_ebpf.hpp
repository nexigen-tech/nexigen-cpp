// nexigen::tools::probe — bounded opt-in per-cgroup eBPF accounting collector.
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

namespace nexigen::tools::probe {

/// @brief Maximum preallocated eBPF map entries (hard cap 256).
inline constexpr std::size_t probe_ebpf_max_cgroups = 256;
/// @brief Hard cap on possible CPUs supported by the bounded per-CPU maps.
inline constexpr std::size_t probe_ebpf_max_cpus = 64;
/// @brief Number of allowed reviewed tracepoint programs.
inline constexpr std::size_t probe_ebpf_program_count = 4;

/// @brief One prepopulated allowed cgroup entry.
struct ProbeEbpfCgroupEntry {
    std::uint64_t cgroup_id = 0;        ///< Map key cgroup id.
    char path[128]{};                   ///< Cgroup v2 label.
    char entity[64]{};                  ///< Entity label fallback.
    std::uint64_t previous[5]{};        ///< Previous cumulative values.
    std::uint8_t has_previous_mask = 0; ///< Baselines present.
};

/// @brief eBPF collector state with preallocated maps/buffers.
struct ProbeEbpfCollector {
    ProbeEbpfCgroupEntry entries[probe_ebpf_max_cgroups]{};
    std::size_t entry_count = 0;
    std::size_t nr_cpus = 1;
    int map_fd = -1;
    int scratch_fd = -1;
    int prog_fds[probe_ebpf_program_count] = {-1, -1, -1, -1};
    int link_fds[probe_ebpf_program_count] = {-1, -1, -1, -1};
    int perf_fds[probe_ebpf_program_count * probe_ebpf_max_cpus]{};
    std::size_t perf_fd_count = 0;
    std::uint32_t online_cpu_ids[probe_ebpf_max_cpus]{};
    std::size_t online_cpu_count = 0;
    std::size_t loaded_programs = 0;
    std::size_t attached_links = 0;
    std::uint64_t lookup_values[probe_ebpf_max_cpus * 7]{};
    protocol::ProbeSourceState state = protocol::ProbeSourceState::Disabled;
    protocol::ProbeDegradationReason reason = protocol::ProbeDegradationReason::DisabledByConfig;
    std::string diagnostic{};
};

/// @brief Gate on caps/features and load own bounded programs/maps (zero bpf()
///        calls when disabled or gates fail).
/// @param collector Collector state.
/// @param platform Read-only facade.
/// @param config Probe configuration.
/// @param selectors Resolved selector tables.
/// @return `Ok` or `InvalidArgument`; load failures degrade without leftovers.
[[nodiscard]] nexigen::core::Status
ebpf_collector_initialize(ProbeEbpfCollector& collector, ProbePlatform& platform,
                          const ProbeConfig& config, const ProbeResolvedSelectors& selectors);

/// @brief Harvest per-CPU map counters at the configured cadence.
/// @param collector Collector state.
/// @param platform Read-only facade.
/// @param t_mono_ns Monotonic timestamp.
/// @param t_utc_ns UTC timestamp.
/// @param utc_valid Whether UTC is valid.
/// @param sequence Per-source sequence counter.
/// @param emit Sample emitter.
/// @param emit_context Emitter context.
/// @return `Ok` on tick completion.
[[nodiscard]] nexigen::core::Status
ebpf_collector_sample(ProbeEbpfCollector& collector, ProbePlatform& platform,
                      std::int64_t t_mono_ns, std::uint64_t t_utc_ns, bool utc_valid,
                      std::uint64_t& sequence, ProbeSampleEmitter emit,
                      void* emit_context) noexcept;

/// @brief Detach own links and close all own program/map fds.
/// @param collector Collector state.
/// @param platform Read-only facade.
void ebpf_collector_shutdown(ProbeEbpfCollector& collector, ProbePlatform& platform) noexcept;

} // namespace nexigen::tools::probe
