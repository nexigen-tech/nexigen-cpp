// nexigen::exec — private runtime suite state shared with the benchmark seam
// (change latency-baseline follow-up).
//
// PRIVATE HEADER. It is listed in the exec target's private file set and is
// never installed. The supervisor translation unit owns the state; the
// benchmark-only tick object includes this header to build the same minimal
// suite the production loop uses.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <nexigen/exec/control/control_host.hpp>
#include <nexigen/exec/control/detail/execution_time_monitor.hpp>
#include <nexigen/exec/process/child_process.hpp>
#include <nexigen/exec/state/unrecoverable_state.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/suite/suite_state.hpp>

namespace nexigen::exec::detail {

/// Runtime state plus lifecycle actions for one child application.
using RuntimeApp = ChildProcess;

/// One configured initial state still being entered through the transition
/// engine.
struct PendingGroupState {
    std::string group{};  ///< Function Group name.
    std::string target{}; ///< Requested state name.
};

/// The supervisor's in-memory suite projection for one polling loop.
struct RuntimeSuite {
    const SuiteManifest* manifest{nullptr};
    std::string suite_dir{};
    std::string state_path{};
    std::string exit_path{};
    std::string stop_path{};
    SuiteState state{SuiteState::Running};
    std::uint32_t suite_restarts_used{0};
    bool suite_restart_pending{false};
    std::uint64_t next_suite_restart_ns{0};
    std::uint64_t start_mono_ns{0};
    std::vector<RuntimeApp> apps{};
    std::unique_ptr<ControlHost> control{};
    std::vector<PendingGroupState> pending_states{};
    UnrecoverableState unrecoverable{};
    ExecutionTimeMonitor execution_time{};
    bool dirty{false};
};

/// @brief Run one real supervisor tick.
///
/// Defined in the supervisor translation unit, where the tick and its helpers
/// live. It is a private detail symbol, not a public API; the benchmark-only
/// harness object calls it to measure the shipped loop.
///
/// @param suite Runtime suite owned by the caller.
/// @param manifest Manifest backing the suite.
/// @param now Monotonic-raw instant for restart-timer decisions.
void supervisor_tick(RuntimeSuite& suite, const SuiteManifest& manifest,
                     std::uint64_t now) noexcept;

} // namespace nexigen::exec::detail
