# Proposal

## Why

`ShardPool` tracks live instances in a fixed 64-slot registry so a producer
thread's TLS destructor can release its slot safely. Registration silently
returns when the table is full:

- the 65th live pool of one template instantiation is never registered;
- when a producer thread exits against that pool, `release_tls` cannot find the
  owner and does not mark the slot `Draining`;
- the still-live pool permanently loses that producer slot;
- there is no diagnostic or counter for the overflow.

The cap is a rare but real correctness edge: the pool remains usable, but its
producer capacity silently shrinks.

## What Changes

- Replace the fixed `live_pools_` array with an intrusive, unbounded live-pool
  list:
  - each `ShardPool` carries a registry `next` pointer;
  - a cold static spinlock protects the list head, registration, destruction
    and TLS release traversal;
  - registration pushes, destruction unlinks, and `release_tls` scans under the
    same lock.
- Keep registration, destruction and TLS release off the producer hot path; no
  per-record registry access is added.
- Add a >64-live-pools test proving every exited producer still marks its slot
  `Draining`, and keep the existing destroyed-pool/stale-TLS tests.
- Document the cold-path registry and its unbounded lifetime behavior.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/multi-producer`: live-pool registration is unbounded, and a stale TLS
  entry never touches a destroyed pool.

## Impact

- **Code:** `include/nexigen/core/shard_pool.hpp` and
  `tests/core/core_test.cpp`.
- **Performance:** no producer/consumer hot-path change. The lock is acquired
  only at pool construction/destruction and thread-exit TLS release; steady
  state never touches the registry. Each pool grows by one pointer.
- **Memory/allocation:** no dynamic allocation; the list is intrusive and the
  lock/head are static.
- **APIs:** no public signature change; `max_live_pools`/`live_pools_` disappear
  from the private implementation.
- **Dependencies:** none.
- **Docs:** Doxygen for the registry and slot-release path.

## Non-Goals

- Changing the per-thread TLS cache size (8 pools) or its counted exhaustion
  behavior.
- Changing the producer/consumer SPSC contract or slot state machine.
- Adding a global registry-overflow metric; the cap is removed instead.
- Changing logging sink, settings, flush, or throughput behavior.
