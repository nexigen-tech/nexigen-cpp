# Proposal

## Why

`nexigen::logging::detail::Producer::emit` (the producer hot path: filter, slot
claim, window budget, pack, anti-spam, push) and
`nexigen::core::ShardPool::claim_slot` (thread-local slot resolution and
registration) both sit at cyclomatic complexity 15 — exactly the ceiling
enforced by the `nexigen_complexity_gate` (`cmake/check_complexity.py`, lizard
threshold 15). They pass today but have zero headroom: any future branch (a new
counter, a new policy check, a new drop cause) pushes either function to 16 and
re-paints the gate red, exactly as `AsyncWorker::run_loop` did until it was
decomposed. Both functions run on the producer side of every log record, so this
is the last remaining hot-path complexity debt in the logging subsystem.

## What Changes

- Decompose `Producer::emit` (CCN 15) into `emit` plus private `noexcept`
  helpers, each owning one decision cluster:
  - `account_window_budget` — the windowed-throttle transition and token check;
  - `apply_suppression` — the token-bucket rate limiter, the FNV repeat check
    and the repeat-summary synthesis.
- Decompose `ShardPool::claim_slot` (CCN 15) into `claim_slot` plus private
  `noexcept` helpers, each owning one registration phase:
  - `find_cached_slot` — TLS-cache lookup and the cache-overflow guard;
  - `claim_free_slot` — the `Free → Active` CAS scan;
  - `publish_active_high_water` — the release-store high-water mark;
  - `install_registration` — the TLS destructor registration and cache write.
- No public API change: all helpers are `private` members of the internal
  `detail::Producer` and `core::ShardPool` templates. No record, sink, logger,
  pool or counter type changes. No `std::memory_order`, cache-line layout or
  counter accounting change.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None.

Pure refactor: no spec-level behavior changes; opts out of specs
(`skip_specs: true`). The existing behavior contracts stay in
`openspec/specs/logging/log-record`, `logging/multi-producer` and
`core/spsc-ring-buffer`.

## Impact

- **Code:** `include/nexigen/logging/detail/producer.hpp` and
  `include/nexigen/core/shard_pool.hpp` only.
- **Performance:** zero. The helpers are `noexcept`, non-virtual and inline;
  they are called on the same paths the inlined blocks were, so the compiler
  emits the same machine code. No new branch, no new load/store.
- **Latency:** no change to the producer hot path — same level filter, same slot
  resolution, same window/suppression checks, same `try_push`, in the same order.
- **Memory/allocation:** no change (no allocation on any path, hot or cold).
- **APIs:** none (private `detail::` / `core::` members only).
- **Dependencies:** none.
