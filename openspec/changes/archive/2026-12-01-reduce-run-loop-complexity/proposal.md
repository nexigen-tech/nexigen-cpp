# Proposal

## Why

`nexigen::logging::detail::AsyncWorker::run_loop` — the background drain loop
that batches records, answers flush barriers and applies idle backoff — has a
cyclomatic complexity of 16, above the 15 ceiling enforced by the
`nexigen_complexity_gate` (spec `quality/code-structure`). The gate has been red
since the flush-wait bounds landed. Reducing the function to the preferred
budget of 12 (and below) restores a green gate without changing any behavior.

## What Changes

- Decompose `AsyncWorker::run_loop` into `run_loop` plus five private `noexcept`
  helpers, each owning one phase of the drain loop:
  - `accept_pending_barrier` — capture the accepted sequence for a pending flush
    barrier;
  - `publish_if_drained` — publish a barrier whose captured target was reached
    (shared by the two call sites);
  - `drain_batch` — pop up to `record_batch_capacity` records into the sink;
  - `wait_for_work` — idle-backoff wait on the request counter;
  - `drain_and_stop` — shutdown drain, final batch boundary, sync and sink stop.
- No public API change: the helpers are `private` members of the internal
  `detail::AsyncWorker`; no record, sink, logger or worker type changes.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None.

Pure refactor: no spec-level behavior changes; opts out of specs
(`skip_specs: true`).

## Impact

- **Code:** `include/nexigen/logging/detail/async_worker.hpp` only.
- **Performance:** zero. The helpers are `noexcept`, non-virtual and inline; the
  call graph has the same effect — records, batch boundaries, barriers and idle
  waits run in the same order. No producer (hot-path) change.
- **Latency:** no change to the producer hot path; the worker loop performs the
  same work in the same order.
- **Memory/allocation:** no change.
- **APIs:** none.
- **Dependencies:** none.
