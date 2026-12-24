// nexigen::metrics — shared multi-threaded scalar storage (detail).
//
// Counter and Gauge both shard a scalar value per recording thread: 32
// exclusive per-thread cells plus one shared fallback, addressed through
// detail::thread_slot(kind). Recording is a relaxed fetch_add on the caller's
// own shard; observe()/take() aggregate over all shards, with take() clearing
// the window under ResetOnRead (exchange-on-read) so every increment lands in
// exactly one window. ShardedScalar factors that aggregate/clear logic out of
// the two instruments so it lives in one place.
#pragma once

#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include <nexigen/metrics/metric_kind.hpp>
#include <nexigen/metrics/reset_policy.hpp>

namespace nexigen::metrics::detail {

/// @brief Sticky process-wide flag: `true` once any provider enables
///        change-detection publishing.
///
/// Read relaxed at the top of every generation bump. Write-once (false -> true)
/// by the owning `MetricProvider` constructor; never reset. A provider that
/// reads generations sets the flag before it creates instruments, so a relaxed
/// read may miss the transition by at most one record for a provider that does
/// not read generations anyway.
inline std::atomic<bool> change_detection_active{false};

/// @brief Number of exclusive per-thread slots (32).
///
/// @note Spec `metrics/counter-gauge`, requirement "Counter multi-threaded
///       sharding".
inline constexpr std::uint8_t max_thread_slots = 32;

/// @brief Slot index handed to threads beyond the exclusive pool.
///
/// Equal to `max_thread_slots`, so it addresses the shared fallback cell.
inline constexpr std::uint8_t fallback_slot = max_thread_slots;

/// @brief Total number of cells a multi-threaded instrument keeps (32 + fallback).
inline constexpr std::size_t shard_count = static_cast<std::size_t>(max_thread_slots) + 1U;

/// @brief Number of independent slot-index spaces, one per sharding kind.
inline constexpr std::size_t slot_kind_count = 6;
static_assert(slot_kind_count == metric_kind_count - 1U,
              "State shares the counter slot space; every other kind must have one");

/// @brief Map an instrument kind to its slot-index space.
///
/// Counter and Gauge each get their own space, as do the three sharded
/// statistical kinds; `State` never shards, so it maps to the unused counter
/// space and its registrations are irrelevant.
///
/// @param kind Instrument kind whose slot space is requested.
/// @return Index in `[0, slot_kind_count)`; always `0` for `State`.
[[nodiscard]] constexpr std::size_t slot_kind_index(MetricKind kind) noexcept {
    switch (kind) {
        case MetricKind::Counter:               return 0;
        case MetricKind::Gauge:                 return 1;
        case MetricKind::DescriptiveStatistics: return 2;
        case MetricKind::ExplicitHistogram:     return 3;
        case MetricKind::ExponentialHistogram:  return 4;
        case MetricKind::ObservableCounter:     return 5;
        case MetricKind::State:                 return 0; // State never shards; the slot space is unused
    }
    return 0;
}

/// @brief Read this thread's shard slot for the given instrument kind.
///
/// Returns an exclusive index below `max_thread_slots` for the first 32 threads
/// of that kind, otherwise `fallback_slot`. The thread-local assignment is
/// acquired once per kind on first use from a relaxed atomic counter: no lock,
/// no allocation and no coordination on the hot path. Slots are never recycled,
/// because real-time platforms keep a stable thread set and recycling would need
/// a handshake on the recording path.
///
/// @param kind Instrument kind whose slot is requested.
/// @return Slot index in `[0, shard_count)`.
/// @note Spec `metrics/counter-gauge`, requirement "Counter multi-threaded
///       sharding"; the same per-thread registration serves the statistics and
///       histogram kinds.
[[nodiscard]] inline std::uint8_t thread_slot(MetricKind kind) noexcept {
    static std::array<std::atomic<std::uint32_t>, slot_kind_count> counters{};
    static thread_local std::array<std::uint8_t, slot_kind_count> slots{};
    static thread_local std::array<bool, slot_kind_count> assigned{};
    const std::size_t index = slot_kind_index(kind);
    if (!assigned[index]) {
        const std::uint32_t raw = counters[index].fetch_add(1U, std::memory_order_relaxed);
        slots[index] = raw < max_thread_slots ? static_cast<std::uint8_t>(raw) : fallback_slot;
        assigned[index] = true;
    }
    return slots[index];
}

/// @brief Add two scalar values, wrapping signed integers in two's complement.
/// @tparam ValueType Scalar value type.
/// @param lhs Left operand.
/// @param rhs Right operand.
/// @return Sum with defined wrap-around for `std::int64_t`.
template <typename ValueType>
[[nodiscard]] constexpr ValueType add_wrapped(ValueType lhs, ValueType rhs) noexcept {
    if constexpr (std::is_same_v<ValueType, std::int64_t>) {
        return std::bit_cast<std::int64_t>(
            static_cast<std::uint64_t>(std::bit_cast<std::uint64_t>(lhs)) +
            static_cast<std::uint64_t>(std::bit_cast<std::uint64_t>(rhs)));
    } else {
        return static_cast<ValueType>(lhs + rhs);
    }
}

/// @brief One 64-byte-aligned atomic scalar cell used as a per-thread shard.
///
/// Cache-line alignment keeps threads that record into different shards off one
/// another's cache lines, so the relaxed `fetch_add` hot path never contends on
/// a shared line.
///
/// @tparam ValueType Trivially copyable arithmetic type stored in the shard.
/// @note Spec `metrics/counter-gauge`, requirement "Counter multi-threaded
///       sharding".
template <typename ValueType> struct alignas(64) ScalarShard {
    /// Atomic cell; relaxed operations only, since exactness comes from sharding.
    std::atomic<ValueType> value{0};
    /// @brief Monotonic change counter, bumped on every mutation of this shard.
    ///
    /// Sampled by the harvest to detect "changed since last publish"; relaxed
    /// because exactness comes from sharding and the value itself carries the
    /// data. Lives on the shard's own cache line, so bumping it never contends
    /// across threads.
    std::atomic<std::uint64_t> generation{0};
};

/// @brief Multi-threaded scalar storage selected by the instrument kind.
///
/// Shards one scalar per recording thread: 32 exclusive per-thread cells plus
/// one shared fallback, addressed through `detail::thread_slot(kind)`. `add` is
/// the wait-free recording path (a relaxed `fetch_add` on the caller's own
/// shard); `observe` and `take` aggregate over all shards. With
/// `ResetPolicy::ResetOnRead`, `take` clears each shard with an exchange so every
/// increment lands in exactly one window.
///
/// @tparam ValueType Stored value type: `std::uint64_t` for counters,
///         `std::int64_t` or `double` for gauges; must be trivially copyable
///         (pinned by a `static_assert`).
/// @tparam Kind Instrument kind, used to select the per-kind thread slot.
/// @tparam Reset Window policy: `Cumulative` reads without clearing,
///         `ResetOnRead` exchanges each shard on `take`.
/// @note Spec `metrics/counter-gauge`, requirement "Counter multi-threaded
///       sharding" and requirement "Counter reset windows".
template <typename ValueType, MetricKind Kind, ResetPolicy Reset> class ShardedScalar {
    static_assert(std::is_trivially_copyable_v<ValueType>, "scalar values are trivially copyable");

public:
    /// @brief Record one delta into this thread's shard.
    ///
    /// @param delta Value to add; for gauges it is the signed change.
    /// @note Wait-free: a single relaxed `fetch_add`, no lock and no allocation
    ///       (spec `metrics/counter-gauge`, requirement "Counter multi-threaded
    ///       sharding").
    void add(ValueType delta) noexcept {
        auto& shard = shards_[thread_slot(Kind)];
        shard.value.fetch_add(delta, std::memory_order_relaxed);
        if (change_detection_active.load(std::memory_order_relaxed)) {
            shard.generation.fetch_add(1U, std::memory_order_relaxed);
        }
    }

    /// @brief Record a negative delta into this thread's shard.
    ///
    /// @param delta Value to subtract; `fetch_sub` defines the `std::int64_t`
    ///        result in two's complement, so `INT64_MIN` is well-defined.
    /// @note Wait-free: a single relaxed `fetch_sub`, no lock and no allocation.
    void sub(ValueType delta) noexcept {
        auto& shard = shards_[thread_slot(Kind)];
        shard.value.fetch_sub(delta, std::memory_order_relaxed);
        if (change_detection_active.load(std::memory_order_relaxed)) {
            shard.generation.fetch_add(1U, std::memory_order_relaxed);
        }
    }

    /// @brief Aggregate every shard without modifying the window.
    ///
    /// @return Sum over all 33 cells at the time of the call; repeated calls
    ///         without intervening `add` return the same total.
    /// @note Spec `metrics/counter-gauge`, requirement "Counter reset windows".
    [[nodiscard]] ValueType observe() const noexcept {
        ValueType total{};
        for (const auto& shard : shards_) {
            total = add_wrapped(total, shard.value.load(std::memory_order_relaxed));
        }
        return total;
    }

    /// @brief Aggregate every shard, clearing the window under `ResetOnRead`.
    ///
    /// @return Sum over all cells; with `ResetOnRead` each cell is exchanged to
    ///         zero, so a subsequent `take` reports only later increments.
    /// @note Spec `metrics/counter-gauge`, requirement "Counter reset windows";
    ///       increments racing the exchange land in exactly one window.
    [[nodiscard]] ValueType take() const noexcept {
        ValueType total{};
        for (auto& shard : shards_) {
            if constexpr (Reset == ResetPolicy::ResetOnRead) {
                total = add_wrapped(total,
                                    shard.value.exchange(ValueType{0}, std::memory_order_relaxed));
            } else {
                total = add_wrapped(total, shard.value.load(std::memory_order_relaxed));
            }
        }
        return total;
    }

    /// @brief Reassign the aggregate to one target value (gauge `set`).
    ///
    /// Shard 0 takes the whole target value and every other shard — including
    /// the shared fallback cell — is zeroed. A racing `add` on another shard
    /// lands either before that shard's store (then it is folded into the
    /// reassigned aggregate) or after (then it shows on top of the target), so
    /// there is no check-then-act delta that a concurrent writer could make
    /// stale. `set` stays a bounded control-plane pass; the hot `add` path keeps
    /// its relaxed `fetch_add` untouched.
    ///
    /// @param value Target value the observed aggregate takes at call time.
    /// @note Spec `metrics/counter-gauge`, requirement "Gauge recording surface"
    ///       (set establishes the observed aggregate).
    void assign(ValueType value) noexcept {
        shards_[0].value.store(value, std::memory_order_relaxed);
        for (std::size_t i = 1; i < shard_count; ++i) {
            shards_[i].value.store(ValueType{}, std::memory_order_relaxed);
        }
        if (change_detection_active.load(std::memory_order_relaxed)) {
            shards_[0].generation.fetch_add(1U, std::memory_order_relaxed);
        }
    }

    /// @brief Reassign the aggregate to an absolute observation.
    ///
    /// Used by `ObservableCounter::observe`: the aggregate becomes `value` and
    /// the generation always advances, independent of change-detection mode.
    ///
    /// @param value Absolute observed value.
    void assign_absolute(ValueType value) noexcept {
        shards_[0].value.store(value, std::memory_order_relaxed);
        for (std::size_t i = 1; i < shard_count; ++i) {
            shards_[i].value.store(ValueType{}, std::memory_order_relaxed);
        }
        shards_[0].generation.fetch_add(1U, std::memory_order_relaxed);
    }

    /// @brief Sum of every shard's change counter.
    ///
    /// Monotonic across resets and reassignments, so a harvest can detect that
    /// this instrument changed since the previous publish by comparing the sum.
    ///
    /// @return Aggregate generation across all `shard_count` cells.
    [[nodiscard]] std::uint64_t generation() const noexcept {
        std::uint64_t total = 0;
        for (const auto& shard : shards_) {
            total += shard.generation.load(std::memory_order_relaxed);
        }
        return total;
    }

private:
    /// The full shard set: `shard_count` cells, index 32 being the fallback.
    mutable ScalarShard<ValueType> shards_[shard_count]{};
};

} // namespace nexigen::metrics::detail
