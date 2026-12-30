# Proposal

## Why

The tracked `quality/release-bar.tsv` artifact is stale: it was produced on
2026-12-16 with `30 header(s): median 475 ms, p95 4078 ms`, while the current
48-header evidence in `quality/header-cost.tsv` was refreshed on 2026-12-30
(max median 3 167.9 ms, max p95/max 3 203.5 ms, worst spread 23.8 %).
`docs/agents/quality-gates.md` already explicitly says the Dec-16 artifact is
not current evidence, and `TODO.md` keeps the refresh as an open item. Leaving
a stale tracked release-bar report undermines the release evidence and hides
sample-count drift; there is also no guard preventing a future sample change
from leaving release-bar evidence stale again.

This is an evidence/documentation/test-guard change only. It refreshes the
committed report on current `HEAD` (post-ADR-0136) and adds a compiler-free
calibration guard around the report's gate schema, verdicts and `header-cost`
row; no runtime code, thresholds, protocol or public surface changes.

## What Changes

- **Refresh `quality/release-bar.tsv` on current `HEAD`:** run the aggregate
  release bar with the CI-compatible `--skip-heavy` invocation against a
  configured `build-release-com` tree so the live `header-cost` row measures
  the current 48-header sample. Keep the twelve canonical gates, their order,
  verdict semantics and all thresholds unchanged; verify 12 rows with no FAIL
  and a PASS `header-cost` row for 48 headers below the 5 000 ms hard bound.
- **Add a compiler-free evidence calibration guard:** extend
  `tests/quality/measurement_calibration_test.py` (existing CTest in both
  Python branches) to validate `quality/release-bar.tsv`: exact twelve gate
  names in `release_bar.py::gates()` order, three columns per row,
  PASS/SKIP-only verdicts (no FAIL), and one PASS `header-cost` row whose
  reported sample count equals the current row count of
  `cmake/header-cost-sample.txt` (currently 48). Fixtures reject the stale
  30-header report, missing/duplicate/reordered gates, malformed rows and FAIL
  rows. The guard validates structure and sample identity only, never timing
  values or runner elapsed times.
- **Synchronize specs, records and docs:** modify the existing
  `quality/header-cost` calibration requirement/scenario to include the
  release-bar report contract (same 3 scenarios/counts); add ADR 0137
  recording the evidence refresh and guard decision; update
  `docs/agents/quality-gates.md` to remove the stale-artifact caveat and
  document the guard; mark the `TODO.md` release-bar item done and update
  `tests/quality/quick_architecture_hygiene_test.py` for the remaining open
  item count; refresh `quality/traceability-risk.tsv` /
  `quality/traceability.tsv` notes for `quality/header-cost`; update ADR
  index, `AGENTS.md`, `openspec/config.yaml` and `CHANGELOG.md`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `quality/header-cost`: the calibration requirement now also requires the
  committed release-bar report to have the canonical twelve-gate schema, no
  FAIL verdicts and a fresh `header-cost` row whose sample count matches the
  current `cmake/header-cost-sample.txt`, enforced compiler-free without
  asserting timing values.

## Impact

- **Performance/latency/memory allocation:** none in production runtime, hot
  paths, memory layout or allocation; no C++ header/source/target/library is
  changed. The one-time implementation refresh runs the existing release-bar
  measurement (`--skip-heavy`, header-cost default 3 measured rounds plus 1
  warmup per sampled header) on the build host; the guard test remains
  compiler-free and adds only Python file parsing/assertions.
- **Evidence/docs/tests:** changes one tracked evidence file
  (`quality/release-bar.tsv`), one existing Python test file (still <=500
  lines), existing `quality/header-cost` spec delta, ADR 0137/docs/TODO and
  existing quality records; no new CTest name or production code is added.
- **Facts:** modules 18, headers 534 (480 public + 54 detail), `source_cpp`
  276, CLI 22, capabilities 249, requirements 1 913, scenarios 5 880 unchanged;
  ADRs 135 → **136**, archived changes 427 → **428**; final ledger closeout
  1 084 → **1 180** data rows (96 snapshots, zero preflight).
