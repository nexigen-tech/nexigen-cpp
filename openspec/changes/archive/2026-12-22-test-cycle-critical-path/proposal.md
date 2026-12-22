# Proposal

## Why

The change feedback loop is still dominated by test scheduling and by two
self-inflicted static-analysis costs, not by compilation. Measured on
2026-12-21 with the canonical warm trees and `-j 64`:

- The eight-cell matrix run (`build-matrix/test-matrix-summary.tsv`) took
  **1 460 s ≈ 24 min 20 s** wall (`debug-nocom` 108 s, `debug-com` 191 s,
  `release-nocom` 108 s, `release-com` 222 s, `tsan-nocom` 165 s,
  `tsan-com` 278 s, `asan-nocom` 139 s, `asan-com` 249 s). Six of its eight
  cells exceed the report-only ceilings in `quality/test-cycle-budget.tsv`.
  CTest alone accounts for 107.5 s / 190.5 s / 107.4 s / 183.7 s / 134.6 s /
  220.1 s / 118.0 s / 215.1 s.
- `CTest` wall time decomposes exactly as
  `longest non-RUN_SERIAL test + sum(all RUN_SERIAL tests)` because
  `RUN_SERIAL TRUE` means exclusive access to the whole machine, not mutual
  exclusion with peers. In `debug-nocom` that is 48.8 s + 58.8 s = 107.5 s;
  in `debug-com` it is 50.3 s + 140.2 s = 190.5 s. There are 32 and 79
  `RUN_SERIAL` assignments respectively, including the 24 example tests (one
  of them, `ex_app_cli_settings`, has an intentional 15 s paced workload) and
  e2e/CLI smoke tests that already carry `RESOURCE_LOCK "nexigen-heavy-com"`.
  The longest non-serial test is
  `nexigen_architecture_facts_integration_test` at 47–50 s in every cell.
- `scripts/run-quality-gates.sh` takes **11.6 s** serially (top gates:
  `check_complexity` 3.06 s, `check_naming` 1.02 s,
  `check_layering_review_rules` 1.01 s, `check_docs_links` 1.01 s,
  `check_public_surface` 0.85 s, `check_result_value` 0.79 s). The
  architecture integration test spawns this full ladder several times, and
  because `check_architecture_docs` (0.11 s) sits 13th in the 27-check
  ladder, every stale-facts failure path still burns ~6.7 s before failing.
- `scripts/validate.sh --tier ci` takes ~551 s (~9.2 min), of which 35 s is a
  broken clang-tidy stage: it runs the PATH `clang-tidy` 21 against the GCC
  `build-verify` compilation database and PCH, producing 399 881 warnings and
  64 errors and a red validation verdict. The pinned 19.1.0 tidy path is
  `--tier tidy` / `cmake/check_tidy.py` on `build-tidy`.
- Incremental compilation is already fast (`build-verify` 13.5 s,
  `build-release` 10.6 s, `build-asan` 20.5 s, `build-tsan` 29.3 s by
  `.ninja_log`); the local ccache/disk pressure (5 GiB cache 99.5 % full,
  30 % hits, 26 GiB free on a 98 %-full disk) is an operator concern, not a
  reason to change build flags.

This change attacks the measured critical path without removing tests,
weakening assertions or timing gates, or adding a timing assertion to CI.

## What Changes

- **Make test scheduling express intent instead of machine-wide exclusion.**
  - Add `cmake/TestScheduling.cmake` with reviewed helpers
    `nexigen_test_mutual_exclusion(...)` (`RESOURCE_LOCK "nexigen-heavy-com"`
    only) and `nexigen_test_exclusive(...)` (`RESOURCE_LOCK` +
    `RUN_SERIAL TRUE`) and include it from the top-level `CMakeLists.txt`.
  - Move `examples/CMakeLists.txt` examples and tests/CMakeLists.txt
    e2e/tool/CLI/smoke tests that only need mutual exclusion onto the
    mutual-exclusion helper. Keep `RUN_SERIAL TRUE` only for tests whose
    contract requires exclusive machine access (wall-clock/latency/affinity
    measurement), recorded with a reason in
    `quality/run-serial-allowlist.tsv`.
  - Add compiler-free gate `cmake/check_test_scheduling.py` (+ fixture tests)
    that rejects raw `RUN_SERIAL` outside the helper, rejects unlisted or
    stale exclusive tests, and verifies every allowlisted test exists and has
    a reason. Wire it into `scripts/run-quality-gates.sh` and CTest.
  - Audit the shared `nexigen-heavy-com` lock after the exclusive-set shrink:
    examples already have unique `WORKING_DIRECTORY`/`NEXIGEN_RUN_DIR`; remove
    or narrow locks only after repeated `-j 64` runs prove no flakes. No test
    name, test count, assertion, named skip, timeout or latency gate changes.
- **Run independent static quality gates with bounded parallelism and
  deterministic fail-fast output.**
  - Add a stdlib-only orchestrator (`cmake/quality_gate_runner.py`, invoked by
    `scripts/run-quality-gates.sh`) that runs the existing 27 checks with a
    bounded worker pool (default `min(4, CPU count)`, overridable by
    `NEXIGEN_GATE_JOBS`), captures per-gate output and reports gates in
    deterministic manifest order. The first failing gate in manifest order
    still determines exit non-zero and its diagnostics.
  - Put the cheap `check_architecture_docs` gate (0.11 s) at the front of the
    manifest and of `scripts/validate.sh`'s static phase so stale active
    change facts fail in ~0.2 s instead of ~6.7 s. Keep the exact gate
    commands, thresholds, `SKIP_QUALITY_GATES=1` and `--format-staged`
    behaviour.
  - Add `tests/quality/quality_gate_runner_test.py` (stub gates, no compiler
    or build tree) covering all-gates-run, deterministic order/first failure
    and skip/format compatibility; register its CTest entry and update the
    wiring assertion in `tests/quality/json_free_gate_test.py`.
- **Remove the incompatible analyzer pass from `validate.sh --tier ci` and
  keep the dedicated tidy tier.**
  - `--tier ci` no longer invokes `clang-tidy -p build-verify`; it prints that
    clang-tidy is covered by `--tier tidy` and keeps its sequential
    Debug/Release/ASan/TSan build+test order, default `-j 64` and
    missing-tree failure contract.
  - `--tier tidy` remains the sole local analyzer entrypoint using
    `cmake/check_tidy.py`, `build-tidy` and the pinned analyzer forwarded via
    `NEXIGEN_CLANG_TIDY`; version/PCH checks are unchanged.
  - Extend `tests/quality/validate_script_test.py` with stubs proving the ci
    tier never invokes clang-tidy with changed `src/*.cpp` files and the tidy
    tier still delegates to the pinned `check_tidy.py` path.
- **Trim the integration fixture and document the inner loop.**
  - In `tests/quality/architecture_facts_integration_test.py`, remove
    `git init/add/commit` from scenarios that never use git, reduce repeated
    full-tree copies where isolation permits, and rely on the fast fail-first
    architecture gate; target ≤15 s per cell instead of 47–50 s. Entrypoint
    coverage (shared runner, CTest gate, `validate.sh`, pre-commit hook)
    stays intact.
  - Document the 10–20 s local inner loop in
    `docs/agents/quality-gates.md`: targeted `cmake --build` +
    `ctest -R`/direct binary, `validate.sh --tier module`, when to run
    `--tier ci`/tidy/coverage/matrix, and never running heavy tiers
    concurrently. Keep the `quality/test-cycle-budget.tsv` report-only rule.
- **Remeasure and tighten report-only budgets.**
  - Run the full sequential eight-cell `scripts/run-test-matrix.sh -j 64`
    and both coverage tiers; record before/after per-cell CTest/wall times,
    gate-runner time, integration-test time and `--tier ci` stage times in
    ADR **0080**. Tighten `quality/test-cycle-budget.tsv` ceilings to the new
    measured wall/CTest values + ~15 % integer headroom, citing
    `0080-test-cycle-critical-path.md`; overruns remain warnings only.
  - Update `quality/traceability.tsv`, `quality/scenario-map.tsv` (after
    archive), `docs/agents/quality-gates.md`,
    `docs/agents/architecture-rules.md` refinement log, generated facts
    regions and `CHANGELOG.md`.
- **Spec delta:** add three requirements (eight scenarios) to
  `quality/definition-of-done`: exclusive scheduling limited to
  timing-sensitive tests, bounded-parallel deterministic static gate
  execution, and CI-tier analyzer compatibility. `skip_specs` is false.

## Capabilities

### Modified Capabilities

- `quality/definition-of-done` — adds:
  1. `Test scheduling reserves exclusive execution for timing-sensitive tests`
     (3 scenarios);
  2. `Static quality gates run with bounded parallelism and deterministic
     fail-fast output` (3 scenarios);
  3. `CI validation tier excludes analyzer passes incompatible with its build
     tree` (2 scenarios).

No new capability, enum, struct or class is introduced; the three new
requirements reuse the existing `quality/definition-of-done` spec.

## Impact

- **Performance / latency (ns) / memory impact:** zero production impact. No
  `include/`, `src/`, `tools/`, `examples/*.cpp` or `benchmarks/` product
  code/header/API/target/link/namespace changes; runtime latency (ns),
  hot-path memory layout, allocation behaviour and ABI are unchanged. The
  only memory/CPU cost is local tooling: the static gate runner transiently
  hosts up to four stdlib Python processes instead of one (~sub-GB host RAM,
  no build tree or compiler), and the architecture integration fixture keeps
  its temporary copies. Strict latency and affinity tests keep exclusive
  CTest windows.
- **Tooling/tests:** `cmake/TestScheduling.cmake`,
  `cmake/check_test_scheduling.py`, `cmake/quality_gate_runner.py`,
  `quality/run-serial-allowlist.tsv`, `scripts/run-quality-gates.sh`,
  `scripts/validate.sh`, `tests/CMakeLists.txt`, `examples/CMakeLists.txt`,
  new tests under `tests/quality/`, updates to
  `tests/quality/{architecture_facts_integration_test,validate_script_test,json_free_gate_test}.py`.
- **Quality records/docs:** `quality/test-cycle-budget.tsv`,
  `quality/traceability.tsv`, `quality/scenario-map.tsv` (post-archive),
  `docs/adr/0080-test-cycle-critical-path.md`,
  `docs/agents/{quality-gates,architecture-rules}.md`,
  generated facts regions in `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview*.md`, `README.md`, and `CHANGELOG.md`.
- **Expected facts:** current active-tree baseline is 19 modules, 608 headers
  (556 public + 52 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 527 requirements, 4 360 scenarios, 76 ADRs, 360 archived changes.
  The change archives now (2026-12-22) before the sibling active changes
  `compile-measurement-calibration` (ADR 0078) and `compile-surface-wave6`
  (ADR 0079); their expected-facts files were manually rebased to this
  post-archive baseline (1 530 requirements, 4 368 scenarios, 77 ADRs,
  361 archived changes). This change's archived after-values are therefore
  1 530 requirements (+3), 4 368 scenarios (+8), 77 ADRs, 361 archived
  changes; all other facts unchanged. All eight new scenarios are annotated
  and bound, so the scenario share moves from 1 046/4 360 = 23.99 % to
  **1 054/4 368 = 24.13 %** (floor 23.92 unchanged, residual 3 314);
  successors must amend this archive when they land their own facts.
- **Gates:** `openspec validate test-cycle-critical-path --strict`;
  `python3 cmake/check_test_scheduling.py --self-test` and `--root .`;
  `python3 cmake/quality_gate_runner.py --self-test` (if provided) and the
  new `tests/quality/*.py` tests; `scripts/run-quality-gates.sh` (timed before
  and after); `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/gen_scenario_map.py --check`; `python3
  cmake/report_test_cycle.py --root .`; targeted module suites;
  `scripts/validate.sh --tier ci --j 64`; both canonical coverage tiers and
  the full sequential eight-cell `scripts/run-test-matrix.sh -j 64` (all 100 %
  test pass in Debug/Release/TSan/ASan × COM/COM-free, existing named skips
  only).
