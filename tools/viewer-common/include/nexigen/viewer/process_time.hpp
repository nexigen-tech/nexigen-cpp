// nexigen_viewer_common — shared process CPU-time sampling (change
// viewer-ui-convergence).
//
// Generic, GUI-free helper shared by the desktop viewers. Monotonic clock
// sampling stays per viewer because their clock sources differ.
#pragma once

#include <cstdint>
#include <ctime>

namespace nexigen::viewer {

/// @brief Sample process CPU time from `CLOCK_PROCESS_CPUTIME_ID`.
/// @return Process CPU time in nanoseconds, or zero on clock failure.
[[nodiscard]] inline std::uint64_t process_cpu_ns() noexcept {
    timespec value{};
    if (::clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &value) != 0) {
        return 0U;
    }
    return static_cast<std::uint64_t>(value.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(value.tv_nsec);
}

} // namespace nexigen::viewer
