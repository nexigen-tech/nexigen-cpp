# Design

## Context

See `proposal.md` - Why. Today the destructor-safe TLS release path scans a
fixed array:

```text
live_pools_[64]  <- register_live() silently stops at the first free slot
release_tls()    <- cannot find an unregistered live pool
```

The registry exists only so a producer thread's TLS destructor can avoid
touching a pool that has already been destroyed. It is not on the producer
steady-state path.

## Goals / Non-Goals

**Goals:**

- Remove the fixed live-pool cap without dropping slots silently.
- Preserve destruction safety for stale TLS registrations.
- Keep registry work off the producer record path.
- Add a test with more than 64 live pools.

**Non-Goals:**

- Changing the 8-entry per-thread TLS cache or its exhaustion drops.
- Changing SPSC ring, slot state machine, or consumer drain behavior.
- Adding a registry-overflow metric; the cap is removed.
- Introducing dynamic allocation or a general-purpose registry framework.

## Decisions

### D1: Intrusive list with a cold static lock

`ShardPool` gains one private pointer:

```cpp
ShardPool* registry_next_{nullptr}; // guarded by registry_lock_
```

The static registry becomes:

```cpp
inline static std::atomic_flag registry_lock_{};
inline static ShardPool* registry_head_{nullptr};
```

The lock is a tiny RAII guard:

```cpp
class RegistryGuard {
public:
    RegistryGuard() noexcept {
        while (registry_lock_.test_and_set(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
    }
    ~RegistryGuard() { registry_lock_.clear(std::memory_order_release); }
    // non-copyable/non-movable
};
```

`register_live()` locks, pushes at the head, and returns. `unregister_live()`
locks and unlinks the node by scanning the intrusive list. `release_tls()`
locks, scans for the owner, compares `instance_id_` under the lock, and calls
`release_slot()` only when the owner is still live.

The lock is a cold-path spinlock: it is acquired only during pool construction,
destruction and thread-exit TLS release. It is never acquired by `emit()`,
`claim_slot()`, `pop()`, the worker loop, or any steady-state consumer.

Why not just enlarge the array: a larger cap is still silent and only moves the
failure. Why not `std::vector`/`std::list`: it introduces allocation and
static-destruction ordering; the intrusive list allocates nothing and has no
node lifetime beyond the pool. Why not `std::mutex`: the registry is a static
of a template instantiation and may be reached from a main-thread TLS destructor
at process exit; the atomic flag has no destructor and avoids that ordering
question. Contention is effectively zero, so the yield loop is cold.

### D2: Destruction and stale TLS safety

The destructor unregisters under the same lock. `release_tls()` holds the lock
while it dereferences a found node and calls `release_slot()`, so a destructor
cannot unlink/free the pool between the find and the slot update. If the pool is
already gone, the scan never finds it and performs no write.

`instance_id_` stays a plain value: it is written before registration under the
lock and read under the registry lock; a reused address with a different
instance id is rejected exactly as before.

### D3: Tests

Add a core test with 65 live pools of one instantiation:

1. create an `std::array<Pool, 65>` (each pool has `MaxThreads = 1`);
2. launch one thread per pool, claim the pool's slot, and exit;
3. after joins, assert every pool reports `SlotState::Draining`.

The old fixed array leaves one pool unregistered and one slot `Active`. Keep the
existing stale-TLS/destroyed-pool test to pin the lifetime edge. Run the new test
under TSan; the registry pointers are protected by the acquire/release flag.

### D4: Documentation

Update the `ShardPool` Doxygen: the registry is an unbounded intrusive list,
cold-path locked, and absent from the producer steady state. No user-facing
config, logger API or wire format changes.

## Risks / Trade-offs

- **Cold spinlock** -> contention only from pool construction/destruction or
  thread exit; a thread preempted while holding it makes other cold callers
  yield. Acceptable because the producer hot path never participates.
- **One pointer per pool** -> negligible cold memory; no allocation.
- **Static registry lifetime** -> atomic flag and pointer have trivial
  destruction; no mutex destructor ordering issue.
- **List traversal cost** -> O(live pools) at thread exit, not per record. The
  previous array was fixed-size; the list is unbounded but the population is
  small in normal deployments.

## Migration Plan

1. Replace the array with the intrusive list and cold lock.
2. Remove `max_live_pools`/`live_pools_`.
3. Add the >64-pool test and update Doxygen.
4. Run Debug/Release, TSan/ASan and the core/logging suites.

Rollback is a revert; no persisted data or public API changes.

## Open Questions

None.
