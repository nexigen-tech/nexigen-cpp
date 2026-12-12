// nexigen::runtime — compiled idle-backoff helper (change split-core-runtime,
// design D3). `clamp_poll_us` and `backoff_us` stay constexpr in the header;
// the one non-constexpr operation lives here.
#include <nexigen/runtime/worker_tuning.hpp>

#include <cstdint>

#if defined(__linux__)
#include <sys/prctl.h>
#endif

namespace nexigen::runtime {

void WorkerTuning::apply_timer_slack(std::uint64_t poll_max_us) noexcept {
#if defined(__linux__) && defined(PR_SET_TIMERSLACK)
    const std::uint64_t slack_ns = poll_max_us * 500U;
    if (slack_ns > 50'000U) { // never below the kernel default (50 us)
        static_cast<void>(
            ::prctl(PR_SET_TIMERSLACK, static_cast<unsigned long>(slack_ns), 0, 0, 0));
    }
#else
    static_cast<void>(poll_max_us);
#endif
}

} // namespace nexigen::runtime
