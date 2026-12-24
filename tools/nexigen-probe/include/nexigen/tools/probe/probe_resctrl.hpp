// nexigen::tools::probe — read-only resctrl monitoring collector.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include <nexigen/tools/probe/protocol/probe_degradation_reason.hpp>
#include <nexigen/tools/probe/protocol/probe_source_state.hpp>

#include "nexigen/tools/probe/probe_config.hpp"
#include "nexigen/tools/probe/probe_l2_source.hpp"
#include "nexigen/tools/probe/probe_platform.hpp"

namespace nexigen::tools::probe {

/// @brief Maximum resctrl monitoring domains (hard cap 256).
inline constexpr std::size_t probe_resctrl_max_domains = 256;

/// @brief One preallocated monitoring domain with fixed read-only paths.
struct ProbeResctrlDomain {
    char name[64]{};                    ///< Domain directory name.
    char occ_path[256]{};               ///< `llc_occupancy` path.
    char total_path[256]{};             ///< `mbm_total_bytes` path.
    char local_path[256]{};             ///< `mbm_local_bytes` path.
    std::uint64_t previous[3]{};        ///< Previous MBM counter baselines.
    std::uint8_t has_previous_mask = 0; ///< Baseline bits for MBM counters.
};

/// @brief resctrl collector state.
struct ProbeResctrlCollector {
    ProbeResctrlDomain domains[probe_resctrl_max_domains]{};
    std::size_t domain_count = 0;
    bool feature_occupancy = false;
    bool feature_mbm_total = false;
    bool feature_mbm_local = false;
    protocol::ProbeSourceState state = protocol::ProbeSourceState::Disabled;
    protocol::ProbeDegradationReason reason = protocol::ProbeDegradationReason::DisabledByConfig;
    std::string diagnostic{};
};

/// @brief Discover resctrl features/domains read-only (never mount/mkdir/write).
/// @param collector Collector state.
/// @param platform Read-only facade.
/// @param config Probe configuration.
/// @return `Ok` or `InvalidArgument`.
[[nodiscard]] nexigen::core::Status resctrl_collector_initialize(ProbeResctrlCollector& collector,
                                                                 ProbePlatform& platform,
                                                                 const ProbeConfig& config);

/// @brief Read available occupancy/MBM files and emit samples/gaps.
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
resctrl_collector_sample(ProbeResctrlCollector& collector, ProbePlatform& platform,
                         std::int64_t t_mono_ns, std::uint64_t t_utc_ns, bool utc_valid,
                         std::uint64_t& sequence, ProbeSampleEmitter emit,
                         void* emit_context) noexcept;

} // namespace nexigen::tools::probe
