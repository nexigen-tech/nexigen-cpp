# Tasks

Run heavy builds/tests/coverage/matrix sequentially with `-j 64`; never run two
heavy jobs concurrently (AGENTS.md). Tooling, tests, quality records and docs
only: no production `include/`/`src/`/`tools/`/`examples/*.cpp`/`benchmarks/`
changes, no test removal/relaxation, no coverage floor/exclusion/compile-budget/
ratchet changes, no retries/quarantine/timeout inflation, and no timing gate.
ADR 0080 is reserved for this change.

## 0. Baseline and rebase

- [x] 0.1 Confirm the active-tree baseline facts: 19 modules, 608 headers
  (556 public + 52 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 527 requirements, 4 360 scenarios, 76 ADRs, 360 archived changes. Note the
  sibling active changes `compile-measurement-calibration` (ADR 0078, +1
  requirement, +3 scenarios) and `compile-surface-wave6` (ADR 0079, no spec
  delta). When either archives first, rebase `expected-facts.tsv` `before`
  values; keep `after` at 1 531 requirements / 4 371 scenarios / 79 ADRs /
  363 archived changes. Stop if overlapping dirty files block the change.
- [x] 0.2 Record baseline sequential timings without editing: matrix summary
  `wall_s` (108/191/108/222/165/278/139/249 = 1 460 s) and CTest real
  (107.5/190.5/107.4/183.7/134.6/220.1/118.0/215.1 s); coverage CTest
  (183.49/283.11 s); `scripts/run-quality-gates.sh` 11.6 s and top-gate table;
  `nexigen_architecture_facts_integration_test` 47–50 s per cell;
  `validate.sh --tier ci` ~551 s with 35 s failing PATH `clang-tidy` 21 on
  `build-verify` GCC PCH (399 881 warnings / 64 errors); incremental build
  `.ninja_log` numbers (Debug 13.5 s, Release 10.6 s, ASan 20.5 s, TSan
  29.3 s). Do not commit generated logs.

## 1. Scheduling intent, allowlist and policy gate

- [x] 1.1 Add `cmake/TestScheduling.cmake` with
  `nexigen_test_mutual_exclusion(...)` (`RESOURCE_LOCK "nexigen-heavy-com"`)
  and `nexigen_test_exclusive(...)` (`RESOURCE_LOCK` + `RUN_SERIAL TRUE`);
  include it from the top-level `CMakeLists.txt` after module path setup.
  Replace the direct `RUN_SERIAL TRUE` property in `examples/CMakeLists.txt`
  with `nexigen_test_mutual_exclusion(${name})`, keeping `TIMEOUT`, `LABELS`,
  `WORKING_DIRECTORY` and `NEXIGEN_RUN_DIR` unchanged.
- [x] 1.2 Audit all direct `RUN_SERIAL TRUE` assignments in
  `tests/CMakeLists.txt` (27 lines; 32 configured non-COM / 79 COM tests) and
  classify each by test source assertions: exclusive for timing/latency/
  affinity/measurement contracts (starting candidates `nexigen_logging_tests`,
  `nexigen_metrics_tests`, `nexigen_tracing_tests`,
  `nexigen_diagnostics_tests`, `nexigen_app_tests`,
  `nexigen_com_latency_tests`, `nexigen_exec_time_budgets_com_tests`,
  `nexigen_tracing_com_tests`; verify each, add/remove with reason), mutual
  exclusion for functional e2e/smoke/tool/CLI/example/process tests. Replace
  assignments with helper calls; keep existing timeouts/labels; no test names,
  counts, assertions or named skips change. Add
  `quality/run-serial-allowlist.tsv` (`# test<TAB>reason`) with the audited
  exclusive set and reasons.
- [x] 1.3 Add compiler-free `cmake/check_test_scheduling.py` (`--root`,
  `--self-test`) per design D1: strict allowlist parsing (duplicate/missing
  reason/malformed fail), raw `RUN_SERIAL` allowed only in
  `cmake/TestScheduling.cmake`, `nexigen_test_exclusive(...)` names equal
  allowlist exactly (unlisted/stale fail naming test/file), all allowlisted
  tests registered via `add_test(NAME ...)`, helper properties still include
  `nexigen-heavy-com`. Add fixture test
  `tests/quality/test_scheduling_policy_test.py` with the three R1
  `# @scenario quality/definition-of-done#...` annotations; register CTest
  `nexigen_test_scheduling_gate` / `nexigen_test_scheduling_gate_selftest`
  (and Python-absent exit-77 fallbacks) in `tests/CMakeLists.txt`; wire
  `check_test_scheduling` into the static gate manifest (task 2).
- [x] 1.4 After D1 removals, measure Debug COM-free and COM CTest wall with
  `-j 64`; expected ≈59 s / ≈140 s before D2/D3 (from 107.5/190.5 s). Then
  audit lock necessity: try removing/narrowing `nexigen-heavy-com` for
  workspace-isolated examples first under at least three repeated `-j 64`
  runs in both Debug trees; accept only with all runs green, otherwise keep
  the lock and record the residual floor in ADR 0080. Never drop exclusivity
  from timing tests.

## 2. Bounded-parallel static gate runner

- [x] 2.1 Add stdlib-only `cmake/quality_gate_runner.py` implementing the
  existing 27 checks as one manifest (24 gate scripts, `json_free_cycles`,
  `scenario_map`, `check_json_field_vocabulary --root .`) plus the new
  scheduling gate from task 1.3; put `check_architecture_docs` first, keep all
  other commands/thresholds/order. Bounded workers default
  `min(4, max(1, cpu_count))`, `--jobs N`/`NEXIGEN_GATE_JOBS`, invalid value
  exit 2; merged captured output reported in deterministic manifest order;
  first failing gate in manifest order decides exit and prints diagnostics;
  cancel not-needed pending work after verdict failure. No compiler/build tree
  required.
- [x] 2.2 Rewrite `scripts/run-quality-gates.sh` to keep early
  `SKIP_QUALITY_GATES=1` message, `python3` presence check and `--format-staged`
  clang-format handling, then delegate the manifest to
  `cmake/quality_gate_runner.py`. Keep `quality gates: <gate>` lines (including
  `quality gates: check_architecture_docs`) and `quality gates: green` in the
  output; update `tests/quality/json_free_gate_test.py` if the wiring assertion
  must inspect the orchestrator manifest instead of shell text.
- [x] 2.3 Reorder `scripts/validate.sh`'s static phase so `timed
  architecture_docs` runs first (keep `timed` logs/filenames, sequential
  static phase and `gate_filtered` baseline-dirt handling unchanged); update
  the header comment fail-fast description. Confirm
  `tests/quality/validate_script_test.py` and
  `tests/quality/architecture_facts_integration_test.py` expectations still
  pass.
- [x] 2.4 Add `tests/quality/quality_gate_runner_test.py` (compiler-free
  stub-gate fixture for every manifest entry) covering: all gates execute once
  and failure sets non-zero with diagnostics; deterministic output order and
  first-manifest-failure selection when completions reorder and two gates fail;
  `SKIP_QUALITY_GATES=1`, `--format-staged`, invalid jobs and
  Python-stdlib-only/no-build-tree constraints. Annotate the three R2
  `# @scenario quality/definition-of-done#...` annotations. Register CTest
  `nexigen_quality_gate_runner_test` with Python-absent exit-77 fallback.
  Measure `scripts/run-quality-gates.sh` before/after (target ≤4.5 s from
  11.6 s).

## 3. Integration fixture and CI-tier analyzer cleanup

- [x] 3.1 Optimize `tests/quality/architecture_facts_integration_test.py` per
  design D3: remove `init_git()` from scenarios that never use git; reduce
  redundant full-tree copies via a reusable pristine fixture/template while
  keeping all seven scenarios, mutations isolated per test and every real
  entrypoint assertion (shared runner, CTest gate, `validate.sh`,
  active/archived facts/amendments, pre-commit hook) unchanged; no test-only
  bypass in the gate runner. Measure direct and matrix CTest time (target
  ≤15 s from 47–50 s).
- [x] 3.2 Remove the `clang-tidy -p build-verify` stage from
  `scripts/validate.sh --tier ci`; update the header comment and print one
  guidance line that clang-tidy belongs to `--tier tidy`. Keep `--tier tidy`
  using `cmake/check_tidy.py`, `build-tidy`, `--jobs`, and
  `NEXIGEN_CLANG_TIDY` forwarding with version/PCH checks unchanged; keep ci
  tier's sequential Debug/Release/ASan/TSan order, `-j 64` and missing-tree
  failure contract.
- [x] 3.3 Extend `tests/quality/validate_script_test.py`: tracked changed
  `src/core/changed.cpp` + failing/recording stub `clang-tidy` on PATH for
  `--tier ci` (assert no invocation, green validation and guidance line);
  `--tier tidy` fixture with stub `cmake`/`ctest` and recording stub
  `python3` (assert `check_tidy.py --self-test` and analysis with
  `--build-dir build-tidy --scope all --jobs 64` and forwarded
  `NEXIGEN_CLANG_TIDY`); keep all existing sequential/default-64/missing-tree
  tests. Annotate the two R3 `# @scenario quality/definition-of-done#...`
  annotations.

## 4. Spec, ADR, budgets and docs

- [x] 4.1 Add
  `openspec/changes/test-cycle-critical-path/specs/quality/definition-of-done/spec.md`
  with the three ADDED requirements and eight scenarios (task artifact
  already authored; verify `openspec validate test-cycle-critical-path
  --strict`).
- [x] 4.2 Add `docs/adr/0080-test-cycle-critical-path.md` (Accepted,
  2026-12-21) with measured baseline, root-cause decomposition, D1–D4
  decisions, rejected alternatives (test removal/skip, retries/quarantine,
  timeout inflation, weakening latency/coverage gates, parallel heavy tiers,
  timing gate, keeping broken clang-tidy, blanket lock removal without soak),
  before/after numbers and residual floors.
- [x] 4.3 After final remeasure, update `quality/test-cycle-budget.tsv`:
  every ceiling = `ceil(new_measured × 1.15)` (matrix `wall_s`; coverage CTest
  real) and adr column `0080-test-cycle-critical-path.md`; keep report-only
  semantics and run `python3 cmake/report_test_cycle.py --root .` + `--self-test`.
- [x] 4.4 Update `docs/agents/quality-gates.md`: add the local change-cycle /
  inner-loop section (targeted `cmake --build build-verify --target
  nexigen_<module>_tests -j 64`, `ctest --test-dir build-verify -j 64 -R
  '^nexigen_<module>_tests$' --output-on-failure` or direct binary,
  `validate.sh --tier module`, when to use ci/tidy/coverage/matrix, no
  concurrent heavy tiers), scheduling helpers/allowlist/gate, parallel gate
  runner jobs/order, ci tier no clang-tidy, updated budget table and counts.
  Update `quality/traceability.tsv` (`quality/definition-of-done` tests/note),
  `docs/agents/architecture-rules.md` Refinement log, and `CHANGELOG.md`.
- [x] 4.5 No production headers are modified: confirm no Doxygen `/// @brief`
  updates are needed in `include/`; confirm no architecture/Mermaid diagram
  change is required. After archive refresh generated facts regions only via
  `python3 cmake/check_architecture_docs.py --root . --write` (twice, second
  clean) and regenerate paired Russian `.doc` only if Russian docs changed.

## 5. Verification, full matrix and archive

- [x] 5.1 Run targeted/static checks sequentially: `openspec validate
  test-cycle-critical-path --strict`; `python3
  cmake/check_test_scheduling.py --self-test` and `--root .`; new
  `tests/quality/{test_scheduling_policy_test,quality_gate_runner_test,architecture_facts_integration_test,validate_script_test,json_free_gate_test}.py`;
  `python3 cmake/check_architecture_docs.py --root .`; `python3
  cmake/check_docs_links.py --root .`; `python3 cmake/check_vocabulary.py
  --root .`; `python3 cmake/check_traceability.py --root .`; `python3
  cmake/check_complexity.py --threshold 15`; `python3
  cmake/gen_scenario_map.py --self-test`; `python3
  cmake/report_test_cycle.py --self-test`; `scripts/run-quality-gates.sh`
  timed before/after.
- [x] 5.2 Compile and pass 100% of unit tests under Debug, Release
  (`-O3 -march=native -flto` with strict latency tests), TSan
  (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`) through
  the canonical eight-cell sequential `scripts/run-test-matrix.sh -j 64`
  (COM/COM-free), plus repeated `-j 64` runs of Debug COM and COM-free to
  prove scheduling changes flake-free; confirm unchanged test names/counts,
  existing named skips only, no retries/quarantine, no production diff.
- [x] 5.3 Run canonical `scripts/validate.sh --tier ci --j 64`, both coverage
  tiers sequentially with `-j 64`, and record stage/CTest/budget before/after
  in ADR 0080 and `CHANGELOG.md`; verify `report_test_cycle.py --root .`
  prints new budgets with warnings only. Do not commit generated logs/reports.
- [x] 5.4 Inspect `git diff --name-status` for planned files only. Run
  `graphify update .`. Archive the change (merging the spec delta into
  `openspec/specs/quality/definition-of-done/spec.md`), run `python3
  cmake/gen_scenario_map.py --check` (expect ~1 057 bound / 4 371 scenarios =
  24.18 %, floor 23.92 unchanged, residual 3 314; all eight new scenarios
  annotated), `python3 cmake/check_architecture_docs.py --root . --write`
  twice (second clean), verify facts: modules 19, headers 608 (556+52),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements
  1 527 → 1 531, scenarios 4 360 → 4 371, ADRs 76 → 79, archived changes
  360 → 363 (rebased if sibling archive order differs). Run
  `--check-change-facts` on the new archive and predecessors with
  `expected-facts.tsv`; append same-commit amendments if their after-values
  drift. Run `scripts/run-quality-gates.sh` and `openspec validate --archived
  --strict`; confirm `openspec list` empty and `git status` clean after commit.

## Archive close-out (2026-12-22)

- Archived before the sibling active changes `compile-measurement-calibration`
  (ADR 0078) and `compile-surface-wave6` (ADR 0079) per explicit decision;
  their `expected-facts.tsv` were manually rebased to this archive baseline
  (1 530 requirements, 4 368 scenarios, 77 ADRs, 361 archived changes; their
  chained after-values are 1 531/4 371/78/362 and 1 531/4 371/79/363), and all
  29 predecessor archives with expected-facts received same-commit amendment
  lines for the new actual values (`requirements: 1530`, `scenarios: 4368`,
  `adrs: 77`, `archived_changes: 361`). Scenario map updated to 1 054 / 4 368
  = 24.13 % bound (floor 23.92 unchanged, residual 3 314); generated facts
  regions refreshed twice and the paired Russian `.doc` regenerated. Two
  sibling changes remain active by design, so `openspec list` intentionally
  shows them until they close out; `git status` is not committed in this
  session (no commit requested).

Successor fact corrections and their evidence are recorded in `amendment.md`.
