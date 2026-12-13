// nexigen latency benchmark — raw monotonic clock and CPU affinity.
//
// Measurement placement, not a library policy: the harness pins its own thread
// with sched_setaffinity and reads CLOCK_MONOTONIC_RAW so `adjtime`/NTP slews
// cannot distort a nanosecond sample (change latency-baseline, design D2/D3).
// A refused pin is a loud error, never an unpinned row.
#pragma once

#include <cerrno>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include <sched.h>
#include <time.h>
#include <unistd.h>

namespace nexigen::latency {

/// @brief Wall-clock nanoseconds from `CLOCK_MONOTONIC_RAW`.
///
/// Raw monotonic is immune to `adjtime`/NTP frequency slews, which is why the
/// harness does not use `std::chrono::steady_clock` (that maps to
/// `CLOCK_MONOTONIC`). The call cannot fail for this clock id; `verify_clock()`
/// proves it at startup so the measured loop needs no error branch.
[[nodiscard]] inline std::uint64_t raw_monotonic_ns() noexcept {
    timespec now{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &now) != 0) {
        return 0;
    }
    return static_cast<std::uint64_t>(now.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(now.tv_nsec);
}

/// @brief Prove that the raw clock is readable and strictly increasing.
///
/// @return `true` when two reads are non-zero and ordered.
[[nodiscard]] inline bool verify_clock() noexcept {
    const std::uint64_t first = raw_monotonic_ns();
    const std::uint64_t second = raw_monotonic_ns();
    return first != 0 && second >= first;
}

/// @brief Parse the `--cpu` value.
///
/// @param text Decimal CPU index.
/// @param cpu Receives the parsed index on success.
/// @return `true` for an index in `[0, CPU_SETSIZE)`.
[[nodiscard]] inline bool parse_cpu(std::string_view text, int& cpu) noexcept {
    if (text.empty()) {
        return false;
    }
    int parsed = 0;
    const char* begin = text.data();
    const char* end = begin + text.size();
    const auto result = std::from_chars(begin, end, parsed);
    if (result.ec != std::errc{} || result.ptr != end || parsed < 0 || parsed >= CPU_SETSIZE) {
        return false;
    }
    cpu = parsed;
    return true;
}

/// @brief The lowest CPU currently allowed for this process.
///
/// @param cpu Receives the index.
/// @return `false` when the affinity mask cannot be read or is empty.
[[nodiscard]] inline bool lowest_allowed_cpu(int& cpu) noexcept {
    cpu_set_t allowed{};
    CPU_ZERO(&allowed);
    if (::sched_getaffinity(0, sizeof(allowed), &allowed) != 0) {
        return false;
    }
    for (int index = 0; index < CPU_SETSIZE; ++index) {
        if (CPU_ISSET(static_cast<std::size_t>(index), &allowed)) {
            cpu = index;
            return true;
        }
    }
    return false;
}

/// @brief Pin the calling thread to one CPU.
///
/// @param cpu Requested CPU, or `std::nullopt` for the lowest allowed CPU.
/// @param pinned_cpu Receives the CPU actually pinned to.
/// @return Empty text on success; otherwise a message naming the CPU and the
///         `sched_setaffinity` errno.
[[nodiscard]] inline std::string pin_current_thread(std::optional<int> cpu, int& pinned_cpu) {
    int target = 0;
    if (cpu.has_value()) {
        target = *cpu;
    } else if (!lowest_allowed_cpu(target)) {
        return "sched_getaffinity failed: cannot read the allowed CPU set";
    }

    cpu_set_t desired{};
    CPU_ZERO(&desired);
    CPU_SET(static_cast<std::size_t>(target), &desired);
    if (::sched_setaffinity(0, sizeof(desired), &desired) != 0) {
        return "sched_setaffinity to CPU " + std::to_string(target) +
               " failed: " + std::strerror(errno);
    }
    pinned_cpu = target;
    return {};
}

} // namespace nexigen::latency
