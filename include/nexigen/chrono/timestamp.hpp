// nexigen::chrono — monotonic nanosecond time source (logging design.md D2,
// relocated by the extract-chrono-module change).
//
// Timestamp is an 8-byte, trivially copyable value type wrapping a nanosecond
// count from CLOCK_MONOTONIC_RAW (the raw monotonic clock: unaffected by
// wall-clock adjustments, and by design not frequency-disciplined — fine for
// intervals and deadlines, not for absolute-time scheduling).
//
// HOT PATH: now() costs one clock_gettime call (vDSO on Linux/x86-64, no
// syscall trap), allocates nothing, locks nothing. A clock failure surfaces
// as Result<Timestamp>'s error arm (core::ErrorCode::SystemError) — never a
// silent zero and never a terminating call.
//
// Usage rule (see core/result.hpp): never call value() on the Result; branch
// on has_value() and use *res.
#pragma once

#include <compare>
#include <cstdint>
#include <ctime>
#include <expected>
#include <optional>
#include <format>
#include <string>
#include <utility>

#include <nexigen/core/error_code.hpp>

namespace nexigen::chrono {

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
/// @brief Test-only: whether the monotonic clock read should fail now.
inline bool g_clock_fault_for_test = false;
#endif

/// @brief A point in time: nanoseconds in the raw monotonic clock domain.
///
/// 8-byte, trivially copyable value type wrapping a `CLOCK_MONOTONIC_RAW`
/// nanosecond count. It carries no ownership and no clock state; reading the
/// current instant costs one `clock_gettime` call (vDSO on Linux/x86-64),
/// allocates nothing, and takes no lock, so it is safe on producer and enqueue
/// hot paths. The raw monotonic clock is unaffected by wall-clock steps but is
/// deliberately not frequency-disciplined: use it for intervals, ordering and
/// deadlines, not absolute-time scheduling.
///
/// @note Spec `chrono/timestamp`, requirement "Nanosecond timestamp value
///       type"; requirement "Hot-path safety of timestamps".
class Timestamp {
public:
    /// @brief Construct the epoch value (zero nanoseconds).
    constexpr Timestamp() noexcept = default;

    /// @brief Wrap a raw nanosecond count.
    ///
    /// @param nanoseconds Unit-bearing count of nanoseconds, not a bare integer.
    explicit constexpr Timestamp(std::uint64_t nanoseconds) noexcept : ns_{nanoseconds} {}

    /// @brief Read the current instant from `CLOCK_MONOTONIC_RAW`.
    ///
    /// Successive reads on the same thread never decrease. A failed clock read
    /// surfaces in the error arm; the call never throws and never terminates.
    ///
    /// @return The current timestamp on success, or `core::ErrorCode::SystemError`
    ///         when the clock read fails.
    /// @note Spec `chrono/timestamp`, requirement "Monotonic clock sourcing";
    ///       branch on the result, never call `value()`.
    [[nodiscard]] static core::Result<Timestamp> now() noexcept {
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
        if (g_clock_fault_for_test) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
#endif
        ::timespec ts{};
        if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        // tv_sec is signed time_t; the casts keep the math in uint64_t (no
        // -Wsign-conversion, no double promotion via the ULL literal).
        return Timestamp{static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
                         static_cast<std::uint64_t>(ts.tv_nsec)};
    }

    /// @brief Raw nanosecond count since the monotonic-raw epoch.
    ///
    /// @return The stored count, without unit conversion.
    [[nodiscard]] constexpr std::uint64_t nanoseconds() const noexcept { return ns_; }

    /// @brief Total ordering on the nanosecond count.
    ///
    /// Equality is part of the generated comparison, so deadline checks and
    /// map/set use resolve against the stored count alone.
    ///
    /// The right-hand operand is compared by its stored nanosecond count.
    ///
    /// @return The synthesized comparison category.
    /// @note Spec `chrono/timestamp`, requirement "Timestamp arithmetic".
    [[nodiscard]] constexpr auto operator<=>(const Timestamp&) const = default;

    /// @brief Deadline arithmetic: instant plus an offset.
    ///
    /// @param offset Nanoseconds to add.
    /// @return A new timestamp advanced by `offset`; wraps on `uint64_t`
    ///         overflow, which callers avoid by keeping offsets small.
    [[nodiscard]] constexpr Timestamp operator+(std::uint64_t offset) const noexcept {
        return Timestamp{ns_ + offset};
    }

    /// @brief Deadline arithmetic: instant minus an offset, saturating at zero.
    ///
    /// @param offset Nanoseconds to subtract.
    /// @return The advanced timestamp, or the epoch value when `offset` exceeds
    ///         the stored count.
    [[nodiscard]] constexpr Timestamp operator-(std::uint64_t offset) const noexcept {
        return ns_ >= offset ? Timestamp{ns_ - offset} : Timestamp{0};
    }

    /// @brief Elapsed nanoseconds between two instants, saturating at zero.
    ///
    /// `earlier > *this` yields zero instead of an unsigned wrap-around
    /// (~584 years) so a reversed subtraction stays a detectable bug.
    ///
    /// @param earlier Timestamp that should precede this one.
    /// @return The non-negative difference in nanoseconds as a Timestamp-valued
    ///         delta.
    /// @note Spec `chrono/timestamp`, requirement "Timestamp arithmetic",
    ///       scenario "Saturating backwards difference".
    [[nodiscard]] constexpr Timestamp operator-(const Timestamp& earlier) const noexcept {
        return ns_ >= earlier.ns_ ? Timestamp{ns_ - earlier.ns_} : Timestamp{0};
    }

    /// @brief Render this instant as a diagnostic string.
    ///
    /// Shows whole monotonic seconds with a nine-digit nanosecond remainder,
    /// for example `Timestamp(1.000000001s monotonic)`. Allocates a
    /// `std::string`, so it is a diagnostics/config utility and never a
    /// hot-path call.
    ///
    /// @return The rendered text.
    /// @note Spec `chrono/timestamp`, requirement "Timestamp diagnostic
    ///       string"; project mandate 9.
    [[nodiscard]] std::string to_string() const {
        std::string frac = std::to_string(ns_ % 1'000'000'000ULL);
        const std::size_t digits = frac.size();
        if (digits < 9U) {
            frac.insert(0, 9U - digits, '0');
        }
        return "Timestamp(" + std::to_string(ns_ / 1'000'000'000ULL) + '.' + frac + "s monotonic)";
    }

private:
    std::uint64_t ns_{};
};

/// @brief Free-helper mirror of `Timestamp::to_string`.
///
/// @param ts Timestamp to render.
/// @return The same text as `ts.to_string()`.
/// @note Spec `chrono/timestamp`, requirement "Timestamp diagnostic string";
///       project mandate 9.
[[nodiscard]] inline std::string to_string(const Timestamp& ts) {
    return ts.to_string();
}

static_assert(sizeof(Timestamp) == 8, "Timestamp must stay a register-sized value type");
static_assert(std::is_trivially_copyable_v<Timestamp>, "Timestamp must be trivially copyable");

} // namespace nexigen::chrono

/// @brief `std::formatter` specialization rendering the raw nanosecond count.
///
/// Formats through `std::formatter<std::uint64_t>`, so integer fill, width and
/// alignment rules apply. Required because the logging `Packable` surface
/// accepts timestamps and `std::format_string<Timestamp>` checks formattability
/// at the call site.
///
/// @note Spec `chrono/timestamp`, requirement "Nanosecond timestamp value
///       type"; project mandate 11.
template <> struct std::formatter<nexigen::chrono::Timestamp> : std::formatter<std::uint64_t> {
    /// @brief Format a timestamp as its raw nanosecond count.
    ///
    /// @tparam Ctx Format context type carrying the parsed integer specifiers.
    /// @param ts Timestamp to format.
    /// @param ctx Format context; the inherited integer fill/align rules apply.
    /// @return Iterator past the last written character.
    /// @note Project mandate 11 (`std::formatter`).
    template <class Ctx>
    constexpr auto format(const nexigen::chrono::Timestamp& ts, Ctx& ctx) const {
        return std::formatter<std::uint64_t>::format(ts.nanoseconds(), ctx);
    }
};

// nexigen::chrono — absolute TAI deadlines for `clock_nanosleep`.
//
// A TAI deadline is an absolute instant on `CLOCK_TAI`. On a kernel that
// exposes `CLOCK_TAI`, sleeping against it needs no conversion and never touches
// the hub or any published row; these helpers keep that property explicit and
// give tests one place to pin the `timespec` construction.

namespace nexigen::chrono {

/// @brief Convert an absolute TAI instant into a `timespec` deadline.
///
/// @param tai_ns Absolute `CLOCK_TAI` instant in nanoseconds; negative values
///               have no `timespec` representation before the epoch.
/// @return The deadline, or `std::nullopt` when `tai_ns` is negative or does
///         not fit `time_t`.
[[nodiscard]] inline std::optional<timespec> tai_deadline(std::int64_t tai_ns) noexcept {
    if (tai_ns < 0) {
        return std::nullopt;
    }
    timespec deadline{};
    deadline.tv_sec = static_cast<time_t>(tai_ns / 1'000'000'000LL);
    deadline.tv_nsec = static_cast<long>(tai_ns % 1'000'000'000LL);
    return deadline;
}

/// @brief Sleep until an absolute TAI deadline on `CLOCK_TAI`.
///
/// The call retries on `EINTR`, so a signal does not shorten the deadline.
///
/// @param tai_ns Absolute `CLOCK_TAI` instant in nanoseconds.
/// @return Success, `InvalidArgument` for a negative deadline, or
///         `SystemError` when the kernel clock is unavailable.
/// @note Requires `CLOCK_TAI`; a client that declared TAI must fail fast when
///       the kernel does not provide it.
[[nodiscard]] core::Status sleep_until_tai(std::int64_t tai_ns) noexcept;

} // namespace nexigen::chrono

// nexigen::chrono — UTC-offset snapshot and consumer-side conversion
// (logging design D10; spec chrono/stamp-source "UTC offset snapshot
// calibration" / "Monotonic-to-UTC conversion").
//
// Cold path (initialize / rotation boundary / flush hook): sample_utc_offset
// reads (CLOCK_REALTIME − CLOCK_MONOTONIC_RAW) at one instant; the producer
// never calls CLOCK_REALTIME — conversion to UTC happens on the consumer
// thread through utc_from_mono_ns. The body of sample_utc_offset lives in
// src/chrono/utc_offset.cpp.

namespace nexigen::chrono {

/// @brief Sample the signed `realtime` minus `monotonic_raw` clock offset.
///
/// Cold-path operation for initialize / rotation boundaries / flush hooks: two
/// clock reads at one instant, no heap allocation. The producer never calls
/// `CLOCK_REALTIME`; consumers apply this offset through `utc_from_mono_ns`.
/// The body lives in `src/chrono/utc_offset.cpp`.
///
/// @param offset_ns_out Destination for the signed offset in nanoseconds;
///        assigned only on success.
/// @return Success with `offset_ns_out` set, or `core::ErrorCode::SystemError`
///         when either clock read fails (the destination keeps its old value).
/// @note Spec `chrono/stamp-source`, requirement "UTC offset snapshot
///       calibration".
[[nodiscard]] core::Status sample_utc_offset(std::int64_t& offset_ns_out) noexcept;

/// @brief Convert a monotonic stamp to UTC using a previously sampled offset.
///
/// Pure consumer-side arithmetic: no clock access, no allocation, no shared
/// state, so any thread may call it. A monotonic event is re-bound to wall
/// time as `mono_ns + offset_ns`.
///
/// @param mono_ns Monotonic-raw nanoseconds of the event or snapshot.
/// @param offset_ns Signed offset produced by `sample_utc_offset`.
/// @return UTC nanoseconds since the Unix epoch.
/// @note Spec `chrono/stamp-source`, requirement "Monotonic-to-UTC conversion".
/// @warning Precision is bounded by the offset's two-read latency.
[[nodiscard]] inline std::int64_t utc_from_mono_ns(std::uint64_t mono_ns,
                                                   std::int64_t offset_ns) noexcept {
    return static_cast<std::int64_t>(mono_ns) + offset_ns;
}

} // namespace nexigen::chrono
