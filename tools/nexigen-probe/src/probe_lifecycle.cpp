// nexigen::tools::probe — lifecycle transitions and self-signal handling.
#include "nexigen/tools/probe/probe_lifecycle.hpp"

#include <utility>

namespace nexigen::tools::probe {

static_assert(std::atomic<bool>::is_always_lock_free,
              "probe signal stop flag must be async-signal-safe");

namespace {

void handle_stop_signal(int /*signal*/) noexcept {
    probe_signal_stop_flag().store(true, std::memory_order_release);
}

} // namespace

bool probe_lifecycle_transition_allowed(protocol::ProbeLifecycleState from,
                                        protocol::ProbeLifecycleState to) noexcept {
    using S = protocol::ProbeLifecycleState;
    static constexpr std::pair<S, S> kAllowed[] = {
        {S::Disabled, S::Starting}, {S::Disabled, S::Failed},   {S::Starting, S::Running},
        {S::Starting, S::Degraded}, {S::Starting, S::Stopping}, {S::Starting, S::Failed},
        {S::Running, S::Degraded},  {S::Running, S::Stopping},  {S::Running, S::Failed},
        {S::Degraded, S::Running},  {S::Degraded, S::Stopping}, {S::Degraded, S::Failed},
        {S::Stopping, S::Stopped},  {S::Stopping, S::Failed},   {S::Stopped, S::Starting},
        {S::Failed, S::Starting},
    };
    for (const auto& [a, b] : kAllowed) {
        if (a == from && b == to) return true;
    }
    return false;
}

bool probe_transition_lifecycle(std::atomic<std::uint8_t>& state,
                                protocol::ProbeLifecycleState to) noexcept {
    const auto from =
        static_cast<protocol::ProbeLifecycleState>(state.load(std::memory_order_acquire));
    if (!probe_lifecycle_transition_allowed(from, to)) {
        return false;
    }
    state.store(static_cast<std::uint8_t>(to), std::memory_order_release);
    return true;
}

std::atomic<bool>& probe_signal_stop_flag() noexcept {
    static std::atomic<bool> flag{false};
    return flag;
}

ProbeSignalGuard::ProbeSignalGuard() noexcept {
    probe_signal_stop_flag().store(false, std::memory_order_release);
    struct sigaction action{};
    action.sa_handler = &handle_stop_signal;
    ::sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    installed_ = ::sigaction(SIGTERM, &action, &previous_term_) == 0 &&
                 ::sigaction(SIGINT, &action, &previous_int_) == 0;
}

ProbeSignalGuard::~ProbeSignalGuard() {
    if (installed_) {
        static_cast<void>(::sigaction(SIGTERM, &previous_term_, nullptr));
        static_cast<void>(::sigaction(SIGINT, &previous_int_, nullptr));
    }
}

bool ProbeSignalGuard::stop_requested() const noexcept {
    return probe_signal_stop_flag().load(std::memory_order_acquire);
}

} // namespace nexigen::tools::probe
