# Design

## Context

Baseline is `HEAD c616bec` (2026-12-20) with no active changes. Wave 4 left a
small, concrete compile-cost floor: `application_impl_definitions.hpp` closure
129 / 1 418.5 ms, synchro support 97/86/94 / 892–950 ms,
`telemetry_core_impl.hpp` closure 90 / 933 ms, `application_impl_state.hpp`
closure 47 / 902 ms, exec supports 46/43 / 668–716 ms; three public headers
remain over closure 50 and the header-cost timing protocol already records
spread and marks noisy runs inconclusive (ADR 0060). Graph metrics are the
authoritative acceptance signal; timing is corroborating only when unchanged
control drift is ≤15 %.

Wave 5 is deliberately prototype-first: it should not spend effort on headers
whose time is dominated by standard-library parsing or irreducible concrete
template members. The implementer measures first, commits only legal measured
wins, and records remaining floors honestly in ADR 0065.

## Goals / Non-Goals

**Goals:**

- Use `-ftime-trace` to identify the reducible share of the top remaining
  sampled headers; improve 2–3 highest-payoff headers through existing-file
  declaration/compiled boundaries or legal include trims.
- Lower `telemetry_core_impl.hpp`/`application_impl_definitions.hpp` and
  synchro/exec support closures where a source-private runtime/opaque boundary
  or non-template outflow is proven to preserve Policy templates, behavior,
  allocation profile and hot-path latency.
- Decide the `hw/can/com/virtual_can_driver.hpp` >50 public-closure audit on
  evidence; if converted cleanly, lower `header_closure_over_50` 3 → 2 with ADR
  0065, otherwise leave it at 3 with rationale.
- Re-measure 48-header sample under protocol v1 and update report-only
  `incremental_p95_ms` only if stable; keep enforced budgets/ratchets/exclusions
  unchanged except the optional ADR-backed closure-over-50 lowering.
- Add ADR 0065, docs/traceability/CHANGELOG; no new public/support header,
  `.cpp`, module, target, edge, packaging row or exclusion in the default plan.

**Non-Goals:**

- No runtime feature/API/behavior, hot-path allocation/lock/latency, signal,
  diagnostic, JSON or formatter changes.
- No new timing gates or budget decisions from noisy timing; no lowering of
  thresholds, no metric gaming by adding headers/exclusions.
- Do not split `app/application_events.hpp` or `logging/iceoryx2_logger.hpp`
  just to zero closure if time-trace shows no real payoff; do not chase
  `json_reach_share` below 1.8 %.
- Do not add scenario/coverage/mutation/tidy/product-backlog changes here.

## Decisions

### D1. Time-trace audit and target selection

Run `clang++ -ftime-trace` (or the repository's equivalent) on the top ten
sampled headers (including `application_impl_definitions`,
`telemetry_core_impl`, synchro supports/publics, `application_impl_state`,
`execution_time_monitor`, `suite_runtime_state`, `iceoryx2_policy`,
`com/pubsub/node`) on a quiet host. Record trace summary (total ms, biggest
include/template contributors) in ADR 0065. Select 2–3 targets where trace
shows avoidable front-end work; do not commit speculative edits to headers
whose trace is dominated by standard library/irreducible template bodies.

### D2. App/synchro/exec declaration boundaries

- `app/detail/telemetry_core_impl.hpp`: move remaining fixed concrete
  non-template state (`chrono::TimeBaseClient`, `metrics::MetricProvider`,
  `tracing::TracerProvider`, bootstrap diagnostics/worker details) behind a
  source-private compiled runtime or opaque handle owned by
  `TelemetryCoreImpl<Policy,...>` where legal, keeping Policy hooks and
  `TelemetryCore` API/template signatures unchanged. Preserve allocation count
  on factory/tick/run paths (cold initialization allocations may increase only
  if measured, documented and allocation-trap tests prove no hot-path/run
  allocation); preserve component build/quiesce/signal ordering, diagnostics and
  `std::formatter` output. Goal closure ≤75 from 90 and median reduction
  ≥15 % if stable timing; if template completeness blocks the boundary, keep
  the measured floor (90) and document why.
- `app/detail/application_impl_definitions.hpp` / `application_impl_state.hpp`:
  apply legal include/non-template outflow enabled by D2; do not move Policy
  template definitions out of their support header or add a new support header
  without an explicit packaging/registry/ADR decision. Goal closures ≤110 and
  ≤40 respectively, measured honestly.
- `synchro/detail/sync_{generator,consumer,runner}_impl.hpp`: move remaining
  non-template cold/state helpers into existing `src/synchro/` units where the
  trace confirms include savings; keep `SyncMetrics` pointer increment/observe
  and event dispatch hot paths inline (no out-of-line per-event call that
  raises latency), and preserve failure/metric registration order. Goal closures
  ≤88/78/85 from 97/86/94; if only small savings are legal, record actual.
- `exec/suite/detail/suite_runtime_state.hpp` and
  `exec/control/detail/execution_time_monitor.hpp`: trim legal includes via
  forward declarations/existing compiled implementation; keep monitor tick
  wait-free/allocation-free and runtime benchmark seam intact. Goals ≤40 and
  ≤38 from 46 and 43, measured honestly.

### D3. Public >50 closure audit

- `hw/can/com/virtual_can_driver.hpp` (60, non-template) is the only candidate
  with an existing compiled unit and no template constraint: prototype moving
  its nested Endpoint/state and method bodies into
  `src/hw/can/com/virtual_can_driver.cpp` behind an opaque `Impl` (constructor/
  destructor already declared; keep `usable()`/driver contract and move/copy
  deletion). If legal, lower `header_closure_over_50` 3 → 2, add header to
  `cmake/header-cost-sample.txt` (48 → 49), update docs count and budget row
  citing ADR 0065; verify packaging/install/public surface unchanged (still
  567 public headers). If public ABI/ownership/lifetime or tests block it,
  leave row 3 and record prototype result.
- `app/application_events.hpp` (55) and `logging/iceoryx2_logger.hpp` (64):
  time-trace audit only; do not split without measurable payoff and no new
  public/support headers.
- Leave `json_reach_share` 1.8 % (10/567), `json_direct_carriers` 8 and
  `header_closure_over_50` floor honest (3 or 2 based on D3 result).

### D4. Budgets, measurements, ADR and close-out

- Update `cmake/header-closure-budget.tsv` rows only for touched headers at
  measured closure; lower `quality/build-budget.tsv` only for
  `header_closure_over_50` if D3 lands (value/target 2/2? keep target date
  policy: set value 2, target 2, date `-` or existing date? If target lowers to
  measured floor use `2 2 - 0065...`; verify `check_build_budget` shrink-only
  and ADR mention). Keep all other enforced budget rows byte-identical.
- Re-measure `quality/header-cost.tsv` on quiet host with protocol v1
  (`--runs 5 --warmup 1`), record all 48/49 samples, control drift ≤15 % rule,
  max <5 000 ms; if spread/drift is unstable, mark timing inconclusive and do
  not cite it for budgets. Remeasure report-only `incremental_p95_ms` on a
  Clang compile database with warmup/interleaving and update only that row if
  stable.
- ADR 0065 (`docs/adr/0065-compile-surface-wave5.md`, Accepted, 2026-12-20):
  baseline, time-trace evidence, selected/rejected targets, exact before/after
  closures and sampled costs/spreads, allocation/behavior evidence, public
  closure decision, residual floors and rejected alternatives. No spec delta
  (`skip_specs: true`).
- Update `docs/agents/quality-gates.md` (sample count 48/49, closure budgets,
  protocol/timing status), `docs/agents/architecture-rules.md` refinement log,
  `docs/architecture.md`, project brief/overviews current compile-surface
  stats, `quality/traceability.tsv`, `CHANGELOG.md`; regenerate Russian paired
  `.doc` if changed.

## Verification

- `openspec validate compile-surface-wave5 --strict` (skip_specs).
- Static gates: `check_header_closure.py`, `check_build_budget.py`,
  `check_json_free.py`, `check_public_surface.py`, `check_detail_privacy.py`,
  `check_definitions_support.py`, `check_layering.py`, `check_link_graph.py`,
  `check_rtti_policy.py`, `check_complexity.py --threshold 15`,
  `check_architecture_docs.py`, `check_traceability.py`, `check_docs_links.py`,
  `check_vocabulary.py`, `scripts/run-quality-gates.sh`.
- Targeted app/telemetry/synchro/exec/hw tests, compile probes, packaging smoke
  COM/COM-free, `nexigen_configure_equivalence` both modes; verify allocation
  traps, hot-path latency and public surface unchanged.
- Header-cost protocol-v1 evidence and report-only incremental measurement;
  record timing-inconclusive outcomes honestly.
- Canonical coverage tiers sequentially with `-j 64` (`scripts/validate.sh
  --tier coverage`, `--tier coverage-com`) and full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` all PASS, zero failures, named skips only;
  record evidence in ADR 0065/CHANGELOG, no generated logs committed.
- After archive refresh facts and `--check-change-facts`; expected: modules 19,
  headers 620 (567+53), `source_cpp` 249, CLI tools 20, capabilities 198,
  requirements 1 524, scenarios 4 348 unchanged; ADRs 63 → 64, archived
  changes 342 → 343.
