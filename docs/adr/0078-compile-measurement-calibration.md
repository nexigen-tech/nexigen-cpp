# ADR 0078: Compile-measurement calibration (sample paths, compiler-free check, fresh baselines)

- **Status:** Accepted
- **Date:** 2026-12-22
- **Change:** `compile-measurement-calibration`
- **Decision:** Repair the fixed incremental build-budget sample paths to five
  existing translation units, add a compiler-free calibration test that fails
  closed on missing/duplicate sample entries or sample/artifact drift, record
  fresh protocol-v1 header-cost and incremental-p95 baselines after
  `public-surface-and-definitions-shrink`, and keep deterministic graph
  metrics as the acceptance authority (ADR 0060); no production code, budget
  ceiling, ratchet floor or gate threshold changes.
- **Gates:** `openspec validate compile-measurement-calibration --strict`,
  `python3 tests/quality/measurement_calibration_test.py`,
  `python3 cmake/measure_build_budget.py --self-test`,
  `python3 cmake/measure_header_cost.py --self-test`,
  `python3 cmake/release_bar.py --self-test`,
  `python3 cmake/check_build_budget.py --root .`,
  `python3 cmake/check_header_closure.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier ci --j 64`,
  canonical coverage tiers and the full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`.

## Context

ADR 0060 makes deterministic include-graph metrics (`check_build_budget.py`,
JSON-free and closure gates) authoritative and treats sampled header cost and
the report-only `incremental_p95_ms` as corroborating evidence only. Two inputs
to those measurements had drifted from the tree after the recent header
work:

- `cmake/measure_build_budget.py` `SAMPLE` listed
  `src/exec/execution_dependency.cpp` and `src/logging/log_level.cpp`, both
  absent from the repository and from `build-tidy/compile_commands.json`.
  Every canonical run therefore warned about two missing samples and measured
  only three TUs instead of five. The current locations are
  `src/exec/control/execution_dependency.cpp` and
  `src/core/log_level_json.cpp`; the other three entries
  (`src/chrono/adjtimex_status.cpp`, `src/metrics/prometheus_render.cpp`,
  `src/hub/discovery.cpp`) were present.
- `quality/header-cost.tsv` held 47 rows (after ADR 0077 dropped the two
  deleted application support headers) with values dated 2026-12-20 from the
  pre-shrink wave-5 run: max median 1 362.7 ms, max p95/max 1 412.1 ms, spread
  range 2.5 %–18.7 %, worst spread `exec/instance/detail/instance_stop.hpp`
  18.7 %. That run was recorded inconclusive under ADR 0060 (the removed
  supervision control drifted +45.7 %), and no baseline existed for the next
  wave.
- Baseline recorded values at implementation time (after
  `public-surface-and-definitions-shrink` and the archived
  `test-cycle-critical-path`): `quality/build-budget.tsv` `public_headers` 556,
  `header_ratio` 1.394, `json_reach_share` 1.8 / target 1.8,
  `json_direct_carriers` 8 / target 8, `header_closure_over_50` 4 / target 4,
  report-only `incremental_p95_ms` 727.0 ms. Facts: 19 modules, 608 headers
  (556 public + 52 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 530 requirements, 4 368 scenarios, 77 ADRs, 361 archived changes.

## Decisions

### D1. Repair the fixed incremental build-budget sample

`cmake/measure_build_budget.py::SAMPLE` becomes the five existing TUs:

```python
SAMPLE = (
    "src/exec/control/execution_dependency.cpp",
    "src/chrono/adjtimex_status.cpp",
    "src/core/log_level_json.cpp",
    "src/metrics/prometheus_render.cpp",
    "src/hub/discovery.cpp",
)
```

All five paths exist in the repository and in
`build-tidy/compile_commands.json`. `select_samples`'s missing-sample
warning/skip path for partial build trees, empty-sample exit 2, warmup and
rotated interleaving, five-column TSV preservation, and report-only
`incremental_p95_ms` semantics are unchanged. `quality/build-budget.tsv` still
has five columns and only its report-only value is refreshed by D3.

### D2. Compiler-free calibration test, spec delta and CTest wiring

Added `tests/quality/measurement_calibration_test.py` (stdlib only, no
compiler, no build tree, no `compile_commands.json` read) importing
`cmake/measure_build_budget.py` and `cmake/measure_header_cost.py` by path. It
provides pure validation helpers and tests:

1. `test_build_budget_sample_paths_exist`: `SAMPLE` has five unique non-empty
   relative paths and each exists under the repository root; synthetic missing
   paths fail naming the path and duplicate paths fail naming the duplicate.
   Bound by
   `# @scenario quality/header-cost#Build-budget sample paths exist`.
2. `test_header_cost_sample_matches_recorded_artifact`: parses
   `cmake/header-cost-sample.txt` via `measure_header_cost.parse_sample`, checks
   every header exists under `include/nexigen/`, is unique, and the ordered
   sample list equals the `quality/header-cost.tsv` data rows; checks the
   protocol line
   `# protocol\tmeasure-header-cost-v1\twarmup=1\trounds=5`, nine-column header,
   nine columns per row, `runs >= 1`, finite non-negative timings and valid ISO
   dates. Bound by
   `# @scenario quality/header-cost#Header-cost sample matches the recorded artifact`.
3. `test_calibration_check_is_compiler_free`: validation runs on a temporary
   root without a build tree/compilation database while `subprocess.run` is
   patched to fail if called; synthetic duplicate sample entries and a
   sample/artifact row mismatch are rejected through the same helpers. Bound by
   `# @scenario quality/header-cost#Calibration check stays compiler-free`.

Registered CTest `nexigen_measurement_calibration_test` in
`tests/CMakeLists.txt` inside `if(NEXIGEN_COMPLEXITY_PYTHON)` with the matching
Python-absent exit-77 `Skipped` fallback in `else()`. Added the test to
`quality/traceability.tsv` rows `quality/header-cost` and
`quality/definition-of-done` and updated their notes.

Spec delta `quality/header-cost` adds
`Requirement: Measurement samples are calibrated to the repository` with the
three scenarios above and no change to the existing ADR 0060 requirement. After
this change archives on top of the already-archived
`test-cycle-critical-path` facts, the scenario map moves from 1 054 / 4 368 =
24.13 % to **1 057 / 4 371 = 24.18 %** bound (the three new scenarios are
annotated; floor 23.92 unchanged, residual 3 314). Before archive,
`gen_scenario_map.py` validates the annotations provisionally against the
active delta spec (ADR 0080) and does not count them until the merge.

### D3. Recalibrated measurements

- **Header cost:** ran
  `python3 cmake/measure_header_cost.py --build-dir build-release-com --runs 5 --warmup 1 --output quality/header-cost.tsv`
  sequentially on a quiet host (47 headers, protocol v1, 1 warmup + 5 measured
  rounds = 282 standalone `-fsyntax-only` compiles, 2 min 27 s). The committed
  artifact keeps the same 47-header order/sample and date 2026-12-22:
  - max median **1 305.0 ms**, max p95/max **1 328.6 ms** on
    `app/detail/application_impl_definitions.hpp`;
  - per-row spread range **1.4 %–17.1 %**, worst spread **17.1 %** on
    `chrono/timestamp.hpp` (next: `hw/can/com/virtual_can_driver.hpp` 15.8 %,
    `runtime/thread_management.hpp` 14.2 %, `synchro/detail/sync_runner_impl.hpp`
    12.9 %, `core/result.hpp` 12.6 %);
  - unchanged-control median drift against the wave-5 artifact (2026-12-20):
    46 of 47 headers moved **−9.2 % … −1.0 %**, all within the ADR 0060 15 %
    bound. One header, `synchro/sync_generator.hpp`, moved **+47.0 %**
    (490.4 → 721.0 ms); that file is not unchanged since the old artifact: ADR
    0075 (`shrink-module-namespace-exceptions`, commit 18537ac8) replaced its
    forward declarations with `com/pubsub/node.hpp` and `metrics/meter.hpp`
    includes before this change. A first run showed the same +45.9 % on that
    header and was re-run; the committed second run has the lower max median
    and worst spread.
  - ADR 0060 verdict: against the old wave-5 artifact the literal
    unchanged-control comparison is **inconclusive** because
    `synchro/sync_generator.hpp` exceeds 15 % (known code change, not host
    noise) and the worst spread is 17.1 %; the fresh 47-row artifact is now the
    recorded baseline for ADR 0079/wave-6 corroboration and is not used to
    decide any budget (graph metrics remain authoritative).
- **Incremental p95:** ran
  `python3 cmake/measure_build_budget.py --build-dir build-tidy --samples 5 --warmup 1`
  (Clang 21.1.8 Debug COM `build-tidy`, `-ftime-trace`, 12.6 s). All five fixed
  TUs were found with no missing-path warnings; per-TU first/committed run:
  `src/exec/control/execution_dependency.cpp` 5 samples, median 364.3 ms,
  spread 1.0 %; `src/chrono/adjtimex_status.cpp` 5 samples, median 651.6 ms,
  spread 3.4 %; `src/core/log_level_json.cpp` 5 samples, median 162.2 ms,
  spread 3.6 %; `src/metrics/prometheus_render.cpp` 5 samples, median 95.8 ms,
  spread 3.4 %; `src/hub/discovery.cpp` 5 samples, median 667.0 ms, spread
  1.9 %. Aggregate **p95 669.3 ms over 25 measured durations** (previous
  report-only value 727.0 ms; 15 → 25 measured durations and 20 → 30 total
  compiles with all five TUs present). Only the report-only
  `incremental_p95_ms` row in `quality/build-budget.tsv` changed
  (`727.0 → 669.3`); all enforced rows/targets/dates/ADRs are byte-identical.
  All five spreads are <3.6 %, so the quiet-run timing is stable; it remains
  report-only corroborating evidence.

### D4. Rejected alternatives

- Leaving the two stale sample paths and accepting three-TU measurements or
  warnings on every canonical run.
- Making missing sample paths fail the build or turning the calibration check
  into a build-tree/compiler requirement; partial build trees still warn/skip
  and the calibration test stays compiler-free.
- Adding timing/spread thresholds, changing `release_bar.py` hard-bound or
  recorded-median comparison, or making timing a pre-commit gate.
- Changing the fixed sample composition beyond repairing the two moved paths,
  adding a third-party dependency, or dropping/renumbering header-cost rows.
- Silently accepting sample/artifact drift or duplicate entries.

## Consequences

- Fresh calibrated baselines are committed for the 47-header sample and the
  five-TU incremental p95; `quality/build-budget.tsv` enforced rows, JSON-free
  list, closure budgets, exclusions and ratchet floors are unchanged.
- Future drift in `SAMPLE`, `cmake/header-cost-sample.txt` or the header-cost
  artifact fails the compiler-free calibration test; the release-bar header
  cost and incremental p95 stay report-only corroboration under ADR 0060.
- No production `include/`, `src/`, `tools/`, target, link, support-header or
  public-surface change; no new enum/struct/class, so no
  `to_string()`/formatter/JSON mandate scenarios apply; no Doxygen or Mermaid
  changes are required (generated facts regions are refreshed only).
- After archive facts (given the already-archived `test-cycle-critical-path`
  baseline 1 530 requirements / 4 368 scenarios / 77 ADRs / 361 archived
  changes): capabilities 198, requirements **1 530 → 1 531**, scenarios
  **4 368 → 4 371**, ADRs **77 → 78**, archived changes **361 → 362**;
  modules 19, headers 608 (556 public + 52 detail), `source_cpp` 249, CLI
  tools 20 unchanged. `compile-surface-wave6` remains active with its
  expected-facts manually rebased to this post-archive baseline; this archive
  amends predecessors' expected-facts and vice versa when later changes land.
