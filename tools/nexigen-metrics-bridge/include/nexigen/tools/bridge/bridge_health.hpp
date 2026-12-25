// nexigen::tools::bridge — bridge PHM health mapping and isolated reporting
// (change nexigen-metrics-bridge; design D3a/D7).
#pragma once

#include <cstdint>

#include <nexigen/phm/health_state.hpp>

#include "nexigen/tools/bridge/metric_catalog.hpp"

namespace nexigen::tools::bridge {

/// @brief Inputs that determine the bridge's reported PHM health state.
struct BridgeHealthInputs {
    bool time_base_configured{false};   ///< A time-base segment is configured.
    bool time_base_attached{false};     ///< `TimeBaseClock::attach` succeeded.
    bool time_base_utc_resolved{false}; ///< Current canonical stamp maps to UTC.
    bool probe_configured{false};       ///< Probe L2 is configured.
    bool probe_connected{false};        ///< Probe L2 transport is connected.
    bool probe_degraded{false};         ///< Probe lifecycle reports degraded.
    bool l1_degraded{false};            ///< L1 source read/parse degradation active.
    bool spool_configured{false};       ///< A shared spool path is configured.
    bool spool_open{false};             ///< The configured spool opened.
    bool spool_worker_failed{false};    ///< The spool worker spec failed.
    bool spool_degraded{false};         ///< The spool is currently I/O degraded.
    bool publish_error_episode{false};  ///< Publish/drop failure episode active.
    bool thread_spec_failed{false};     ///< A BestEffort placement spec failed.
    bool em_report_failures{false};     ///< EM phase reporting failed.
};

/// @brief Evaluate the bounded v1 PHM health state.
///
/// Returns `Ok` for nominal inputs and `Warning` for any live degradation
/// condition. `Error` is reserved for fatal startup/runtime failure paths and
/// `Critical` is never emitted by the bridge in v1.
///
/// @param inputs Current health conditions.
/// @return `Ok` or `Warning` (never `Error` or `Critical`).
[[nodiscard]] inline phm::HealthState
bridge_health_state(const BridgeHealthInputs& inputs) noexcept {
    if (inputs.time_base_configured &&
        (!inputs.time_base_attached || !inputs.time_base_utc_resolved)) {
        return phm::HealthState::Warning;
    }
    if (inputs.probe_configured && (!inputs.probe_connected || inputs.probe_degraded)) {
        return phm::HealthState::Warning;
    }
    if (inputs.l1_degraded) {
        return phm::HealthState::Warning;
    }
    if (inputs.spool_configured &&
        (!inputs.spool_open || inputs.spool_worker_failed || inputs.spool_degraded)) {
        return phm::HealthState::Warning;
    }
    if (inputs.publish_error_episode || inputs.thread_spec_failed || inputs.em_report_failures) {
        return phm::HealthState::Warning;
    }
    return phm::HealthState::Ok;
}

/// @brief Report health through a PHM entity and count transport failures.
///
/// @tparam Reporter Type exposing `report_health(phm::HealthState)` returning
///         a boolean-like transport status.
/// @param reporter PHM entity or test double.
/// @param state Health state to report.
/// @param catalog Metric catalog receiving the failure self-counter.
/// @return `true` when the report succeeded; `false` after counting the failure.
template <typename Reporter>
[[nodiscard]] bool report_bridge_health(Reporter& reporter, phm::HealthState state,
                                        MetricCatalog& catalog) noexcept {
    if (!reporter.report_health(state)) {
        catalog.add_self(SelfCounterId::PhmHealthReportErrors);
        return false;
    }
    return true;
}

/// @brief Report one checkpoint through a PHM entity and count failures.
///
/// @tparam Reporter Type exposing `report_checkpoint(std::uint32_t)` returning
///         a boolean-like transport status.
/// @param reporter PHM entity or test double.
/// @param checkpoint_id Checkpoint identifier.
/// @param catalog Metric catalog receiving the failure self-counter.
/// @return `true` when the report succeeded; `false` after counting the failure.
template <typename Reporter>
[[nodiscard]] bool report_bridge_checkpoint(Reporter& reporter, std::uint32_t checkpoint_id,
                                            MetricCatalog& catalog) noexcept {
    if (!reporter.report_checkpoint(checkpoint_id)) {
        catalog.add_self(SelfCounterId::PhmCheckpointErrors);
        return false;
    }
    return true;
}

} // namespace nexigen::tools::bridge
