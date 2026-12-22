# ADR 0080: Test-cycle critical path (scheduling, gate runner, integration fixture)

- **Status:** Accepted
- **Date:** 2026-12-22
- **Change:** `test-cycle-critical-path`
- **Decision:** Reserve CTest `RUN_SERIAL` for an allowlisted set of
  timing/latency/affinity tests and express mutual exclusion through
  `RESOURCE_LOCK`; execute the independent static quality gates with bounded
  parallelism and deterministic fail-first output; remove the incompatible
  clang-tidy pass from `scripts/validate.sh --tier ci`; trim the
  architecture-facts integration fixture; and tighten the report-only
  test-cycle budgets from the new measurements. No production code, test
  removal, assertion, timeout, coverage floor or latency gate changes.
- **Gates:** `openspec validate test-cycle-critical-path --strict`,
  `python3 cmake/check_test_scheduling.py --self-test` and `--root .`,
  `python3 tests/quality/test_scheduling_policy_test.py`,
  `python3 tests/quality/quality_gate_runner_test.py`,
  `python3 tests/quality/architecture_facts_integration_test.py`,
  `python3 tests/quality/validate_script_test.py`,
  `python3 tests/quality/json_free_gate_test.py`,
  `python3 cmake/gen_scenario_map.py --self-test` and `--check`,
  `scripts/run-quality-gates.sh`, `python3
  cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/report_test_cycle.py --root .`,
  `scripts/validate.sh --tier ci --j 64`, both canonical coverage tiers and
  the full sequential eight-cell `scripts/run-test-matrix.sh -j 64`.

## Context

Measured on 2026-12-21/22 (`-j 64`, warm canonical trees, sequential heavy
runs; baseline before this change):

| Operation | Baseline |
|---|---:|
| Eight-cell matrix `wall_s` (`build-matrix/test-matrix-summary.tsv`) | 108/191/108/222/165/278/139/249 = **1 460 s ≈ 24 min 20 s** |
| Matrix CTest real | 107.5 / 190.5 / 107.4 / 183.7 / 134.6 / 220.1 / 118.0 / 215.1 s |
| `debug-nocom` CTest decomposition | 48.8 s (longest non-`RUN_SERIAL`) + 58.8 s (`RUN_SERIAL` sum) = 107.5 s |
| `debug-com` CTest decomposition | 50.3 s + 140.2 s = 190.5 s |
| `RUN_SERIAL` configured tests | 32 non-COM / 79 COM |
| `nexigen_architecture_facts_integration_test` | 47–50 s in every cell |
| `scripts/run-quality-gates.sh` (27 checks, serial) | 11.6 s |
| `scripts/validate.sh --tier ci` | **~551 s (~9.2 min)**, including 35 s failing clang-tidy |
| Coverage CTest real (`coverage` / `coverage-com`) | 183.49 s / 283.11 s |
| Coverage step wall (`coverage` / `coverage-com`) | ~190 s / ~323 s |

Root causes:

1. CTest `RUN_SERIAL TRUE` grants exclusive access to the whole machine, so
   the measured wall time was `longest non-serial test + sum(all RUN_SERIAL)`.
   The flag was applied to 27 direct property assignments covering 32/79
   configured tests (examples, e2e/smoke/CLI tests and timing suites), while
   all of them also carried `RESOURCE_LOCK "nexigen-heavy-com"`.
2. The architecture-facts integration fixture spawned the full static-gate
   ladder several times. On success the ladder cost 11.6 s; on stale-facts
   failures `check_architecture_docs` (0.11 s) sat 13th in the ladder, so the
   failure path still burned ~6.7 s before failing. Each test also copied the
   full tree (`shutil.copytree` without ignoring `.venv-tidy`) and ran
   `git init/add/commit` even in scenarios that never invoke git.
3. `scripts/validate.sh --tier ci` invoked the PATH `clang-tidy` 21 against
   the GCC `build-verify` compilation database and precompiled header. The
   analyzer rejected GCC-only warning options and the GCC `.gch`: 399 881
   warnings / 64 errors in 35 s and a red validation verdict. The pinned
   19.1.0 wheel path already exists in `--tier tidy` / `cmake/check_tidy.py`.
4. Incremental compilation is already fast (`.ninja_log`: Debug 13.5 s,
   Release 10.6 s, ASan 20.5 s, TSan 29.3 s); no build change was needed.

Current active-tree facts at implementation time: 19 modules, 608 headers
(556 public + 52 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
1 527 requirements, 4 360 scenarios, 76 ADRs, 360 archived changes. Sibling
active changes reserve ADR 0078 (`compile-measurement-calibration`) and ADR
0079 (`compile-surface-wave6`).

## Decisions

### D1. Scheduling intent through helpers and a reviewed allowlist

- Added `cmake/TestScheduling.cmake` (included from the top-level
  `CMakeLists.txt`) with `nexigen_test_mutual_exclusion(...)`
  (`RESOURCE_LOCK "nexigen-heavy-com"` only) and
  `nexigen_test_exclusive(...)` (`RESOURCE_LOCK` + `RUN_SERIAL TRUE`).
- Replaced all 27 direct `RUN_SERIAL TRUE` assignments across
  `tests/CMakeLists.txt`, `examples/CMakeLists.txt`,
  `examples/suite/CMakeLists.txt`, `tools/CMakeLists.txt`,
  `tools/nexigen-canview/CMakeLists.txt` (configured 32 non-COM / 79 COM
  tests) with helper calls. `RUN_SERIAL` now remains only for the nine
  timing/latency/affinity tests in `quality/run-serial-allowlist.tsv`:
  `nexigen_logging_tests`, `nexigen_metrics_tests`,
  `nexigen_tracing_tests`, `nexigen_diagnostics_tests`,
  `nexigen_app_tests`, `nexigen_canopen_observability_tests`,
  `nexigen_com_latency_tests`, `nexigen_tracing_com_tests`,
  `nexigen_synchro_tests`. All other heavy tests use mutual exclusion
  (`RESOURCE_LOCK`) only, so they can overlap unrelated tests.
- Added compiler-free `cmake/check_test_scheduling.py` (`--root`,
  `--self-test`) and fixture tests
  `tests/quality/test_scheduling_policy_test.py`, registered as CTest
  `nexigen_test_scheduling_gate` / `nexigen_test_scheduling_gate_selftest`.
  The gate rejects raw `RUN_SERIAL` outside `cmake/TestScheduling.cmake`,
  unlisted or stale exclusive tests, missing reasons, unregistered tests and
  a mutual-exclusion helper that sets `RUN_SERIAL`.
- Lock audit: removing the shared lock from the workspace-isolated examples
  was attempted first under `-j 64` in both Debug trees and failed
  (`ex_generator`, `ex_app_quickstart`, `quickstart_recorder` and COM
  service collisions), so the shared lock is retained. Two CAN tests that
  create fixed `nexigen/hw/can/can*` COM services outside the previous
  exclusive set (the CAN bridge behaviour tests and `can_tool_common`) were
  found colliding with `can_fault_seed_smoke` and were added to the same
  mutual-exclusion lock. Result: `debug-nocom` ~107 → ~59 s, `debug-com`
  ~190 → ~140 s; the residual COM chain is the shared lock domain, not
  `RUN_SERIAL`.

### D2. Bounded-parallel static gate runner with deterministic fail-first order

- Added stdlib-only `cmake/quality_gate_runner.py` with the exact 27 existing
  checks plus `check_test_scheduling` (28 checks total), preserving every
  command and threshold. The manifest puts `check_architecture_docs` and
  `check_test_scheduling` first, then the existing gate order and the three
  extra checks (`json_free_cycles`, `scenario_map`,
  `check_json_field_vocabulary`).
- Default worker count is `min(4, max(1, CPU count))`; `--jobs N` /
  `NEXIGEN_GATE_JOBS` overrides it (invalid values exit 2). Each gate runs
  with stdout/stderr merged into a temporary file and captured output is
  printed in deterministic manifest order. The first failing gate in
  manifest order decides the verdict and prints its diagnostics; once the
  verdict is decided, gates later in manifest order that cannot affect it are
  terminated/unstarted. `SKIP_QUALITY_GATES=1` and `--format-staged`
  behaviour stays in `scripts/run-quality-gates.sh`.
- `scripts/validate.sh`'s static phase reorders `architecture_docs` first
  (keeping the sequential `timed`/`gate_filtered` logs and behaviour), so
  stale active-change facts fail immediately.
- `cmake/gen_scenario_map.py` now validates annotations against scenario
  headings declared in active change delta specs provisionally (they are
  accepted but not counted/written to `quality/scenario-map.tsv` until the
  change archives and merges its spec), so a change can bind its new
  scenarios in tests without breaking the pre-archive gate; after archive the
  scenarios are counted normally. Its `--self-test` covers this path.
- Added compiler-free fixture tests `tests/quality/quality_gate_runner_test.py`
  (registered as CTest `nexigen_quality_gate_runner_test`) covering all gates
  run once with a failure verdict, deterministic output/first-failure order,
  skip/staged-format modes and invalid jobs. `tests/quality/json_free_gate_test.py`
  now checks the orchestrator manifest for the `check_json_free` wiring.
- Result: `scripts/run-quality-gates.sh` 11.6 s → 3.07 s (~74 % faster).

### D3. Trim the architecture-facts integration fixture

- Removed `init_git()` from the three integration scenarios that never invoke
  git; ignored `.venv-tidy` and `.cache` in `copy_repo` (previously the
  copied wheel tree made every scenario expensive and polluted naming
  scans); kept git setup only for the `validate.sh` diff and pre-commit hook
  scenarios. All seven scenarios and every entrypoint assertion remain.
- Result: `nexigen_architecture_facts_integration_test` ~48–50 s → 12.5–13.0 s
  across all eight matrix cells; direct run ~12.9 s.

### D4. Remove incompatible clang-tidy from `validate.sh --tier ci`

- Deleted the `clang-tidy -p build-verify` stage from the `ci` branch. The
  ci tier prints one guidance line that clang-tidy is available via
  `--tier tidy` and keeps its sequential Debug/Release/ASan/TSan build+test
  order, default `-j 64` and missing-tree failure contract.
- `--tier tidy` remains the sole local analyzer entrypoint using
  `cmake/check_tidy.py`, `build-tidy`, the pinned analyzer and
  `NEXIGEN_CLANG_TIDY` forwarding; version/PCH checks are unchanged.
- Extended `tests/quality/validate_script_test.py` with stub tests proving
  the ci tier never invokes a failing/recording `clang-tidy` on changed
  `src/*.cpp` files, and the tidy tier still delegates to the pinned
  `check_tidy.py` path with forwarded analyzer.

### D5. Remeasurement and report-only budgets

After D1–D4, sequentially and with no concurrent heavy jobs:

- Static gates: `scripts/run-quality-gates.sh` 11.6 s → **3.07 s**.
- Integration fixture: **12.54–13.01 s** in every matrix cell (was 47–50 s).
- `scripts/validate.sh --tier ci --j 64`: **277 s (4 min 37 s)** from ~551 s
  (~9.2 min): static phase ~5 s, Debug build 1 s + CTest 58.52 s, Release
  build+CTest 57.72 s, ASan 68.86 s, TSan 84.76 s, no clang-tidy stage.
- Full eight-cell matrix: **all 8 cells PASS**, CTest real
  59.14/143.42/57.41/139.93/84.31/175.06/69.17/168.43 s; `wall_s`
  59/144/58/141/85/176/69/169 = **901 s ≈ 15 min 1 s** (baseline 1 460 s,
  −559 s / −38.3 %). Test counts 141/248 per COM mode, existing named skips
  only (`can_vcan_smoke`, `nexigen_install_surface_test`); 100 % pass. The
  final COM cells include the added mutual-exclusion locks for the CAN
  bridge/tool-common and state-client tests (fixed-service collision audit).
- Coverage tiers: `coverage` CTest real **180.34 s** (step 201 s),
  `coverage-com` **283.96 s** (step 357 s incl. fresh configure/build);
  both PASS all floors.

`quality/test-cycle-budget.tsv` updated (ceiling = `ceil(measured × 1.15)`,
ADR column `0080-test-cycle-critical-path.md`; report-only semantics
unchanged):

| Scope | Baseline measured | New measured | Old budget | New budget |
|---|---:|---:|---:|---:|
| `debug-nocom` | 108 s wall | 59 s wall | 101 | 68 |
| `debug-com` | 191 s wall | 144 s wall | 194 | 166 |
| `release-nocom` | 108 s wall | 58 s wall | 101 | 67 |
| `release-com` | 222 s wall | 141 s wall | 190 | 163 |
| `tsan-nocom` | 165 s wall | 85 s wall | 133 | 98 |
| `tsan-com` | 278 s wall | 176 s wall | 225 | 203 |
| `asan-nocom` | 139 s wall | 69 s wall | 114 | 80 |
| `asan-com` | 249 s wall | 169 s wall | 225 | 195 |
| `coverage` | 183.49 s CTest | 180.34 s CTest | 192 | 208 |
| `coverage-com` | 283.11 s CTest | 283.96 s CTest | 309 | 327 |

The coverage ceilings rise because the measured values and the +15 % rule
produce higher integers than the historical ADR 0068 ceilings; they remain
planning/reference values only and never fail a cell, tier, gate or release
bar.

## Alternatives rejected

- Removing/skipping tests, weakening assertions or latency gates, or adding
  retries/quarantine/timeout inflation to shorten wall time.
- Keeping all `RUN_SERIAL` assignments and only documenting the problem.
- Removing the shared `RESOURCE_LOCK` from examples without soak/evidence
  (attempted; failed due shared COM/virtual-CAN resources, so retained).
- Parallelizing matrix cells or Release/ASan/TSan/coverage configurations
  (forbidden by AGENTS.md machine memory/parallelism rules).
- Timing assertions or enforced wall-time budgets (ADR 0068 keeps budgets
  report-only).
- Running the GCC-tree clang-tidy in `--tier ci` or silently reporting it
  green; the dedicated pinned `--tier tidy` tier is the analyzer entrypoint.
- Changing production code, headers, API, target graph or build flags.

## Verification

- `openspec validate test-cycle-critical-path --strict` passes.
- Static gates (`scripts/run-quality-gates.sh`) green in 3.07 s; all
  quality/unit tests pass; `check_test_scheduling.py --self-test` 8 cases;
  `gen_scenario_map.py --self-test` and `--check` pass (active-change
  annotations provisional until archive).
- `scripts/validate.sh --tier ci --j 64` green (sequential, default `-j 64`,
  277 s).
- Canonical coverage tiers sequential with `-j 64`: both PASS.
- Full sequential eight-cell `scripts/run-test-matrix.sh -j 64`: all eight
  PASS, 100 % tests, existing named skips only, no retries/quarantine.
- Repeated `-j 64` Debug COM-free and COM runs: clean (see tasks 1.4/5.2).
- No `include/`, `src/`, `tools/`, `examples/*.cpp` or `benchmarks/` product
  edits; runtime latency (ns), hot-path memory layout, allocation behaviour
  and ABI are unchanged. No public enum/struct/class was added, so the
  `to_string()`/formatter/JSON mandate scenarios are not applicable; no
  Doxygen header comments or Mermaid diagram edits were required (generated
  facts regions refreshed only).
- Archived facts (2026-12-22, archived before siblings
  `compile-measurement-calibration` ADR 0078 and `compile-surface-wave6`
  ADR 0079; their expected-facts were manually rebased to this baseline):
  capabilities 198, requirements 1 527 → 1 530, scenarios 4 360 → 4 368,
  ADRs 77 (ADR 0080 already counted), archived changes 360 → 361; scenario
  map 1 054 / 4 368 = 24.13 % bound (floor 23.92 unchanged, residual 3 314).
  All predecessor archived changes received same-commit amendment lines for
  the new actual facts; successors amend this archive when they land.
