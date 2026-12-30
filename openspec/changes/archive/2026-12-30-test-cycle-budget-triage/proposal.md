# Proposal

## Why

`TODO.md` still carries the last residual risk item: the report-only budgets in
`quality/test-cycle-budget.tsv` (set by ADR 0080 as `ceil(measured_s × 1.15)`)
show 5 of 10 scopes `OVER` on the last all-PASS matrix evidence (matrix wall
sum 1307 s: `debug-com` 247/166, `release-com` 240/163, `tsan-com` 283/203,
`asan-com` 282/195, `coverage-com` 397.15/327). Since ADR 0080 the test suite
grew from 141/248 to 191/341 tests per COM mode and the
`com-transport-backend-seam` change added a 16 s `nexigen_packaging_tests`
mutual-exclusion lock on the shared `nexigen-heavy-com` chain plus a ~3 s
seam test in every cell. The growth is therefore partly a real scheduling
regression from the seam and partly legitimate test-count growth, while the
old ceilings were never re-triaged.

The latest local `build-matrix/test-matrix-summary.tsv` also records an
`asan-com` failure in `nexigen_can_client_tests` (CAN status service
connection collision), so the triage must start from a clean all-PASS
measurement and must not adjust budgets from a failing cell. This change
triages the overruns, reclaims the seam-introduced serialization overhead
where safe, and records fresh report-only ceilings under a new ADR. No
production runtime/API/behavior change is involved; `skip_specs: true` is set
because the existing `quality/definition-of-done` spec already defines
report-only wall-time budgets and test scheduling policy, and only planning
values/measurement evidence and scheduling of non-timing tests change.

## What Changes

- **Clean baseline and triage:** reproduce the current matrix evidence on a
  clean all-PASS tree, inspect CTest cost data, and classify the overruns into
  the seam regression (`nexigen_packaging_tests` shared `RESOURCE_LOCK` on
  the COM critical path + new seam smoke test) versus real sustained suite
  growth since ADR 0080 and host noise. Any reproducible `asan-com`
  `nexigen_can_client_tests` service collision is diagnosed before budget
  work; a failing cell is never accepted as budget evidence.
- **Scheduling optimization and soak:** remove `nexigen_packaging_tests` from
  the shared `nexigen-heavy-com` lock (its work is isolated in temporary
  prefix/build directories and raw COM services are not used) after verifying
  its parallel safety; keep `nexigen_com_tests` locked unless repeated `-j 64`
  runs prove it safe. Preserve every test name, count, assertion, timeout,
  named skip, `RUN_SERIAL` allowlist entry and coverage/flake rule; no retries
  or quarantine rows.
- **Refresh report-only ceilings via ADR 0138:** after the optimized tree
  runs the canonical sequential eight-cell matrix and both coverage tiers to
  clean PASS, record measured values and set all ten rows in
  `quality/test-cycle-budget.tsv` to `ceil(measured_s × 1.15)` (positive integer
  seconds) with ADR column `0138-test-cycle-budget-triage.md`. Keep budgets
  strictly report-only (overruns warn but never fail a cell/tier/gate/release
  bar); record baseline/old/new values, critical-path findings, rejected
  alternatives and verification in ADR
  `docs/adr/0138-test-cycle-budget-triage.md`.
- **Synchronize records and tests:** update `TODO.md` (mark the test-cycle item
  done), `docs/agents/quality-gates.md` budget table/prose,
  `docs/project-overview.md` / `docs/project-overview-rus.md` (and regenerated
  `.doc`), `README.md` residual-evidence line, ADR index, `AGENTS.md`,
  `openspec/config.yaml`, `CHANGELOG.md`, architecture-rules refinement log,
  `quality/traceability-risk.tsv` / `quality/traceability.tsv` notes if
  needed, and active tests with pinned old values/checklist counts
  (`documentation_integrity_test.py`, `quick_architecture_hygiene_test.py`,
  scheduling/quality tests). Update `build-matrix`/coverage evidence with the
  fresh all-PASS run; add no new capability, requirement, scenario or source
  unit.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. `skip_specs: true` is set: existing `quality/definition-of-done`
requirements already specify report-only budgets, their non-failing overrun
behavior and CTest scheduling rules; this change only adjusts planning
ceiling values, non-timing test scheduling and evidence/records.

## Impact

- **Performance/latency/memory allocation:** no production C++ header, source,
  library, API, schema, hot path, memory layout or allocation behavior changes;
  runtime latency impact is 0 ns and production allocations are unchanged.
  The only execution changes are test-suite scheduling (removing one
  unnecessary `RESOURCE_LOCK` on `nexigen_packaging_tests`) and fresh
  sequential matrix/coverage measurements; no new atomics, `alignas(64)`,
  sharding or `std::memory_order` logic.
- **Tests/evidence:** preserves every CTest name/count/assertion/status and
  named skip; updates report-only budgets and documentation/project-overview
  numbers from the fresh measurements; no new test file or CTest row.
- **Facts:** modules 18, headers 534 (480 public + 54 detail), `source_cpp`
  276, CLI 22, capabilities 249, requirements 1 913, scenarios 5 880 unchanged;
  ADRs 136 → **137**, archived changes 428 → **429**; final ledger closeout
  1 180 → **1 277** data rows (97 snapshots, zero preflight).
