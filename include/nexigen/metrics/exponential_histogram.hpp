// nexigen::metrics — the exponential histogram (design D11;
// spec metrics/exponential-histogram).
//
// ExponentialHistogram<Concurrency, Access, Reset> maps a positive value to a
// bucket index in O(1) bounded work using the IEEE-754 exponent and mantissa
// bits alone (std::bit_cast) — no std::log, no std::pow, no allocation:
//
//   index(v) = (exponent << scale) + (mantissa >> (52 - scale))
//
// Each power-of-two octave is subdivided into 2^scale equal significand
// intervals, so bucket k of octave e covers [2^e * (1 + k/S), 2^e * (1 +
// (k+1)/S)) with S = 2^scale. Both edges are exactly representable doubles,
// so a value is assigned to a bucket exactly — no value can fall on the wrong
// side of an edge. The nominal geometric ratio of the bucket series is
// base = 2^(2^-scale) (the geometric mean of the per-bucket ratios).
//
// The inline bucket table is bounded (256 buckets). When the observed value
// range does not fit, the instrument COARSENS: the effective scale drops by
// one, the buckets collapse pairwise and the window widens. Coarsening never
// loses a sample: the bucket totals plus the zero count always equal the
// accepted sample count.
//
// Scale 0..20 is supported; the configured scale is the finest resolution.
#pragma once

#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>

#include <nexigen/metrics/concepts/metric_concept.hpp>
#include <nexigen/metrics/sharded_scalar.hpp>
#include <nexigen/metrics/instrument_facade.hpp>
#include <nexigen/metrics/instrument_helpers.hpp>
#include <nexigen/metrics/metric_snapshot.hpp>
#include <nexigen/metrics/access_policy.hpp>
#include <nexigen/metrics/concurrency_policy.hpp>
#include <nexigen/metrics/metric_kind.hpp>
#include <nexigen/metrics/reset_policy.hpp>

namespace nexigen::metrics {

template <nexigen::metrics::ConcurrencyPolicy Concurrency, nexigen::metrics::AccessPolicy Access,
          nexigen::metrics::ResetPolicy Reset>
class ExponentialHistogram;

/// @brief Construction guard: only a Meter may create instruments.
///
/// Forward-declared so instrument constructors can take it by reference; the
/// complete definition lives in `meter.hpp`.
class MeterPasskey;

/// @brief A histogram with automatic base-2 exponential buckets.
///
/// Maps each positive finite sample to a bucket index in O(1) bounded work from
/// the IEEE-754 exponent and mantissa, so recording needs no logarithm and no
/// allocation. The configured `scale` sets the finest resolution: octave `e` is
/// split into `2^scale` intervals of ratio `base = 2^(2^-scale)`. When the
/// observed range cannot fit the 256 inline buckets, the instrument coarsens its
/// effective scale (halving resolution) while keeping every sample counted.
///
/// `SingleThreaded` recording folds into one plain bank. `MultiThreaded`
/// recording uses a `thread_local`-assigned exclusive slot per thread plus a
/// shared, fixed-scale-0 fallback bank beyond the shard pool. Harvests are
/// cold-path and merge the banks under a sequence handshake; `ResetOnRead` swaps
/// the double-buffered bank so a racing record still lands in exactly one
/// window.
///
/// @tparam Concurrency Recording policy: `SingleThreaded` (single writer) or
///         `MultiThreaded` (per-thread shards plus a shared fallback).
/// @tparam Access `Readable` exposes `read()` and `snapshot()`; `WriteOnly`
///         removes both at compile time.
/// @tparam Reset `Cumulative` keeps totals across reads; `ResetOnRead` reports
///         and clears one window per observation.
///
/// @note Spec `metrics/exponential-histogram`, requirement "Exponential scale
///       configuration".
/// @note Construction is Meter-only: spec `metrics/metric-provider`,
///       requirement "Factory hierarchy and passkey construction".
/// @warning A `SingleThreaded` instrument is single-writer: reads and harvests
///          must not run concurrently with recording unless the caller
///          establishes happens-before.
template <ConcurrencyPolicy Concurrency = ConcurrencyPolicy::SingleThreaded,
          AccessPolicy Access = AccessPolicy::Readable, ResetPolicy Reset = ResetPolicy::Cumulative>
class ExponentialHistogram
    : public detail::InstrumentFacade<ExponentialHistogram<Concurrency, Access, Reset>,
                                      MetricKind::ExponentialHistogram, Concurrency, Access,
                                      Reset> {
    using Base =
        detail::InstrumentFacade<ExponentialHistogram<Concurrency, Access, Reset>,
                                 MetricKind::ExponentialHistogram, Concurrency, Access, Reset>;

public:
    using Base::kind;
    using Base::concurrency;
    using Base::access;
    using Base::reset;

    /// @brief Record one sample into its bucket and the running summary.
    ///
    /// Positive finite values land in a bucket, coarsening the window if needed.
    /// Positive and negative zeros increment the zero counter (they rank below
    /// every bucket in percentiles). Negative and non-finite values leave the
    /// buckets and summary untouched and increment the ignored-sample counter.
    ///
    /// @param value Sample to record; sign and finiteness select its disposition.
    /// @note Spec `metrics/exponential-histogram`, requirement "Value domain
    ///       handling".
    /// @warning Under `ConcurrencyPolicy::SingleThreaded` the caller must be the
    ///          only writer.
    void record(double value) noexcept {
        if (!std::isfinite(value)) {
            ignored_.fetch_add(1U, std::memory_order_relaxed);
            return;
        }
        if (value == 0.0) {
            zero_count_.fetch_add(1U, std::memory_order_relaxed);
            zero_generation_.fetch_add(1U, std::memory_order_relaxed);
            return;
        }
        if (value < 0.0) {
            ignored_.fetch_add(1U, std::memory_order_relaxed);
            return;
        }
        if constexpr (Concurrency == ConcurrencyPolicy::SingleThreaded) {
            apply_to_bank(cell_, value);
            if (detail::change_detection_active.load(std::memory_order_relaxed)) {
                ++generation_;
            }
        } else {
            const std::uint8_t slot = detail::thread_slot(MetricKind::ExponentialHistogram);
            if (slot == detail::fallback_slot) {
                // Shared fallback shard (beyond MaxThreads): bucketed at the
                // fixed scale-0 window [base, base + 256) octaves, with
                // extreme octaves folded into the edge buckets.
                const std::int64_t position =
                    detail::exponential_index(value, 0) + detail::fallback_window_base;
                const std::size_t clamped =
                    (position < 0)
                        ? 0U
                        : ((position >= static_cast<std::int64_t>(detail::max_exponential_buckets))
                               ? detail::max_exponential_buckets - 1U
                               : static_cast<std::size_t>(position));
                fallback_.apply_multi_at(clamped, value);
                fallback_generation_.fetch_add(1U, std::memory_order_relaxed);
                return;
            }
            auto& target = slots_[slot];
            target.record([&](auto& bank) noexcept { apply_to_bank(bank, value); });
        }
    }

    /// @brief Take a snapshot of the current (or current window's) values.
    ///
    /// Finds the coarsest effective scale in play so every slot can be rebased
    /// onto one axis, merges the slots and the fallback bank, then renders bucket
    /// edges and computes `p50`/`p90`/`p99`/`p99.9` from bucket representatives
    /// with zeros ranked first. Under `ResetOnRead` the merged banks and the zero
    /// counter are consumed as they are read.
    ///
    /// @return `HistogramSnapshot` with effective scale, bucket edges and counts,
    ///         summary, zero count, percentiles and ignored samples.
    /// @note Spec `metrics/exponential-histogram`, requirement "Exponential
    ///       histogram read surface".
    /// @note Spec `metrics/exponential-histogram`, requirement "Exponential
    ///       histogram reset windows".
    [[nodiscard]] HistogramSnapshot read() const
        requires(Access == AccessPolicy::Readable)
    {
        // Pass 1: the coarsest scale in play — the merged frame lives there so
        // every slot's buckets land on a common axis.
        std::int32_t merged_scale = scale_;
        if constexpr (Concurrency == ConcurrencyPolicy::SingleThreaded) {
            merged_scale = cell_.effective_scale.load(std::memory_order_relaxed);
        } else {
            for (std::size_t i = 0; i < detail::shard_count; ++i) {
                const std::int32_t first =
                    slots_[i].bank[0].effective_scale.load(std::memory_order_relaxed);
                const std::int32_t second =
                    slots_[i].bank[1].effective_scale.load(std::memory_order_relaxed);
                const std::int32_t slot_scale = (first < second) ? first : second;
                if (slot_scale < merged_scale) {
                    merged_scale = slot_scale;
                }
            }
        }

        detail::ExponentialMerge merged{};
        merged.scale = merged_scale;
        merged.base = compute_merged_base(merged_scale);
        if constexpr (Concurrency == ConcurrencyPolicy::SingleThreaded) {
            const detail::ExponentialBank::View cell_view = cell_.load_view();
            if (Reset == ResetPolicy::ResetOnRead) {
                cell_.clear();
                cell_.effective_scale.store(scale_, std::memory_order_relaxed);
            }
            detail::ExponentialBank::merge_view(cell_view, merged, merged_scale);
        } else {
            for (std::size_t i = 0; i < detail::shard_count; ++i) {
                merge_slot(i, merged, merged_scale);
            }
        }

        const bool consuming = (Reset == ResetPolicy::ResetOnRead);
        // The shared fallback shard lives in a fixed scale-0 window and is
        // rebased onto the merged frame by merge_bank.
        detail::ExponentialBank::merge_view(
            consuming ? fallback_.take_view() : fallback_.load_view(), merged, merged_scale);
        const std::uint64_t zeros = consuming ? zero_count_.exchange(0U, std::memory_order_relaxed)
                                              : zero_count_.load(std::memory_order_relaxed);

        HistogramSnapshot snapshot{};
        snapshot.ignored_samples = ignored_.load(std::memory_order_relaxed);
        snapshot.zero_count = zeros;
        snapshot.count = merged.total + zeros;
        snapshot.sum = merged.sum;
        snapshot.effective_scale = merged_scale;
        snapshot.configured_scale = scale_;

        bool have_value = false;
        if (!merged.empty) {
            snapshot.min = merged.minimum;
            snapshot.max = merged.maximum;
            have_value = true;
        }
        if (zeros > 0U) {
            snapshot.min = 0.0; // zeros rank below every positive bucket
            if (!have_value) {
                snapshot.max = 0.0;
            }
        }

        snapshot.bucket_count = detail::max_exponential_buckets;
        const std::int64_t base = (merged.base == detail::unanchored_index) ? 0 : merged.base;
        for (std::size_t i = 0; i < snapshot.bucket_count; ++i) {
            snapshot.buckets_lower[i] =
                detail::bucket_lower_edge(base + static_cast<std::int64_t>(i), merged_scale);
            snapshot.buckets_count[i] = merged.buckets[i];
        }
        compute_percentiles(snapshot);
        return snapshot;
    }

    /// @brief Build the full `MetricRecord` for this instrument.
    ///
    /// Combines the identity installed by the Meter, the policy classification
    /// and the current histogram values from `read()`.
    ///
    /// @return `MetricRecord` carrying `MetricKind::ExponentialHistogram` and the
    ///         histogram snapshot from `read()`.
    /// @note Spec `metrics/exponential-histogram`, requirement "Exponential
    ///       histogram read surface".
    [[nodiscard]] MetricRecord snapshot() const
        requires(Access == AccessPolicy::Readable)
    {
        MetricRecord record = detail::make_record(kind, concurrency, access, reset, identity_);
        record.histogram = read();
        return record;
    }

    /// @brief Change counter: advances on every published-observable mutation.
    ///
    /// Combines the folded-sample generations with the cumulative ignored-sample
    /// counter and the monotonic zero generation, so a rejected sample or a
    /// recorded zero also registers as a change. Never resets, even though
    /// `zero_count_` does under `ResetOnRead`.
    ///
    /// @return The storage's aggregate generation (plain cell under
    ///         `SingleThreaded`, summed slot generations plus the fallback under
    ///         `MultiThreaded`).
    [[nodiscard]] std::uint64_t generation() const noexcept {
        const std::uint64_t diagnostics = ignored_.load(std::memory_order_relaxed) +
                                          zero_generation_.load(std::memory_order_relaxed);
        if constexpr (Concurrency == ConcurrencyPolicy::SingleThreaded) {
            return generation_ + diagnostics;
        } else {
            std::uint64_t total =
                diagnostics + fallback_generation_.load(std::memory_order_relaxed);
            for (std::size_t i = 0; i < detail::shard_count; ++i) {
                total += slots_[i].generation.load(std::memory_order_relaxed);
            }
            return total;
        }
    }

    /// @brief Cold-path diagnostic string; never resets a window.
    ///
    /// @return Implementation-defined text naming the kind, policies and
    ///         configured scale; the free `to_string` and `std::formatter`
    ///         mirror it.
    /// @note Project mandate 9: every public type renders `to_string()`.
    /// @note Spec `metrics/exponential-histogram`, requirement "Exponential
    ///       histogram serialization contract".
    [[nodiscard]] std::string to_string() const {
        std::string out = "ExponentialHistogram(kind=";
        detail::append_classification(out, kind, concurrency, access, reset);
        out += ", scale=" + std::to_string(scale_);
        out += ")";
        return out;
    }

    /// @brief Diagnostic JSON for the instrument (cold path, write-only).
    ///
    /// Emits the policy classification and the configured scale. The instrument
    /// is deliberately NOT deserializable: its construction is Meter-only.
    ///
    /// @param j JSON value overwritten with the instrument diagnostics.
    /// @param histogram Instrument to describe.
    /// @note Project mandate 10: JSON is the structured diagnostic surface.
    /// @note Spec `metrics/exponential-histogram`, requirement "Exponential
    ///       histogram serialization contract".
    friend void to_json(nlohmann::json& j, const ExponentialHistogram& histogram) {
        detail::write_classification_json(
            j, ExponentialHistogram::kind, ExponentialHistogram::concurrency,
            ExponentialHistogram::access, ExponentialHistogram::reset);
        detail::write_exponential_histogram_scale_json(j, histogram.scale_);
    }

private:
    friend class Meter;
    friend class MetricProvider;

    /// @brief Meter-only constructor; the passkey proves factory authority.
    ///
    /// Seeds the configured scale into the single-threaded bank, both banks of
    /// every slot, and the fallback bank, then warms the boundary table while
    /// still on the cold path. The fallback bank keeps its fixed scale-0 window.
    /// The unnamed `MeterPasskey` argument proves factory authority and carries
    /// no state.
    ///
    /// @param scale Configured scale in `[0, max_exponential_scale]`, already
    ///        validated by the Meter.
    explicit ExponentialHistogram(const MeterPasskey& passkey, std::int32_t scale) noexcept
        : detail::InstrumentFacade<ExponentialHistogram<Concurrency, Access, Reset>,
                                   MetricKind::ExponentialHistogram, Concurrency, Access, Reset>(
              passkey),
          scale_(scale) {
        cell_.effective_scale.store(scale, std::memory_order_relaxed);
        for (auto& slot : slots_) {
            slot.bank[0].effective_scale.store(scale, std::memory_order_relaxed);
            slot.bank[1].effective_scale.store(scale, std::memory_order_relaxed);
        }
        // The shared fallback shard uses a fixed scale-0 window that never
        // coarsens; warm the boundary table while we are on the cold path.
        fallback_.effective_scale.store(0, std::memory_order_relaxed);
        fallback_.base_index.store(detail::fallback_window_base, std::memory_order_relaxed);
        static_cast<void>(detail::bucket_lower_edge(0, scale));
    }

    /// @brief Registry harvest hook: fill `record.histogram` from the instrument.
    ///
    /// @param object Type-erased pointer to this instrument.
    /// @param record Record to populate in place.
    /// @note Spec `metrics/metric-provider`, requirement "Background harvesting
    ///       and collection period".
    static void harvest_thunk(void* object, MetricRecord& record) noexcept {
        const auto& self = *static_cast<const ExponentialHistogram*>(object);
        record.histogram = self.read();
    }

    /// @brief Type-erased generation accessor used by the provider's change
    ///        detection.
    ///
    /// @param object Instrument addressed as `void*` by the registry slot.
    /// @return The instrument's aggregate generation counter.
    static std::uint64_t generation_thunk(void* object) noexcept {
        return static_cast<const ExponentialHistogram*>(object)->generation();
    }

    /// @brief Map a value into the bank's window, coarsening when it does not fit.
    ///
    /// Anchors the window on the first sample. A position inside the 256 inline
    /// buckets is recorded directly; otherwise the bank coarsens and retries, and
    /// at scale 0 the sample folds into the nearest edge bucket so totals stay
    /// exact.
    ///
    /// @param bank Bank to receive the sample.
    /// @param value Positive finite sample value.
    /// @note Spec `metrics/exponential-histogram`, requirement "Bounded bucket
    ///       storage and coarsening".
    void apply_to_bank(detail::ExponentialBank& bank, double value) const noexcept {
        const std::int32_t scale = bank.effective_scale.load(std::memory_order_relaxed);
        const std::int64_t base = bank.base_index.load(std::memory_order_relaxed);
        const std::int64_t index = detail::exponential_index(value, scale);
        if (base == detail::unanchored_index) {
            bank.base_index.store(index, std::memory_order_relaxed);
            bank.apply(value, 0U);
            return;
        }
        const std::int64_t position = index - base;
        if (position >= 0 &&
            position < static_cast<std::int64_t>(detail::max_exponential_buckets)) {
            bank.apply(value, static_cast<std::size_t>(position));
            return;
        }
        if (scale <= 0) {
            // Cannot coarsen any further: fold into the nearest edge so the
            // sample still counts (bucket totals stay exact).
            const std::size_t edge = (position < 0) ? 0U : (detail::max_exponential_buckets - 1U);
            bank.apply(value, edge);
            return;
        }
        // One computed coarsening pass, then retry once at the new window.
        bank.coarsen(index);
        const std::int32_t new_scale = bank.effective_scale.load(std::memory_order_relaxed);
        const std::int64_t new_base = bank.base_index.load(std::memory_order_relaxed);
        const std::int64_t new_index = detail::exponential_index(value, new_scale);
        const std::int64_t new_position = new_index - new_base;
        if (new_position >= 0 &&
            new_position < static_cast<std::int64_t>(detail::max_exponential_buckets)) {
            bank.apply(value, static_cast<std::size_t>(new_position));
            return;
        }
        const std::size_t edge = (new_position < 0) ? 0U : (detail::max_exponential_buckets - 1U);
        bank.apply(value, edge);
    }

    /// @brief Lowest bucket index in play, expressed at the merged scale.
    ///
    /// Scans the live bank(s) and, when no recorded slot is anchored, the
    /// fallback bank's fixed scale-0 frame, so all banks share one rendered axis.
    ///
    /// @param merged_scale Coarsest scale among the contributing banks.
    /// @return The lowest rebased index, or `detail::unanchored_index` when
    ///         nothing has been recorded.
    [[nodiscard]] std::int64_t compute_merged_base(std::int32_t merged_scale) const noexcept {
        std::int64_t lowest = detail::unanchored_index;
        const auto consider = [&](const detail::ExponentialBank& bank) {
            const std::int64_t base = bank.base_index.load(std::memory_order_relaxed);
            if (base == detail::unanchored_index) {
                return;
            }
            const std::int32_t scale = bank.effective_scale.load(std::memory_order_relaxed);
            const std::int32_t delta = scale - merged_scale;
            const std::int64_t here =
                (delta > 0) ? detail::floor_div_pow2(base, static_cast<std::uint32_t>(delta))
                            : (base << (-delta));
            if (lowest == detail::unanchored_index || here < lowest) {
                lowest = here;
            }
        };
        if constexpr (Concurrency == ConcurrencyPolicy::SingleThreaded) {
            consider(cell_);
        } else {
            for (std::size_t i = 0; i < detail::shard_count; ++i) {
                consider(slots_[i].bank[0]);
                consider(slots_[i].bank[1]);
            }
        }
        // The fallback cell's fixed scale-0 frame only anchors the merged
        // window when no recorded slot provides a base; otherwise its counts
        // fold into the edge buckets of the slots' window (documented
        // precision degradation beyond MaxThreads).
        if (lowest == detail::unanchored_index) {
            consider(fallback_);
        }
        return lowest;
    }

    /// @brief Merge one bank without consuming it (Cumulative fallback path).
    ///
    /// @param bank Bank to copy and absorb.
    /// @param merged Accumulator receiving the rebased buckets and summary.
    /// @param merged_scale Scale of the merged frame.
    void merge_bank(detail::ExponentialBank& bank, detail::ExponentialMerge& merged,
                    std::int32_t merged_scale) const noexcept {
        detail::ExponentialBank::merge_view(bank.load_view(), merged, merged_scale);
    }

    /// @brief Merge one recording slot under the sequence handshake (design D9).
    ///
    /// The bank is copied into a plain view and, for `ResetOnRead`, cleared only
    /// while the sequence proves no producer is mid-record. A stalled slot is
    /// deferred to a later window with its contents untouched, so every record
    /// lands in exactly one window.
    ///
    /// @param index Recording-slot index in `[0, detail::shard_count)`.
    /// @param merged Accumulator receiving the rebased buckets and summary.
    /// @param merged_scale Scale of the merged frame.
    /// @note Spec `metrics/exponential-histogram`, requirement "Exponential
    ///       histogram reset windows".
    /// @note Spec `metrics/exponential-histogram`, requirement "Multi-threaded
    ///       exponential histogram recording".
    void merge_slot(std::size_t index, detail::ExponentialMerge& merged,
                    std::int32_t merged_scale) const noexcept {
        auto& slot = slots_[index];
        const auto read_view = [](const detail::ExponentialBank& bank) noexcept {
            return bank.load_view();
        };
        if constexpr (Reset == ResetPolicy::ResetOnRead) {
            const detail::ExponentialBank::View view =
                slot.take(read_view, [this](detail::ExponentialBank& bank) noexcept {
                    bank.clear();
                    bank.effective_scale.store(scale_, std::memory_order_relaxed);
                });
            detail::ExponentialBank::merge_view(view, merged, merged_scale);
        } else {
            detail::ExponentialBank::merge_view(slot.peek(read_view), merged, merged_scale);
        }
    }

    /// @brief Fill the four percentiles from the rendered bucket table.
    ///
    /// Leaves them at zero when no samples were recorded.
    ///
    /// @param snapshot Snapshot whose buckets, zero count and summary are read
    ///        and whose `p50`/`p90`/`p99`/`p999` fields are written.
    /// @note Spec `metrics/exponential-histogram`, requirement "Exponential
    ///       histogram percentile snapshots".
    void compute_percentiles(HistogramSnapshot& snapshot) const noexcept {
        if (snapshot.count == 0U) {
            return;
        }
        const auto rank_of = [&snapshot](double quantile) {
            return quantile * static_cast<double>(snapshot.count);
        };
        snapshot.p50 = percentile_of(snapshot, rank_of(0.50));
        snapshot.p90 = percentile_of(snapshot, rank_of(0.90));
        snapshot.p99 = percentile_of(snapshot, rank_of(0.99));
        snapshot.p999 = percentile_of(snapshot, rank_of(0.999));
    }

    /// @brief Interpolate one quantile from the bucket table.
    ///
    /// Zeros rank first and report `0.0`; a positive sample reports the midpoint
    /// between its bucket's lower edge and the next bucket's lower edge.
    ///
    /// @param snapshot Merged snapshot supplying buckets, zero count and max.
    /// @param rank Absolute rank in `(0, count]`, not a fraction.
    /// @return Representative value, or `snapshot.max` when no bucket matches.
    /// @note Spec `metrics/exponential-histogram`, requirement "Exponential
    ///       histogram percentile snapshots".
    [[nodiscard]] double percentile_of(const HistogramSnapshot& snapshot,
                                       double rank) const noexcept {
        if (snapshot.zero_count > 0U && rank <= static_cast<double>(snapshot.zero_count)) {
            return 0.0;
        }
        std::uint64_t cumulative = snapshot.zero_count;
        for (std::uint32_t i = 0; i < snapshot.bucket_count; ++i) {
            const std::uint64_t in_bucket = snapshot.buckets_count[i];
            if (in_bucket == 0U) {
                continue;
            }
            if (static_cast<double>(cumulative + in_bucket) >= rank) {
                const double lower = snapshot.buckets_lower[i];
                const double upper =
                    (i + 1U < snapshot.bucket_count) ? snapshot.buckets_lower[i + 1U] : lower;
                return (lower + upper) * 0.5;
            }
            cumulative += in_bucket;
        }
        return snapshot.max;
    }

    /// @brief Identity of the owning registry slot (set by the Meter).
    ///        (Inherited from `detail::InstrumentFacade`.)
    using Base::identity_;

    /// @brief Configured (finest) scale reported by `to_string()` and snapshots.
    std::int32_t scale_{0};

    /// @brief SingleThreaded recording bank.
    mutable detail::ExponentialBank cell_{};
    /// @brief MultiThreaded per-thread recording slots.
    mutable detail::ExponentialSlot slots_[detail::shard_count]{};
    /// @brief Shared fixed-scale fallback bank beyond the shard pool.
    mutable detail::ExponentialBank fallback_{};
    /// @brief Change counter for the `SingleThreaded` cell (unused under MT).
    mutable std::uint64_t generation_{0};
    /// @brief Change counter for the shared fallback bank (MultiThreaded only).
    std::atomic<std::uint64_t> fallback_generation_{0};
    /// @brief Count of rejected negative/non-finite samples.
    mutable std::atomic<std::uint64_t> ignored_{0};
    /// @brief Count of accepted samples at exactly zero (both signed zeros).
    mutable std::atomic<std::uint64_t> zero_count_{0};
    /// @brief Monotonic change counter for accepted zeros.
    ///
    /// `zero_count_` is exchanged back to zero under `ResetOnRead`, so it cannot
    /// feed `generation()` without making it non-monotonic. This counter never
    /// resets, so a zero recorded after a reset still advances `generation()`.
    std::atomic<std::uint64_t> zero_generation_{0};
};

static_assert(
    concepts::Metric<ExponentialHistogram<ConcurrencyPolicy::SingleThreaded, AccessPolicy::Readable,
                                          ResetPolicy::Cumulative>>,
    "ExponentialHistogram must satisfy the Metric concept");
static_assert(
    concepts::ReadableMetric<ExponentialHistogram<ConcurrencyPolicy::SingleThreaded,
                                                  AccessPolicy::Readable, ResetPolicy::Cumulative>>,
    "a Readable exponential histogram must satisfy the ReadableMetric concept");
static_assert(
    !concepts::ReadableMetric<ExponentialHistogram<
        ConcurrencyPolicy::SingleThreaded, AccessPolicy::WriteOnly, ResetPolicy::Cumulative>>,
    "a WriteOnly exponential histogram must NOT satisfy the ReadableMetric concept");

/// @brief Free `to_string` overload mirroring the member (project mandate 9).
///
/// @tparam Concurrency Recording policy of the instrument.
/// @tparam Access Access policy of the instrument.
/// @tparam Reset Reset policy of the instrument.
/// @param histogram Instrument to render.
/// @return The same diagnostic text as `histogram.to_string()`.
/// @note Spec `metrics/exponential-histogram`, requirement "Exponential
///       histogram serialization contract".
template <nexigen::metrics::ConcurrencyPolicy Concurrency, nexigen::metrics::AccessPolicy Access,
          nexigen::metrics::ResetPolicy Reset>
[[nodiscard]] std::string
to_string(const nexigen::metrics::ExponentialHistogram<Concurrency, Access, Reset>& histogram) {
    return histogram.to_string();
}

} // namespace nexigen::metrics

/// @brief `std::formatter` that renders a histogram as its diagnostic string.
///
/// Inherits the `std::string_view` formatter, so format specs apply to the
/// rendered text (project mandate 11).
///
/// @tparam Concurrency Recording policy of the instrument.
/// @tparam Access Access policy of the instrument.
/// @tparam Reset Reset policy of the instrument.
/// @note Spec `metrics/exponential-histogram`, requirement "Exponential
///       histogram serialization contract".
template <nexigen::metrics::ConcurrencyPolicy Concurrency, nexigen::metrics::AccessPolicy Access,
          nexigen::metrics::ResetPolicy Reset>
struct std::formatter<nexigen::metrics::ExponentialHistogram<Concurrency, Access, Reset>>
    : std::formatter<std::string_view> {
    /// @brief Format the instrument by delegating to its `to_string()`.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param histogram Instrument to render.
    /// @param ctx Output context to append the text to.
    /// @return Iterator past the last character written.
    /// @note Project mandate 11: `std::formatter` support for diagnostics.
    template <class Ctx>
    auto format(const nexigen::metrics::ExponentialHistogram<Concurrency, Access, Reset>& histogram,
                Ctx& ctx) const {
        const std::string text = histogram.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
