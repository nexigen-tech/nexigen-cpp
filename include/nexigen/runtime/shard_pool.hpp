// nexigen::runtime — shared per-thread sharded SPSC pool.
//
// Both the logging Producer and the tracing TracerProvider build the same
// multi-producer machinery: a fixed array of SPSC rings (one per thread, up to
// MaxThreads), per-shard accounting cells, a slot-registration cell with a
// thread_local claim cache, a pool-exhaustion counter, a single-consumer
// round-robin drain, and a cold-path live-pool registry that keeps thread-exit
// TLS release safe after a pool is destroyed. ShardPool is that machinery,
// factored out of the two hot paths so the wait-free invariants and memory
// orders live in exactly one place.
//
// WAIT-FREE CONTRACT: exactly MaxThreads distinct producer threads may call
// claim_slot()/ring()/state() on one pool; each owns one ring. The single
// consumer calls pop(). Threads beyond the pool are dropped and counted
// (slot_exhausted) — never blocked. A producer thread's registration
// destructor marks its slot Draining; pop() returns it to Free only after the
// ring is empty, and a later producer may claim it.
//
// MEMORY ORDERS: slot state cells are Free/Active/Draining atomics; claim is
// an acquire-release CAS, release is a release store, free is a release store,
// and the consumer observes them with acquire loads. The SPSC rings keep their
// own release/acquire contract; drop counters are relaxed. The slot-state
// block, ShardPoolState cells and registration/exhaustion cells each own whole
// cache lines (alignas(64)) to avoid false sharing.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <thread>

#include <nexigen/core/error_code.hpp>
#include <nexigen/runtime/spsc_ring_buffer.hpp>

namespace nexigen::core {

/// @brief Per-shard accounting plus throttle window.
///
/// The slot's owner commits increments of the two counters with a single
/// relaxed atomic `fetch_add` (never `store(load + 1)`: the consumer resets
/// cells it has reported, so each increment must survive as an atomic RMW). The
/// window fields are plain single-writer state. One cache line per shard.
///
/// @note The composition follows Spec `core/spsc-ring-buffer`, requirement
///       "Single-producer single-consumer contract": each cell belongs to one
///       producer slot.
struct alignas(64) ShardPoolState {
    std::atomic<std::uint64_t> rate_limited{};       ///< pending window drops, summary resets
    std::atomic<std::uint64_t> buffer_full{};        ///< pending ring-full drops, summary resets
    std::uint64_t window_start_ns{};                 ///< owner-only plain state
    std::uint64_t tokens_used{};                     ///< owner-only plain state
    std::atomic<std::uint64_t> rate_limited_total{}; ///< cumulative window drops
    std::atomic<std::uint64_t> buffer_full_total{};  ///< cumulative ring-full drops
    std::uint8_t pad_[16]{}; ///< Padding so each cell owns whole cache lines.
};
static_assert(sizeof(ShardPoolState) % 64 == 0, "shard pool state owns whole cache lines");

/// @brief Shared shard pool (see the file header for the full contract).
///
/// A fixed array of SPSC rings (one per registered thread), per-shard accounting
/// cells, a slot-registration cell with a thread-local claim cache, a
/// pool-exhaustion counter, and a single-consumer round-robin drain. At most
/// `MaxThreads` distinct producer threads call `claim_slot()`/`ring()`/
/// `state()`, each owning one ring; the single consumer calls `pop()`. Threads
/// beyond the pool are dropped and counted, never blocked.
///
/// Live pools of one instantiation are tracked in an unbounded intrusive list
/// behind a cold-path spinlock. Registration happens at construction, removal in
/// the destructor, and the only reader is a producer thread's TLS destructor; no
/// producer steady-state call (`claim_slot()`, `ring()`, `state()`, `pop()`)
/// touches the list or its lock.
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring; `static_assert` requires a positive
///         power of two.
/// @tparam MaxThreads Maximum number of producer slots; `static_assert`
///         requires at least one.
/// @note Spec `core/spsc-ring-buffer`, requirement "Single-producer
///       single-consumer contract" applies per shard; the pool adds the
///       multi-producer registration layer on top.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
class alignas(64) ShardPool {
    static_assert(ShardCapacity >= 1 && (ShardCapacity & (ShardCapacity - 1)) == 0,
                  "shard capacity must be a positive power of two");
    static_assert(MaxThreads >= 1, "shard pool must hold at least one slot");

public:
    /// @brief Lifecycle state of one producer slot.
    ///
    /// `Free` cells are claimable, `Active` cells have a live owner, and
    /// `Draining` cells have an exited owner whose ring may still hold records.
    /// The consumer is the only writer of `Draining -> Free`.
    enum class SlotState : std::uint8_t {
        Free,     ///< Claimable by a new producer thread.
        Active,   ///< Owned by a live producer thread.
        Draining, ///< Owner exited; the consumer must drain the ring.
    };

    /// @brief Default-construct an empty pool with every slot Free.
    ShardPool() noexcept;
    /// @brief Destroy the pool and unregister it from the live-pool registry.
    ~ShardPool();
    /// @brief Copy construction is deleted: shards hold unique ownership.
    ShardPool(const ShardPool&) = delete;
    /// @brief Copy assignment is deleted: shards hold unique ownership.
    ShardPool& operator=(const ShardPool&) = delete;
    /// @brief Move construction is deleted: atomics are address-bound.
    ShardPool(ShardPool&&) = delete;
    /// @brief Move assignment is deleted: atomics are address-bound.
    ShardPool& operator=(ShardPool&&) = delete;

    /// @brief Compile-time capacity of each shard ring.
    ///
    /// @return The `ShardCapacity` template argument.
    [[nodiscard]] static constexpr std::size_t capacity() noexcept { return ShardCapacity; }
    /// @brief Compile-time number of producer slots.
    ///
    /// @return The `MaxThreads` template argument.
    [[nodiscard]] static constexpr std::size_t max_threads() noexcept { return MaxThreads; }

    /// @brief Per-shard producer positions captured at a flush barrier.
    ///
    /// One absolute ring index per shard: the value of each shard's
    /// `producer_position()` when the target was captured.
    using FlushTargets = std::array<std::size_t, MaxThreads>;

    /// @brief Resolve this thread's shard slot (producer hot path).
    ///
    /// `thread_local` cached: the first call per (thread, pool) claims a free
    /// slot with a bounded CAS scan over the slot-state cells, then caches it.
    /// A cache hit requires both the pool address and the per-pool instance id
    /// to match, so a stale entry from a destroyed pool can never adopt a slot
    /// of a new pool created at the same address.
    ///
    /// @param fresh Optional out-parameter set to `true` only on the first call
    ///        after a successful claim; `false` on a cache hit or failure.
    /// @return Slot index in `[0, MaxThreads)`; `-1` when the pool (or this
    ///         thread's TLS cache) is exhausted, already counted in
    ///         `slot_exhausted()`.
    /// @note Spec `core/spsc-ring-buffer`, requirement "Single-producer
    ///       single-consumer contract"; each returned slot is drained by exactly
    ///       one consumer.
    /// @warning Never blocks: exhaustion is a counted drop.
    [[nodiscard]] std::int32_t claim_slot(bool* fresh = nullptr) noexcept;

    /// @brief Current lifecycle state of one slot (diagnostics/tests only).
    ///
    /// @param slot Slot index; out-of-range values return `Free`.
    /// @return Acquire-load snapshot of the slot state.
    [[nodiscard]] SlotState slot_state(std::size_t slot) const noexcept;

    /// @brief Mark one owned slot as draining (owner thread exit only).
    ///
    /// Called by the thread-local registration destructor. The consumer frees
    /// the slot after it observes the ring empty.
    ///
    /// @param slot Slot owned by the exiting thread.
    void release_slot(std::size_t slot) noexcept;

    /// @brief Ring belonging to `slot` (producer accessor).
    ///
    /// @param slot Slot index previously returned by `claim_slot()`.
    /// @return Reference to that slot's ring; the owner thread is its only
    ///         producer.
    /// @note Spec `core/spsc-ring-buffer`, requirement "Single-producer
    ///       single-consumer contract".
    /// @warning Owner thread only; no bounds check is performed.
    [[nodiscard]] core::SpscRingBuffer<Record, ShardCapacity>& ring(std::size_t slot) noexcept {
        return shards_[slot];
    }
    /// @brief Const ring access for diagnostics.
    ///
    /// @param slot Slot index previously returned by `claim_slot()`.
    /// @return Const reference to that slot's ring.
    /// @warning Cold-path diagnostics only; no bounds check is performed.
    [[nodiscard]] const core::SpscRingBuffer<Record, ShardCapacity>&
    ring(std::size_t slot) const noexcept {
        return shards_[slot];
    }
    /// @brief Accounting cell belonging to `slot` (owner thread only).
    ///
    /// @param slot Slot index previously returned by `claim_slot()`.
    /// @return Reference to that slot's accounting cell.
    /// @warning Owner thread writes it; other threads may only load the
    ///          counters.
    [[nodiscard]] ShardPoolState& state(std::size_t slot) noexcept { return state_[slot]; }

    /// @brief Registered high-water mark of producer slots.
    ///
    /// Read with acquire ordering; the consumer bounds its sweep by it.
    ///
    /// @return Number of slots that may currently hold records.
    [[nodiscard]] std::uint32_t active() const noexcept {
        return registration_.active.load(std::memory_order_acquire);
    }

    /// @brief Pop one record round-robin across registered shards (consumer).
    ///
    /// Gives each shard a 16-record slice per sweep so one flooded shard cannot
    /// starve the others; a shard skipped at its cap is retried once before any
    /// "empty" verdict.
    ///
    /// @param out Destination assigned only on success.
    /// @return `Status{}` with one record moved into `out`; `BufferEmpty` when
    ///         every registered shard is momentarily empty.
    /// @note Spec `core/spsc-ring-buffer`, requirement "First-in/first-out
    ///       ordering and element integrity" is preserved per shard.
    /// @warning Only the single consumer thread may call this.
    [[nodiscard]] core::Status pop(Record& out) noexcept;

    // -- third-thread relaxed snapshots (diagnostics, never synchronization)
    /// @brief Total records currently pending across every shard.
    ///
    /// @return Sum of the per-shard snapshot sizes; relaxed, not linearizable.
    [[nodiscard]] std::size_t ring_size() const noexcept;
    /// @brief Whether every shard snapshot is empty.
    ///
    /// @return `true` when no shard reports a pending record.
    [[nodiscard]] bool ring_empty() const noexcept;
    /// @brief Capture every shard's relaxed producer position (barrier target).
    ///
    /// Reads `producer_position()` on each shard, so the result is a
    /// non-linearizable snapshot of the accepted sequence. A free or unused
    /// shard contributes its current producer position, which `drained_to()`
    /// treats as already satisfied because the consumer head equals that
    /// position while the slot is free.
    /// Cold path only (flush control plane); no allocation, no blocking.
    ///
    /// @return One producer index per shard slot.
    /// @note Spec `logging/multi-producer`, requirement "Flush barrier targets
    ///       the accepted sequence".
    [[nodiscard]] FlushTargets capture_flush_targets() const noexcept;
    /// @brief Whether every shard consumed at least its captured target.
    ///
    /// Compares each shard's relaxed `consumer_position()` against the captured
    /// target. A ring whose consumer already passed its target also satisfies
    /// it, so records accepted after the snapshot never extend the barrier.
    /// Cold path only (flush control plane).
    ///
    /// @param targets Snapshot previously returned by `capture_flush_targets()`.
    /// @return `true` when every shard's consumer head is at least its target.
    /// @note Spec `logging/multi-producer`, requirement "Flush barrier targets
    ///       the accepted sequence".
    [[nodiscard]] bool drained_to(const FlushTargets& targets) const noexcept;
    /// @brief Sum of the per-shard primary rate-limited cells.
    ///
    /// @return Counted rate-limit rejections across all shards. Logging treats
    ///         this cell as pending and resets it after a summary; tracing
    ///         never resets it, so the same accessor is cumulative there.
    [[nodiscard]] std::uint64_t rate_limited_total() const noexcept;
    /// @brief Sum of the per-shard primary buffer-full cells.
    ///
    /// @return Counted full-ring rejections across all shards. Same pending
    ///         vs cumulative note as `rate_limited_total()`.
    [[nodiscard]] std::uint64_t buffer_full_total() const noexcept;
    /// @brief Sum of the per-shard cumulative rate-limited totals.
    ///
    /// @return Monotonic rate-limit drop total across all shards.
    [[nodiscard]] std::uint64_t rate_limited_cumulative_total() const noexcept;
    /// @brief Sum of the per-shard cumulative buffer-full totals.
    ///
    /// @return Monotonic full-ring drop total across all shards.
    [[nodiscard]] std::uint64_t buffer_full_cumulative_total() const noexcept;
    /// @brief Records dropped because no producer slot was available.
    ///
    /// @return Counted slot-exhaustion drops across the pool's lifetime.
    [[nodiscard]] std::uint64_t slot_exhausted() const noexcept {
        return exhausted_.slot_exhausted.load(std::memory_order_relaxed);
    }
    /// @brief Pending slot-exhaustion drops not yet carried by a summary.
    ///
    /// @return Relaxed snapshot of the claimable pending cell.
    [[nodiscard]] std::uint64_t slot_exhausted_pending() const noexcept {
        return exhausted_.slot_exhausted_pending.load(std::memory_order_relaxed);
    }
    /// @brief Claim every pending slot-exhaustion drop for one summary.
    ///
    /// Exchanges the pending cell to zero with a relaxed CAS loop. The caller
    /// owns the returned count and must either report it exactly once or
    /// restore it with `restore_slot_exhausted()` when composition/delivery
    /// fails.
    ///
    /// @return Pending count claimed; 0 when another summary already took it.
    [[nodiscard]] std::uint64_t take_slot_exhausted_pending() noexcept {
        std::uint64_t expected = exhausted_.slot_exhausted_pending.load(std::memory_order_relaxed);
        while (expected != 0U &&
               !exhausted_.slot_exhausted_pending.compare_exchange_weak(
                   expected, 0U, std::memory_order_relaxed, std::memory_order_relaxed)) {}
        return expected;
    }
    /// @brief Return a claimed slot-exhaustion count to the pending cell.
    ///
    /// @param count Count returned by `take_slot_exhausted_pending()` whose
    ///        summary was not committed.
    void restore_slot_exhausted(std::uint64_t count) noexcept {
        if (count != 0U) {
            exhausted_.slot_exhausted_pending.fetch_add(count, std::memory_order_relaxed);
        }
    }

    /// @brief Cold-path test/diagnostic accessor for one shard.
    ///
    /// @param index Shard index; out-of-range values fall back to shard 0.
    /// @return Reference to the selected shard ring.
    [[nodiscard]] core::SpscRingBuffer<Record, ShardCapacity>& shard(std::size_t index) noexcept {
        return shards_[index < MaxThreads ? index : 0U];
    }

private:
    /// @brief High-water mark of producer slots (consumer bound).
    struct alignas(64) RegistrationCell {
        std::atomic<std::uint32_t> active{}; ///< Release `fetch_max` (CAS loop).
        std::uint8_t pad_[60]{};             ///< Padding to one cache line.
    };
    /// @brief Pool-exhaustion counters, isolated on their own cache line.
    struct alignas(64) ExhaustedCell {
        std::atomic<std::uint64_t> slot_exhausted{};         ///< Cumulative drops.
        std::atomic<std::uint64_t> slot_exhausted_pending{}; ///< Claimable drops.
        std::uint8_t pad_[48]{};                             ///< Padding to one cache line.
    };
    /// @brief One state cell per producer slot, isolated on a cache line.
    struct alignas(64) SlotStateBlock {
        std::array<std::atomic<SlotState>, MaxThreads> state{}; ///< Lifecycle cells.
    };

    /// @brief Trivial thread-local cache entry (no destructor, no allocation).
    struct ThreadCache {
        ShardPool* owner_{nullptr};    ///< Pool that owns the cached slot.
        std::uint64_t instance_id_{0}; ///< Pool instance identity.
        std::int32_t slot_{-1};        ///< Cached slot, -1 when unset.
    };

    /// @brief Cold-path guard for the live-pool registry spinlock.
    ///
    /// Acquires `registry_lock_` with an acquire test-and-set, yielding while
    /// another cold caller holds it, and releases it on scope exit. The lock is
    /// a static `std::atomic_flag`, so it has no destructor and no static
    /// destruction-order question; contention is limited to pool
    /// construction/destruction and thread-exit TLS release.
    class RegistryGuard {
    public:
        RegistryGuard() noexcept {
            while (registry_lock_.test_and_set(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
        }
        ~RegistryGuard() { registry_lock_.clear(std::memory_order_release); }
        RegistryGuard(const RegistryGuard&) = delete;
        RegistryGuard& operator=(const RegistryGuard&) = delete;
        RegistryGuard(RegistryGuard&&) = delete;
        RegistryGuard& operator=(RegistryGuard&&) = delete;
    };

    /// @brief Thread-local registration entry with destructor-driven release.
    class ThreadRegistration {
    public:
        ThreadRegistration() noexcept = default;
        ThreadRegistration(const ThreadRegistration&) = delete;
        ThreadRegistration& operator=(const ThreadRegistration&) = delete;
        ThreadRegistration(ThreadRegistration&&) = delete;
        ThreadRegistration& operator=(ThreadRegistration&&) = delete;
        ~ThreadRegistration() { ShardPool::release_tls(owner_, instance_id_, slot_); }

        ShardPool* owner_{nullptr};    ///< Pool that owns the cached slot.
        std::uint64_t instance_id_{0}; ///< Pool instance identity.
        std::int32_t slot_{-1};        ///< Cached slot, -1 when unset.
    };

    alignas(64) std::array<core::SpscRingBuffer<Record, ShardCapacity>,
                           MaxThreads> shards_{}; ///< Per-slot SPSC rings.
    ShardPoolState state_[MaxThreads]{};          ///< Per-slot accounting cells.
    SlotStateBlock slot_states_{};                ///< Per-slot lifecycle cells.
    RegistrationCell registration_{};             ///< Slot high-water mark.
    ExhaustedCell exhausted_{};                   ///< Pool-exhaustion counter.
    std::uint64_t instance_id_{0};                ///< Process-unique pool identity.

    /// @brief Consumer-only round-robin cursor (the sole `pop()` caller).
    std::uint32_t drain_shard_{};
    /// @brief Records drained from `drain_shard_` in the current sweep.
    std::uint32_t drain_shard_pops_{};

    /// @brief Intrusive registry link to the next live pool (cold path only).
    ShardPool* registry_next_{nullptr};

    /// @brief Live-pool registry head, guarded by `registry_lock_`.
    ///
    /// An unbounded intrusive list: a producer thread's TLS destructor scans it
    /// to avoid touching a pool that has already been destroyed. Registration
    /// happens at construction, removal at destruction, so the list only changes
    /// off the producer steady-state path.
    inline static ShardPool* registry_head_{nullptr};
    /// @brief Cold-path spinlock over `registry_head_` and every `registry_next_`.
    inline static std::atomic_flag registry_lock_{};
    /// @brief Source of process-unique pool instance ids.
    inline static std::atomic<std::uint64_t> next_instance_id_{1U};

    /// @brief Register this pool in the live-pool registry (cold path).
    void register_live() noexcept;
    /// @brief Remove this pool from the live-pool registry (cold path).
    void unregister_live() noexcept;
    /// @brief Release a TLS slot only when its pool and instance are still live.
    /// @param owner Pool pointer recorded by the registration.
    /// @param instance_id Pool identity recorded by the registration.
    /// @param slot Cached slot, or negative for an unset entry.
    static void release_tls(ShardPool* owner, std::uint64_t instance_id,
                            std::int32_t slot) noexcept;

    /// @brief Per-thread (pool → slot) claim cache — 8 distinct pools per thread.
    ///
    /// Equivalent to the former function-local `thread_local` in `claim_slot`:
    /// one array per (thread, template instantiation). A cache entry is trivial,
    /// so an exhausted thread never installs the non-trivial registration (and
    /// therefore never allocates its TLS destructor).
    inline static thread_local ThreadCache cache_[8]{};
    /// @brief Per-thread destructor-backed registration cells, index-aligned
    /// with `cache_`.
    inline static thread_local ThreadRegistration registrations_[8]{};

    /// @brief Steady-path TLS-cache lookup (phase helper, design D2).
    ///
    /// Returns the cached slot (≥ 0) on a hit; clears a stale entry and returns
    /// `-1` otherwise (miss).
    [[nodiscard]] std::int32_t lookup_cached_slot() noexcept;
    /// @brief Reserve a free TLS-cache entry (phase helper, design D2).
    ///
    /// Returns the entry, or `nullptr` on overflow after counting the
    /// `slot_exhausted` drop. The entry cleared by `lookup_cached_slot` is
    /// reused, preserving a thread's own index.
    [[nodiscard]] ThreadCache* reserve_cache_entry() noexcept;
    /// @brief Claim a free slot via the `Free → Active` CAS scan (design D2).
    ///
    /// Returns the claimed slot, or `-1` with the `slot_exhausted` drop counted
    /// when the pool is exhausted.
    [[nodiscard]] std::int32_t claim_free_slot() noexcept;
    /// @brief Publish the slot high-water mark with a release store (design D2).
    void publish_active_high_water(std::int32_t claimed) noexcept;
    /// @brief Install the destructor-backed registration and cache entry
    /// (design D2).
    void install_registration(std::int32_t claimed, ThreadCache* target) noexcept;

    static_assert(sizeof(RegistrationCell) == 64);
    static_assert(sizeof(ExhaustedCell) == 64);
};

// --- out-of-line definitions ------------------------------------------------

/// @brief Default-construct an empty pool with every slot Free.
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
ShardPool<Record, ShardCapacity, MaxThreads>::ShardPool() noexcept {
    for (auto& cell : slot_states_.state) {
        cell.store(SlotState::Free, std::memory_order_relaxed);
    }
    instance_id_ = next_instance_id_.fetch_add(1U, std::memory_order_relaxed);
    register_live();
}

/// @brief Destroy the pool and unregister it from the live-pool registry.
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
ShardPool<Record, ShardCapacity, MaxThreads>::~ShardPool() {
    unregister_live();
}

/// @brief Register this pool at the head of the live-pool registry (cold path).
///
/// The registry makes a producer thread's registration destructor safe when it
/// runs after the pool was destroyed: the destructor scans the list and only
/// touches a pool that is still registered. Registration is unbounded — it never
/// silently drops the pool at a fixed cap.
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
void ShardPool<Record, ShardCapacity, MaxThreads>::register_live() noexcept {
    const RegistryGuard guard{};
    registry_next_ = registry_head_;
    registry_head_ = this;
}

/// @brief Unlink this pool from the live-pool registry (cold path).
///
/// Holds the registry lock, so a concurrent `release_tls()` either sees this
/// pool while it is still live and releases the slot under the same lock, or
/// does not see it at all and writes nothing.
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
void ShardPool<Record, ShardCapacity, MaxThreads>::unregister_live() noexcept {
    const RegistryGuard guard{};
    ShardPool** link = &registry_head_;
    while (*link != nullptr) {
        if (*link == this) {
            *link = registry_next_;
            registry_next_ = nullptr;
            return;
        }
        link = &(*link)->registry_next_;
    }
}

/// @brief Release a TLS slot only when its pool and instance are still live.
///
/// Scans the live-pool list under the registry lock and keeps the lock while it
/// dereferences the owner and calls `release_slot()`, so a destructor cannot
/// unlink (and a later owner free the storage of) the pool between the find and
/// the slot update. A destroyed pool is never found, so a stale TLS entry
/// performs no write.
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
/// @param owner Pool pointer recorded by the registration.
/// @param instance_id Pool identity recorded by the registration.
/// @param slot Cached slot, or negative for an unset entry.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
void ShardPool<Record, ShardCapacity, MaxThreads>::release_tls(ShardPool* owner,
                                                               std::uint64_t instance_id,
                                                               std::int32_t slot) noexcept {
    if (owner == nullptr || slot < 0) {
        return;
    }
    const RegistryGuard guard{};
    for (ShardPool* pool = registry_head_; pool != nullptr; pool = pool->registry_next_) {
        if (pool != owner) {
            continue;
        }
        if (pool->instance_id_ == instance_id) {
            pool->release_slot(static_cast<std::size_t>(slot));
        }
        return;
    }
}

/// @brief Mark one owned slot as draining (owner thread exit only).
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
/// @param slot Slot owned by the exiting thread.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
void ShardPool<Record, ShardCapacity, MaxThreads>::release_slot(std::size_t slot) noexcept {
    if (slot >= MaxThreads) {
        return;
    }
    SlotState expected = SlotState::Active;
    static_cast<void>(slot_states_.state[slot].compare_exchange_strong(
        expected, SlotState::Draining, std::memory_order_release, std::memory_order_relaxed));
}

/// @brief Current lifecycle state of one slot (diagnostics/tests only).
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
/// @param slot Slot index.
/// @return Acquire-load snapshot of the slot state.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
typename ShardPool<Record, ShardCapacity, MaxThreads>::SlotState
ShardPool<Record, ShardCapacity, MaxThreads>::slot_state(std::size_t slot) const noexcept {
    if (slot >= MaxThreads) {
        return SlotState::Free;
    }
    return slot_states_.state[slot].load(std::memory_order_acquire);
}

/// @brief Resolve this thread's shard slot (out-of-line definition).
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
/// @param fresh Optional out-parameter set to `true` on a new claim only.
/// @return Slot index in `[0, MaxThreads)`, or `-1` on exhaustion (counted).
/// @note Steady path touches TLS only: no shared atomics after the first claim.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
std::int32_t ShardPool<Record, ShardCapacity, MaxThreads>::claim_slot(bool* fresh) noexcept {
    if (fresh != nullptr) {
        *fresh = false;
    }
    if (const std::int32_t cached = lookup_cached_slot(); cached >= 0) {
        return cached; // steady path: TLS only, no shared atomics
    }
    ThreadCache* target = reserve_cache_entry();
    if (target == nullptr) {
        return -1; // TLS-cache overflow: counted drop (never blocks)
    }
    const std::int32_t claimed = claim_free_slot();
    if (claimed < 0) {
        return -1; // dropped: no slot (never blocks)
    }
    publish_active_high_water(claimed);
    install_registration(claimed, target);
    if (fresh != nullptr) {
        *fresh = true;
    }
    return claimed;
}

/// @brief Steady-path TLS-cache lookup (out-of-line, see declaration).
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
std::int32_t ShardPool<Record, ShardCapacity, MaxThreads>::lookup_cached_slot() noexcept {
    // Per-thread (pool → slot) cache. 8 distinct pools per thread: the
    // realistic population is logging · metrics · tracing · chrono plus
    // headroom overflow — analysis #10 showed the old size-4 map pushed 5+-
    // pool threads into a per-record global-slot burn.
    for (ThreadCache& entry : cache_) {
        if (entry.owner_ == this) {
            if (entry.instance_id_ == instance_id_ && entry.slot_ >= 0) {
                return entry.slot_; // steady path: TLS only, no shared atomics
            }
            entry.owner_ = nullptr;
            entry.instance_id_ = 0U;
            entry.slot_ = -1;
            break;
        }
    }
    return -1;
}

/// @brief Reserve a free TLS-cache entry (out-of-line, see declaration).
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
typename ShardPool<Record, ShardCapacity, MaxThreads>::ThreadCache*
ShardPool<Record, ShardCapacity, MaxThreads>::reserve_cache_entry() noexcept {
    // Overflow guard (spec logging/multi-producer "Thread-local slot
    // registration", TLS-cache-exhaustion scenario): a thread logged into
    // more distinct pools than its cache holds must NOT register per record —
    // the old path burned one global slot number per emit until the pool was
    // exhausted and every record dropped silently. The counted slot_exhausted
    // drop is the honest bounded behavior.
    for (std::size_t index = 0U; index < 8U; ++index) {
        if (cache_[index].owner_ == nullptr) {
            return &cache_[index];
        }
    }
    exhausted_.slot_exhausted.fetch_add(1U, std::memory_order_relaxed);
    exhausted_.slot_exhausted_pending.fetch_add(1U, std::memory_order_relaxed);
    return nullptr;
}

/// @brief Claim a free slot via the `Free → Active` CAS scan (out-of-line).
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
std::int32_t ShardPool<Record, ShardCapacity, MaxThreads>::claim_free_slot() noexcept {
    for (std::size_t slot = 0U; slot < MaxThreads; ++slot) {
        SlotState expected = SlotState::Free;
        if (slot_states_.state[slot].compare_exchange_strong(expected, SlotState::Active,
                                                             std::memory_order_acq_rel,
                                                             std::memory_order_relaxed)) {
            return static_cast<std::int32_t>(slot);
        }
    }
    exhausted_.slot_exhausted.fetch_add(1U, std::memory_order_relaxed);
    exhausted_.slot_exhausted_pending.fetch_add(1U, std::memory_order_relaxed);
    return -1;
}

/// @brief Publish the slot high-water mark with a release store (out-of-line).
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
void ShardPool<Record, ShardCapacity, MaxThreads>::publish_active_high_water(
    std::int32_t claimed) noexcept {
    // The consumer's acquire-load of active() must not order *before* the slot
    // it will drain exists.
    const std::uint32_t wanted = static_cast<std::uint32_t>(claimed) + 1U;
    std::uint32_t current = registration_.active.load(std::memory_order_relaxed);
    while (wanted > current &&
           !registration_.active.compare_exchange_weak(current, wanted, std::memory_order_release,
                                                       std::memory_order_relaxed)) {
        // bounded: current strictly increases per retry, ≤ MaxThreads contenders
    }
}

/// @brief Install the destructor-backed registration and cache entry (out-of-line).
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
void ShardPool<Record, ShardCapacity, MaxThreads>::install_registration(
    std::int32_t claimed, ThreadCache* target) noexcept {
    // Install the destructor-backed registration only after a free slot was
    // found. A thread that finds the pool exhausted returns above without
    // touching this array, so it never allocates a TLS destructor.
    const std::size_t index = static_cast<std::size_t>(target - cache_);
    registrations_[index].owner_ = this;
    registrations_[index].instance_id_ = instance_id_;
    registrations_[index].slot_ = claimed;
    target->owner_ = this;
    target->instance_id_ = instance_id_;
    target->slot_ = claimed;
}

/// @brief Out-of-line definition of `ShardPool::pop`; see the declaration.
///
/// A draining slot whose ring is empty is returned to `Free` here. The free
/// transition is consumer-only, so a new producer can never claim a slot whose
/// previous owner's records are still pending.
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
/// @param out Destination assigned only on success.
/// @return OK with one record, or `BufferEmpty`.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
core::Status ShardPool<Record, ShardCapacity, MaxThreads>::pop(Record& out) noexcept {
    const std::uint32_t active = registration_.active.load(std::memory_order_acquire);
    bool deferred = false; // a shard was skipped at its 16-record slice
    for (std::uint32_t tried = 0U; tried < active; ++tried) {
        const std::uint32_t shard = drain_shard_;
        const SlotState state = slot_states_.state[shard].load(std::memory_order_acquire);
        if (state == SlotState::Free) {
            deferred = deferred || drain_shard_pops_ >= 16U;
        } else {
            if (state == SlotState::Draining && shards_[shard].is_empty()) {
                slot_states_.state[shard].store(SlotState::Free, std::memory_order_release);
                deferred = deferred || drain_shard_pops_ >= 16U;
            } else if (drain_shard_pops_ >= 16U) {
                deferred = true;
            } else if (shards_[shard].try_pop(out)) {
                ++drain_shard_pops_;
                if (state == SlotState::Draining && shards_[shard].is_empty()) {
                    slot_states_.state[shard].store(SlotState::Free, std::memory_order_release);
                }
                return {};
            }
        }
        drain_shard_ = active == 0U ? 0U : (shard + 1U) % active;
        drain_shard_pops_ = 0U;
    }
    if (deferred) {
        return pop(out); // one retry: budgets reset, real records surface
    }
    return std::unexpected(core::ErrorCode::BufferEmpty);
}

/// @brief Sum of the per-shard snapshot sizes (definition).
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
/// @return Records currently pending across every shard.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
std::size_t ShardPool<Record, ShardCapacity, MaxThreads>::ring_size() const noexcept {
    std::size_t pending = 0;
    for (const auto& shard : shards_) {
        pending += shard.size();
    }
    return pending;
}

/// @brief Whether every shard snapshot is empty (definition).
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
/// @return `true` when no shard reports a pending record.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
bool ShardPool<Record, ShardCapacity, MaxThreads>::ring_empty() const noexcept {
    for (const auto& shard : shards_) {
        if (!shard.is_empty()) {
            return false;
        }
    }
    return true;
}

/// @brief Capture every shard's relaxed producer position (definition).
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
/// @return One producer index per shard slot.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
typename ShardPool<Record, ShardCapacity, MaxThreads>::FlushTargets
ShardPool<Record, ShardCapacity, MaxThreads>::capture_flush_targets() const noexcept {
    FlushTargets targets{};
    for (std::size_t slot = 0U; slot < MaxThreads; ++slot) {
        targets[slot] = shards_[slot].producer_position();
    }
    return targets;
}

/// @brief Whether every shard consumed at least its captured target (definition).
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
/// @param targets Snapshot previously returned by `capture_flush_targets()`.
/// @return `true` when every shard's consumer head is at least its target.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
bool ShardPool<Record, ShardCapacity, MaxThreads>::drained_to(
    const FlushTargets& targets) const noexcept {
    for (std::size_t slot = 0U; slot < MaxThreads; ++slot) {
        if (shards_[slot].consumer_position() < targets[slot]) {
            return false;
        }
    }
    return true;
}

/// @brief Sum of the per-shard rate-limited counters (definition).
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
/// @return Counted rate-limit rejections across all shards.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
std::uint64_t ShardPool<Record, ShardCapacity, MaxThreads>::rate_limited_total() const noexcept {
    std::uint64_t total = 0;
    for (const ShardPoolState& state : state_) {
        total += state.rate_limited.load(std::memory_order_relaxed);
    }
    return total;
}

/// @brief Sum of the per-shard buffer-full counters (definition).
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
/// @return Counted full-ring rejections across all shards.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
std::uint64_t ShardPool<Record, ShardCapacity, MaxThreads>::buffer_full_total() const noexcept {
    std::uint64_t total = 0;
    for (const ShardPoolState& state : state_) {
        total += state.buffer_full.load(std::memory_order_relaxed);
    }
    return total;
}

/// @brief Sum of the per-shard cumulative rate-limited totals (definition).
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
/// @return Monotonic rate-limit drop total across all shards.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
std::uint64_t
ShardPool<Record, ShardCapacity, MaxThreads>::rate_limited_cumulative_total() const noexcept {
    std::uint64_t total = 0;
    for (const ShardPoolState& state : state_) {
        total += state.rate_limited_total.load(std::memory_order_relaxed);
    }
    return total;
}

/// @brief Sum of the per-shard cumulative buffer-full totals (definition).
///
/// @tparam Record Element type stored in each shard ring.
/// @tparam ShardCapacity Slots per ring.
/// @tparam MaxThreads Maximum number of producer slots.
/// @return Monotonic full-ring drop total across all shards.
template <class Record, std::size_t ShardCapacity, std::size_t MaxThreads>
std::uint64_t
ShardPool<Record, ShardCapacity, MaxThreads>::buffer_full_cumulative_total() const noexcept {
    std::uint64_t total = 0;
    for (const ShardPoolState& state : state_) {
        total += state.buffer_full_total.load(std::memory_order_relaxed);
    }
    return total;
}

} // namespace nexigen::core
