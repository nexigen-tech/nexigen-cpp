# Design

## Context

ADR 0060 established protocol v1: deterministic include-graph metrics decide
compile-surface budgets; sampled header cost and the report-only
`incremental_p95_ms` are corroborating evidence only; unchanged controls must
stay within 15 % median drift or the timing run is inconclusive.

Current state after `public-surface-and-definitions-shrink` (expected baseline
after its archive: 76 ADRs, 360 archived changes, 1 527 requirements,
4 360 scenarios, headers 608 = 556 public + 52 detail, 249 `src/` `.cpp`,
20 CLI tools, 198 capabilities):

- `cmake/measure_build_budget.py` `SAMPLE` contains
  `src/exec/execution_dependency.cpp` and `src/logging/log_level.cpp`, both
  absent from the tree. The moved files are
  `src/exec/control/execution_dependency.cpp` and
  `src/core/log_level_json.cpp`; the other three paths
  (`src/chrono/adjtimex_status.cpp`, `src/metrics/prometheus_render.cpp`,
  `src/hub/discovery.cpp`) exist and are present in `build-tidy/compile_commands.json`.
- `cmake/header-cost-sample.txt` and `quality/header-cost.tsv` have 47 rows
  after the public-surface shrink; the recorded values are from the 49-header
  wave-5 run, whose worst control drift was the removed
  `app/detail/application_supervision.hpp` (+45.7 %, inconclusive under ADR
  0060).
- `quality/build-budget.tsv` records `public_headers` 556, `header_ratio` 1.394,
  `json_reach_share` 1.8 (target 1.8), `json_direct_carriers` 8 (target 8),
  `header_closure_over_50` 4 (target 4, ADR 0075), and report-only
  `incremental_p95_ms` 727.0.
- `quality/header-cost` spec has the ADR 0060 protocol requirement but no
  requirement that committed sample lists reference existing files and match
  the recorded artifact.

## Goals / Non-Goals

**Goals:**

- Repair the fixed incremental sample to five existing TUs and keep the
  missing-sample warning/skip behavior for partial build trees.
- Add a compiler-free calibration test (and spec requirement/scenarios) that
  fails closed on a missing/duplicate build-budget sample path, a missing/
  duplicate header-cost sample header, or sample/artifact row mismatch.
- Record fresh calibrated baselines for header-cost (47 headers) and
  incremental p95 (five TUs) with explicit control-drift/verdict evidence in
  ADR 0078; make `compile-surface-wave6` decisions measurable against that
  baseline.

**Non-Goals:**

- No production code/header/source changes, no new or removed headers, no
  module/target/link changes, no definitions-support/public-surface/closure
  registry changes.
- No change to protocol v1 (warmup/interleaving/spread/columns), no timing
  gate, no spread threshold, no hard-bound change, no recorded-median
  comparison in `release_bar.py`, no budget/ratchet/coverage change.
- No new measurement dependency, no build-tree requirement in the calibration
  test, and no silent fallback when a committed sample path is missing.

## Decisions

### D1. Repair the fixed incremental build-budget sample

Update `cmake/measure_build_budget.py`:

```python
SAMPLE = (
    "src/exec/control/execution_dependency.cpp",
    "src/chrono/adjtimex_status.cpp",
    "src/core/log_level_json.cpp",
    "src/metrics/prometheus_render.cpp",
    "src/hub/discovery.cpp",
)
```

`src/exec/execution_dependency.cpp` moved under `src/exec/control/`;
`src/logging/log_level.cpp` corresponds to the compiled LogLevel JSON pair now
at `src/core/log_level_json.cpp`. All five paths exist in the repository and in
`build-tidy/compile_commands.json`. Keep `select_samples`'s warning/skip path
for partial build trees (missing paths still warn and are skipped; an empty
sample set still exits 2) and keep `--self-test` dynamic over `SAMPLE`.
`quality/build-budget.tsv` keeps the five-column shape and report-only
`incremental_p95_ms` row; only its measured value is refreshed by D3.

### D2. Calibration check, spec delta and CTest wiring

Add `tests/quality/measurement_calibration_test.py` (stdlib only,
compiler-free) importing `cmake/measure_build_budget.py` and
`cmake/measure_header_cost.py` by path. Tests:

1. `test_build_budget_sample_paths_exist`: `SAMPLE` has five unique non-empty
   relative paths and each `(REPO_ROOT / path).is_file()` is true. On failure
   names the missing path(s). Bound by
   `# @scenario quality/header-cost#Build-budget sample paths exist`.
2. `test_header_cost_sample_matches_recorded_artifact`: parse
   `cmake/header-cost-sample.txt` with `measure_header_cost.parse_sample`
   (no errors), assert every header exists under `include/nexigen/`, is unique,
   and the ordered header list equals the data-row headers of
   `quality/header-cost.tsv`; assert the TSV starts with
   `# protocol\tmeasure-header-cost-v1\twarmup=1\trounds=5` and nine-column
   header, each data row has nine columns, `runs >= 1`, finite non-negative
   median/p95/max/spread and a valid date. Bound by
   `# @scenario quality/header-cost#Header-cost sample matches the recorded artifact`.
3. `test_calibration_check_is_compiler_free`: the check completes with only the
   Python standard library, no compiler/build tree/compile_commands is read,
   and a synthetic missing/duplicate sample list is rejected through the same
   helper logic (no timing-value assertion). Bound by
   `# @scenario quality/header-cost#Calibration check stays compiler-free`.

Register CTest `nexigen_measurement_calibration_test` in
`tests/CMakeLists.txt` inside `if(NEXIGEN_COMPLEXITY_PYTHON)` and add the
matching exit-77 `Skipped` fallback in the `else()` block. Add the test name to
`quality/traceability.tsv` rows `quality/header-cost` and
`quality/definition-of-done`.

Spec delta `specs/quality/header-cost/spec.md` (`## ADDED Requirements`):

- `Requirement: Measurement samples are calibrated to the repository`: the
  committed incremental build-budget sample SHALL reference only existing
  repository translation units, and the header-cost sample SHALL reference only
  existing unique public headers whose set equals the data rows of
  `quality/header-cost.tsv`; a static compiler-free check SHALL enforce this
  and SHALL NOT gate on timing values. Three scenarios matching the test
  annotations above. Existing requirements/scenarios untouched; after archive
  requirements 1 527 → 1 528, scenarios 4 360 → 4 363. Because scenario headings
  enter `openspec/specs/**` only on archive, the full scenario-map gate is run
  after archive: `quality/scenario-map.tsv` 1 046 → 1 049 rows, 1 049 / 4 363 =
  24.04 %, floor 23.92 unchanged, residual 3 314; update the scenario numbers
  in `docs/agents/quality-gates.md` and `quality/traceability.tsv`.

### D3. Recalibrated measurements and records

- Run `python3 cmake/measure_header_cost.py --build-dir build-release-com
  --runs 5 --warmup 1 --output quality/header-cost.tsv` sequentially on a quiet
  host after `public-surface-and-definitions-shrink`; the file keeps the
  protocol comment and 47 rows (same sample list), date 2026-12-21. Record in
  ADR 0078: per-row spread range, max median/p95/max, worst-spread header,
  unchanged-control median drift (using the pre-run values as before), and
  whether the run is conclusive or inconclusive under ADR 0060. No header or
  sample row is added/removed in this change.
- Run `python3 cmake/measure_build_budget.py --build-dir build-tidy --samples
  5 --warmup 1`; with all five fixed paths present, stdout reports five TUs
  (no missing-path warnings) and replaces only the report-only
  `incremental_p95_ms` row in `quality/build-budget.tsv`. Record per-TU sample
  counts, medians, spreads, aggregate p95 and the quiet-run verdict in ADR 0078;
  no enforced row changes.
- Add `docs/adr/0078-compile-measurement-calibration.md` (Accepted,
  2026-12-21) recording the repaired paths, calibration test/spec, baseline
  values, control-drift verdict, rejected alternatives (leaving stale paths,
  turning missing paths into a build-tree failure, adding timing/spread gates,
  changing the fixed sample composition beyond path repair, adding a third-party
  dependency) and consequences.
- Update `docs/agents/quality-gates.md` build-budget/header-cost sections
  (five present sample paths, new `incremental_p95_ms`, 47-header header-cost
  baseline, calibration test and scenario counts), `docs/agents/architecture-rules.md`
  Refinement log, `quality/traceability.tsv` notes, `CHANGELOG.md`; run
  `check_architecture_docs.py --root . --write` twice after archive.

### D4. Verification and archive

- Pre-archive: `openspec validate compile-measurement-calibration --strict`;
  `python3 tests/quality/measurement_calibration_test.py`;
  `python3 cmake/measure_build_budget.py --self-test`;
  `python3 cmake/measure_header_cost.py --self-test`;
  `python3 cmake/release_bar.py --self-test`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`; affected measurement runs;
  note that the full `scripts/run-quality-gates.sh` / `gen_scenario_map.py
  --check` scenario-map step is verified after archive merges the new spec
  headings (task 3.3).
- Build/test verification: affected quality CTests (including
  `nexigen_measurement_calibration_test`), `scripts/validate.sh --tier ci
  --j 64` (or canonical tiers), canonical coverage tiers and full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`; all pass, existing named
  skips only; no production code changed, but the matrix confirms the test
  registration in all COM/sanitizer cells. Run heavy jobs sequentially with
  `-j 64`.
- Archive: `graphify update .`, archive the change (merging the spec delta into
  `openspec/specs/quality/header-cost/spec.md`), run `gen_scenario_map.py
  --check` to regenerate `quality/scenario-map.tsv` (1 046 → 1 049 rows,
  24.04 %), run `check_architecture_docs.py --root . --write` twice (second
  clean), verify facts: modules 19, headers 608 (556+52), `source_cpp` 249,
  CLI tools 20, capabilities 198, requirements 1 527 → 1 528, scenarios
  4 360 → 4 363, ADRs 76 → 77, archived changes 360 → 361. Run
  `--check-change-facts` on the new archive and all predecessor archives with
  `expected-facts.tsv`; append `requirements: 1528`, `scenarios: 4363`,
  `adrs: 77`, `archived_changes: 361` corrections to their `amendment.md` files
  (exact references where missing) in the same commit; verify
  `scripts/run-quality-gates.sh` green, `openspec list` empty and `git status`
  clean after commit.
