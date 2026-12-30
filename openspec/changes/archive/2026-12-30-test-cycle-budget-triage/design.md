# Design

## Context

See `proposal.md` — Why. `quality/test-cycle-budget.tsv` uses ADR 0080's
formula `budget_s = ceil(measured_s × 1.15)` and currently records
68/166/67/163/98/203/80/195 for the eight matrix cells and 208/327 for
`coverage`/`coverage-com`. The last all-PASS matrix (`build-matrix/`
summary, 1307 s wall sum) reports the five COM scopes over budget; the latest
local rerun at 14:40 also has `asan-com` `FAIL` with one failed test
(`nexigen_can_client_tests`), while `coverage` (162.02 s) and all nocom cells
are within budget. CTest cost data shows the shared
`RESOURCE_LOCK "nexigen-heavy-com"` chain is the COM critical path; the
`com-transport-backend-seam` commit added `nexigen_test_mutual_exclusion(
nexigen_packaging_tests)` (~16 s, isolated temp-prefix configure + stub
build) and `nexigen_test_mutual_exclusion(nexigen_com_tests)` (~3 s), plus
the ~3 s `nexigen_com_transport_backend_test` in every cell. Since ADR 0080
the suite grew from 141/248 to 191/341 tests per mode (new quality
capabilities/guards), which raises the COM-critical-path sum independently of
host noise.

## Goals / Non-Goals

**Goals:**

- Establish a clean all-PASS measurement baseline and separate seam-added
  scheduling regression from real suite growth and host noise.
- Reclaim the safe seam serialization overhead without changing tests,
  assertions, timeouts, skips, retries, quarantine or COM service/latency
  guarantees.
- Refresh report-only budgets from the final fresh sequential matrix and
  coverage measurements via ADR 0138, keeping the `ceil(measured × 1.15)`
  rule and non-failing semantics.
- Keep TODO/docs/overview/records and active assertions synchronized, and
  close the last open residual-risk item with clean final evidence.

**Non-Goals:**

- Do not change production C++/headers/API/CMake targets/libraries, coverage
  floors, ratchet rows, release-bar gates or `cmake/report_test_cycle.py`
  semantics/grammar.
- Do not delete, skip, merge, retry or weaken tests; do not inflate timeouts;
  do not alter `RUN_SERIAL` timing/latency/affinity tests or `com` service
  contracts.
- Do not add enforced wall-time gates or release-bar rows; budgets remain
  planning references only (ADR 0068).
- Do not add new capabilities/requirements/scenarios (skip_specs is set), nor
  rewrite old archived specs.

## Decisions

### D1. Clean baseline, reproduction and triage

Before touching budgets, confirm `HEAD` is clean and run/inspect a fresh
canonical sequential matrix from a clean runtime environment (no stale
processes/iceoryx2 services; use the repository's normal runner/log paths).
Every cell must be PASS with only existing named skips. If the observed
`asan-com` `nexigen_can_client_tests` failure (`nexigen/hw/can/can0/status`
connection collision / `BufferFull` assertion) reproduces, diagnose whether
it is stale-service residue, an unlocked CAN peer collision or a test-local
isolation bug; fix the test/scheduling root cause if deterministic (no
assertion weakening or timeout inflation) and record the diagnosis. Classify
overruns by comparing CTest costs/critical path against the ADR 0080 baseline
and the 2026-12-30 seam evidence:
- `nexigen_packaging_tests` shared-lock addition accounts for ~16 s on each
  COM cell; `nexigen_com_transport_backend_test` adds ~3 s in every cell;
  `nexigen_com_tests` lock adds ~3 s on COM.
- Remaining COM walls (~228/221/262/265 s pre-seam, 5 scopes over old
  budgets) reflect legitimate test-count/runtime growth since ADR 0080, not
  merely host noise. Repeat/control runs on the quiet host distinguish noise
  from stable growth; record measured values in ADR 0138.

### D2. Reclaim safe scheduling overhead without weakening contracts

- Remove `nexigen_test_mutual_exclusion(nexigen_packaging_tests)` from
  `tests/CMakeLists.txt`: the test configures/builds only isolated temporary
  directories, uses no raw iceoryx2 services or shared test resources, and
  therefore does not belong on the `nexigen-heavy-com` critical-path lock.
  Keep its name, labels, timeout and coverage; run repeated `-j 64` Debug
  COM/COM-free soak runs to prove parallel safety. If contention still makes
  the matrix slower or causes flakes, fall back to a dedicated non-shared
  lock or reduce the nested stub-build target set/parallelism while
  preserving the stub smoke assertions.
- Keep `nexigen_test_mutual_exclusion(nexigen_com_tests)` unless repeated
  `-j 64` soak runs prove its raw COM usage is collision-safe; its ~3 s
  saving is not worth a service-collision risk. Do not touch any other
  `RESOURCE_LOCK`/`RUN_SERIAL` assignment.
- Do not modify `tests/com/backend_seam_test.cpp` or quality test assertions
  to shave seconds; any optimization is limited to test scheduling/process
  isolation and does not change test names, counts, assertions, skips,
  timeouts or coverage/flake policy.

### D3. Refresh report-only ceilings with ADR 0138

After D2, run the canonical sequential eight-cell matrix
(`scripts/run-test-matrix.sh -j 64`) and both coverage tiers sequentially
(`scripts/validate.sh --tier coverage --j 64`,
`--tier coverage-com --j 64`) on the clean host, recording logs and CTest
times. For the final measured values, set every row of
`quality/test-cycle-budget.tsv` to:

`budget_s = ceil(measured_s × 1.15)` (positive integer seconds), ADR column
`0138-test-cycle-budget-triage.md`.

Record the measured values (matrix `wall_s`; coverage last `Total Test time
(real)`), old budgets, new budgets, critical-path analysis and lock decision
in ADR `docs/adr/0138-test-cycle-budget-triage.md`. All ten scopes are
refreshed with the same formula (including within-budget scopes if their
formula value differs, as ADR 0080 did), and the resulting report must show
all `within` against the recorded final measurements. Report-only semantics
stay unchanged: overruns warn and exit 0; no helper/gate/release-bar wiring
changes. If host noise shifts a final verification rerun above a recorded
ceiling, the warning is report-only; the recorded numbers come from the
final measurement run and ADR documents variability rather than introducing
timing assertions.

### D4. Records, docs, tests and verification

Add ADR 0138 (Accepted, 2026-12-30) with alternatives rejected: deleting/
skipping tests, weakening assertions, adding retries/quarantine/timeout
inflation, increasing lock coverage, enforcing wall-time gates/release-bar
rows, or leaving stale ceilings without triage. Update:

- `quality/test-cycle-budget.tsv`; `docs/agents/quality-gates.md` budget
  table/prose; `docs/project-overview.md` and `docs/project-overview-rus.md`
  (and regenerated paired `.doc`); `README.md` test-cycle evidence line;
  `TODO.md` (check the item `[x]` with final measured/budget summary);
  `docs/adr/README.md`, `AGENTS.md`, `openspec/config.yaml`, `CHANGELOG.md`,
  `docs/agents/architecture-rules.md` refinement log;
  `quality/traceability-risk.tsv`/`quality/traceability.tsv` notes if they
  carry old budget/ADR references.
- Update active tests/fixtures pinned to old values: 
  `tests/quality/documentation_integrity_test.py` (TODO/test-cycle token list
  and stale tokens), `tests/quality/quick_architecture_hygiene_test.py`
  (unchecked TODO count 1 → 0, ADR 0138 references), and any quality/docs
  consistency fixtures affected by the new budget table/README numbers.
  Keep all test files ≤500 lines and scenario annotations intact; no new
  CTest names.

No specification requirement changes: existing `quality/definition-of-done`
requirements already govern report-only budgets, their non-failing overrun
behavior and scheduling rules; `skip_specs: true` records this deliberate
skip. Architecture/header/concurrency docs need no diagram change: no
production code, headers, targets, atomics (`std::memory_order`), `alignas`
or sharding are touched.

## Risks / Trade-offs

- **Unlocking `nexigen_packaging_tests` can overlap nested stub compilation
  with other tests and cause CPU contention** → soak-test repeated `-j 64`
  Debug COM/COM-free runs; keep its temp-dir isolation; fall back to a
  dedicated lock or lighter stub build if wall time/flakes regress.
- **The observed `asan-com` `nexigen_can_client_tests` failure may be a
  service-collision flake or a real defect** → reproduce on a clean service
  state; if deterministic, fix test isolation/scheduling root cause first
  and rerun full matrix; never record budgets from a failing cell.
- **Recomputed ceilings can mask future growth if never reviewed** → ADR
  0138 records measurement basis and the +15% formula; report-only warnings
  remain visible; future changes can re-triage at milestones (same policy as
  ADR 0068/0080).
- **Updating docs/tests pinned to old numbers can drift** → use final
  measurement values consistently across `quality/test-cycle-budget.tsv`,
  ADR 0138, quality-gates/project-overview/README/TODO and active test
  tokens; run docs/spec/quality consistency gates.

## Migration Plan

1. Clean baseline checkout; clear stale runtime services/processes if any;
   establish clean all-PASS matrix evidence and triage the observed
   `asan-com` failure.
2. Apply the `nexigen_packaging_tests` lock change, soak-test repeated `-j 64`
   runs, then run the final sequential eight-cell matrix and both coverage
   tiers; compute the ten `ceil(measured × 1.15)` budgets.
3. Add ADR 0138 and update budget file, docs/overviews/`.doc`, TODO, records
   and active tests; run targeted quality/docs tests, static gates, strict
   validations and final verification.
4. Archive `test-cycle-budget-triage` with one ledger closeout for successor
   `test-cycle-budget-triage`/date `2026-12-30` (97 snapshots, 1 180 → 1 277
   rows, zero preflight), run `graphify update .`, verify final facts
   `18/534/480/54/276/22/249/1913/5880/137/429` and clean tree. Rollback is a
   revert of test scheduling/docs/budget evidence only.

## Open Questions

None. Exact final budget integers depend on the clean final measurement run
and are recorded in ADR 0138 and `quality/test-cycle-budget.tsv`; the
`ceil(measured_s × 1.15)` rule and report-only semantics are fixed here.
