// nexigen::metrics — one seqlock double-buffer slot, shared by every sharded
// statistical instrument (detail).
//
// The per-slot handshake that makes a ResetOnRead harvest non-blocking is
// identical across the statistics, explicit-histogram and exponential-histogram
// instruments; only the bank payload and its `apply`/`read`/`clear` operations
// differ. `SeqLockBank<Bank>` owns the two banks, the sequence counter and the
// active-bank selector, plus the producer announce/publish and the two harvest
// reads (peek and take). The exact memory-order contract is documented once
// here instead of being re-derived in three places:
//
//   producer:  seq <- odd (seq_cst announce) | pick active (relaxed) |
//              apply(bank[active])           | seq <- even (release publish)
//   harvester: swap active (acq_rel, take only) | wait for an even seq
//              (acquire) | read the bank | atomic_signal_fence(acq_rel) |
//              re-check seq == before
//
// A stalled slot (still odd after the bounded retry budget) is deferred to the
// next window with its contents untouched, so no sample is lost or double
// counted.
#pragma once

#include <atomic>
#include <cstdint>

#include <nexigen/metrics/detail/change_detection.hpp>

namespace nexigen::metrics::detail {

/// @brief Bounded retry budget for the harvest sequence handshake.
///
/// A slot that stays busy for this many attempts is deferred to the next window
/// with its contents untouched, so no sample is lost.
inline constexpr int seqlock_handshake_attempts = 64;

/// @brief A double-buffered recording slot with a seqlock sequence handshake.
///
/// `bank[2]` holds the active and shadow banks; `active` selects the bank the
/// producer records into; `seq` is odd while a producer is mid-record and even
/// while the slot is stable. `alignas(64)` keeps each thread's slot on its own
/// cache line.
///
/// @tparam Bank Bank payload type. Must expose an `apply` operation for the
///         producer and a const read plus a `clear` operation for the
///         harvester; the read result type must be default-constructible so a
///         deferred slot can yield an empty value.
template <class Bank>
struct alignas(64) SeqLockBank {
    /// @brief The two banks a reset-on-read harvest swaps between.
    Bank bank[2]{};
    /// @brief Sequence handshake: odd during a record, even when stable.
    std::atomic<std::uint32_t> seq{0};
    /// @brief Index of the bank currently receiving samples.
    std::atomic<std::uint8_t> active{0};
    /// @brief Monotonic change counter, bumped on every record through this slot.
    ///
    /// Sampled by the harvest (summed over slots) to detect "changed since last
    /// publish"; a 64-bit counter, so aliasing needs 2^64 records. Relaxed only:
    /// it is a change signal, and the value itself carries the data.
    std::atomic<std::uint64_t> generation{0};

    /// @brief Record one sample: announce, apply, publish.
    ///
    /// @param apply Callable `void(Bank&)` folding the sample into the active
    ///        bank. Called once between the odd announce and the even publish.
    /// @note Wait-free on the producer path: one relaxed load, one `seq_cst`
    ///       store, one relaxed load, and one release store.
    template <class ApplyFn>
    void record(ApplyFn apply) noexcept {
        const std::uint32_t marker = seq.load(std::memory_order_relaxed);
        // Announce as a full barrier (xchg on x86): the update below must not
        // become visible before the announcement, or the harvester's even-seq
        // check can pass mid-record and tear the window.
        seq.store(marker + 1U, std::memory_order_seq_cst);
        const std::uint8_t index = active.load(std::memory_order_relaxed);
        apply(bank[index]);
        seq.store(marker + 2U, std::memory_order_release); // done
        if (change_detection_active.load(std::memory_order_relaxed)) {
            generation.fetch_add(1U, std::memory_order_relaxed);
        }
    }

    /// @brief Read the active bank without consuming it, under a stable sequence.
    ///
    /// @param read Callable `Value(const Bank&)` copying the bank's contents.
    /// @return The read value, or a default-constructed one when the bounded
    ///         handshake gives up (the samples are deferred, not lost).
    template <class ReadFn>
    auto peek(ReadFn read) const noexcept -> decltype(read(bank[0])) {
        using Value = decltype(read(bank[0]));
        for (int attempt = 0; attempt < seqlock_handshake_attempts; ++attempt) {
            const std::uint32_t before = seq.load(std::memory_order_acquire);
            if ((before & 1U) != 0U) {
                continue; // a producer is mid-record
            }
            const std::uint8_t index = active.load(std::memory_order_relaxed);
            Value value = read(bank[index]);
            // Keep the bank reads inside the checked window: compiler barrier
            // only (x86 TSO already orders loads).
            std::atomic_signal_fence(std::memory_order_acq_rel);
            if (seq.load(std::memory_order_acquire) == before) {
                return value;
            }
        }
        return Value{}; // deferred to the next window
    }

    /// @brief Swap the active bank and read+clear the taken bank under a stable
    ///        sequence (the ResetOnRead harvest).
    ///
    /// The swap happens first, so a concurrent record lands in the other bank
    /// and is read exactly once by the window that takes this bank again.
    ///
    /// @param read Callable `Value(const Bank&)` copying the bank's contents.
    /// @param clear Callable `void(Bank&)` resetting the taken bank.
    /// @return The taken window's value, or a default-constructed one when the
    ///         bounded handshake gives up (the bank is left untouched).
    template <class ReadFn, class ClearFn>
    auto take(ReadFn read, ClearFn clear) noexcept -> decltype(read(bank[0])) {
        using Value = decltype(read(bank[0]));
        const std::uint8_t current = active.load(std::memory_order_relaxed);
        const std::uint8_t taken =
            active.exchange(static_cast<std::uint8_t>(current ^ 1U), std::memory_order_acq_rel);
        for (int attempt = 0; attempt < seqlock_handshake_attempts; ++attempt) {
            const std::uint32_t before = seq.load(std::memory_order_acquire);
            if ((before & 1U) != 0U) {
                continue;
            }
            Value value = read(bank[taken]);
            // Keep the bank reads inside the checked window: compiler barrier
            // only (x86 TSO already orders loads).
            std::atomic_signal_fence(std::memory_order_acq_rel);
            if (seq.load(std::memory_order_acquire) == before) {
                clear(bank[taken]);
                return value;
            }
        }
        return Value{}; // deferred to the next window
    }
};

} // namespace nexigen::metrics::detail
