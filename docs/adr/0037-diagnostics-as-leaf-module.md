# ADR 0037 — `diagnostics` stays a leaf public module

- **Status:** Accepted
- **Date:** 2026-12-13
- **Scope:** `include/nexigen/diagnostics/`, `src/diagnostics/`, `tests/diagnostics/`,
  `examples/diagnostics/`, `tests/packaging/consumer/diagnostics_json.cpp`,
  `cmake/nexigenConfig.cmake.in`, `quality/ratchet.tsv`
- **Change:** `openspec/changes/close-hygiene`
- **Spec:** `diagnostics/stopwatch`, `diagnostics/scoped-stopwatch`, `core/serialization`
- **Gates:** `cmake/check_layering.py`, `cmake/check_ratchet.py`,
  `cmake/check_public_surface.py`, `tests/packaging/smoke_test.sh`

## Context

The architecture review left one open question on `diagnostics`: five public headers, zero
in-module consumers (Ca = 0), and an unrecorded "merge into `chrono` or find a consumer"
suggestion. The module sits at rank R3 beside `contracts`, `logging`, `metrics` and `tracing`,
and provides `Stopwatch`, `ScopedStopwatch`, `OutRefSink`, `StopwatchState` and `LapSnapshot`
for application code that needs to time an operation or a real-time budget without allocating,
locking, or taking an atomic on the measured path.

`Ca = 0` was read as a sign the module might be vestigial. It is not: `Ca` in the module
dependency graph counts *module-to-module* edges. A leaf public library has no in-tree module
consumer by construction — its consumers are the examples, the tests and the packaging
consumer.

## Decision

`diagnostics` stays a public leaf module at rank R3.

### Why Ca = 0 is the expected state

- **The consumers are outside the module graph.** `examples/diagnostics/*`,
  `tests/diagnostics/diagnostics_test.cpp` and
  `tests/packaging/consumer/diagnostics_json.cpp` use the types directly. The packaging
  consumer is the proof that an installed `nexigen::diagnostics` target resolves and that the
  serialization pair works from an external translation unit (`tests/packaging/smoke_test.sh`).
- **Nothing else needs to include it.** The other modules time themselves with `chrono`
  directly; making `logging` or `metrics` include `diagnostics` would add an edge purely to
  raise `Ca`, which is exactly the kind of edge the layering rules exist to prevent.
- **A leaf of an installed library is a supported shape.** `contracts` is also a leaf in the
  same sense: the value is the public type, not an internal dependency.

### Why not merge it into `chrono`

The merge would buy no runtime property and would touch every gate that encodes the module
surface:

- `nexigen::diagnostics` types would be renamed and moved, breaking the documented include
  paths and the packaging consumer.
- Install entries (`cmake/nexigenConfig.cmake.in`), the layering rank table, the
  `coverage.module diagnostics` ratchet row, the capability list and
  `docs/architecture.md` §4.7 would all be rewritten for a relocation.
- `chrono` would gain a public surface it does not use; the stopwatch is an application
  measurement tool, not a clock.

## Consequences

- **Positive.** The module keeps a stable installed name, one covered module row, 100 % of its
  surface reachable by the packaging consumer, and the layering table keeps one leaf that
  demonstrates the "install what you test" pattern.
- **Negative.** `Ca = 0` will keep showing up in reviews as a question until this ADR is read;
  the module costs five public headers and one installed target that only external consumers
  use.
- **Neutral.** `cmake/check_public_surface.py` and the coverage floors continue to score the
  module as before.

## Revisit criterion

Revisit only if a *module* (not an example, test or packaging consumer) needs the stopwatch
types, or if the split starts costing a dependency edge — for example if `metrics` or
`logging` would have to depend on `diagnostics` to avoid duplicating interval logic. In that
case the move is a deliberate rank change with its own ADR, not an incidental include.

## References

- `docs/architecture.md` §4.7 (`diagnostics` responsibility, types and dependencies)
- `docs/adr/0015-module-layering.md` (rank table and the `[review]` placement rules)
- `quality/ratchet.tsv` (`coverage.module diagnostics`)
- `tests/packaging/consumer/diagnostics_json.cpp`, `tests/diagnostics/diagnostics_test.cpp`
