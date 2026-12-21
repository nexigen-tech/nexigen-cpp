# Tasks

Build/measure/run heavy suites/coverage/matrix sequentially with `-j 64`; never
run two heavy jobs concurrently (AGENTS.md). Use protocol v1
(`measure_header_cost.py --runs 5 --warmup 1`) on a quiet host; deterministic
closures/graph metrics decide, timing only corroborates under ADR 0060's 15 %
unchanged-control drift bound. Do not add public/support headers, `.cpp`,
modules, targets, edges, exclusions, packaging rows or spec deltas. No new
`include/` or `src/` file is expected; if a prototype proves a source-private
header is unavoidable, stop and update facts/design before adding it.

## 0. Baseline, time-trace audit and prototype

- [x] 0.1 Confirm clean baseline (commit `c616bec`): 19 modules, 620 headers
  (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 524 requirements, 4 348 scenarios, 63 ADRs, 342 archived changes; build
  budget `public_headers` 567, `header_ratio` 1.421/1.422, `json_reach_share`
  1.8 % (10/567), `json_direct_carriers` 8, `header_closure_over_50` 3,
  report-only `incremental_p95_ms` 740.9; header-cost sample 48 (protocol v1,
  max median 1 418.5 ms, max p95 1 448.4 ms, worst spread 19.1 %). Record in
  ADR 0065 draft; stop if active changes/dirty files overlap.
- [x] 0.2 Run `-ftime-trace` (or equivalent) on the top ten sampled headers:
  `app/detail/application_impl_definitions.hpp`,
  `app/detail/telemetry_core_impl.hpp`,
  `app/detail/application_impl_state.hpp`,
  `synchro/detail/sync_{generator,consumer,runner}_impl.hpp`,
  `exec/suite/detail/suite_runtime_state.hpp`,
  `exec/control/detail/execution_time_monitor.hpp`,
  `app/policies/iceoryx2_policy.hpp`, `com/pubsub/node.hpp`. Record total ms
  and largest include/template contributors; identify the reducible share vs
  standard-library/irreducible template parse. Select 2–3 targets for edits;
  record rejected targets/why in ADR 0065.
- [x] 0.3 In scratch copies only, prototype:
  - app `TelemetryCoreImpl` source-private runtime/opaque boundary for fixed
    concrete providers/time-base/bootstrap state; measure closures and verify
    Policy template signatures, factory/tick/run allocation profile, signal
    build/quiesce order, diagnostics/formatters;
  - synchro support non-template helper/state outflow to existing `src/synchro`
    units keeping hot-path metric increments/dispatch inline; measure closures
    and latency/allocation;
  - app/exec legal include trims (`application_impl_state`,
    `suite_runtime_state`, `execution_time_monitor`);
  - `hw/can/com/virtual_can_driver.hpp` declaration surface over existing
    `src/hw/can/com/virtual_can_driver.cpp` (nested Endpoint/state moved behind
    opaque Impl, constructor/destructor/methods out-of-line, `usable()`/driver
    semantics preserved).
  Record achievable closures/timing and stop if a target is not reachable
  without public API/behavior/packaging risk; set final budgets from measured
  closures only.

## 1. App/synchro/exec declaration boundaries

- [x] 1.1 Implement the proven `app/detail/telemetry_core_impl.hpp` boundary:
  move only non-template/fixed concrete state or helper bodies into existing
  `src/app/` units via source-private runtime/pimpl where legal; keep all
  Policy-templated runtime definitions, `TelemetryCore`/factory signatures,
  component build/quiesce/signal ordering, rollback, diagnostics, formatter
  output and allocation contracts unchanged. Preserve zero allocations on
  tick/run/hot paths; record any cold initialization allocation delta and
  allocation-trap evidence. Update closure budget to measured value (goal ≤75
  from 90; keep 90 as documented floor if template completeness blocks more).
- [x] 1.2 Apply the resulting legal trims to
  `app/detail/application_impl_definitions.hpp` and
  `app/detail/application_impl_state.hpp`; do not move Policy templates out or
  add a support header. Lower their closure-budget rows to measured values
  (goals ≤110 and ≤40 from 129 and 47; record actual if different).
- [x] 1.3 Implement the proven synchro support outflow in
  `include/nexigen/synchro/detail/sync_{generator,consumer,runner}_impl.hpp`
  and existing `src/synchro/` units: move only non-template/cold state/helpers
  proven by trace, keep `SyncMetrics` pointer increments/observes, event
  handling and failure/metric registration order identical; verify latency and
  allocation profiles unchanged. Lower budget rows to measured closures (goals
  ≤88/78/85 from 97/86/94; record actual legal floor).
- [x] 1.4 Apply proven legal include/declaration trims to
  `include/nexigen/exec/suite/detail/suite_runtime_state.hpp` and
  `include/nexigen/exec/control/detail/execution_time_monitor.hpp`; preserve
  monitor tick wait-free/allocation-free behavior, benchmark seam and
  formatter/to_string. Lower budget rows to measured closures (goals ≤40/38
  from 46/43; record actual if types require completeness).

## 2. Public >50 closure audit and virtual CAN driver decision

- [x] 2.1 Prototype `include/nexigen/hw/can/com/virtual_can_driver.hpp`
  declaration surface over existing `src/hw/can/com/virtual_can_driver.cpp`:
  move nested Endpoint/state/wait loop behind opaque Impl, keep public methods,
  `usable()` semantics, ownership/lifetime, virtual capabilities, attach/
  detach, batch validation, loss accounting and behavior identical; verify
  packaging/public surface unchanged (567 public headers) and add tests only
  in existing suites if needed. If closure drops below 50 and all checks pass,
  lower `quality/build-budget.tsv` `header_closure_over_50` 3 → 2 (value/target
  measured, date `-`, adr `0065-compile-surface-wave5.md`; verify
  `check_build_budget.py` shrink-only/ADR rules) and add
  `hw/can/com/virtual_can_driver.hpp` to `cmake/header-cost-sample.txt`
  (48 → 49). If blocked by ABI/ownership/behavior, leave row 3 and record the
  prototype evidence in ADR 0065.
- [x] 2.2 Time-trace audit `app/application_events.hpp` (55) and
  `logging/iceoryx2_logger.hpp` (64) plus low-closure heavy
  `app/policies/iceoryx2_policy.hpp`/`com/pubsub/node.hpp`; do not force splits
  without measurable payoff, and do not add public/support headers. Record
  decisions/residual floors. Leave JSON reach/direct carrier rows (1.8/8) and
  all JSON keepers untouched.

## 3. Measurements, budgets and ADR 0065

- [x] 3.1 Update `cmake/header-closure-budget.tsv` for every touched/improved
  header at measured closures (no stale higher values, all rows green). Keep
  enforced `quality/build-budget.tsv` rows unchanged except the optional
  `header_closure_over_50` 3→2 lowering from task 2.1; verify
  `check_build_budget.py --root .` and `check_header_closure.py --root .`.
- [x] 3.2 On a quiet host with current Release COM build, run
  `python3 cmake/measure_header_cost.py --build-dir build-release-com --runs 5
  --warmup 1 --output quality/header-cost.tsv` sequentially. Verify protocol
  comment, 48/49 9-column rows, all maxima <5 000 ms, record before/after
  closure/median/p95/spread for every touched sample and control median drift
  (≤15 % per ADR 0060). If timing is inconclusive, state so and do not cite it
  for budget decisions. Update docs sample-count prose (48 or 49).
- [x] 3.3 On a Clang compile database (existing tidy/measurement tree, no
  committed build dirs) run `python3 cmake/measure_build_budget.py --build-dir
  <clang-build> --samples 5 --warmup 1` sequentially; if stable record old
  740.9 ms, new `incremental_p95_ms`, per-TU medians/spreads and update only
  the report-only row. Keep all enforced rows byte-identical except optional
  closure_over_50 lowering.
- [x] 3.4 Write/finalize `docs/adr/0065-compile-surface-wave5.md` (Accepted,
  2026-12-20): baseline, time-trace audit, selected/rejected targets, exact
  before/after closures/timing/spread, allocation/behavior/hot-path evidence,
  virtual-driver/public-closure decision, residual floors (telemetry,
  synchro, exec, 3/2 public >50, 8 JSON keepers) and verification evidence.
  Keep `.openspec.yaml` `skip_specs: true`.

## 4. Documentation, verification and archive

- [x] 4.1 Update `docs/agents/quality-gates.md` (header-cost sample 48/49 and
  touched closure budgets/protocol status), `docs/agents/architecture-rules.md`
  refinement log, `docs/architecture.md`, `docs/project-brief.md`, both project
  overviews current compile-surface residual stats, `quality/traceability.tsv`
  quality/header-cost note/tests, `CHANGELOG.md`; regenerate paired
  `docs/project-overview-rus.doc` if Russian article changed. Run
  `check_docs_links.py`, `check_architecture_docs.py --root .`,
  `check_traceability.py`, `check_vocabulary.py`.
- [x] 4.2 Run targeted verification sequentially: affected app/telemetry,
  synchro, exec time-budget/suite, virtual CAN driver/bridge/transport tests,
  compile-surface probes, packaging smoke COM/COM-free and
  `nexigen_configure_equivalence` both modes; verify allocation traps, latency
  and public surface unchanged. Run `scripts/run-quality-gates.sh`,
  `check_complexity.py --threshold 15`, and all static gates in design.
- [x] 4.3 Run canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage`, `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` for COM) to verify existing floors stay green
  after header/source changes; do not edit ratchet/exclusions. Then run full
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`: all eight PASS,
  zero failures, only existing named skips; record counts/times in ADR 0065/
  CHANGELOG. Do not commit generated logs.
- [x] 4.4 Inspect `git diff --name-status` for planned files only (no new
  headers/support headers/`.cpp`/modules/targets/edges/packaging/exclusions;
  no unintended public surface/behavior change). Run `graphify update .`,
  `openspec validate compile-surface-wave5 --strict`, archive the change,
  run `python3 cmake/check_architecture_docs.py --root . --write` and verify a
  clean second `--write`. Confirm facts after archive relative current baseline:
  modules 19, headers 620 (567+53), `source_cpp` 249, CLI tools 20,
  capabilities 198, requirements 1 524, scenarios 4 348 unchanged; ADRs 63 → 64,
  archived changes 342 → 343 (refresh baseline if another active change
  archives first). Run `--check-change-facts` on the archived change.

## Workflow follow-up

- Remaining compile-surface debt after wave 5: whatever residual floors ADR
  0065 records (likely `telemetry_core_impl`/synchro/exec and 3 or 2 public
  >50 headers), plus 8 intentional JSON keepers/10 reachable headers. Do not
  mix scenario-traceability, tidy/mutation or product-backlog work into this
  wave; schedule them separately with measured payoff.

## Amendment reference

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
