# Proposal

## Why

Coverage waves 1–2 and the test-architecture hygiene change closed the large
bucket gaps, but the remaining dated coverage rows and residual defensive
lines are still open in the canonical ratchet:

| Row | Floor | Target (2027-03-31) | Measured / note |
|---|---:|---:|---|
| `coverage.module.com app` | 94.8 | **96.7** | COM app ~95.2 % |
| `coverage.file include/nexigen/phm/claim_publisher.hpp` | 82.8 | **99.0** | file target |
| `coverage.file include/nexigen/phm/supervised_entity.hpp` | 94.4 | **99.0** | file target |
| `coverage.file src/chrono/time_sync_monitor.cpp` | 98.2 | **99.0** | file target |

`quality/ratchet.tsv` also keeps `com` residual debt reported in ADR 0058:
78 uncovered lines, mostly defensive OS/transport error arms in
`event_time_source`, `raw_subscriber`, event consumer/set/waitset, field writer
and publisher failure paths. Viewer/tool/product-only floors after ADR 0061
are currently `canview` 89.7 %, `logview` 91.3 %, `videoview` 92.8 %, `tools`
94.0 % (COM) and `com-viewers` aggregate 95.3 % on the committed 2026-12-20
baseline; their floors can be raised to measured values without new exclusions,
but the wave's mandatory debt is the dated app/file rows plus a triage of the
`com` residual.

Baseline facts on the current tree (2026-12-20, after `compile-surface-wave4`
and `scenario-traceability-wave1` archived): 19 modules, 620 headers (567 public
+ 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 524
requirements, 4 348 scenarios, 61 ADRs, 341 archived changes. No coverage
exclusions are added and no floor/target/budget is lowered.

## What Changes

- **Close `coverage.module.com app` to ≥ 96.7 %** with deterministic tests in
  existing app/COM test suites (no new compiled targets, no production behavior
  change), targeting the remaining lowest-uncovered app paths revealed by fresh
  gcov data: COM built-in application/policy instantiation and failure arms,
  telemetry-core/supervision wiring, settings/bootstrap diagnostics and
  `Application` event/input/output error paths. Record exact covered/total and
  branch values in ADR 0063; no exclusion or denominator trick.
- **Close the three dated file floors to ≥ 99.0 %:**
  - `include/nexigen/phm/claim_publisher.hpp` — extend existing PHM tests for
    claim publication/lease/abort/error and failure branches;
  - `include/nexigen/phm/supervised_entity.hpp` — extend existing PHM/exec
    tests for health/checkpoint/recovery rejection and defensive guard arms;
  - `src/chrono/time_sync_monitor.cpp` — extend existing chrono time-base tests
    for monitor state, clock/fault and timeout/error branches.
  Keep deterministic tests, no sleeps-as-synchronization, no checks removed.
- **Triage the `com` residual 78 lines.** Add deterministic tests for reachable
  failure/error arms in existing `tests/com` suites; classify remaining truly
  defensive/OS-failure arms by file/line/reason in ADR 0063 instead of adding
  `cmake/coverage-exclusions.tsv` rows. If line coverage improves, raise
  `coverage.module com` only to the measured floor (never lower).
- **Ratchet only measured values.** Once targets are met, update
  `quality/ratchet.tsv`:
  - `coverage.module.com app`: floor/target measured ≥ 96.7, date `-`, ADR
    0063;
  - the three `coverage.file` rows: floor/target measured ≥ 99.0, date `-`,
    ADR 0063;
  - optionally raise `coverage.module canview`, `logview`, `videoview` and
    `coverage.module.com tools` (and `coverage.module tools` if both trees
    justify) to the measured product-only minimum ≤ actual, date `-`, ADR
    0063; never lower any row.
  Keep `quality/coverage` behavior/spec unchanged (`skip_specs: true`);
  existing `quality/coverage` contract already governs floors/files/aggregate.
- **ADR 0063 and docs.** Record baseline, fresh per-file uncovered inventory,
  tests/file mapping, exact before/after metrics, `com` residual triage, final
  ratchet rows, rejected alternatives (exclusions/lowering), and verification
  evidence. Update `docs/agents/quality-gates.md` coverage section and residual
  status, `docs/architecture.md`, project briefs/overviews, paired Russian
  `.doc` if edited, `quality/traceability.tsv` `quality/coverage` note,
  `CHANGELOG.md`.

## Capabilities

### Modified Capabilities

None. Tests and ratchet values only; `skip_specs: true` applies.

## Impact

- **Files:** `quality/ratchet.tsv`, existing tests under `tests/app/`,
  `tests/phm/`, `tests/chrono/`, `tests/com/` (and existing app/COM test
  helpers/scripts if needed), `docs/adr/0063-coverage-debt-wave3.md`,
  `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview*.md` and paired Russian
  `.doc` if changed, `quality/traceability.tsv`, `CHANGELOG.md`. No
  `include/`, `src/`, `tools/`, public/support header, target, module, edge,
  packaging or exclusion-table changes.
- **Behavior/performance:** none; tests and coverage metadata only. No
  weakened assertions, exclusions or lowered thresholds. All existing floors,
  including newly raised ones, remain enforced in both canonical trees.
- **Gates:** `nexigen_coverage_*`, `nexigen_com_*`, `nexigen_phm_tests`,
  `nexigen_chrono_tests`, `nexigen_app_tests`/COM app tests,
  `nexigen_validate_script_test`, `check_ratchet.py`, `check_traceability.py`,
  `check_architecture_docs.py`, `check_docs_links.py`, `check_vocabulary.py`,
  `scripts/run-quality-gates.sh`, coverage tiers sequentially (`-j 64`) and
  full eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive (baseline current):** modules 19, headers 620
  (567 public + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198,
  requirements 1 524, scenarios 4 348 unchanged; ADRs 61 → 62, archived changes
  341 → 342. Refresh the baseline cells if another active change archives first.
