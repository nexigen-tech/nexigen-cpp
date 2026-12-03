# Proposal

## Why

`nexigen-chronod`'s publish pipeline has three remaining correctness defects in
its crash-consistency and certification paths: the append-only history is
written before the block reaches shared memory (a crash in between leaves a
"future" generation that a restart reuses, duplicating entries), a clean
shutdown (`mark_lost`) leaves no trace in the history file, and the TSC
cross-core probe certifies the counter as synchronized even when it could not
sample a single CPU. Each fix aligns the implementation with the existing
spec; none changes the service contract.

## What Changes

- `TimeBasePublisher::publish()` commits the block (`writer_.publish`) before
  appending history, so the history never records a generation that did not
  reach shared memory.
- `TimeBasePublisher::mark_lost()` appends an explicit `gap` entry with
  `status = Lost`, symmetric with the recorder session's `gap=1` for a lost
  base.
- `cpu_offsets_agree` returns `have_reference`, so a probe that could not pin
  and sample any CPU fails closed instead of vacuously certifying the counter.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. These are correctness fixes that align the implementation with existing
requirements; no spec-level requirement changes (`skip_specs: true`).

## Impact

- `src/chrono/time_base_publisher.cpp` — publish/history ordering and the
  shutdown history entry.
- `src/chrono/time_base_host_domain.cpp` — fail-closed TSC certification.
- `include/nexigen/chrono/detail/time_base_seqlock.hpp` — a comment documenting
  that the writer's field list must stay in sync with `TimeBaseBlock` (the
  `memcpy` alternative was investigated and rejected; see design.md).
- `tests/chrono/time_base_test.cpp` — `test_time_base_publisher` asserts the
  shutdown gap entry.

Performance and allocation: the publish loop remains cold (10 Hz) and
allocation-free; the only added work is one history append on shutdown and a
reordering of existing calls within `publish()`.
