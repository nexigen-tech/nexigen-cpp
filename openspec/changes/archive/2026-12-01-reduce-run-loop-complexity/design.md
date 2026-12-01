# Design

## Context

See proposal.md. `run_loop` (include/nexigen/logging/detail/async_worker.hpp) is
at CCN 16; `cmake/check_complexity.py` (lizard, threshold 15) flags it and only
it. Spec `quality/code-structure` requires the refactor to preserve observable
behavior and the public surface, and the gate scans `include/`/`src/`/`tests/`/
`tools/`.

## Goals / Non-Goals

**Goals:**

- Bring `run_loop` to CCN ≤ 12 (targeting ~6 for headroom), with every extracted
  helper well under the ceiling.
- Preserve exact drain/barrier/idle semantics: same record order, same batch
  boundaries, same flush-barrier accept/publish ordering, same idle backoff.

**Non-Goals:**

- No change to producers, sinks, `WorkerTuning`, or the flush handshake.
- No public-symbol change (helpers are private members of the internal
  `detail::AsyncWorker`).
- No spec text change.

## Decisions

### D1 — Extract five private phase helpers from `run_loop`

Each phase becomes a private `noexcept` member with a single responsibility:

1. `accept_pending_barrier(FlushTargets&, std::uint64_t& active_seq, bool& flush_active)` — the barrier-accept block (`requested > drained && (!active || supersede)` plus capture). CCN 4.
2. `publish_if_drained(Sink&, const FlushTargets&, std::uint64_t active_seq, bool& flush_active) -> bool` — the `flush_active && drained_to` publish, shared by the two call sites. CCN 3.
3. `drain_batch(Sink&, record_type&) -> std::size_t` — the bounded pop loop. CCN 3.
4. `wait_for_work(std::stop_token, std::uint64_t observed, std::uint64_t idle, std::uint64_t poll_max_us, std::uint64_t spin_budget)` — the idle wait. CCN 1 (the predicate lambda counts separately, CCN 2).
5. `drain_and_stop(Sink&, record_type&)` — the shutdown drain, final batch boundary, `publish_sync`, `sink.stop()`. CCN 2.

After extraction `run_loop` has CCN 6 (base + sink guard + loop + three `if`s).

Rationale: extracting `publish_if_drained` removes the duplicated
`flush_active && drained_to` test from two sites; extracting the barrier accept
and the batch loop moves the two densest decision clusters out of the loop body.
Five tiny helpers beat three larger ones because each maps to one verb in the
existing header comment ("accept", "drain", "wait", "publish", "stop").

Alternatives considered:

- Fewer, larger helpers (e.g. one `sweep`) — rejected: a `sweep` helper would
  keep several decision points and hover near the budget again.
- Free functions in an anonymous namespace — rejected: they cannot reach the
  private `flush_`, `producer_`, `idle_mutex_` members without widening access.
- A state machine — rejected: heavier than the loop needs and would obscure the
  sequential phases.

### D2 — Preserve ordering and the `continue` semantics exactly

The loop body's three exits (publish, batch, idle) map to `continue`s in the
refactored body; the helpers only perform work and report via return value, so
the observable record/batch/barrier ordering is identical. Verified by the
existing logging suite (ordering/flush/throughput tests) passing unchanged.

## Risks / Trade-offs

- **Behavioral drift from reordering** → mitigated by keeping the exact statement
  order inside each helper and running the logging suite across Debug/Release/
  TSan/ASan.
- **Private members in a `detail` header** → they are internal (`detail::`), not
  public API, so the spec's "public header gains no symbol" intent is met (no
  public surface change).
- **Over-decomposition** → five helpers is deliberate; each has CCN ≤ 4 and a
  one-verb name.

## Migration Plan

None — internal refactor, no runtime/config/format change. Rollback is a revert.
