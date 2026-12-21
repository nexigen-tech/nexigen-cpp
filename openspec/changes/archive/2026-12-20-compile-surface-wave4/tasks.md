# Tasks

Build, measure and run heavy suites/coverage/matrix sequentially with `-j 64`;
never run two heavy builds/tests/measurements concurrently (AGENTS.md). Use
protocol v1 (`measure_header_cost.py --runs 5 --warmup 1`) on a quiet host;
deterministic closure/JSON metrics decide, timing only corroborates under the
ADR 0060 15 % control-drift bound. Do not add headers, support headers, `.cpp`
files, modules, targets, edges, exclusions, ratchet changes or packaging rows.
No new `include/` or `src/` file may be created by this change.

## 0. Baseline and prototype

- [x] 0.1 Confirm clean current baseline (commit `133cfa5`, after
  measurement-hardening and test-architecture-hygiene): 19 modules, 620
  headers (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198
  capabilities, 1 524 requirements, 4 347 scenarios, 60 ADRs, 339 archived
  changes; build budget `public_headers` 567, `header_ratio` 1.421/1.422,
  `json_reach_share` 1.8 % (10/567), `json_direct_carriers` 8,
  `header_closure_over_50` 3, report-only `incremental_p95_ms` 728.4;
  header-cost sample 41, max median 1 594.0 ms, max p95 1 602.7 ms, worst
  spread 13.2 % (protocol v1). Record in `docs/adr/0062-compile-surface-wave4.md`
  draft; stop if active changes/unexpected dirty files overlap.
- [x] 0.2 In scratch copies only, prototype:
  - pimpl declaration surfaces for `ApplicationSupervision` and
    `ExecutionTimeMonitor`, `SignalWatcher` helper outflow, synchro metric
    registration compiled in existing units, and forward/light include trims;
  - measure graph closures: targets `application_impl_definitions` 148 → ≤140,
    `application_impl_state` 64 → ≤50, `application_supervision` 40 → ≤20,
    `telemetry_core_impl` 94 → measured/lower if legally achievable,
    `sync_generator_impl` 103 → ≤97, `sync_consumer_impl` 92 → ≤86,
    `sync_runner_impl` 100 → ≤94, `execution_time_monitor.hpp` 55 → ≤45,
    `suite_runtime_state.hpp` 66 → ≤55; record actual values and any blocked
    floor;
  - verify COM and COM-free compile, allocation traps, signal/shutdown order,
    metric registration/failure order, benchmark seam and formatter outputs.
    Record actual achievable budgets in ADR 0062; if a target is not reachable
    without semantic/packaging risk, keep the measured floor and document it
    rather than adding files or weakening behavior.

## 1. App declaration surfaces

- [x] 1.1 Convert `include/nexigen/app/detail/application_supervision.hpp` into
  a declaration surface: keep `ApplicationSupervision` public detail API
  signatures/noexcept/return types and `to_string` helper; forward-declare and
  own an `Impl` behind pointer, declare ctor/dtor/methods, and move definitions
  into existing `src/app/supervision_channels.cpp` (or another existing
  `src/app` unit) using the current heavy includes (`com` field/client/node/
  service, contracts, phm, sm) only in the `.cpp`. Preserve all-or-nothing
  initialize rollback, disabled path, membership queries, shutdown reset order
  and error mapping. Allocate the impl only on cold active initialize if the
  disabled path was allocation-free; record exact allocations and verify no
  allocations on query/run/shutdown hot consumers. Update Doxygen comments in
  the touched installed header.
- [x] 1.2 In `application_impl_state.hpp` / `application_impl_definitions.hpp`
  keep declarations/fields unchanged and rely on the lighter supervision
  header; remove any direct include in the state header proven unused by the
  prototype; do not move Policy template bodies out of `application_impl_definitions.hpp`.
  Add/lower `cmake/header-closure-budget.tsv` rows for
  `application_impl_state.hpp`, `application_supervision.hpp` and
  `application_impl_definitions.hpp` at final measured closures; verify
  `check_header_closure.py`.
- [x] 1.3 In `include/nexigen/app/detail/telemetry_core_impl.hpp` move legal
  non-template helper definitions (`SignalWatcher` and bootstrap/forwarder
  pieces if proven) into existing `src/app/telemetry_core.cpp` or another
  existing app compiled unit via forward declarations/pimpl in the support
  header. Keep `TelemetryCoreImpl` template definitions, signal mask ownership,
  watcher poll/stop behavior, component build/quiesce order, diagnostics,
  allocation counts and factory `make_telemetry_core` unchanged; keep no new
  allocations on tick/run/hot paths. Lower
  `telemetry_core_impl.hpp` closure budget only to the measured value achieved
  (94 remains the recorded floor if `TracerProvider`/`MetricProvider`/
  `TimeBaseClient` template ownership blocks further legal drops; record this
  honestly in ADR 0062). Verify app/telemetry compile-surface, custom-policy
  and packaging consumer tests in both COM modes.

## 2. Synchro support metric registration

- [x] 2.1 Extract non-template `SyncMetrics` and `register_metrics` bodies from
  `include/nexigen/synchro/detail/sync_generator_impl.hpp` and
  `sync_consumer_impl.hpp` into namespace-scope metric structs/declared
  non-template registration helpers (unchanged metric names/units, registration
  count/order/failure diagnostics) declared in those existing support headers.
  Define the registration functions in existing
  `src/synchro/endpoint_stats.cpp` (or another existing `src/synchro` unit)
  which includes `metrics/detail/meter_impl.hpp`; keep raw instrument pointers
  and inline increment/observe operations unchanged on the hot path.
- [x] 2.2 Remove `metrics/detail/meter_impl.hpp` from all three synchro support
  headers and remove any other include proven unnecessary after the move
  (for `sync_runner_impl.hpp`, forward-declare `metrics::Meter` instead of
  pulling `metrics/meter.hpp` if legal); keep public `synchro/*.hpp`
  declaration surfaces/closures unchanged and definitions-support registry rows
  unchanged. Verify no extra allocation or counter behavior changes; check
  synchro latency/clock-fault/generator/consumer/runner/integration tests and
  compile-surface probes both declaration-only and with-support paths.
- [x] 2.3 Add/lower closure-budget rows for
  `synchro/detail/sync_generator_impl.hpp` (target ≤97),
  `sync_consumer_impl.hpp` (≤86) and `sync_runner_impl.hpp` (≤94) at measured
  values; if legal trim yields more, use actual; record final closures in ADR
  0062.

## 3. Exec support declaration surfaces

- [x] 3.1 Convert `include/nexigen/exec/control/detail/execution_time_monitor.hpp`
  into a declaration surface over a compiled implementation in existing
  `src/exec/control/execution_time_monitor.cpp`: keep public method
  declarations/return types/`to_string` and `std::formatter` text; move
  `ThrottleTracker`, `ExecutionManagerMetrics`, `CpuStat`, probe/cgroup state
  and heavy includes to the `.cpp` (leave only types truly required in the
  header, e.g. nested `RegistrationFailure` if not separately splittable;
  record actual floor). Preserve initialize registration failure identities and
  order, baseline priming, sample diff/edge logging/threshold behavior,
  tick-jitter histogram/snapshot/record and wait-free allocation-free
  `sample`/`record_tick_duration_us`; do not put lazy allocation in those hot
  paths. Verify `execution_time_budgets_test`, latency/benchmark seam and exec
  unit tests.
- [x] 3.2 Trim `include/nexigen/exec/suite/detail/suite_runtime_state.hpp`
  includes that exist only for the monitor implementation; keep the private
  `RuntimeSuite`/`PendingGroupState`/`supervisor_tick` contract and benchmark
  harness semantics unchanged. Add/lower closure-budget rows for
  `exec/control/detail/execution_time_monitor.hpp` (≤45) and
  `exec/suite/detail/suite_runtime_state.hpp` (≤55) at measured closures;
  record actuals and residual.
- [x] 3.3 Run compile checks for affected private headers/probes in COM and
  COM-free trees; no new header/`.cpp`, no module/layering/link-graph or
  packaging registry change.

## 4. Sample 41 → 48, measurements and ADR 0062

- [x] 4.1 Update `cmake/header-cost-sample.txt`: append
  `app/detail/application_impl_state.hpp`,
  `app/detail/application_supervision.hpp`,
  `exec/control/detail/execution_time_monitor.hpp`,
  `exec/suite/detail/suite_runtime_state.hpp`,
  `synchro/detail/sync_generator_impl.hpp`,
  `synchro/detail/sync_consumer_impl.hpp`,
  `synchro/detail/sync_runner_impl.hpp` as recorded heavy support/private
  samples (41 → 48 headers), update closure/reason notes for touched existing
  samples. Update sample-count/support prose in `docs/agents/quality-gates.md`.
- [x] 4.2 On a quiet host with a current Release COM build, run
  `python3 cmake/measure_header_cost.py --build-dir build-release-com --runs 5
  --warmup 1 --output quality/header-cost.tsv` sequentially. Verify protocol
  comments and 9-column rows, all 48 maxima < 5 000 ms, record before/after
  closure/median/p95/spread for every touched sample and verify unchanged
  control median drift ≤ 15 %; if drift exceeds it, re-run/mark timing
  inconclusive and do not cite timing as evidence. Update ADR 0062 with exact
  numbers and worst spread.
- [x] 4.3 On a Clang compile database (configured tidy/measurement tree, no
  committed build dirs) run `python3 cmake/measure_build_budget.py --build-dir
  <clang-build> --samples 5 --warmup 1` sequentially; if stable record old
  728.4 ms, new `incremental_p95_ms`, per-TU medians/spreads and update only
  that report-only row in `quality/build-budget.tsv`. Keep every enforced row
  in `quality/build-budget.tsv` byte-identical (public_headers 567,
  header_ratio 1.422, json_reach_share 1.8/1.8, json_direct_carriers 8/8,
  header_closure_over_50 3/3/2027-03-31). Run
  `python3 cmake/check_build_budget.py --root .`.
- [x] 4.4 Finalize `docs/adr/0062-compile-surface-wave4.md` (Accepted,
  2026-12-20) with baseline/prototype, D1–D4, exact before/after closures,
  sample table (41→48), timing/protocol outcomes, allocation evidence,
  residual floors (telemetry providers if blocked; 8 JSON keepers; 3 public
  headers >50 out of scope), and verification evidence. No spec delta; keep
  `.openspec.yaml` `skip_specs: true`.

## 5. Documentation, traceability and close-out

- [x] 5.1 Update `docs/agents/quality-gates.md` (sampled header list/count 48,
  closure budgets/support notes, protocol v1 use, wave-4 measured values),
  `docs/agents/architecture-rules.md` refinement log,
  `docs/architecture.md` app/synchro/exec compile-surface/quality-gate notes,
  `docs/project-brief.md`, both overview articles' residual compile-surface
  summaries (mark wave 4 closed and list what remains), `quality/traceability.tsv`
  `quality/header-cost` note/tests, and `CHANGELOG.md`. Regenerate paired
  `docs/project-overview-rus.doc` with `python3 scripts/regenerate-rus-docs.py`
  if Russian article changed. Run `check_docs_links.py`,
  `check_architecture_docs.py --root .`, `check_traceability.py`,
  `check_vocabulary.py`.
- [x] 5.2 Verify static/targeted gates sequentially:
  `scripts/run-quality-gates.sh`; `check_header_closure.py`,
  `check_build_budget.py`, `check_json_free.py`, `check_public_surface.py`,
  `check_detail_privacy.py`, `check_definitions_support.py`,
  `check_layering.py`, `check_link_graph.py`, `check_rtti_policy.py`,
  `check_complexity.py --threshold 15`; app custom-policy/compile-surface and
  telemetry tests, synchro unit/integration/compile probes, exec instance
  budget/monitor tests, packaging smoke COM/COM-free and
  `nexigen_configure_equivalence` both modes. Confirm facts: headers 620
  (567+53), `source_cpp` 249, modules 19, targets/edges unchanged, zero new
  files under `include/`/`src/` or support registry rows.
- [x] 5.3 Run canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage` and `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` for COM) to verify all existing floors remain
  green after the support/header refactors; do not edit ratchet rows or
  exclusions. Then run full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` (all eight cells PASS, zero failures,
  only existing named skips; record times/counts). Record exact evidence in
  ADR 0062/design and CHANGELOG; do not commit generated logs.
- [x] 5.4 Inspect `git diff --name-status` for planned files only (no new
  headers/support headers/`.cpp`/fixtures; no public surface/packaging/ratchet/
  exclusion/enforced build-budget changes; tests only existing files). Run
  `graphify update .`, `openspec validate compile-surface-wave4 --strict`,
  archive the change, then
  `python3 cmake/check_architecture_docs.py --root . --write` and verify a
  clean second `--write`. Confirm facts after archive relative current baseline:
  requirements 1 524 unchanged, scenarios 4 347 unchanged, ADRs 60 → 61,
  archived changes 339 → 340; modules 19, headers 620 (567 public + 53 detail),
  `source_cpp` 249, CLI tools 20, capabilities 198 unchanged. Run
  `--check-change-facts` on the archived change.

## Workflow follow-up

- Remaining compile-surface debt after wave 4: 3 public headers with closure
  >50 (`app/application_events.hpp`, `logging/iceoryx2_logger.hpp`,
  `hw/can/com/virtual_can_driver.hpp`), 8 intentional JSON keepers/10 reachable
  public headers, and any measured residual support floor recorded in ADR 0062.
  Treat them as separate waves only with deterministic graph payoff; do not
  reopen coverage/test-architecture work in this change.

## Amendment reference

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
