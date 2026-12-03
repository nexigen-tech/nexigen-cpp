// nexigen::chrono — testable absolute-deadline arithmetic for fixed-cadence loops.
#pragma once

#include <ctime>

namespace nexigen::chrono::detail {

/// @brief Whether `a` is strictly earlier than `b`.
///
/// @param a First deadline.
/// @param b Second deadline.
/// @return `true` when `a` precedes `b`.
[[nodiscard]] inline bool deadline_less(const ::timespec& a, const ::timespec& b) noexcept {
    return a.tv_sec < b.tv_sec || (a.tv_sec == b.tv_sec && a.tv_nsec < b.tv_nsec);
}

/// @brief Add `sec`/`nsec` to `ts`, normalizing the nanosecond field.
///
/// @param ts Deadline to advance.
/// @param sec Whole seconds to add.
/// @param nsec Sub-second nanoseconds to add.
inline void add_interval(::timespec& ts, long sec, long nsec) noexcept {
    ts.tv_sec += sec;
    ts.tv_nsec += nsec;
    while (ts.tv_nsec >= 1'000'000'000L) {
        ts.tv_nsec -= 1'000'000'000L;
        ++ts.tv_sec;
    }
}

/// @brief The next deadline one interval after `prev`, never in the past.
///
/// If `prev + interval` is already behind `now` (a slow tick), the missed
/// deadline is dropped and the result is `now + interval`, so a fixed-cadence
/// loop never chases a backlog.
///
/// @param prev Previous deadline.
/// @param now Current instant.
/// @param sec Whole seconds of the interval.
/// @param nsec Sub-second nanoseconds of the interval.
/// @return The next absolute deadline to sleep to.
[[nodiscard]] inline ::timespec next_deadline(const ::timespec& prev, const ::timespec& now,
                                              long sec, long nsec) noexcept {
    ::timespec result = prev;
    add_interval(result, sec, nsec);
    if (deadline_less(result, now)) {
        result = now;
        add_interval(result, sec, nsec);
    }
    return result;
}

} // namespace nexigen::chrono::detail
