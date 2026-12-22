# Proposal

## Why

The compile-surface measurement protocol (ADR 0060) is sound, but its committed
inputs drifted from the tree:

- `cmake/measure_build_budget.py` fixes five sample translation units; two paths
  are absent from the repository (`src/exec/execution_dependency.cpp` and
  `src/logging/log_level.cpp`), so the report-only `incremental_p95_ms` covers
  only three TUs and prints skip warnings on every canonical run. The current
  locations are `src/exec/control/execution_dependency.cpp` and
  `src/core/log_level_json.cpp`.
- After `public-surface-and-definitions-shrink` the header-cost sample and
  `quality/header-cost.tsv` hold **47** headers (two removed support headers
  are gone), while the recorded values still come from the 49-header wave-5 run
  whose worst control drift was the now-removed
  `app/detail/application_supervision.hpp`. Wave 5 timing was therefore
  inconclusive and there is no calibrated baseline for the next wave.

This change repairs the sample inputs, adds a compiler-free calibration test so
stale sample paths or sample/artifact drift cannot recur silently, and records
a fresh calibrated baseline for `compile-surface-wave6`. No production header,
source, budget ceiling, ratchet floor or gate threshold changes.

Baseline: after `public-surface-and-definitions-shrink` archives (expected:
76 ADRs, 360 archived changes, 1 527 requirements, 4 360 scenarios, headers
608 total = 556 public + 52 detail, 249 `src/` `.cpp`, 20 CLI tools,
198 capabilities), the current tree has 47 header-cost sample rows and
`quality/build-budget.tsv` `public_headers` 556, `header_ratio` 1.394,
`header_closure_over_50` 4, `incremental_p95_ms` 727.0. While that change is
still active, task 0.1 rebases `expected-facts.tsv` `before` values after it
archives; ADR **0078** is reserved for this change.

## What Changes

- **Repair the fixed incremental build-budget sample**
  (`cmake/measure_build_budget.py`): set `SAMPLE` to five existing translation
  units — `src/exec/control/execution_dependency.cpp`,
  `src/chrono/adjtimex_status.cpp`, `src/core/log_level_json.cpp`,
  `src/metrics/prometheus_render.cpp`, `src/hub/discovery.cpp`. Keep the
  missing-sample warning/skip behavior for partial build trees, the
  warmup/interleaved protocol, the five-column TSV shape and the report-only
  `incremental_p95_ms` semantics; no new gate or threshold.
- **Add a compiler-free calibration test**
  `tests/quality/measurement_calibration_test.py` (registered as CTest
  `nexigen_measurement_calibration_test` with Python-absent `Skipped` fallback):
  - every fixed `SAMPLE` path is unique and exists under the repository root;
  - `cmake/header-cost-sample.txt` parses, every sampled header exists under
    `include/nexigen/`, headers are unique, and the sample header set equals
    the data rows of `quality/header-cost.tsv`;
  - the header-cost artifact has the protocol comment, nine columns, valid
    run counts and finite non-negative timings, without requiring a compiler
    or build tree.
  The three new scenarios are annotated in the test with
  `# @scenario quality/header-cost#...` beside the real assertions; after the
  spec delta merges on archive, `quality/scenario-map.tsv` grows 1 046 → 1 049
  rows and the global share 23.99 % → 24.04 % (1 049 / 4 363; floor 23.92
  unchanged, residual 3 314).
- **Recalibrate committed measurements:**
  - run `measure_header_cost.py --build-dir build-release-com --runs 5
    --warmup 1` on the 47-header sample after `public-surface-and-definitions-shrink`
    and update `quality/header-cost.tsv` with the fresh baseline; record the
    max median/p95/spread and unchanged-control drift in ADR 0078;
  - run `measure_build_budget.py --build-dir build-tidy --samples 5 --warmup 1`
    with all five fixed TUs present and update the report-only
    `incremental_p95_ms` row in `quality/build-budget.tsv`; record per-TU
    medians/spreads and the aggregate p95 in ADR 0078.
  Timing remains corroborating evidence only (ADR 0060); deterministic graph
  metrics remain the acceptance authority and no enforced row is relaxed.
- **Spec delta for `quality/header-cost`:** add requirement
  `Measurement samples are calibrated to the repository` with three scenarios
  (build-budget sample paths exist, header-cost sample matches the recorded
  artifact, calibration check stays compiler-free) — requirements 1 527 →
  1 528, scenarios 4 360 → 4 363 on archive; existing requirements/scenarios
  stay unchanged.
- **Records and docs:** add
  `docs/adr/0078-compile-measurement-calibration.md`; update
  `docs/agents/quality-gates.md` (build-budget/header-cost current values and
  sample-path status, calibration test, scenario counts),
  `quality/traceability.tsv` (new test in `quality/header-cost` and
  `quality/definition-of-done` rows; scenario counts), `CHANGELOG.md`,
  `docs/agents/architecture-rules.md` Refinement log, and generated facts
  regions after archive. No production `include/`, `src/`, `tools/`, CMake
  target, registry, closure budget, coverage exclusion or ratchet change.

## Capabilities

### Modified Capabilities

- **`quality/header-cost`** — adds one requirement and three scenarios for
  repository-calibrated measurement samples; existing requirements/scenarios
  stay unchanged.

## Impact

- **Tooling/tests:** `cmake/measure_build_budget.py` (fixed sample paths only),
  new `tests/quality/measurement_calibration_test.py`,
  `tests/CMakeLists.txt` (two CTest entries + Python-absent fallback).
- **Quality records:** `quality/header-cost.tsv` (47-row recalibrated
  baseline), `quality/build-budget.tsv` (report-only `incremental_p95_ms`),
  `quality/scenario-map.tsv` (+3 bindings after archive),
  `quality/traceability.tsv`.
- **Specs/docs:** `openspec/specs/quality/header-cost/spec.md` via delta,
  `docs/adr/0078-compile-measurement-calibration.md`,
  `docs/agents/quality-gates.md`, `docs/agents/architecture-rules.md`,
  `CHANGELOG.md`, generated facts regions.
- **No production changes:** no `include/`, `src/`, `tools/`, module/target,
  definitions-support, public-surface, closure-budget, coverage or ratchet
  edits; no threshold or hard-bound change.
- **Gates:** `openspec validate compile-measurement-calibration --strict`;
  `python3 tests/quality/measurement_calibration_test.py`;
  `python3 cmake/measure_build_budget.py --self-test`;
  `python3 cmake/measure_header_cost.py --self-test`;
  `python3 cmake/check_architecture_docs.py --root . --check-change-facts`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_ratchet.py --root .`;
  `scripts/run-quality-gates.sh`; `scripts/validate.sh --tier ci --j 64`;
  canonical coverage tiers and full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive (post-public-surface baseline: 76 ADRs /
  360 archived changes, 1 527 requirements, 4 360 scenarios):** modules 19,
  headers 608 (556 public + 52 detail), `source_cpp` 249, CLI tools 20,
  capabilities 198; requirements **1 527 → 1 528**, scenarios **4 360 → 4 363**,
  ADRs **76 → 77**, archived changes **360 → 361**.
