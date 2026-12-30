# Design

## Context

See `proposal.md` — Why. `cmake/release_bar.py` emits
`quality/release-bar.tsv` (`# gate<TAB>verdict<TAB>detail`) for twelve gates
in fixed `gates()` order. The committed file still records the 2026-12-16 run
(`header-cost PASS 30 header(s): median 475 ms, p95 4078 ms`), while the
current `quality/header-cost.tsv` has 48 rows dated 2026-12-30 and
`cmake/header-cost-sample.txt` has 48 headers. `docs/agents/quality-gates.md`
currently says the stale Dec-16 artifact is not current evidence, `TODO.md`
keeps the refresh open, and `tests/quality/quick_architecture_hygiene_test.py`
asserts exactly two unchecked TODO items. The CI aggregate job invokes
`python3 cmake/release_bar.py --skip-heavy` without a configured build tree
(so `header-cost` can SKIP there and CI uploads an artifact); the tracked
report is curated evidence produced with a configured `build-release-com`
tree so `header-cost` is measured live.

`cmake/measure_header_cost.py` compiles each of the 48 sampled headers
standalone with `--fsyntax-only` using project semantic flags, records
median/p95/max/date/runs/spread in nine-column rows; values and release-bar
elapsed seconds vary by runner. `release_bar.py` rejects malformed rows and a
sample over the 5 000 ms hard bound, but does not compare committed numbers or
prevent a tracked release-bar file from drifting when the sample changes.

## Goals / Non-Goals

**Goals:**

- Refresh the tracked `quality/release-bar.tsv` on current `HEAD` with the
  current 48-header header-cost sample and canonical twelve-gate schema.
- Add a compiler-free guard that fails if the tracked report drifts in gate
  set/order/verdict schema or `header-cost` sample count, and prove fixtures
  fail closed.
- Keep active docs/specs/TODO/ADR/records truthful and close the release-bar
  TODO item without changing thresholds, gates, protocol or runtime code.

**Non-Goals:**

- Do not change `cmake/release_bar.py` gate list, thresholds, verdict rules,
  header-cost protocol, hard bound or CI job semantics.
- Do not guard exact timing values, elapsed times, spread or host-specific
  measurements; these vary by runner and remain corroborating evidence only
  (ADR 0060).
- Do not fix the separate `test-cycle-budget.tsv` overruns or any component
  architecture/behavior; no production source, header, CMake target or public
  API changes.

## Decisions

### D1. Refresh the tracked report with the existing aggregate runner

Run, on current `HEAD` with a configured `build-release-com` tree:

```sh
python3 cmake/release_bar.py --root . --skip-heavy
```

This is the same gate selection as CI's `release-bar` job, while
`build-release-com/compile_commands.json` lets the `header-cost` row run the
live 3-round/1-warmup measurement (192 compiles) instead of SKIP. Verify the
generated file has the header plus 12 rows in canonical order
(`coverage`, `measurement`, `flake`, `static-depth`, `fuzzing`, `mutation`,
`latency`, `traceability`, `safety`, `maintainability`, `header-cost`,
`supply-chain`), zero FAIL rows, and a `header-cost PASS` row reporting 48
headers with median/p95/worst-spread below the hard bound. Commit the fresh
report as point-in-time evidence; do not normalize or hand-edit its timing
integers. Leave CI's workflow unchanged: CI continues to upload the
aggregate artifact, while the tracked report is curated from a configured
run.

Alternative rejected: replacing the tracked report by a SKIP-only static CI
artifact — it would not contain the required live `header-cost` evidence that
the TODO item asks to refresh.

### D2. Compiler-free release-bar calibration guard

Extend `tests/quality/measurement_calibration_test.py` (already registered as
`nexigen_measurement_calibration_test` in both Python CTest branches) with
pure helper functions and one extended existing scenario:

- Load `cmake/release_bar.py` by path (as the test already loads
  `measure_header_cost.py`) and derive the canonical gate names from
  `gates(root, True)` without executing subprocesses; assert the tracked
  report header is exactly `# gate<TAB>verdict<TAB>detail`.
- Parse rows: each has exactly 3 tab-separated fields, gate names match the
  canonical list exactly in order with no missing/extra/duplicate gate, every
  verdict is `PASS` or `SKIP` (no `FAIL`), and `header-cost` has one row with
  verdict `PASS`.
- Parse its detail with a strict pattern
  `<N> header(s): median <number> ms, p95 <number> ms, worst spread <number>% on <header>`;
  require `N` to equal `len(parse_sample(cmake/header-cost-sample.txt)[0])`
  (currently 48) and the numeric fields to be finite/non-negative. Do not
  assert their magnitudes, ordering, elapsed times or the worst-spread header
  identity against the report — timing values are runner-dependent.
- Fixtures in the existing test method verify a valid fixture passes, the
  stale `30 header(s): median 475 ms, p95 4078 ms` report fails naming the
  expected sample count, and missing/duplicate/reordered gates, malformed
  rows and FAIL rows are rejected. Keep the test file <=500 lines and keep
  the existing three scenario annotations bound (no new CTest registration
  and no scenario-count change).

Alternative rejected: adding a full `cmake/check_release_bar_evidence.py`
gate/CTest — overkill for one report schema and would duplicate the existing
compiler-free calibration test; extending the existing test keeps one owner.
Alternative rejected: asserting exact measured values or elapsed times —
would produce flaky failures across hosts.

### D3. Spec, ADR and active-record synchronization

Modify the existing `quality/header-cost` requirement
`Measurement samples are calibrated to the repository` (same requirement and
three scenario names/counts) so scenario 2 covers the release-bar report and
fixture rejection and scenario 3 states the guard stays compiler-free and
does not assert timing values. Add ADR
`docs/adr/0137-release-bar-evidence-calibration.md` (Accepted, 2026-12-30)
recording the refresh command/methodology, report schema/sample-count guard,
non-timing limitation, rejected alternatives and verification. Update the ADR
index, `AGENTS.md`, `openspec/config.yaml`, `CHANGELOG.md`,
`docs/agents/quality-gates.md` (remove the stale-artifact caveat and describe
the guard), `TODO.md` (mark the release-bar item done with refreshed
2026-12-30 evidence), `tests/quality/quick_architecture_hygiene_test.py`
(unchecked TODO count 2 → 1 and ADR 0137 token checks if appropriate), and
`quality/traceability-risk.tsv`/`quality/traceability.tsv` header-cost notes
(current 48-header sample + release-bar calibration). No new capability,
requirement or scenario is introduced.

### D4. Concurrency, layout and memory allocation

No concurrent, atomic, shared-memory or public layout change is introduced;
there are no sharding, `alignas(64)` or `std::memory_order` decisions. The
release-bar refresh invokes the existing measurement tool once during
implementation; the guard is deterministic Python file parsing with no
compiler, build tree or subprocess invocation. Runtime hot-path cost is zero
and no production heap allocation changes.

## Risks / Trade-offs

- **Measurement noise makes exact values irreproducible** → commit the fresh
  point-in-time report as evidence but guard only schema/order/verdicts and
  sample row count; never assert exact timings, elapsed seconds or spread.
- **Future sample changes make the tracked report stale again** → the
  calibration guard fails on sample-count mismatch, so refreshing
  `quality/header-cost.tsv`/sample forces a matching release-bar refresh in
  the same change; documented in ADR 0137.
- **CI's `release-bar` job runs without a build tree** → CI's uploaded
  artifact may have `header-cost` SKIP; the tracked report is curated from a
  configured `build-release-com` run and the guard requires the committed
  row's `PASS` + current sample count. No CI workflow/threshold changes.
- **TODO/quick-hygiene assertions depend on open-item count** → update
  `quick_architecture_hygiene_test.py` to expect one remaining unchecked
  item and run the affected quality tests.
- **Stale active-spec prose in older capabilities** → only update
  `quality/header-cost` for this evidence contract; unrelated historical
  specs remain untouched, and docs-links/spec-consistency gates validate
  active docs.

## Migration Plan

1. Add ADR 0137 and the `quality/header-cost` spec delta; update
   docs/TODO/traceability notes/guard fixture definitions.
2. Configure/build `build-release-com` if needed and run
   `python3 cmake/release_bar.py --root . --skip-heavy` to regenerate
   `quality/release-bar.tsv`; verify 12 canonical gates, no FAIL and a fresh
   `header-cost PASS` row for 48 headers.
3. Extend `tests/quality/measurement_calibration_test.py` with the report
   validator/fixtures; run targeted tests, quality gates, strict validations
   and the required Debug/Release/TSan/ASan test matrix sequentially; update
   records/facts.
4. Archive with one ledger closeout for successor
   `refresh-release-bar-evidence` (96 snapshots, 1 084 → 1 180 rows, zero
   preflight), run `graphify update .`, verify final facts
   `18/534/480/54/276/22/249/1913/5880/136/428` and clean tree. Rollback is a
   revert of docs/test/report only; no runtime/data migration.

## Open Questions

None. The refreshed report's exact measured numbers depend on the
implementation host run and are recorded in `quality/release-bar.tsv` at that
time; the guard intentionally does not depend on those numbers.
