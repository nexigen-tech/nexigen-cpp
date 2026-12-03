# Design

## Context

`nexigen-chronod` publishes one fixed-size block to shared memory under a
seqlock and appends domain-map changes to an append-only JSONL history; a
separate recorder bridge stores a `TimeBasePayload` per generation. See
proposal.md for motivation. The publish loop is cold (10 Hz), allocation-free,
and the seqlock writer/reader are `no_sanitize_thread`-annotated because
ThreadSanitizer cannot model a seqlock's benign mixed atomic/plain access.

## Goals / Non-Goals

**Goals:**

- History and shared-memory block can no longer diverge on a crash.
- A clean shutdown is observable in the history file, matching the recorder.
- TSC certification fails closed when no CPU can be sampled.

**Non-Goals:**

- No spec-level requirement changes (`skip_specs: true`).
- No change to the block layout or the wire format.
- No full rewrite of the seqlock copy (see the rejected memcpy decision).

## Decisions

**D1 — Publish the block before appending history.**
The generation is computed once, the block is committed via `writer_.publish`,
and only then are the gap/changed/removed entries appended (detection still
reads the previous `last_`/`last_publish_ns_`, so results are unchanged).
Rationale: on a crash the history can at worst miss a generation that was
published, which a restart records as a gap, instead of carrying a future
generation that a restart would reuse and duplicate.
Alternative: append-then-publish (the old order) — rejected for the duplicate
generation it produces.

**D2 — Record the clean shutdown as a gap.**
`mark_lost()` appends `{generation, status = Lost, gap = true}` after
publishing, mirroring the recorder bridge's `gap=1` for a lost base. The
`coefficient` field is left default (zeroed), consistent with the gap entries
`publish()` emits.

**D3 — Fail-closed TSC certification.**
`cpu_offsets_agree` returns `have_reference` instead of `true`: if every
`pin_to_cpu` was skipped (e.g. affinity fully blocked), no CPU was actually
compared, so the counter is not certified. This leaves the publication
`Degraded` with no `CycleCounter` row, matching the existing "uncertified
counter SHALL remain unpublished" requirement.

**D4 — Rejected: `memcpy` the block in the seqlock writer.**
To make new `TimeBaseBlock` fields copy automatically, the writer was switched
from a field list to `std::memcpy`. This was reverted: the memcpy interceptor is
not silenced by `no_sanitize_thread`, so ThreadSanitizer reports three benign
races against the reader's memcpy. The field-by-field copy is retained with a
comment to keep it in sync; a completeness check is left as a future concern.

## Risks / Trade-offs

- [History can miss the last published generation on crash] -> recorded as a gap
  on restart; strictly better than the previous duplicate-generation failure.
- [Shutdown gap has an empty coefficient] -> readers already treat gap entries
  as interval markers, not maps.
- [TSC probe with a single samplable CPU still certifies] -> unchanged; only the
  zero-CPU case is tightened (fail-closed).
