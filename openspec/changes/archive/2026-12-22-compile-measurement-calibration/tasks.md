# Tasks

Run heavy builds/tests/coverage/matrix sequentially with `-j 64`; never run two
heavy jobs concurrently (AGENTS.md). Tooling, tests, spec, measurement records
and docs only: no production `include/`/`src/`/`tools/`/CMake target changes,
no header count or budget/ratchet/coverage changes. Baseline assumes
`public-surface-and-definitions-shrink` is archived first (post-archive facts:
76 ADRs, 360 archived changes, 1 527 requirements, 4 360 scenarios, headers
608 = 556 public + 52 detail).

## 0. Baseline and rebase

- [x] 0.1 Confirm `public-surface-and-definitions-shrink` is archived and the
  tree facts are: 19 modules, 608 headers (556 public + 52 detail), 249
  `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 527 requirements, 4 360
  scenarios, 76 ADRs, 360 archived changes; no other active changes. If it is
  still active, update `expected-facts.tsv` `before` values after it archives;
  keep `after` at final values (77 ADRs / 361 archived changes, 1 528
  requirements, 4 363 scenarios). Record:
  `quality/build-budget.tsv` (`public_headers` 556, `header_ratio` 1.394,
  `header_closure_over_50` 4, `incremental_p95_ms` 727.0),
  `cmake/header-cost-sample.txt` and `quality/header-cost.tsv` 47 data rows,
  and `measure_build_budget.SAMPLE` with two absent paths
  (`src/exec/execution_dependency.cpp`, `src/logging/log_level.cpp`).
- [x] 0.2 Confirm the current locations
  `src/exec/control/execution_dependency.cpp` and
  `src/core/log_level_json.cpp` exist and are present in
  `build-tidy/compile_commands.json`; record the pre-calibration
  `quality/header-cost.tsv` values (47 rows, dated 2026-12-20) for control
  drift comparison; confirm `build-release-com/compile_commands.json` exists.

## 1. Repair samples and add calibration check

- [x] 1.1 Update `cmake/measure_build_budget.py` `SAMPLE` to:
  `src/exec/control/execution_dependency.cpp`,
  `src/chrono/adjtimex_status.cpp`, `src/core/log_level_json.cpp`,
  `src/metrics/prometheus_render.cpp`, `src/hub/discovery.cpp`. Keep
  missing-path warning/skip behavior, empty-sample exit 2, warmup/interleaved
  protocol, five-column TSV shape and report-only `incremental_p95_ms`. Run
  `python3 cmake/measure_build_budget.py --self-test`.
- [x] 1.2 Add `tests/quality/measurement_calibration_test.py` (stdlib-only,
  compiler-free) covering: five unique existing `SAMPLE` paths with missing
  path diagnostic; `header-cost-sample.txt` parses, all headers exist and are
  unique, ordered header list equals `quality/header-cost.tsv` data rows, TSV
  protocol/9-column/run/spread/finite/date checks; synthetic missing/duplicate
  sample rejection without timing assertions. Bind the three scenarios with
  `# @scenario quality/header-cost#Build-budget sample paths exist`,
  `# @scenario quality/header-cost#Header-cost sample matches the recorded artifact`,
  `# @scenario quality/header-cost#Calibration check stays compiler-free`
  beside the real assertions. Run the test.
- [x] 1.3 Register CTest `nexigen_measurement_calibration_test` in
  `tests/CMakeLists.txt` inside `if(NEXIGEN_COMPLEXITY_PYTHON)` (running
  `tests/quality/measurement_calibration_test.py`) and add the matching
  Python-absent exit-77 `Skipped` entry in `else()`. Update
  `quality/traceability.tsv` rows `quality/header-cost` and
  `quality/definition-of-done` with the new test name and scenario/measurement
  notes. Run `python3 cmake/check_traceability.py --root .`.

## 2. Recalibrate measurements and add spec/docs

- [x] 2.1 Run `python3 cmake/measure_header_cost.py --build-dir
  build-release-com --runs 5 --warmup 1 --output quality/header-cost.tsv`
  sequentially on a quiet host; keep the 47-header sample/protocol and update
  the measured baseline (date 2026-12-21). Record per-row spread range, max
  median/p95/max, worst-spread header and unchanged-control median drift
  (against task 0.2 baseline) and the ADR 0060 conclusive/inconclusive verdict.
- [x] 2.2 Run `python3 cmake/measure_build_budget.py --build-dir build-tidy
  --samples 5 --warmup 1`; confirm all five fixed TUs are measured with no
  missing-path warnings and only the report-only `incremental_p95_ms` row in
  `quality/build-budget.tsv` changes. Record per-TU sample counts, medians,
  spreads, aggregate p95 and quiet-run verdict.
- [x] 2.3 Add `openspec/changes/compile-measurement-calibration/specs/quality/header-cost/spec.md`
  with `# Spec Delta`, `## ADDED Requirements`, requirement
  `Measurement samples are calibrated to the repository` and the three
  scenarios; keep existing requirements/scenarios untouched. Verify
  `openspec validate compile-measurement-calibration --strict`.
- [x] 2.4 Add `docs/adr/0078-compile-measurement-calibration.md` (Accepted,
  2026-12-21) with repaired sample paths, calibration test/spec, header-cost
  and incremental p95 baseline values, control-drift verdict, rejected
  alternatives (leave stale paths, make missing paths fail builds, add
  timing/spread gates, change sample composition beyond path repair, add
  third-party dependency) and consequences. Update
  `docs/agents/quality-gates.md` (all five build-budget sample paths present,
  new `incremental_p95_ms`, 47-header header-cost baseline, calibration test,
  scenario counts 1 049 / 4 363 = 24.04 %), `docs/agents/architecture-rules.md`
  Refinement log, `quality/traceability.tsv` notes, and `CHANGELOG.md`.

## 3. Verification and archive

- [x] 3.1 Run pre-archive static gates sequentially: `openspec validate
  compile-measurement-calibration --strict`; `python3
  tests/quality/measurement_calibration_test.py`; `python3
  cmake/measure_build_budget.py --self-test`; `python3
  cmake/measure_header_cost.py --self-test`; `python3
  cmake/release_bar.py --self-test`; `python3
  cmake/check_build_budget.py --root .`; `python3
  cmake/check_header_closure.py --root .`; `python3
  cmake/check_architecture_docs.py --root .`; `python3
  cmake/check_docs_links.py --root .`; `python3 cmake/check_vocabulary.py
  --root .`; `python3 cmake/check_traceability.py --root .`; `python3
  cmake/check_ratchet.py --root .`; `python3 cmake/check_complexity.py
  --threshold 15`; `python3 cmake/report_test_cycle.py --self-test`; `openspec
  validate --archived --strict` (360 passed / 0 failed after public-surface
  closeout). The scenario-map step and full `scripts/run-quality-gates.sh`
  are verified after archive merges the new scenario headings (task 3.3).
- [x] 3.2 Run affected quality CTests, `scripts/validate.sh --tier ci --j 64`
  (or canonical tiers), canonical coverage tiers and the full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`; all PASS, zero failures,
  existing named skips only; no budget/ratchet/coverage/threshold changes; do
  not commit generated logs.
- [x] 3.3 Inspect `git diff --name-status` for planned files only
  (`cmake/measure_build_budget.py`, new `tests/quality/measurement_calibration_test.py`,
  `tests/CMakeLists.txt`, spec delta/archived change,
  `quality/{header-cost,build-budget,scenario-map,traceability}.tsv`,
  ADR 0078, `docs/agents/{quality-gates,architecture-rules}.md`,
  `CHANGELOG.md`, generated facts regions). Run `graphify update .`, archive
  the change (merging the spec delta into
  `openspec/specs/quality/header-cost/spec.md`), run `python3
  cmake/gen_scenario_map.py --check` to regenerate `quality/scenario-map.tsv`
  (1 046 → 1 049 rows; 1 049 / 4 363 = 24.04 % ≥ 23.92 floor; residual 3 314;
  no threshold change), run `python3 cmake/check_architecture_docs.py --root .
  --write` twice (second clean), verify facts: modules 19, headers 608
  (556+52), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
  1 527 → 1 528, scenarios 4 360 → 4 363, ADRs 76 → 77, archived changes
  360 → 361. Run `--check-change-facts` on the new archive and all predecessor
  archives with `expected-facts.tsv`; append `requirements: 1528`,
  `scenarios: 4363`, `adrs: 77`, `archived_changes: 361` corrections to their
  `amendment.md` files (exact references where missing) in the same commit.
- [x] 3.4 Run `scripts/run-quality-gates.sh` and `openspec validate --archived
  --strict`; verify green with 1 049 / 4 363 = 24.04 % scenario share,
  `openspec list` empty and `git status` clean after commit.

## Archive close-out (2026-12-22)

- Archived on top of the already-archived `test-cycle-critical-path` (ADR 0080)
  and with sibling `compile-surface-wave6` (ADR 0079) still active. Actual
  archived facts: requirements 1 530 → 1 531, scenarios 4 368 → 4 371,
  ADRs 77 → 78, archived_changes 361 → 362; headers 608 (556 public + 52
  detail), `source_cpp` 249, CLI tools 20, capabilities 198 unchanged.
  `compile-surface-wave6` expected-facts were manually rebased to this
  post-archive baseline (before 1 531/4 371/78/362; after 1 531/4 371/79/363),
  and all 30 predecessor archives with expected-facts received amendment lines
  for the new actual values (`requirements: 1531`, `scenarios: 4371`,
  `adrs: 78`, `archived_changes: 362`). Scenario map regenerated to
  1 057 / 4 371 = 24.18 % bound (floor 23.92, residual 3 314); generated facts
  regions refreshed twice and paired Russian `.doc` regenerated. One sibling
  remains active by design; no commit was made in this session.
