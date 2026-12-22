// nexigen::metrics — shared instrument boilerplate (detail).
//
// Every instrument repeats the same classification scaffolding: the
// type-erased destroy hook, the kind/concurrency/access/reset + identity
// prefix of a harvested record, and the kind/concurrency/access/reset
// classification in to_string/to_json. These free helpers centralize that
// boilerplate so it lives in one place.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/metrics/metric_snapshot.hpp>
#include <nexigen/metrics/access_policy.hpp>
#include <nexigen/metrics/concurrency_policy.hpp>
#include <nexigen/metrics/metric_kind.hpp>
#include <nexigen/metrics/reset_policy.hpp>
#include <nexigen/metrics/seq_lock_bank.hpp>
#include <nexigen/metrics/sharded_scalar.hpp>

namespace nexigen::metrics::detail {

/// @brief Placement-destruct an instrument through its type-erased destroy hook.
///
/// The instrument's destructor is public, so no friendship is required; the
/// registry stores this instantiation next to the erased object pointer.
///
/// @tparam Instrument Concrete instrument type to destroy.
/// @param object Pointer to the fully constructed instrument; must be non-null
///        and must point to an object of exactly `Instrument`.
template <class Instrument> void destroy_instrument(void* object) noexcept {
    static_cast<Instrument*>(object)->~Instrument();
}

/// @brief Build the classification and identity prefix of a harvested record.
///
/// The kind-specific payload (scalar, statistics, histogram, state) is filled
/// separately by the instrument; this helper only stamps the policy enums and
/// copies the identity.
///
/// @param kind Instrument kind stored in the record.
/// @param concurrency Concurrency policy the instrument was created with.
/// @param access Access policy the instrument was created with.
/// @param reset Reset policy the instrument was created with.
/// @param identity Meter/metric identity to copy, or `nullptr` to leave the
///        record identity zeroed.
/// @return A record with classification and identity set and the payload zeroed.
inline MetricRecord make_record(MetricKind kind, ConcurrencyPolicy concurrency, AccessPolicy access,
                                ResetPolicy reset, const MetricIdentity* identity) {
    MetricRecord record{};
    record.kind = kind;
    record.concurrency = concurrency;
    record.access = access;
    record.reset = reset;
    if (identity != nullptr) {
        record.identity = *identity;
    }
    return record;
}

/// @brief Append the `kind/concurrency/access/reset` classification to a diagnostic.
///
/// @param out Destination string, appended in place.
/// @param kind Instrument kind to render.
/// @param concurrency Concurrency policy to render.
/// @param access Access policy to render.
/// @param reset Reset policy to render.
/// @note Uses the constexpr enum `to_string` helpers (project mandate 9);
///       allocates as part of the diagnostic string, so cold path only.
inline void append_classification(std::string& out, MetricKind kind, ConcurrencyPolicy concurrency,
                                  AccessPolicy access, ResetPolicy reset) {
    out += std::string(metrics::to_string(kind));
    out += ", concurrency=" + std::string(metrics::to_string(concurrency));
    out += ", access=" + std::string(metrics::to_string(access));
    out += ", reset=" + std::string(metrics::to_string(reset));
}

/// @brief Write the `kind/concurrency/access/reset` classification as JSON.
///
/// @param j Destination JSON object; overwritten with the four canonical name
///        strings.
/// @param kind Instrument kind to render.
/// @param concurrency Concurrency policy to render.
/// @param access Access policy to render.
/// @param reset Reset policy to render.
/// @note Project mandate 10 (JSON); allocates, cold path only. The body lives
///       in `src/metrics/snapshot_format.cpp` so inline `to_json` templates stay
///       parser-free.
void write_classification_json(nlohmann::json& j, MetricKind kind, ConcurrencyPolicy concurrency,
                               AccessPolicy access, ResetPolicy reset) noexcept;

/// @brief Write a counter's `value` field (compiled cold-path helper).
/// @param j Destination JSON object.
/// @param value Current counter value.
void write_counter_value_json(nlohmann::json& j, std::uint64_t value) noexcept;

/// @brief Write an int64 gauge's `value` field (compiled cold-path helper).
/// @param j Destination JSON object.
/// @param value Current gauge value.
void write_gauge_value_json(nlohmann::json& j, std::int64_t value) noexcept;

/// @brief Write a double gauge's `value` field (compiled cold-path helper).
/// @param j Destination JSON object.
/// @param value Current gauge value.
void write_gauge_value_json(nlohmann::json& j, double value) noexcept;

/// @brief Write a state gauge's `value` string field (compiled cold-path helper).
/// @param j Destination JSON object.
/// @param value Current state text.
void write_state_gauge_value_json(nlohmann::json& j, std::string_view value) noexcept;

/// @brief Write a descriptive-statistics snapshot into `statistics`.
/// @param j Destination JSON object.
/// @param snapshot Current statistics snapshot.
void write_statistics_field_json(nlohmann::json& j, const StatisticsSnapshot& snapshot) noexcept;

/// @brief Write an explicit histogram's `bounds` count (compiled helper).
/// @param j Destination JSON object.
/// @param bounds Configured explicit bound count.
void write_explicit_histogram_bounds_json(nlohmann::json& j, std::uint32_t bounds) noexcept;

/// @brief Write an exponential histogram's `scale` field (compiled helper).
/// @param j Destination JSON object.
/// @param scale Configured scale.
void write_exponential_histogram_scale_json(nlohmann::json& j, std::int32_t scale) noexcept;

/// @brief Number of inline bucket counters kept per recording slot.
///
/// A slot that cannot hold the observed value range coarsens until it fits
/// within this fixed window, so recording never allocates.
inline constexpr std::size_t max_exponential_buckets = 256;

/// @brief Highest supported scale, i.e. the finest bucket resolution.
///
/// At scale 20 each power-of-two octave is split into `2^20` intervals, one per
/// entry of the shared boundary table.
inline constexpr std::int32_t max_exponential_scale = 20;

/// @brief Sentinel for "the window has not been anchored yet".
inline constexpr std::int64_t unanchored_index = std::numeric_limits<std::int64_t>::min();

/// @brief Lower octave of the shared fallback window.
///
/// The fixed scale-0 bucket range `[fallback_window_base, fallback_window_base +
/// 256)` covers octaves 2^-128 .. 2^128; more extreme values fold into the edge
/// buckets. The window never coarsens, so the fallback shard stays exact under
/// contention.
inline constexpr std::int64_t fallback_window_base = -128;

/// @brief Floor division by a power of two, portable for negative values.
///
/// Avoids the implementation-defined right shift of negative integers, so index
/// rebasing is well-defined on every platform.
///
/// @param value Dividend (may be negative).
/// @param shift Base-2 logarithm of the divisor; `0` returns `value` unchanged.
/// @return `floor(value / 2^shift)`.
[[nodiscard]] inline std::int64_t floor_div_pow2(std::int64_t value, std::uint32_t shift) noexcept {
    if (shift == 0U) {
        return value;
    }
    if (value >= 0) {
        return value >> shift;
    }
    const std::int64_t magnitude = -value;
    return -((magnitude + ((1LL << shift) - 1LL)) >> shift);
}

/// @brief Bit width of the shared boundary table: `2^20` entries.
///
/// Bucket `i`'s exact geometric lower edge at scale `s` is
/// `B(i) = 2^(i / 2^s)` for base `2^(2^-s)` (design D11). One table serves every
/// scale: `factor_s[r] = master[r << (20 - s)]`, so the edges agree bit-for-bit
/// with `std::pow(2.0, r / 2^s)`.
inline constexpr std::int32_t boundary_master_bits = 20;
/// @brief Number of entries in the shared boundary table.
inline constexpr std::size_t boundary_master_size = std::size_t{1} << boundary_master_bits;

/// @brief Lazily generated, process-wide table of exact bucket lower edges.
///
/// Entry `r` holds `2^(r / 2^20)`; a scale `s` bucket edge reads
/// `master[r << (20 - s)]`. Generated once on the first exponential-histogram
/// creation, in static storage: zero heap allocation and demand-paged, so a
/// scale-10 user touches only 8 KiB of it.
///
/// @return Pointer to the first of `boundary_master_size` doubles, valid for
///         the lifetime of the process.
/// @note Cold path; thread-safe initialization is guaranteed by the language.
[[nodiscard]] inline const double* boundary_master() noexcept {
    static const std::array<double, boundary_master_size> table = [] {
        std::array<double, boundary_master_size> out{};
        for (std::size_t r = 0; r < boundary_master_size; ++r) {
            out[r] =
                std::pow(2.0, static_cast<double>(r) / static_cast<double>(boundary_master_size));
        }
        return out;
    }();
    return table.data();
}

/// @brief Exact lower edge `B(i) = 2^(i / 2^scale)` of bucket `i`.
///
/// @param index Bucket index; may be negative.
/// @param scale Effective scale, clamped to `[0, boundary_master_bits]` here.
/// @return The exact, representable double lower bound of the bucket.
/// @note Spec `metrics/exponential-histogram`, requirement "Bitwise bucket index
///       mapping".
/// @note Cold path: only snapshots and the bounded index correction call it.
[[nodiscard]] inline double bucket_lower_edge(std::int64_t index, std::int32_t scale) noexcept {
    const std::int32_t s =
        (scale < 0) ? 0 : ((scale > boundary_master_bits) ? boundary_master_bits : scale);
    const std::int64_t quotient = floor_div_pow2(index, static_cast<std::uint32_t>(s));
    const std::int64_t remainder = index - (quotient << s); // 0 <= remainder < 2^s
    return std::ldexp(
        boundary_master()[static_cast<std::size_t>(remainder) << (boundary_master_bits - s)],
        static_cast<int>(quotient));
}

/// @brief Bucket index of a positive finite value at the given scale.
///
/// Computes the exact `floor(2^scale * log2(v))`, so bucket `i` covers
/// `[B(i), B(i+1))` (design D11). Work is O(1) and bounded: IEEE-754 exponent
/// and mantissa extraction via `std::bit_cast`, a small log2 lookup, and at most
/// four boundary corrections — no `std::log`, `std::log2` or allocation per
/// record.
///
/// @param value Positive, finite sample value.
/// @param scale Effective scale in `[0, max_exponential_scale]`.
/// @return The bucket index; monotonic in `value`.
/// @note Spec `metrics/exponential-histogram`, requirement "Bitwise bucket index
///       mapping".
[[nodiscard]] inline std::int64_t exponential_index(double value, std::int32_t scale) noexcept {
    // Normalize subnormals exactly (v * 2^64 is normal) and work entirely in
    // the scaled domain: there the boundary doubles cannot collapse onto the
    // subnormal grid, so the correction comparisons stay decisive. The index
    // is compensated by shift * 2^scale at the end.
    double probe = value;
    std::int64_t shift = 0;
    std::uint64_t bits = std::bit_cast<std::uint64_t>(probe);
    if (((bits >> 52U) & 0x7FFU) == 0U) {
        probe = value * 0x1p64;
        shift = 64;
        bits = std::bit_cast<std::uint64_t>(probe);
    }
    const std::int64_t exponent = static_cast<std::int64_t>((bits >> 52U) & 0x7FFU) - 1023;
    const double m = static_cast<double>(bits & ((1ULL << 52U) - 1ULL)) * 0x1p-52; // [0, 1)

    // Candidate for floor(2^scale * log2(1 + m)): log2 lookup on the top 8
    // fraction bits plus a quadratic fit on the residual — error far below one
    // index unit at every supported scale, so the correction rarely moves.
    static const std::array<double, 256> log2_lookup = [] {
        std::array<double, 256> out{};
        for (std::size_t i = 0; i < out.size(); ++i) {
            out[i] = std::log2(1.0 + static_cast<double>(i) / 256.0);
        }
        return out;
    }();
    const std::size_t hi_index = static_cast<std::size_t>(m * 256.0);
    const double hi = static_cast<double>(hi_index) / 256.0;
    const double z = (m - hi) / (1.0 + hi); // [0, 2^-8)
    constexpr double log2e = 1.4426950408889634;
    const double approx = (log2_lookup[hi_index] + (z - 0.5 * z * z) * log2e) *
                          static_cast<double>(std::size_t{1} << scale);
    std::int64_t index =
        (exponent << scale) + static_cast<std::int64_t>(approx < 0.0 ? approx - 1.0 : approx);

    // Bounded correction against the exact boundaries (design D11).
    for (int step = 0; step < 4; ++step) {
        if (probe < bucket_lower_edge(index, scale)) {
            --index;
            continue;
        }
        if (probe >= bucket_lower_edge(index + 1, scale)) {
            ++index;
            continue;
        }
        break;
    }
    return index - (shift << scale);
}

/// @brief One exponential bank: buckets, window anchor and running summary.
///
/// `base_index` anchors the 256-entry bucket window in index space and
/// `effective_scale` records the resolution in force after any coarsening. A
/// bank is the consistency unit of the instrument, copied out under the
/// sequence handshake. `alignas(64)` keeps neighbouring slots' banks apart.
///
/// @note Spec `metrics/exponential-histogram`, requirement "Bounded bucket
///       storage and coarsening".
struct alignas(64) ExponentialBank {
    /// @brief Plain, non-atomic copy of one bank's contents (harvest side).
    ///
    /// `base_index == unanchored_index` means the bank has not seen a sample
    /// yet; `count` excludes zeros, which the instrument tracks separately.
    struct View {
        /// @brief Per-bucket sample counts; index `j` is `base_index + j`.
        std::uint64_t buckets[max_exponential_buckets]{};
        /// @brief Total positive samples folded into the bank.
        std::uint64_t count{0};
        /// @brief Sum of the recorded values.
        double sum{0.0};
        /// @brief Smallest recorded value; meaningful only when `count > 0`.
        double minimum{0.0};
        /// @brief Largest recorded value; meaningful only when `count > 0`.
        double maximum{0.0};
        /// @brief Resolution in force after any coarsening.
        std::int32_t effective_scale{0};
        /// @brief Bucket index of `buckets[0]`, or `unanchored_index`.
        std::int64_t base_index{unanchored_index};
    };

    /// @brief Bucket counters, indexed relative to `base_index`.
    std::atomic<std::uint64_t> buckets[max_exponential_buckets]{};
    /// @brief Total positive samples in the bank.
    std::atomic<std::uint64_t> count{0};
    /// @brief Samples recorded at exactly zero (tracked per bank).
    std::atomic<std::uint64_t> zero_count{0};
    /// @brief Sum of the recorded values.
    std::atomic<double> sum{0.0};
    /// @brief Smallest recorded value, seeded at +infinity.
    std::atomic<double> minimum{std::numeric_limits<double>::infinity()};
    /// @brief Largest recorded value, seeded at -infinity.
    std::atomic<double> maximum{-std::numeric_limits<double>::infinity()};
    /// @brief First bucket index of the window, or `unanchored_index`.
    std::atomic<std::int64_t> base_index{unanchored_index};
    /// @brief Current resolution of the window.
    std::atomic<std::int32_t> effective_scale{0};

    /// @brief Reset the bank to empty, unanchored and at scale 0.
    ///
    /// Cold path; only a harvest holding the sequence handshake may call it.
    void clear() noexcept {
        for (std::size_t i = 0; i < max_exponential_buckets; ++i) {
            buckets[i].store(0, std::memory_order_relaxed);
        }
        count.store(0, std::memory_order_relaxed);
        zero_count.store(0, std::memory_order_relaxed);
        sum.store(0.0, std::memory_order_relaxed);
        minimum.store(std::numeric_limits<double>::infinity(), std::memory_order_relaxed);
        maximum.store(-std::numeric_limits<double>::infinity(), std::memory_order_relaxed);
        base_index.store(unanchored_index, std::memory_order_relaxed);
    }

    /// @brief Copy the bank without consuming it (Cumulative harvests).
    ///
    /// @return A plain `View` of the current buckets, window and summary.
    /// @note Callers must hold the sequence handshake while copying a
    ///       multi-writer bank; the loads themselves are relaxed.
    [[nodiscard]] View load_view() const noexcept {
        View view{};
        for (std::size_t i = 0; i < max_exponential_buckets; ++i) {
            view.buckets[i] = buckets[i].load(std::memory_order_relaxed);
        }
        view.count = count.load(std::memory_order_relaxed);
        view.sum = sum.load(std::memory_order_relaxed);
        view.minimum = minimum.load(std::memory_order_relaxed);
        view.maximum = maximum.load(std::memory_order_relaxed);
        view.effective_scale = effective_scale.load(std::memory_order_relaxed);
        view.base_index = base_index.load(std::memory_order_relaxed);
        return view;
    }

    /// @brief Consuming copy for the multi-writer fallback bank.
    ///
    /// Each counter and summary field is exchanged to its empty value, so every
    /// update lands in exactly one window. A single record can straddle two
    /// fields because the exchanges are not one atomic operation; that
    /// record-level straddle is documented in design D15.
    ///
    /// @return A plain `View` of the harvested buckets and summary.
    /// @note Spec `metrics/exponential-histogram`, requirement "Exponential
    ///       histogram reset windows".
    [[nodiscard]] View take_view() noexcept {
        View view{};
        for (std::size_t i = 0; i < max_exponential_buckets; ++i) {
            view.buckets[i] = buckets[i].exchange(0U, std::memory_order_relaxed);
        }
        view.count = count.exchange(0U, std::memory_order_relaxed);
        view.sum = sum.exchange(0.0, std::memory_order_relaxed);
        view.minimum =
            minimum.exchange(std::numeric_limits<double>::infinity(), std::memory_order_relaxed);
        view.maximum =
            maximum.exchange(-std::numeric_limits<double>::infinity(), std::memory_order_relaxed);
        view.effective_scale = effective_scale.load(std::memory_order_relaxed);
        view.base_index = base_index.load(std::memory_order_relaxed);
        return view;
    }

    /// @brief Fold one bank view into a merged frame at a common scale.
    ///
    /// Rebases the bank's index space onto `merged_scale` (finer banks shift
    /// down, the scale-0 fallback up) and folds out-of-window buckets into the
    /// edge buckets, so no sample is dropped.
    ///
    /// @param view Bank copy to absorb.
    /// @param merged Accumulator receiving the rebased buckets and summary.
    /// @param merged_scale Scale of the merged frame (the coarsest in play).
    /// @note Spec `metrics/exponential-histogram`, requirement "Bounded bucket
    ///       storage and coarsening".
    static void merge_view(const View& view, struct ExponentialMerge& merged,
                           std::int32_t merged_scale) noexcept;

    /// @brief Fold one sample into an exclusive bank (single writer).
    ///
    /// Plain load/store pairs at the caller-computed window position; the first
    /// sample seeds `minimum` and `maximum`.
    ///
    /// @param value Positive finite sample value.
    /// @param position Window position in `[0, max_exponential_buckets)`.
    /// @warning Exclusive-slot use only: the caller must be the sole writer of
    ///          this bank, guarded by the sequence handshake.
    void apply(double value, std::size_t position) noexcept {
        const std::uint64_t seen = count.load(std::memory_order_relaxed);
        buckets[position].store(buckets[position].load(std::memory_order_relaxed) + 1U,
                                std::memory_order_relaxed);
        count.store(seen + 1U, std::memory_order_relaxed);
        sum.store(sum.load(std::memory_order_relaxed) + value, std::memory_order_relaxed);
        if (seen == 0U) {
            minimum.store(value, std::memory_order_relaxed);
            maximum.store(value, std::memory_order_relaxed);
        } else {
            if (value < minimum.load(std::memory_order_relaxed)) {
                minimum.store(value, std::memory_order_relaxed);
            }
            if (value > maximum.load(std::memory_order_relaxed)) {
                maximum.store(value, std::memory_order_relaxed);
            }
        }
    }

    /// @brief Fold one sample into the fixed-window shared fallback bank.
    ///
    /// Every update is an atomic read-modify-write: `fetch_add` for counters and
    /// sum, a compare-exchange loop for the extrema. The caller derives `position`
    /// from the octave, so the window never coarsens and totals stay exact under
    /// contention.
    ///
    /// @param position Fixed scale-0 window position in
    ///        `[0, max_exponential_buckets)`.
    /// @param value Positive finite sample value.
    /// @note Spec `metrics/exponential-histogram`, requirement "Multi-threaded
    ///       exponential histogram recording".
    void apply_multi_at(std::size_t position, double value) noexcept {
        buckets[position].fetch_add(1U, std::memory_order_relaxed);
        count.fetch_add(1U, std::memory_order_relaxed);
        sum.fetch_add(value, std::memory_order_relaxed);
        double current = minimum.load(std::memory_order_relaxed);
        while (value < current &&
               !minimum.compare_exchange_weak(current, value, std::memory_order_relaxed,
                                              std::memory_order_relaxed)) {}
        current = maximum.load(std::memory_order_relaxed);
        while (value > current &&
               !maximum.compare_exchange_weak(current, value, std::memory_order_relaxed,
                                              std::memory_order_relaxed)) {}
    }

    /// @brief Coarsen the window by the number of steps needed in one pass.
    ///
    /// Computes how many halvings are required for the existing buckets and the
    /// out-of-window index to fit one 256-bucket window, rebases every bucket
    /// directly to that coarser scale in a single pass, and folds anything that
    /// still falls outside into the edge buckets. One 2 KiB scratch array is
    /// used for the pass; there is no per-step convergence loop.
    ///
    /// @param lowest_index Lowest bucket index that must remain representable
    ///        after coarsening.
    /// @note Spec `metrics/exponential-histogram`, requirement "Bounded bucket
    ///       storage and coarsening".
    void coarsen(std::int64_t lowest_index) noexcept {
        const std::int32_t scale = effective_scale.load(std::memory_order_relaxed);
        if (scale <= 0) {
            return;
        }
        const std::int64_t base = base_index.load(std::memory_order_relaxed);
        std::int32_t steps = 1;
        if (base != unanchored_index) {
            const std::int64_t low = (base < lowest_index) ? base : lowest_index;
            const std::int64_t window_high =
                base + static_cast<std::int64_t>(max_exponential_buckets - 1);
            const std::int64_t high = (window_high > lowest_index) ? window_high : lowest_index;
            for (; steps < scale; ++steps) {
                const std::int64_t new_low = floor_div_pow2(low, static_cast<std::uint32_t>(steps));
                const std::int64_t new_high =
                    floor_div_pow2(high, static_cast<std::uint32_t>(steps));
                if (new_high - new_low < static_cast<std::int64_t>(max_exponential_buckets)) {
                    break;
                }
            }
        }
        const std::int64_t anchor = (base == unanchored_index)
                                        ? lowest_index
                                        : ((base < lowest_index) ? base : lowest_index);
        const std::int64_t new_base = floor_div_pow2(anchor, static_cast<std::uint32_t>(steps));
        std::uint64_t collapsed[max_exponential_buckets]{};
        if (base != unanchored_index) {
            for (std::size_t j = 0; j < max_exponential_buckets; ++j) {
                const std::uint64_t value = buckets[j].load(std::memory_order_relaxed);
                if (value == 0U) {
                    continue;
                }
                const std::int64_t index = base + static_cast<std::int64_t>(j);
                const std::int64_t new_index =
                    floor_div_pow2(index, static_cast<std::uint32_t>(steps));
                const std::int64_t position = new_index - new_base;
                // Loss-free collapse: buckets falling outside the new window
                // fold into the edge buckets (spec "coarsen without losing
                // samples"), matching the merge and scale-0 paths.
                if (position >= 0 &&
                    position < static_cast<std::int64_t>(max_exponential_buckets)) {
                    collapsed[static_cast<std::size_t>(position)] += value;
                } else if (position < 0) {
                    collapsed[0] += value;
                } else {
                    collapsed[max_exponential_buckets - 1U] += value;
                }
            }
        }
        for (std::size_t j = 0; j < max_exponential_buckets; ++j) {
            buckets[j].store(collapsed[j], std::memory_order_relaxed);
        }
        base_index.store(new_base, std::memory_order_relaxed);
        effective_scale.store(scale - steps, std::memory_order_relaxed);
    }
};

/// @brief A recording slot: double-buffered banks plus the sequence handshake.
///
/// `active` selects the bank receiving new samples; `seq` is odd while a
/// producer is mid-record. `alignas(64)` keeps each thread's slot on its own
/// cache line.
using ExponentialSlot = SeqLockBank<ExponentialBank>;

// Layout pin: the migrated slot keeps the pre-extraction cache-line contract.
static_assert(alignof(ExponentialSlot) == 64, "an exponential slot must own one cache line");

/// @brief Merged view of exponential buckets at a common scale.
///
/// Harvests rebase every slot and the fallback bank into this frame, then render
/// a `HistogramSnapshot` from it. `zeros` counts samples at exactly zero, which
/// rank below every bucket; `empty` keeps min/max meaningful for an empty window.
struct ExponentialMerge {
    /// @brief Accumulated per-bucket counts in the merged window.
    std::uint64_t buckets[max_exponential_buckets]{};
    /// @brief Accumulated positive sample count.
    std::uint64_t total{0};
    /// @brief Accumulated count of exact-zero samples in the frame.
    ///
    /// Zeros rank below every positive bucket; the instrument tracks them in its
    /// own zero counter, so harvests may leave this at zero.
    std::uint64_t zeros{0};
    /// @brief Accumulated sum of recorded values.
    double sum{0.0};
    /// @brief Smallest recorded value across banks; valid when `!empty`.
    double minimum{0.0};
    /// @brief Largest recorded value across banks; valid when `!empty`.
    double maximum{0.0};
    /// @brief Scale all buckets were rebased onto.
    std::int32_t scale{0};
    /// @brief Bucket index of `buckets[0]`, or `unanchored_index`.
    std::int64_t base{unanchored_index};
    /// @brief True until a bank with a non-zero count has been absorbed.
    bool empty{true};
};

/// @brief Fold one bank view into the merged frame at `merged_scale`.
///
/// Definition of the in-class declaration; see it for the full rebasing and
/// edge-folding contract.
///
/// @note Spec `metrics/exponential-histogram`, requirement "Bounded bucket
///       storage and coarsening".
inline void ExponentialBank::merge_view(const View& view, ExponentialMerge& merged,
                                        std::int32_t merged_scale) noexcept {
    if (view.base_index == unanchored_index) {
        return;
    }
    const std::int32_t delta = view.effective_scale - merged_scale;
    const auto rebase = [delta](std::int64_t index) noexcept {
        return (delta > 0) ? floor_div_pow2(index, static_cast<std::uint32_t>(delta))
                           : (index << (-delta));
    };
    // The merged base is precomputed before the fold; lowering it here would
    // desynchronize buckets placed by earlier banks from the rendered edges.
    // A bank outside the window folds into the edge buckets instead.
    if (merged.base == unanchored_index) {
        merged.base = rebase(view.base_index);
    }
    for (std::size_t j = 0; j < max_exponential_buckets; ++j) {
        const std::uint64_t value = view.buckets[j];
        if (value == 0U) {
            continue;
        }
        const std::int64_t index_here = rebase(view.base_index + static_cast<std::int64_t>(j));
        const std::int64_t position = index_here - merged.base;
        if (position < 0) {
            merged.buckets[0] += value;
        } else if (position >= static_cast<std::int64_t>(max_exponential_buckets)) {
            merged.buckets[max_exponential_buckets - 1U] += value;
        } else {
            merged.buckets[static_cast<std::size_t>(position)] += value;
        }
    }
    merged.total += view.count;
    merged.sum += view.sum;
    if (view.count > 0U) {
        if (merged.empty) {
            merged.minimum = view.minimum;
            merged.maximum = view.maximum;
            merged.empty = false;
        } else {
            if (view.minimum < merged.minimum) {
                merged.minimum = view.minimum;
            }
            if (view.maximum > merged.maximum) {
                merged.maximum = view.maximum;
            }
        }
    }
}

} // namespace nexigen::metrics::detail
