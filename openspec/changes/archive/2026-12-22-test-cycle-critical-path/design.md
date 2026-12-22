# Design

## Context

Measured on 2026-12-21 (`-j 64`, warm canonical trees, sequential heavy runs):

| Artifact / operation | Measured |
|---|---:|
| `scripts/run-quality-gates.sh` (27 checks, serial) | 11.6 s |
| └ `check_complexity` / `check_naming` / `check_layering_review_rules` / `check_docs_links` / `check_public_surface` / `check_result_value` | 3.06 / 1.02 / 1.01 / 1.01 / 0.85 / 0.79 s |
| └ `check_architecture_docs` (currently 13th in ladder) | 0.11 s |
| Incremental build: Debug / Release / ASan / TSan | 13.5 / 10.6 / 20.5 / 29.3 s |
| Full matrix (`build-matrix/test-matrix-summary.tsv`, eight `wall_s`) | 108/191/108/222/165/278/139/249 = **1 460 s ≈ 24 min 20 s** |
| CTest real `debug-nocom` / `debug-com` | 107.5 s = 48.8 s + 58.8 s; 190.5 s = 50.3 s + 140.2 s |
| CTest real `release-nocom` / `release-com` | 107.4 s / 183.7 s |
| CTest real `tsan-nocom` / `tsan-com` | 134.6 s / 220.1 s |
| CTest real `asan-nocom` / `asan-com` | 118.0 s / 215.1 s |
| Coverage CTest real `coverage` / `coverage-com` | 183.5 s / 283.1 s |
| `nexigen_architecture_facts_integration_test` | 47–50 s in every cell |
| `scripts/validate.sh --tier ci` | ~551 s (~9.2 min), including 35 s failing clang-tidy |
| Serialized `RUN_SERIAL` set | 32 tests / 58.8 s non-COM; 79 tests / 140.2 s COM |
| Largest non-serial tests | `nexigen_architecture_facts_integration_test` 48–50 s, `nexigen_app_suite_tests` 29.7 s, `nexigen_hub_tests` 18.8 s, `nexigen_exec_tests` 17.4 s |
| Largest serialized tests (COM) | `nexigen_run_cli_tests` 21.3 s, `ex_app_cli_settings` 15.2 s (intentional `kRunDuration{15}`), `can_fault_seed_smoke` 11.1 s, `nexigen_logging_tests` 8.4 s, `nexigen_logd_cli` 5.2 s, `can_virtual_e2e` 4.8 s, `nexigen_phmd_identity` 4.5 s, `nexigen_recd_smoke` 4.4 s, `nexigen_phmd_safety_loop` 4.3 s |

`quality/test-cycle-budget.tsv` currently reports 6/8 matrix cells `OVER`
(only `debug-com` 191 ≤ 194, `release-nocom` 108 > 101 etc.; coverage tiers
remain within 192/309). The budgets are report-only (ADR 0068) and stay so.

Root causes:

1. `RUN_SERIAL TRUE` is used as if it were mutual exclusion. CTest semantics
   are machine-wide exclusive access, so the scheduler runs non-serial tests
   in parallel, then runs each `RUN_SERIAL` test alone: wall is
   `max(non-serial) + sum(all RUN_SERIAL)`.
2. The longest non-serial test is the architecture-facts integration fixture;
   each scenario copies the tree and spawns the full 27-check gate ladder
   (11.6 s on success, ~6.7 s on stale failures because
   `check_architecture_docs` is 13th).
3. `--tier ci` calls `clang-tidy` 21 from `PATH` with the GCC
   `build-verify/compile_commands.json` and GCC PCH. Clang rejects GCC-only
   warnings and the GCC `.gch` (399 881 warnings / 64 errors in 35 s). The
   pinned 19.1.0 toolchain and PCH stripping exist in `cmake/check_tidy.py`
   for `--tier tidy`.

Current active-change baseline: 19 modules, 608 headers (556 public + 52
detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 527
requirements, 4 360 scenarios, 76 ADRs, 360 archived changes. Sibling active
changes: `compile-measurement-calibration` (ADR 0078, +1 requirement, +3
scenarios) and `compile-surface-wave6` (ADR 0079, no spec delta). ADR **0080**
is reserved for this change.

## Goals / Non-Goals

**Goals:**

- Reduce matrix CTest wall time and the local validation loop by removing
  machine-wide exclusivity from tests that only need mutual exclusion, making
  static gate execution bounded-parallel and fail-first on cheap gates, and
  shrinking the architecture integration fixture's repeated work.
- Remove the incompatible `--tier ci` clang-tidy stage (35 s + false red)
  while preserving the pinned `--tier tidy` analyzer path.
- Keep every test name/count/assertion, named skip, timeout, coverage floor,
  ratchet, latency gate and production behaviour unchanged; no timing assertion
  or enforced wall-time gate is introduced.
- Remeasure and tighten report-only budgets; document the inner loop.

**Non-Goals:**

- No production `include/`, `src/`, `tools/`, `examples/*.cpp`, `benchmarks/`
  edits, no API/ABI/target/link/namespace/support/budget-threshold changes.
- No test removal, skip addition, assertion weakening, retry/quarantine,
  timeout inflation, or relaxation of strict latency gates.
- No parallelization of matrix cells or Release/ASan/TSan/coverage configs;
  heavy tiers stay strictly sequential with `-j 64` (ADR 0068 / AGENTS.md).
- No attempt to cancel running heavy builds; no CI timing gate; no change to
  `cmake/report_test_cycle.py` report-only semantics.
- No new public types/enums/structs/classes, so no `to_string()`/formatter/JSON
  mandate scenarios are required. No Doxygen header edits or Mermaid diagram
  changes are expected; only generated facts regions are refreshed.

## Decisions

### D1. Express test scheduling intent through helpers and an allowlist

- Add `cmake/TestScheduling.cmake` and include it after the module path setup
  in the top-level `CMakeLists.txt`:

  ```cmake
  function(nexigen_test_mutual_exclusion)
      set_tests_properties(${ARGN} PROPERTIES RESOURCE_LOCK "nexigen-heavy-com")
  endfunction()

  function(nexigen_test_exclusive)
      set_tests_properties(${ARGN} PROPERTIES
          RESOURCE_LOCK "nexigen-heavy-com" RUN_SERIAL TRUE)
  endfunction()
  ```

  Tests keep their existing `TIMEOUT`/`LABELS`/`WORKING_DIRECTORY` properties;
  the helpers add only the scheduling properties. `examples/CMakeLists.txt`:
  replace `RESOURCE_LOCK "nexigen-heavy-com" RUN_SERIAL TRUE` with
  `nexigen_test_mutual_exclusion(${name})`. `tests/CMakeLists.txt`: replace
  every direct `RUN_SERIAL TRUE` assignment with either helper according to
  the audit below.

- Classification policy, applied test-by-test to all 27 direct assignments
  (32 configured non-COM / 79 COM tests):
  - **Exclusive (`nexigen_test_exclusive`, kept in allowlist):** the test's
    assertions depend on wall-clock/latency/affinity/CPU isolation, strict
    latency gates, or an exclusive measurement window. Starting candidates:
    `nexigen_logging_tests`, `nexigen_metrics_tests`, `nexigen_tracing_tests`,
    `nexigen_diagnostics_tests`, `nexigen_app_tests`,
    `nexigen_com_latency_tests`, `nexigen_exec_time_budgets_com_tests`,
    `nexigen_tracing_com_tests`; audit each source for timing assertions and
    add/remove with recorded reason. If an assertion bound cannot be shown
    timing-sensitive, mutual exclusion suffices; if in doubt keep exclusive.
  - **Mutually exclusive only:** e2e/smoke/tool/CLI/example tests and
    process/suite tests that share host resources but assert functional
    outcomes (`nexigen_run_cli_tests`, `nexigen_hub_cli_tests`, all examples
    including `ex_app_cli_settings`, CAN/recorder/PHM/chronod smokes,
    `nexigen_synchro_tests`, `nexigen_sm_tests`, `nexigen_suite_control_tests`,
    `nexigen_app_policies_com_tests`, `nexigen_exec_time_budgets_com_tests`
    only if no timing bound, etc.). Keep `RESOURCE_LOCK` initially.
  - After the exclusive set shrinks, measure CTest wall; if the remaining
    shared `nexigen-heavy-com` chain still dominates, audit lock removal for
    workspace-isolated examples first (unique `WORKING_DIRECTORY` and
    `NEXIGEN_RUN_DIR`) under repeated `-j 64` runs in Debug COM/COM-free; only
    remove/narrow a lock with repeated green evidence, otherwise record the
    residual floor in ADR 0080. Never remove `RUN_SERIAL` from a timing test.

- Add `quality/run-serial-allowlist.tsv` with strict header
  `# test<TAB>reason`; each row names an existing registered test and a
  non-empty timing/latency/affinity/measurement reason. Add
  `cmake/check_test_scheduling.py` (stdlib-only, `--root`, `--self-test`):
  - parse allowlist strictly (dupes, missing reason, malformed row fail);
  - scan `tests/CMakeLists.txt`, `examples/CMakeLists.txt` and `cmake/*.cmake`
    for raw `RUN_SERIAL` (allowed only in `cmake/TestScheduling.cmake`);
  - collect `nexigen_test_exclusive(...)` names and require exact equality
    with the allowlist (new unlisted exclusive fails; stale row fails);
  - require every allowlisted test to be registered by `add_test(NAME ...)`
    in `tests/CMakeLists.txt`/tool CMake and every helper lock to remain
    `nexigen-heavy-com`;
  - `--self-test` covers raw assignment, unlisted, stale, duplicate,
    missing-reason and valid fixtures.
  Wire into `scripts/run-quality-gates.sh` (manifest) and CTest
  `nexigen_test_scheduling_gate` + selftest
  `tests/quality/test_scheduling_policy_test.py` (fixture assertions,
  `# @scenario quality/definition-of-done#...` annotations). Update docs table
  and `quality/traceability.tsv`.

Expected effect: with all non-timing `RUN_SERIAL` flags removed (locks kept),
`debug-nocom` wall ≈ `max(lock chain 58.8 s, architecture integration 48.8 s)`
≈ 59 s (saving ~49 s) and `debug-com` ≈ `max(140.2, 50.3)` ≈ 140 s (saving
~50 s) before D2/D3; if safe lock narrowing succeeds, further reduction is
measured and recorded. Across eight cells this alone saves ~6–7 min.

### D2. Bounded-parallel static gate runner with deterministic fail-fast order

- Add `cmake/quality_gate_runner.py` (stdlib only), invoked from
  `scripts/run-quality-gates.sh`. Manifest holds the exact 27 current commands
  in one list: the 24 gate scripts
  (`check_complexity` … `check_rtti_policy`), `json_free_cycles`,
  `scenario_map`, `check_json_field_vocabulary --root .`. Keep the exact
  invocations and thresholds; no gate skipped or added beyond this change's
  new scheduling gate.
- Reorder the manifest so cheap high-signal `check_architecture_docs` (0.11 s)
  is first; order of remaining gates otherwise preserved. `validate.sh`'s
  static phase keeps its sequential per-gate `timed`/`gate_filtered` behaviour
  and file logging but moves `timed architecture_docs` to the front so stale
  change facts fail in ~0.2 s instead of ~6.7 s. Update `docs/agents/quality-gates.md`
  to state the measured fail-fast order; `architecture_facts_integration_test`
  greps still see `quality gates: check_architecture_docs` and the gate
  diagnostics.
- Runner behaviour:
  - default workers `min(4, max(1, os.cpu_count() or 1))`; optional
    `--jobs N` / `NEXIGEN_GATE_JOBS` (invalid values exit 2);
  - launch each gate with stdout+stderr merged (`stderr=STDOUT`) and capture;
    execute gates in bounded pool; once a failure is known to decide the
    verdict (all earlier manifest gates passed), cancel unstarted work and
    terminate not-needed running processes; wait for earlier in-flight results
    to determine the first failure in manifest order;
  - print `quality gates: <name>` and captured output in manifest order; print
    `quality gates: green` only when all pass; exit 1 with the first failing
    gate's output on failure. If multiple failures race, manifest order wins.
  - `scripts/run-quality-gates.sh` keeps `SKIP_QUALITY_GATES=1` early exit
    (same message), `python3` presence check and `--format-staged`
    clang-format handling; it simply invokes the orchestrator for the manifest.
  - Keep `check_json_free` wire visibility: update
    `tests/quality/json_free_gate_test.py` to inspect the orchestrator/manifest
    for `check_json_free` instead of the shell script text (or keep a generated
    manifest file readable by both).
- Add `tests/quality/quality_gate_runner_test.py` (compiler-free fixture root
  with stub gate scripts for every manifest entry):
  - all gates run once, controlled failure yields non-zero with diagnostics;
  - repeated runs with reordered completion still print fixed order and report
    the first manifest failure when two fail;
  - `SKIP_QUALITY_GATES=1`, `--format-staged` and invalid `--jobs` semantics
    preserved; no compiler/build tree used.
  Register CTest `nexigen_quality_gate_runner_test` in `tests/CMakeLists.txt`
  inside `if(NEXIGEN_COMPLEXITY_PYTHON)` with Python-absent exit-77 fallback.
  Annotate the three R2 scenarios in the new test.
  - `cmake/gen_scenario_map.py` validates annotations provisionally against
    scenario headings declared in active change delta specs (accepted for the
    gate, not counted/written to `quality/scenario-map.tsv` until the change
    archives and merges its spec), with a `--self-test` fixture. This keeps
    pre-archive test runs and the integration fixture green while new
    scenarios are bound in tests; post-archive counts are unchanged.
- Expected effect: `run-quality-gates.sh` 11.6 s → ~3.5–4.5 s on a green tree;
  stale architecture facts fail in ~0.2 s. Architecture integration fixture
  drops from ~48–50 s to ≤15 s target (see D3).

### D3. Trim the architecture-facts integration fixture

- `tests/quality/architecture_facts_integration_test.py`:
  - remove `init_git()` from tests that never invoke git commands
    (`test_shared_runner_and_ctest_enforce_archived_change_facts`,
    `test_shared_runner_and_ctest_fail_together`,
    `test_shared_runner_fails_on_active_change_without_expected_facts`);
    keep it only for `validate.sh` diff and pre-commit hook scenarios;
  - reuse a class-level pristine fixture/template where safe and copy only the
    tracked/project directories the gates read (excluding `build*`,
    `graphify-out`, `.opencode`, suite outputs); ensure mutations (stale docs,
    amendment, active change) are per-test and never shared;
  - keep all seven scenarios and their assertions (shared runner, CTest gate,
    `validate.sh`, active/archived change facts/amendments, pre-commit hook);
    no skipping of slow scenarios to make the test pass earlier.
- Do not edit `run-quality-gates.sh` behavior for tests (no test-only bypass);
  the speedup must come from the real runner/fixture improvements.
- Target: `nexigen_architecture_facts_integration_test` ≤15 s (from 47–50 s)
  and Debug/Release/TSan/ASan CTest walls reduced by ≥25 %; record exact new
  per-cell numbers and residual floor in ADR 0080.

### D4. Remove incompatible clang-tidy from `validate.sh --tier ci`

- Delete the `tidy_files`/`clang-tidy -p build-verify` block from the `ci`
  branch of `scripts/validate.sh`; update the header comment and the
  `docs/agents/quality-gates.md` full-matrix/ci description. Keep the `tidy`
  tier unchanged (`check_tidy.py --self-test`, configure Clang `build-tidy`,
  build, `check_tidy.py --root --build-dir build-tidy --scope all --jobs
  --clang-tidy "$NEXIGEN_CLANG_TIDY"` when set). In the ci tier print a
  single guidance line that clang-tidy analysis is available via `--tier
  tidy`; do not fabricate a passing analyzer verdict.
- Extend `tests/quality/validate_script_test.py`:
  - add a tracked `src/core/changed.cpp` to the fixture and commit it, modify
    it so `git diff --name-only HEAD` lists it, put a recording/failing stub
    `clang-tidy` first on `PATH`, run `--tier ci`; assert no clang-tidy
    invocation event, green validation, and the guidance line;
  - add a `--tier tidy` fixture with stub `cmake`/`ctest` and a stub `python3`
    recorder: assert `cmake/check_tidy.py --self-test` and analysis with
    `--build-dir build-tidy --scope all --jobs 64` and forwarded
    `NEXIGEN_CLANG_TIDY` are invoked; green.
  - keep existing sequential/default-64/missing-tree assertions unchanged.
  Annotate the two R3 scenarios in this test file.
- Expected effect: removes the 35 s false-failing stage; combined with D1–D3,
  `--tier ci` drops from ~9.2 min toward ~5–6 min measured (record exact
  stage times).

### D5. Remeasurement, report-only budgets, docs and records

- After D1–D4, run sequentially on a quiet host (no heavy job in parallel;
  clean stale build trees via `scripts/clean.sh` if needed, raise ccache
  `max_size` operationally, never encode machine-local paths or cache sizes in
  the repo):
  1. `scripts/run-quality-gates.sh` wall time before/after (report top gates);
  2. `tests/quality/architecture_facts_integration_test.py` direct timing;
  3. affected quality tests + module suites in Debug COM/COM-free;
  4. `scripts/validate.sh --tier ci --j 64` stage timings;
  5. canonical `scripts/run-test-matrix.sh -j 64` eight cells (PASS all, existing
     named skips only) and both coverage tiers.
- Update `quality/test-cycle-budget.tsv` after the final remeasure: each
  ceiling = `ceil(new_measured × 1.15)` (matrix cell `wall_s`; coverage tier
  CTest real, same formula as ADR 0068) and set adr column to
  `0080-test-cycle-critical-path.md`. Keep report-only semantics: `OVER`
  warns and exits 0; never wire into gates/matrix exit.
- Add `docs/adr/0080-test-cycle-critical-path.md` (Accepted, 2026-12-21) with
  baseline table, root-cause formulas, D1–D4 decisions, rejected alternatives
  (removing/skipping tests, retries/quarantine, timeout inflation, weakening
  latency/coverage gates, parallel heavy tiers, timing gate, keeping broken
  clang-tidy, blanket lock removal without soak), before/after measurements
  and residual floors.
- Update `docs/agents/quality-gates.md` (inner-loop commands: targeted
  `cmake --build build-verify --target nexigen_<module>_tests -j 64`,
  `ctest --test-dir build-verify -j 64 -R '^nexigen_<module>_tests$'`,
  `--tier module` ~7 s gates + targeted test, when to run heavy tiers; new
  scheduling gate/allowlist; parallel runner default jobs/deterministic order;
  ci tier has no clang-tidy; budget table; scenario counts),
  `docs/agents/architecture-rules.md` Refinement log, `quality/traceability.tsv`
  row update (new tests and scenario counts), `CHANGELOG.md`, and generated
  facts regions after archive (`check_architecture_docs.py --root . --write`
  twice); regenerate paired Russian `.doc` only if Russian docs change.
- Archived facts (archived 2026-12-22 before sibling changes
  `compile-measurement-calibration` ADR 0078 and `compile-surface-wave6`
  ADR 0079; their expected-facts were manually rebased to this baseline):
  capabilities 198, requirements 1 527 → 1 530, scenarios 4 360 → 4 368,
  ADRs 77 → 77 (ADR 0080 already counted), archived changes 360 → 361;
  scenario map 1 054 / 4 368 = 24.13 % bound (floor 23.92 unchanged, residual
  3 314). Verified with `gen_scenario_map.py --check`, amendments for all
  predecessor archives and `--check-change-facts`; successors amend this
  archive when they land.
- Doxygen/Mermaid: no production headers or architecture are changed; record
  in tasks that no Doxygen updates or Mermaid diagram edits are required
  (only generated architecture-facts regions are refreshed).

## Risks / Trade-offs

- Removing `RUN_SERIAL` could expose timing-sensitive tests under load; the
  audit + allowlist + repeated full `-j 64` runs guard this; any flake keeps
  exclusive scheduling (no retries/quarantine).
- Parallel gates increase transient process count/memory (~4 Python processes)
  and can interleave host CPU with other local work; they run from the same
  working tree read-only, use captured output for deterministic ordering, and
  are never used for heavy builds/tests. `NEXIGEN_GATE_JOBS=1` restores serial
  behaviour for constrained hosts.
- Moving `check_architecture_docs` first changes failure output order; docs
  and tests that grep gate names still pass, and the fixed manifest order is
  documented.
- Dropping ci clang-tidy reduces automatic local static-depth coverage in that
  tier; CI's dedicated tidy job and `--tier tidy` remain the authoritative
  pinned analyzer run, explicitly documented.
- Integration fixture sharing must not leak mutations between tests; if a
  class-level template is unsafe, keep per-test copy and use git-init removal
  plus fast runner as the measured floor.

## No concurrency/atomic production component

Nothing in this change adds a C++ concurrent/atomic component: no `alignas(64)`
layout, per-thread shard sizing or `std::memory_order` choices are introduced.
The gate orchestrator uses Python subprocesses with captured pipes only.
