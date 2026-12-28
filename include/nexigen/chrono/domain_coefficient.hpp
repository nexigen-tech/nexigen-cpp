// nexigen::chrono — one bidirectional time-domain coefficient row.
//
// A row is the whole truth about one domain for one validity interval: its
// class, epoch, name, forward and reverse anchored maps, uncertainty, lock
// state, and validity in native and hub units. The row is 128 bytes so it can
// live in the shared-memory block, history, and recorder payload without
// conversion.
//
// HOT PATH: forward/reverse conversion is pure integer arithmetic through
// `detail::int128`; no clock read, lock, or allocation.
#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/chrono/lock_state.hpp>
#include <nexigen/chrono/time_domain_class.hpp>

namespace nexigen::chrono::detail {

#if defined(__SIZEOF_INT128__)
/// @brief Compiler 128-bit signed integer when available.
__extension__ using int128 = __int128;
/// @brief Compiler 128-bit unsigned integer when available.
__extension__ using uint128 = unsigned __int128;
#else
/// @brief Portable 128-bit unsigned value.
struct uint128 {
    std::uint64_t hi{0}; ///< High 64 bits.
    std::uint64_t lo{0}; ///< Low 64 bits.
};
/// @brief Portable 128-bit signed value.
struct int128 {
    std::int64_t hi{0};  ///< High 64 bits (two's complement).
    std::uint64_t lo{0}; ///< Low 64 bits.
};
#endif

/// @brief Construct a 128-bit unsigned value from high and low halves.
/// @param hi High 64 bits.
/// @param lo Low 64 bits.
/// @return The combined value.
[[nodiscard]] inline uint128 make_u128(std::uint64_t hi, std::uint64_t lo) noexcept {
#if defined(__SIZEOF_INT128__)
    return (static_cast<uint128>(hi) << 64U) | lo;
#else
    return uint128{hi, lo};
#endif
}

/// @brief Portable 64x64 -> 128 unsigned product.
/// @param a First factor.
/// @param b Second factor.
/// @return The 128-bit product.
[[nodiscard]] inline uint128 multiply_u64(std::uint64_t a, std::uint64_t b) noexcept {
#if defined(__SIZEOF_INT128__)
    const uint128 product = static_cast<uint128>(a) * b;
    return static_cast<uint128>(product);
#else
    const std::uint64_t a_lo = a & 0xFFFF'FFFFULL;
    const std::uint64_t a_hi = a >> 32U;
    const std::uint64_t b_lo = b & 0xFFFF'FFFFULL;
    const std::uint64_t b_hi = b >> 32U;
    const std::uint64_t p0 = a_lo * b_lo;
    const std::uint64_t p1 = a_lo * b_hi;
    const std::uint64_t p2 = a_hi * b_lo;
    const std::uint64_t p3 = a_hi * b_hi;
    const std::uint64_t middle = (p0 >> 32U) + (p1 & 0xFFFF'FFFFULL) + (p2 & 0xFFFF'FFFFULL);
    uint128 result{};
    result.lo = (p0 & 0xFFFF'FFFFULL) | (middle << 32U);
    result.hi = p3 + (p1 >> 32U) + (p2 >> 32U) + (middle >> 32U);
    return result;
#endif
}

/// @brief Logical right shift of a 128-bit value.
/// @param value Value to shift.
/// @param shift Bit count; values of 128 or more yield zero.
/// @return Shifted low 64 bits.
[[nodiscard]] inline std::uint64_t shift_right_u128(uint128 value, unsigned shift) noexcept {
#if defined(__SIZEOF_INT128__)
    if (shift >= 128U) {
        return 0U;
    }
    return static_cast<std::uint64_t>(value >> shift);
#else
    if (shift >= 128U) {
        return 0U;
    }
    if (shift == 0U) {
        return value.lo;
    }
    if (shift < 64U) {
        return (value.lo >> shift) | (value.hi << (64U - shift));
    }
    if (shift == 64U) {
        return value.hi;
    }
    return value.hi >> (shift - 64U);
#endif
}

/// @brief Divide a 128-bit value by a 64-bit value.
///
/// The quotient is expected to fit 64 bits, which holds for every scale the
/// time base publishes.
///
/// @param numerator 128-bit numerator.
/// @param divisor Non-zero divisor.
/// @return Quotient low 64 bits.
[[nodiscard]] inline std::uint64_t divide_u128_u64(uint128 numerator,
                                                   std::uint64_t divisor) noexcept {
    if (divisor == 0U) {
        return 0U;
    }
#if defined(__SIZEOF_INT128__)
    return static_cast<std::uint64_t>(numerator / divisor);
#else
    std::uint64_t remainder = 0U;
    std::uint64_t quotient = 0U;
    for (int bit = 127; bit >= 0; --bit) {
        const std::uint64_t incoming =
            bit >= 64 ? ((numerator.hi >> (bit - 64)) & 1U) : ((numerator.lo >> bit) & 1U);
        remainder = (remainder << 1U) | incoming;
        if (remainder >= divisor) {
            remainder -= divisor;
            if (bit < 64) {
                quotient |= (1ULL << bit);
            }
        }
    }
    return quotient;
#endif
}

/// @brief Multiply a signed 64-bit value by an unsigned scale, then shift right.
///
/// @param value Signed value.
/// @param scale Unsigned Q-format scale.
/// @param shift Right shift applied after multiplication.
/// @return `(value * scale) >> shift`, clamped to the `int64` range.
[[nodiscard]] inline std::int64_t mul_shift_i64(std::int64_t value, std::uint64_t scale,
                                                unsigned shift) noexcept {
    const bool negative = value < 0;
    const std::uint64_t magnitude = negative ? static_cast<std::uint64_t>(-(value + 1)) + 1U
                                             : static_cast<std::uint64_t>(value);
    const uint128 product = multiply_u64(magnitude, scale);
    const std::uint64_t shifted = shift_right_u128(product, shift);
    if (negative) {
        constexpr std::uint64_t limit = 1ULL << 63U;
        if (shifted >= limit) {
            return std::numeric_limits<std::int64_t>::min();
        }
        return -static_cast<std::int64_t>(shifted);
    }
    if (shifted > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        return std::numeric_limits<std::int64_t>::max();
    }
    return static_cast<std::int64_t>(shifted);
}

/// @brief Multiply two signed 64-bit values, then shift right.
///
/// Both operands are signed; the product sign is the XOR of the operand signs
/// and the magnitudes are multiplied in 128 bits before the shift. The result
/// is clamped to the int64 range.
///
/// @param lhs Signed multiplicand.
/// @param rhs Signed multiplier.
/// @param shift Right shift applied after the product.
/// @return `(lhs * rhs) >> shift`, clamped to the int64 range.
[[nodiscard]] inline std::int64_t mul_shift_i64_signed(std::int64_t lhs, std::int64_t rhs,
                                                       unsigned shift) noexcept {
    const bool negative = (lhs < 0) != (rhs < 0);
    const std::uint64_t left =
        lhs < 0 ? static_cast<std::uint64_t>(-(lhs + 1)) + 1U : static_cast<std::uint64_t>(lhs);
    const std::uint64_t right =
        rhs < 0 ? static_cast<std::uint64_t>(-(rhs + 1)) + 1U : static_cast<std::uint64_t>(rhs);
    const std::uint64_t shifted = shift_right_u128(multiply_u64(left, right), shift);
    if (negative) {
        constexpr std::uint64_t limit = 1ULL << 63U;
        if (shifted >= limit) {
            return std::numeric_limits<std::int64_t>::min();
        }
        return -static_cast<std::int64_t>(shifted);
    }
    if (shifted > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        return std::numeric_limits<std::int64_t>::max();
    }
    return static_cast<std::int64_t>(shifted);
}

} // namespace nexigen::chrono::detail

namespace nexigen::chrono {

/// @brief Q32 fixed-point fractional bits.
inline constexpr unsigned domain_scale_shift = 32U;

/// @brief Forward anchored map: native -> hub nanoseconds.
///
/// @param native Native value.
/// @param native_anchor Native anchor.
/// @param canonical_anchor Hub anchor in nanoseconds.
/// @param scale_fwd_q32 Hub nanoseconds per native unit in Q32.
/// @return Hub nanoseconds, clamped to the int64 range.
[[nodiscard]] inline std::int64_t map_forward(std::uint64_t native, std::uint64_t native_anchor,
                                              std::int64_t canonical_anchor,
                                              std::uint64_t scale_fwd_q32) noexcept {
    const std::int64_t delta = static_cast<std::int64_t>(native - native_anchor);
    const std::int64_t scaled = detail::mul_shift_i64(delta, scale_fwd_q32, domain_scale_shift);
    const std::int64_t anchor = canonical_anchor;
    if (scaled > 0 && anchor > std::numeric_limits<std::int64_t>::max() - scaled) {
        return std::numeric_limits<std::int64_t>::max();
    }
    if (scaled < 0 && anchor < std::numeric_limits<std::int64_t>::min() - scaled) {
        return std::numeric_limits<std::int64_t>::min();
    }
    return anchor + scaled;
}

/// @brief Reverse anchored map: hub nanoseconds -> native.
///
/// @param canonical Hub value in nanoseconds.
/// @param canonical_anchor Hub anchor in nanoseconds.
/// @param native_anchor Native anchor.
/// @param scale_rev_q32 Native units per hub nanosecond in Q32.
/// @return Native value, saturated at the uint64 range.
[[nodiscard]] inline std::uint64_t map_reverse(std::int64_t canonical,
                                               std::int64_t canonical_anchor,
                                               std::uint64_t native_anchor,
                                               std::uint64_t scale_rev_q32) noexcept {
    const std::int64_t delta = canonical - canonical_anchor;
    const std::int64_t scaled = detail::mul_shift_i64(delta, scale_rev_q32, domain_scale_shift);
    if (scaled < 0) {
        const std::uint64_t magnitude = static_cast<std::uint64_t>(-(scaled + 1)) + 1U;
        return native_anchor > magnitude ? native_anchor - magnitude : 0U;
    }
    const std::uint64_t addition = static_cast<std::uint64_t>(scaled);
    if (native_anchor > std::numeric_limits<std::uint64_t>::max() - addition) {
        return std::numeric_limits<std::uint64_t>::max();
    }
    return native_anchor + addition;
}

/// @brief Reciprocal Q32 scale: native units per hub nanosecond.
///
/// @param scale_fwd_q32 Hub nanoseconds per native unit in Q32.
/// @return Reciprocal scale, or zero for a non-positive input.
[[nodiscard]] inline std::uint64_t reciprocal_scale_q32(std::uint64_t scale_fwd_q32) noexcept {
    if (scale_fwd_q32 == 0U) {
        return 0U;
    }
    return detail::divide_u128_u64(detail::make_u128(1U, 0U), scale_fwd_q32);
}

/// @brief Whether a domain scale moved by more than one part per million.
///
/// `difference > published / 1e6` is exactly `difference * 1e6 > published`
/// without the 64-bit overflow the product could suffer for a pathological
/// scale.
///
/// @param candidate Newly sampled Q32 scale.
/// @param published Last published Q32 scale.
/// @return `true` when the scales differ by more than 1 ppm of `published`.
[[nodiscard]] inline bool scale_moved_ppm(std::uint64_t candidate,
                                          std::uint64_t published) noexcept {
    const std::uint64_t difference =
        candidate > published ? candidate - published : published - candidate;
    return difference > published / 1'000'000U;
}

/// @brief Affine maps and validity interval of one time domain.
///
/// `native_anchor` and `canonical_anchor_ns` are one measured pair. The forward
/// map converts native units to hub nanoseconds; the reverse map converts hub
/// nanoseconds back to native units. Both scales are Q32.
///
/// "canonical" in these field names is the design's wire term for hub units
/// (`CLOCK_MONOTONIC_RAW`); it is not a domain or class name.
///
/// @note Spec `chrono/time-base`, requirement "Domain coefficient row".
struct alignas(64) DomainCoefficient {
    static constexpr std::uint16_t has_reverse_bit = 1U << 0U; ///< Reverse map is valid.
    static constexpr std::uint16_t latched_bit = 1U << 1U;     ///< Pair came from a latch.
    static constexpr std::uint16_t ptm_capable_bit = 1U << 2U; ///< Device supports PCIe PTM.
    static constexpr std::uint16_t manual_pair_bit = 1U << 3U; ///< Software-read pair.

    std::uint16_t domain_id{0};                                 ///< Stable domain identity.
    TimeDomainClass domain_class{TimeDomainClass::DeviceClock}; ///< Domain role.
    LockState lock{LockState::Unsupported};                     ///< Measurement state.
    std::uint16_t flags{0};                                     ///< Domain flags.
    std::uint16_t reserved0{0};                                 ///< Reserved; zero in this version.
    std::uint64_t epoch{0};                                     ///< Domain lifecycle epoch.
    std::uint64_t native_anchor{0};           ///< Native value of the anchor pair.
    std::int64_t canonical_anchor_ns{0};      ///< Hub instant of the anchor pair.
    std::uint64_t scale_fwd_q32{1ULL << 32U}; ///< Hub ns per native unit, Q32.
    std::uint64_t scale_rev_q32{1ULL << 32U}; ///< Native units per hub ns, Q32.
    std::uint64_t unc_ns{0};                  ///< Map uncertainty in nanoseconds.
    std::uint64_t valid_from_native{0};       ///< First native value covered.
    std::uint64_t valid_to_native{
        std::numeric_limits<std::uint64_t>::max()}; ///< Last native value covered.
    std::uint64_t valid_from_canonical{0};          ///< First hub instant covered.
    std::uint64_t valid_to_canonical{std::numeric_limits<std::uint64_t>::max()}; ///< Last instant.
    char name[16]{};             ///< Stable domain name (NUL-terminated).
    std::uint8_t reserved[24]{}; ///< Reserved; zero in this version.

    /// @brief Whether the reverse map is valid.
    /// @return `true` when `scale_rev_q32` may be applied.
    /// @note Spec `chrono/time-base`, requirement "Domain coefficient row".
    [[nodiscard]] constexpr bool has_reverse() const noexcept {
        return (flags & has_reverse_bit) != 0U;
    }

    /// @brief Whether the pair came from a hardware latch.
    /// @return `true` for a latched register pair or cross-timestamp.
    /// @note Spec `chrono/time-base`, requirement "Hardware domain access modes".
    [[nodiscard]] constexpr bool latched() const noexcept { return (flags & latched_bit) != 0U; }

    /// @brief Whether the device supports PCIe PTM.
    /// @return `true` when the firmware advertised the PTM capability.
    /// @note Spec `chrono/time-base`, requirement "Hardware domain access modes".
    [[nodiscard]] constexpr bool ptm_capable() const noexcept {
        return (flags & ptm_capable_bit) != 0U;
    }

    /// @brief Whether the pair is a software-read manual pair.
    /// @return `true` when the counter and hub clock were read in software.
    /// @note Spec `chrono/time-base`, requirement "Hardware domain access modes".
    [[nodiscard]] constexpr bool manual_pair() const noexcept {
        return (flags & manual_pair_bit) != 0U;
    }

    /// @brief The stored domain name as a view.
    /// @return Text up to the NUL terminator of `name`.
    /// @note Spec `chrono/time-base`, requirement "Domain coefficient row".
    [[nodiscard]] std::string_view name_view() const noexcept;

    /// @brief Render the row as a diagnostic string.
    /// @return Text naming the id, class, epoch, maps, validity and flags.
    /// @note Spec `chrono/time-base`, requirement "Time-base serialization";
    ///       cold path only (allocates).
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free-helper mirror of `DomainCoefficient::to_string`.
[[nodiscard]] std::string to_string(const DomainCoefficient& coefficient);

/// @brief Forward map: native value to hub nanoseconds.
///
/// @param coefficient Row.
/// @param native Value inside the row's native validity.
/// @return Hub nanoseconds.
/// @note Hot path safe.
[[nodiscard]] inline std::int64_t canonical_from_native(const DomainCoefficient& coefficient,
                                                        std::uint64_t native) noexcept {
    return map_forward(native, coefficient.native_anchor, coefficient.canonical_anchor_ns,
                       coefficient.scale_fwd_q32);
}

/// @brief Reverse map: hub nanoseconds to the native domain.
///
/// @param coefficient Row.
/// @param canonical Hub value inside the row's canonical validity.
/// @return Native value; zero or saturated when the row has no reverse map.
/// @note Hot path safe.
[[nodiscard]] inline std::uint64_t native_from_canonical(const DomainCoefficient& coefficient,
                                                         std::int64_t canonical) noexcept {
    if (!coefficient.has_reverse()) {
        return 0U;
    }
    return map_reverse(canonical, coefficient.canonical_anchor_ns, coefficient.native_anchor,
                       coefficient.scale_rev_q32);
}

/// @brief Whether a native value is inside the row's native validity.
[[nodiscard]] inline bool contains_native(const DomainCoefficient& coefficient,
                                          std::uint64_t native) noexcept {
    return native >= coefficient.valid_from_native && native <= coefficient.valid_to_native;
}

/// @brief Whether a hub instant is inside the row's canonical validity.
[[nodiscard]] inline bool contains_canonical(const DomainCoefficient& coefficient,
                                             std::uint64_t canonical_ns) noexcept {
    return canonical_ns >= coefficient.valid_from_canonical &&
           canonical_ns <= coefficient.valid_to_canonical;
}

/// @brief Serialize a row as JSON (cold path only).
void to_json(nlohmann::json& j, const DomainCoefficient& coefficient);

/// @brief Parse a row from JSON, non-throwing.
void from_json(const nlohmann::json& j, DomainCoefficient& coefficient) noexcept;

static_assert(sizeof(DomainCoefficient) == 128U, "a coefficient row is two cache lines");
static_assert(alignof(DomainCoefficient) == 64U, "a coefficient row starts on a cache line");
static_assert(offsetof(DomainCoefficient, name) == 88U, "row name offset is a wire constant");

} // namespace nexigen::chrono
