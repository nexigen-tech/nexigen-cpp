// nexigen::chrono — fixed-point two-state Kalman filter implementation.
#include <cstdint>
#include <limits>

#include <nexigen/chrono/detail/kalman2.hpp>
#include <nexigen/core/detail/int128.hpp>

namespace nexigen::chrono::detail {
namespace {

/// @brief Q12 fractional bits used by the covariance entries.
constexpr unsigned kQ12 = 12U;
/// @brief Gain fractional bits (Q20 keeps sub-unit gains representable).
constexpr unsigned kQ20 = 20U;
/// @brief Nanoseconds per second.
constexpr std::int64_t kNanosecondsPerSecond = 1'000'000'000LL;

using nexigen::core::detail::mul_shift_i64_signed;

/// @brief Add with saturation.
[[nodiscard]] std::int64_t add_sat(std::int64_t lhs, std::int64_t rhs) noexcept {
    if (rhs > 0 && lhs > std::numeric_limits<std::int64_t>::max() - rhs) {
        return std::numeric_limits<std::int64_t>::max();
    }
    if (rhs < 0 && lhs < std::numeric_limits<std::int64_t>::min() - rhs) {
        return std::numeric_limits<std::int64_t>::min();
    }
    return lhs + rhs;
}

/// @brief Multiply by `2^shift` and divide by a positive divisor, in 128 bits.
///
/// Computes `(value * 2^shift) / divisor` with the product widened to 128 bits,
/// so the numerator never overflows. The Kalman gains use this instead of a
/// signed `value << shift`, which is undefined behavior once the covariance has
/// grown large enough that the shifted product no longer fits. The sign is
/// applied to the magnitude and the quotient is clamped to the int64 range.
///
/// @param value Signed numerator.
/// @param shift Left shift applied before the division; must be < 64.
/// @param divisor Positive divisor.
/// @return `(value * 2^shift) / divisor`, clamped to the int64 range.
[[nodiscard]] std::int64_t mul_div_shift(std::int64_t value, unsigned shift,
                                         std::int64_t divisor) noexcept {
    const bool negative = value < 0;
    const std::uint64_t magnitude = negative ? static_cast<std::uint64_t>(-(value + 1)) + 1U
                                            : static_cast<std::uint64_t>(value);
    const std::uint64_t quotient = nexigen::core::detail::divide_u128_u64(
        nexigen::core::detail::multiply_u64(magnitude, 1ULL << shift),
        static_cast<std::uint64_t>(divisor));
    if (negative) {
        constexpr std::uint64_t limit = 1ULL << 63U;
        if (quotient >= limit) {
            return std::numeric_limits<std::int64_t>::min();
        }
        return -static_cast<std::int64_t>(quotient);
    }
    if (quotient > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        return std::numeric_limits<std::int64_t>::max();
    }
    return static_cast<std::int64_t>(quotient);
}

/// @brief Convert a nanosecond interval into Q12 seconds.
[[nodiscard]] std::int64_t dt_to_q12_seconds(std::uint64_t dt_ns) noexcept {
    if (dt_ns >= static_cast<std::uint64_t>(kNanosecondsPerSecond)) {
        const std::uint64_t seconds = dt_ns / static_cast<std::uint64_t>(kNanosecondsPerSecond);
        if (seconds >
            static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max() >> kQ12)) {
            return std::numeric_limits<std::int64_t>::max();
        }
        return static_cast<std::int64_t>(seconds) << kQ12;
    }
    return static_cast<std::int64_t>((dt_ns << kQ12) /
                                     static_cast<std::uint64_t>(kNanosecondsPerSecond));
}

/// @brief Floor integer square root.
///
/// Newton's method on the integer value; converges to `floor(sqrt(value))` and
/// needs no floating point, so the publish loop stays soft-float free.
///
/// @param value Non-negative value.
/// @return `floor(sqrt(value))`.
[[nodiscard]] std::uint64_t isqrt_u64(std::uint64_t value) noexcept {
    if (value <= 1U) {
        return value;
    }
    std::uint64_t root = value;
    std::uint64_t next = (root + value / root) / 2U;
    while (next < root) {
        root = next;
        next = (root + value / root) / 2U;
    }
    return root;
}

} // namespace

void Kalman2::reset(std::int64_t offset_ns) noexcept {
    offset_ns_ = offset_ns;
    drift_q20_ = 0;
    p00_ = config_.measurement_ns2 << kQ12;
    p01_ = 0;
    p11_ = config_.process_drift_q12;
    last_dt_ns_ = 0U;
    initialized_ = true;
}

void Kalman2::update(std::int64_t measured_offset_ns, std::uint64_t dt_ns) noexcept {
    if (!initialized_) {
        reset(measured_offset_ns);
        last_dt_ns_ = dt_ns;
        return;
    }
    const std::uint64_t interval = dt_ns == 0U ? last_dt_ns_ : dt_ns;
    last_dt_ns_ = interval;
    const std::int64_t dt_q12 = dt_to_q12_seconds(interval);

    // Predict: offset += drift * dt, P = F P F^T + Q.
    offset_ns_ = add_sat(offset_ns_, mul_shift_i64_signed(drift_q20_, dt_q12, kQ12 + kQ20));
    const std::int64_t dt_p01 = mul_shift_i64_signed(dt_q12, p01_, kQ12);
    const std::int64_t two_dt_p01 = add_sat(dt_p01, dt_p01); // 2*x without overflow
    const std::int64_t dt_p11 = mul_shift_i64_signed(dt_q12, p11_, kQ12);
    p00_ = add_sat(p00_, add_sat(two_dt_p01, mul_shift_i64_signed(dt_q12, dt_p11, kQ12)));
    p00_ = add_sat(p00_, config_.process_offset_ns2 << kQ12);
    p01_ = add_sat(p01_, dt_p11);
    p11_ = add_sat(p11_, config_.process_drift_q12);

    // Update: S = P00 + R, K = P / S.
    const std::int64_t innovation = measured_offset_ns - offset_ns_;
    const std::int64_t s = add_sat(p00_, config_.measurement_ns2 << kQ12);
    if (s <= 0) {
        return;
    }
    const std::int64_t k0 = mul_div_shift(p00_, kQ20, s);
    const std::int64_t k1 = mul_div_shift(p01_, kQ20, s);
    offset_ns_ = add_sat(offset_ns_, mul_shift_i64_signed(k0, innovation, kQ20));
    drift_q20_ = add_sat(drift_q20_, mul_shift_i64_signed(k1, innovation, 0U));
    p00_ = add_sat(p00_, -mul_shift_i64_signed(k0, p00_, kQ20));
    p01_ = add_sat(p01_, -mul_shift_i64_signed(k0, p01_, kQ20));
    p11_ = add_sat(p11_, -mul_shift_i64_signed(k1, p01_, kQ20));
    if (p00_ < 0) {
        p00_ = 0;
    }
    if (p11_ < 0) {
        p11_ = 0;
    }
}

std::int64_t Kalman2::drift_ppb() const noexcept {
    // 1 ns/s is 1e9 ppb; `mul_shift_i64_signed` keeps the product in 128 bits.
    return mul_shift_i64_signed(drift_q20_, 1'000'000'000LL, kQ20);
}

std::int64_t Kalman2::offset_sigma_ns() const noexcept {
    const std::int64_t variance = p00_ >> kQ12;
    if (variance <= 0) {
        return 0;
    }
    return static_cast<std::int64_t>(isqrt_u64(static_cast<std::uint64_t>(variance)));
}

std::int64_t Kalman2::predict_offset_ns(std::uint64_t horizon_ns) const noexcept {
    if (!initialized_) {
        return offset_ns_;
    }
    if (horizon_ns > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        return offset_ns_;
    }
    const std::int64_t horizon = static_cast<std::int64_t>(horizon_ns);
    const std::int64_t delta = mul_shift_i64_signed(drift_q20_, horizon, kQ20) /
                               kNanosecondsPerSecond;
    return add_sat(offset_ns_, delta);
}

} // namespace nexigen::chrono::detail
