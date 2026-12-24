// nexigen::tools::probe — lifecycle transitions and self-signal handling.
#pragma once

#include <atomic>
#include <csignal>

#include <nexigen/tools/probe/protocol/probe_lifecycle_state.hpp>

namespace nexigen::tools::probe {

/// @brief Whether a lifecycle transition is allowed.
/// @param from Current state.
/// @param to Requested state.
/// @return `true` when the transition is part of the probe state machine.
[[nodiscard]] bool probe_lifecycle_transition_allowed(protocol::ProbeLifecycleState from,
                                                      protocol::ProbeLifecycleState to) noexcept;

/// @brief Apply a transition to an atomic lifecycle state if allowed.
/// @param state Atomic lifecycle state.
/// @param to Requested state.
/// @return `true` when applied.
bool probe_transition_lifecycle(std::atomic<std::uint8_t>& state,
                                protocol::ProbeLifecycleState to) noexcept;

/// @brief Process-wide self-lifecycle stop flag set by SIGTERM/SIGINT.
[[nodiscard]] std::atomic<bool>& probe_signal_stop_flag() noexcept;

/// @brief RAII SIGTERM/SIGINT handler installation (self-lifecycle only).
class ProbeSignalGuard {
public:
    ProbeSignalGuard() noexcept;
    ~ProbeSignalGuard();
    ProbeSignalGuard(const ProbeSignalGuard&) = delete;
    ProbeSignalGuard& operator=(const ProbeSignalGuard&) = delete;

    /// @brief Whether a stop signal was observed.
    [[nodiscard]] bool stop_requested() const noexcept;

private:
    struct sigaction previous_term_{};
    struct sigaction previous_int_{};
    bool installed_ = false;
};

} // namespace nexigen::tools::probe
