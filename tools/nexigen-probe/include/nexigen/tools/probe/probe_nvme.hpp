// nexigen::tools::probe — read-only NVMe SMART/admin collector.
#pragma once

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

/// @brief Maximum allowed NVMe devices (selector cap 32).
inline constexpr std::size_t probe_nvme_max_devices = 32;
/// @brief Fixed SMART/identify buffer size.
inline constexpr std::size_t probe_nvme_io_buffer_size = 4096;

/// @brief One opened read-only NVMe device.
struct ProbeNvmeDevice {
    char sysname[32]{};                 ///< Short device name (`nvme0`).
    char device_path[64]{};             ///< `/dev/<sysname>` path.
    char temp_path[256]{};              ///< Optional read-only sysfs temperature path.
    int fd = -1;                        ///< Read-only device descriptor.
    bool alive = false;                 ///< Device opened earlier.
    bool admin_ok = false;              ///< Read-only SMART admin path permitted.
    bool has_sysfs_temp = false;        ///< Sysfs temperature readable path known.
    std::uint64_t previous[8]{};        ///< Previous SMART cumulative counter baselines.
    std::uint8_t has_previous_mask = 0; ///< Baseline bits per NvmeMetric.
};

/// @brief NVMe collector state.
struct ProbeNvmeCollector {
    ProbeNvmeDevice devices[probe_nvme_max_devices]{};
    std::size_t device_count = 0;
    alignas(4096) std::uint8_t io_buffer[probe_nvme_io_buffer_size]{};
    protocol::ProbeSourceState state = protocol::ProbeSourceState::Disabled;
    protocol::ProbeDegradationReason reason = protocol::ProbeDegradationReason::DisabledByConfig;
    std::string diagnostic{};
};

/// @brief Discover allowed NVMe devices and verify read-only admin access.
/// @param collector Collector state.
/// @param platform Read-only facade.
/// @param config Probe configuration.
/// @param selectors Resolved selectors.
/// @return `Ok` or `InvalidArgument`.
[[nodiscard]] nexigen::core::Status
nvme_collector_initialize(ProbeNvmeCollector& collector, ProbePlatform& platform,
                          const ProbeConfig& config, const ProbeResolvedSelectors& selectors);

/// @brief Read sysfs/SMART fields and emit metrics or typed gaps.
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
nvme_collector_sample(ProbeNvmeCollector& collector, ProbePlatform& platform,
                      std::int64_t t_mono_ns, std::uint64_t t_utc_ns, bool utc_valid,
                      std::uint64_t& sequence, ProbeSampleEmitter emit,
                      void* emit_context) noexcept;

/// @brief Close read-only device descriptors.
/// @param collector Collector state.
/// @param platform Read-only facade.
void nvme_collector_shutdown(ProbeNvmeCollector& collector, ProbePlatform& platform) noexcept;

} // namespace nexigen::tools::probe
