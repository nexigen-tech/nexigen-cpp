# Design

## Context

See `proposal.md` — Why. `core::ShardPool` currently registers slots with a
monotonic `next_slot` counter and publishes an `active` high-water mark; the
thread-local cache in `claim_slot()` maps pool address to slot and is never
released. `logging::ShardState` (`Active`, `Draining`, `Free`) already exists as
vocabulary but is used by nothing. `LoggerOptions` is consumed by `apply_to` and
`check_capacity`; capacities are compile-time template parameters.

## Goals / Non-Goals

**Goals:**

- Make the spec's `Active -> Draining -> Free` lifecycle real, with no hot-path
  cost for threads that already own a slot.
- Keep every accepted record: no loss, duplication, or misrouting across reuse.
- Remove configuration surface the engine does not read, and make the remaining
  contract accurate.

**Non-Goals:**

- Implementing `OverwriteOldest` or any second overflow policy.
- Changing the thread-local cache size (8 pools) or the per-shard ring design.
- Adding a public release API; automatic release on thread exit is the contract.

## Decisions

### D1: Slot lifecycle lives in `ShardPool`, one atomic state cell per slot

Replace the monotonic `next_slot` counter with a per-slot
`ShardPool::SlotState` atomic array (`Free`/`Active`/`Draining`, one byte each,
`alignas(64)` block) plus the existing `active` high-water mark. The public
`logging::ShardState` vocabulary remains the diagnostic mirror; core cannot
depend on logging.

```text
claim (first call for a thread, cold):
  for i in [0, MaxThreads):
      if state[i].compare_exchange_strong(Free, Active, acq_rel):
          publish active = max(active, i+1) with release
          return i
  slot_exhausted.fetch_add(1, relaxed); return -1

release (thread exit, cold):
  if pool still registered and instance id matches:
      state[slot].store(Draining, release)

free (consumer, after a sweep found the ring empty):
  if state[slot].load(acquire) == Draining and ring.is_empty():
      state[slot].store(Free, release)
```

`Draining -> Free` is consumer-only; `Free -> Active` is a CAS, so two threads
cannot claim one slot. There is no ABA: the state never returns to `Active`
without passing through `Draining` and `Free`, and the ring is drained before
`Free` is published.

*Alternative rejected:* a free bitmap with `fetch_and`/`fetch_or`. It is smaller
but needs a second bitmap for `Draining`, plus bit arithmetic and a retry loop;
the CAS on a byte-sized state is simpler to reason about and the claim is cold.

*Alternative rejected:* keeping `next_slot` and adding a free list. Two sources
of slot numbers complicate exhaustion accounting and the consumer bound.

### D2: Claim cost is cold, steady path untouched

`claim_slot()` keeps its cache hit branch first: a thread that already owns a
slot returns from the thread-local entry with no shared atomic, exactly as today.
Only the first call per thread pays the bounded CAS scan (at most `MaxThreads`
cells) and the `active` publish; `MaxThreads = 32` bounds the scan.

### D3: Per-slot producer state resets on adoption

`claim_slot()` gains an optional `bool* fresh` out-parameter (default `nullptr`,
so `TracerProvider` and the core tests compile unchanged). `Producer::emit` uses
it on the first call after a claim to reset:

- `ShardPoolState::window_start_ns` and `tokens_used` (throttle window),
- `SpamShardState` for the slot (token window, repeat hash, repeat count,
  throttled count).

Drop counters (`rate_limited`, `buffer_full`) stay cumulative: `dropped()` is a
lifetime snapshot, and resetting them on reuse would hide earlier losses. Stamp
state is not reset: the TSC anchor is process-global and `last_ns_` only ever
moves forward.

### D4: Instance identity makes stale cache entries inert

The thread-local entry becomes `{const void* owner, std::uint64_t instance_id,
std::int32_t slot}`. Each pool takes a process-wide unique id (one relaxed
`fetch_add` on a static counter at construction). A cache hit requires both the
address *and* the id to match, which fixes address reuse: a new pool at the same
address has a different id, so the stale entry is discarded instead of returning
a slot the new pool never published.

### D5: Destructor safety uses a bounded live-pool registry

The destructor runs at thread exit and may outlive the pool. Each `ShardPool`
instantiation keeps `inline static std::array<std::atomic<ShardPool*>, 64>` of
live pools: the constructor registers (CAS into a free cell), the destructor
clears the cell first. A registration destructor scans that array (cold, <= 64
entries) and only touches the pool when it is still registered.

Residual risk: destroying a logger concurrently with a producer thread's exit is
a data race, the same class as destroying a logger while a producer logs (already
undefined). The registry makes the common ordering — logger destroyed, threads
exit later — safe; orchestration must still quiesce producers before
destruction. Registry overflow (more than 64 live pools of one instantiation)
disables automatic release for the extras; the slot then stays `Active` until
process exit, which is today's behavior.

*Alternative rejected:* an explicit `release_thread_slot()` API only. It is
simpler but relies on every thread owner calling it; the failure mode we are
fixing is precisely threads that nobody tracks.

### D6: Options removal is a breaking, mechanical edit

Delete `overflow_policy.hpp`, `LoggerOptions::overflow_policy` and
`LoggerOptions::sync_flush_on_critical`, plus their `to_json`/`from_json`/
`to_string`/sanitizer/tests references. `from_json` reads only known fields, so
old documents keep parsing with those keys ignored. No migration shim is added:
the values never had an effect, and a shim would preserve the false promise.

## Risks / Trade-offs

- **Consumer cost** -> one relaxed state load per shard per sweep; `pop()`
  already touches every ring, so the added load is noise, and the free transition
  happens only on the empty path.
- **Claim scan on a heavily contended first call** -> bounded by `MaxThreads`
  CAS attempts, once per thread; the current path already does shared atomics on
  that call.
- **TLS registration allocation** -> the first claim on a thread installs a
  `thread_local` registration and its destructor; libc may allocate once for
  that registration. After the slot is cached, the accepted path allocates
  nothing. The zero-allocation tests warm the slot before the measured window.
- **Destructor after pool destruction** -> live-pool registry plus instance id;
  documented quiescence precondition.
- **Lost drops accounting on reuse** -> counters stay cumulative by decision;
  tests pin the snapshot semantics.
- **Breaking removal** -> callers of `OverflowPolicy` and the two fields fail to
  compile/serialize; the proposal marks it and the migration note covers it.

## Migration Plan

1. Land the pool lifecycle and adoption reset; run core/logging/tracing suites
   under TSan.
2. Remove the options and the enum in the same change; update settings, JSON,
   tests and docs.
3. Rollback is a revert of the change: no persisted data depends on either part,
   and old configuration files keep parsing.

## Open Questions

None. A user-facing explicit release API and a second overflow policy are
separate changes if they are ever needed.
