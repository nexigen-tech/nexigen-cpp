/// @file
/// @brief Policy-independent template member definitions for `Application`.
///
/// `nexigen/app/application.hpp` declares the facade without defining any
/// member body. A translation unit that calls `run(Tick)` or `logger()` includes
/// this header (or `detail/application_impl_definitions.hpp`, which includes
/// it) explicitly; `application_events.hpp` no longer provides it transitively.
///
/// @note Spec `app/compile-surface`, requirement "The application header
///       declares the facade and does not define the runtime".
#pragma once

#include <functional>
#include <string>
#include <type_traits>
#include <utility>

#include <nexigen/app/application.hpp>
#include <nexigen/core/result.hpp>

namespace nexigen::app {

template <class Policy>
template <class Tick>
[[nodiscard]] core::Result<StopReason> Application<Policy>::run(Tick&& tick) noexcept {
    if (!initialized() || shutdown_done()) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    if (has_diagnostics()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    bool wait_failed = false;
    std::function<bool()> step = [this, &tick, &wait_failed]() -> bool {
        if (!drain_inputs()) {
            wait_failed = true;
            return false;
        }
        if constexpr (std::is_invocable_r_v<bool, Tick&>) {
            return tick();
        } else {
            tick();
            return true;
        }
    };
    const core::Result<StopReason> reason = run_cycle(std::move(step));
    if (wait_failed) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return reason;
}

template <class Policy> auto Application<Policy>::logger() noexcept {
    auto erased = logger_erased();
    if (!erased) {
        return core::Result<typename Policy::Logger*>{std::unexpected(erased.error())};
    }
    return core::Result<typename Policy::Logger*>{static_cast<typename Policy::Logger*>(*erased)};
}

} // namespace nexigen::app
