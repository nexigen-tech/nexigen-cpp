// nexigen latency benchmark — scenario dispatch.
//
// The five row-producing scenarios are fixed by the spec; a COM-free build
// still names them so the failure message is explicit instead of a missing row
// (change latency-baseline, design D6).
#include "scenarios.hpp"

#include <span>

namespace nexigen::latency {

std::span<const ScenarioEntry> scenario_entries() noexcept {
    static const ScenarioEntry entries[] = {
        {"supervisor_tick", run_supervisor_tick},
        {"com_publish_receive", run_com_publish_receive},
        {"logging_emit_drain", run_logging_emit_drain},
        {"recorder_capture_pwrite", run_recorder_capture_pwrite},
        {"waitset_try_wait_drain", run_waitset_try_wait_drain},
    };
    return entries;
}

#ifndef NEXIGEN_LATENCY_HAS_COM
ScenarioOutcome run_com_publish_receive(const RunConfig& /*config*/, ScenarioStats& /*stats*/) {
    return {false, "com_publish_receive requires NEXIGEN_ENABLE_COM=ON; reconfigure with "
                   "-DNEXIGEN_ENABLE_COM=ON"};
}

ScenarioOutcome run_waitset_try_wait_drain(const RunConfig& /*config*/, ScenarioStats& /*stats*/) {
    return {false, "waitset_try_wait_drain requires NEXIGEN_ENABLE_COM=ON; reconfigure with "
                   "-DNEXIGEN_ENABLE_COM=ON"};
}
#endif

} // namespace nexigen::latency
