# Proposal

## Why

Two contracts in the async logger promise behavior the engine does not implement.

**Slot lifecycle.** `logging/multi-producer` requires that a producer thread which
exits transitions its shard `Active -> Draining -> Free`, so the slot can be
reused. The code has no reclamation at all: `thread_local` entries have no
destructor, `ShardPool` has no free state, and `logging::ShardState` is dead
vocabulary included by `LoggerOptions`. Slots are handed out by a monotonic
counter, so once `MaxThreads` distinct threads have *ever* logged to one logger,
every later thread is silently dropped as `slot_exhausted` — even when all older
threads are long gone. A long-running process with per-request or pooled threads
loses logging entirely after 32 distinct threads.

**Options.** `LoggerOptions` exposes `overflow_policy` (with an
`OverflowPolicy::OverwriteOldest` mode that no engine path implements) and
`sync_flush_on_critical` (read only by the settings sanitizer, never by a
logger). `logging/logger-options` additionally says options replace the
compile-time capacities and that `spsc_ring_buffer_capacity` is applied with
`std::bit_ceil`, while the engine's capacities are template parameters and the
settings path only *validates* requested values — which `logging-settings`
describes correctly. The two specs contradict each other, and the documented
`LoggerOptions` defaults (`65536` ring, `64` threads) are rejected by the
documented logger defaults (`128`/`32`) when written explicitly.

## What Changes

- Implement the shard slot lifecycle: `Active -> Draining -> Free`. A producer
  thread's `thread_local` registration destructor marks its slot `Draining`; the
  consumer frees it once the shard ring is empty; a later producer claims a free
  slot before falling back to exhaustion.
- Bind the thread-local slot cache to a per-pool instance identity so a cache
  entry left by a destroyed pool can never adopt a slot of a new pool created at
  the same address.
- Reset per-slot producer state (throttle window, anti-spam token window and
  repeat tracking) when a slot is adopted, so a new thread never inherits the
  previous owner's suppression state.
- Remove `OverflowPolicy` and the `LoggerOptions` fields `overflow_policy` and
  `sync_flush_on_critical`; the engine has exactly one overflow behavior
  (`DropNewest`, counted per cause) and no critical-flush hook.
- **BREAKING**: `nexigen/logging/overflow_policy.hpp`,
  `LoggerOptions::overflow_policy`, `LoggerOptions::sync_flush_on_critical` and
  their JSON keys disappear. Existing configuration files that carry those keys
  are read with the keys ignored.
- Correct `logging/logger-options` normative text: `LoggerOptions` is the
  settings-facing request validated against the instantiation, not the source of
  the actual capacities.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/multi-producer`: slot exhaustion, the producer-slot lifecycle and
  slot adoption semantics are rewritten and split into explicit requirements.
- `logging/logger-options`: the engine-configuration requirement is corrected
  and the `OverflowPolicy` requirement is removed.

## Impact

- **Code:** `include/nexigen/core/shard_pool.hpp`,
  `include/nexigen/logging/detail/producer.hpp`,
  `include/nexigen/logging/logger_options.hpp`,
  `include/nexigen/logging/shard_state.hpp` (becomes live), delete
  `include/nexigen/logging/overflow_policy.hpp`, `src/logging/logger_options.cpp`,
  `src/logging/settings.cpp`, and the affected tests (`core`, `logging`,
  `tracing` claim path).
- **Performance:** the accepted-record hot path is unchanged — the steady path
  is still a thread-local hit with no shared atomic; slot state is touched only
  on a thread's first claim, on thread exit, and by the consumer. The consumer
  gains one relaxed state load per shard per sweep. Claim cost moves from one
  `fetch_add` to a bounded CAS scan over at most `MaxThreads` state cells, on the
  first call only. Latency gates (accepted <= 20 ns, metered <= 20 ns) must stay
  green.
- **Memory:** one slot-state byte per slot plus padding (<= 64 B for
  `MaxThreads = 32`) and one 8-byte instance id per pool; no per-record storage
  is added. The first claim per thread installs a TLS registration and may make
  one libc allocation for its destructor; steady-state logging allocates nothing.
- **APIs:** breaking removal of the overflow enum and two option fields. The
  settings loader keeps accepting the old keys but ignores them.
- **Docs:** `docs/architecture.md` logging section (overflow policy wording) and
  the option inventory.
