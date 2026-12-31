# Tasks

## 1. Baseline and hotspot profile

- [x] 1.1 Capture the clean baseline after `architecture-quality-rubric` is
  archived: current facts (expected `18/534/480/54/276/22/249/1918/5897/139/432`),
  latest matrix walls/status from `build-matrix/test-matrix-summary.tsv`,
  coverage logs and `python3 cmake/report_test_cycle.py --root .`; record the
  per-test top durations and copy/subprocess counts from
  `build-matrix/*/Testing/Temporary/LastTest.log` (expected hotspots:
  `nexigen_retire_nexigen_hub_test`, `nexigen_architecture_facts_integration_test`
  with seven full-tree copies, `nexigen_quick_architecture_hygiene_test`,
  `nexigen_documentation_integrity_test`, `nexigen_config_api_gate_selftest`).
  Create `openspec/changes/optimize-quality-test-cycle/expected-facts.tsv` with
  computed `before` values and expected `after` (`archived_changes 432 -> 433`,
  plus conditional `adrs 139 -> 140` only if the budget-refresh ADR is added).
  Verify: `python3 cmake/check_architecture_docs.py --root . --check-change-facts openspec/changes/optimize-quality-test-cycle`
  and `openspec validate optimize-quality-test-cycle --strict` pass, and the
  baseline numbers/results are recorded for later comparison.
- [x] 1.2 Profile only quality/evidence tests: measure per-test durations and
  identify every >5 s quality test plus exact copy counts/subprocess counts;
  confirm no product source or CTest registration change is needed and list the
  target files for optimization. Verify: each target has a measured baseline
  and a stated, contract-preserving optimization approach before editing.

## 2. Safe test-fixture and subprocess optimization

- [x] 2.1 Reduce repeated repository copies in
  `tests/quality/architecture_facts_integration_test.py`: use a minimal
  fixture tree or one reusable temporary snapshot with explicit reset between
  scenarios, preserve all seven tests, the real shared-runner/CTest-command/
  pre-commit-hook/gate error paths and `git init`/commit fixtures. If shared
  by multiple tests, add a small stdlib-only helper under `tests/quality/`
  using explicit copied-subtree allowlists, isolated temp roots and no mutable
  source hardlinks/symlinks. Verify: the full test file passes, test
  names/assertions/annotations are unchanged, no source tree file is modified
  by the test, and measured runtime/copied bytes drop from the baseline.
- [x] 2.2 Remove redundant read-only gate subprocesses and fixture-copy setup
  in `tests/quality/quick_architecture_hygiene_test.py`,
  `tests/quality/retire_nexigen_hub_test.py`,
  `tests/quality/documentation_integrity_test.py` and
  `tests/quality/config_api_gate_test.py`: use safe per-process memoization of
  immutable repository-root gate results, direct Python imports for non-CLI
  conditions where appropriate, and minimal fixtures instead of full
  `include`/`docs` copies; keep at least one real CLI/subprocess assertion per
  gate contract and keep every negative/fail-closed fixture intact. Verify:
  each affected test passes individually and in the full quality suite,
  test/scenario counts and assertions are unchanged, cached calls never cover
  mutated temp fixtures, and measured durations drop.
- [x] 2.3 Profile and optimize any remaining quality tests above the selected
  threshold (e.g. `public_surface_compression_test.py`,
  `test_suite_retirement_test.py`, `critical_scenario_traceability_test.py`)
  only when measurements justify it, using the same safe fixture/cache rules.
  Verify: each touched test passes independently and together with unchanged
  names, assertions, annotations and fail-closed behavior.
- [x] 2.4 Verify test-contract invariants before full measurement: compare
  registered test names/counts (`191` COM-free / `341` COM) and labels/skips/
  timeouts; confirm no `@scenario` annotation, assertion, failure fixture,
  coverage floor, traceability/risk row, quality-gate threshold or production
  file changed; run `python3 cmake/check_test_scheduling.py --root .`,
  `python3 cmake/check_test_size.py --root .`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `python3 cmake/check_traceability.py --root .` and the touched Python test
  files. Verify all are green and the diff is test-support/test-only.

## 3. Clean evidence measurement and budget decision

- [x] 3.1 Clear stale iceoryx2 service state and run the canonical sequential
  eight-cell matrix with `-j 64` (`scripts/run-test-matrix.sh -j 64`):
  Debug, Release (`-O3 -march=native -flto` with latency gates),
  ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`) and AddressSanitizer
  (`-DNEXIGEN_ENABLE_ASAN=ON`) in COM and COM-free modes. Verify: 8/8 cells
  PASS, 100% tests pass with only existing named skips, and record per-cell
  walls and top per-test durations versus the pre-optimization baseline.
- [x] 3.2 Run both coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage --j 64` and
  `scripts/validate.sh --tier coverage-com --j 64`), and repeat clean Debug
  COM-free/COM soak runs if any matrix wall is at or near its ceiling. Verify:
  coverage gates PASS with walls within budgets (or recorded), soak results are
  repeatable, and no test flake, retry, skip or timeout changes appeared.
- [x] 3.3 Run `python3 cmake/report_test_cycle.py --root .` and apply the
  budget decision from design D4:
  - if all 10 scopes are `within` with repeatable clean measurements, leave
    `quality/test-cycle-budget.tsv` unchanged and record the confirmed
    post-optimization measurement in `docs/agents/quality-gates.md` (dated
    current-measurement sentence; do not rewrite historical ADR 0138 evidence)
    and `CHANGELOG.md`;
  - if stable clean measurements still exceed ceilings, add the next accepted
    ADR (expected `0141-optimize-quality-test-cycle.md`, verify free number),
    refresh all ten `quality/test-cycle-budget.tsv` rows using
    `ceil(measured_s * 1.15)` with that ADR, update the budget/evidence prose
    in `docs/agents/quality-gates.md`, and update `expected-facts.tsv` and
    archive-fact corrections as required.
  Verify the chosen branch: `report_test_cycle.py --root .` shows 10/10
  `within`, `python3 cmake/report_test_cycle.py --self-test` passes,
  warning-only/non-gating semantics remain unchanged, and if an ADR was added
  `docs/adr/README.md`, ADR index, docs and facts gates pass. Never refresh
  from a noisy/failing run.
- [x] 3.4 Update `CHANGELOG.md` with the optimization summary, before/after
  walls and budget decision; run final static/doc/traceability gates
  (`scripts/run-quality-gates.sh`, `check_docs_links.py`,
  `check_quality_gates_docs.py`, `check_architecture_docs.py`,
  `check_ratchet.py`, `gen_scenario_map.py --check`) and confirm no
  `include/` header or architecture diagram changed (Doxygen/Mermaid updates
  not required; update them only if unexpected header/flow changes appear).
  Verify all gates pass, `git diff --name-only` contains only test-quality
  support/test files plus conditional budget/ADR/docs/CHANGELOG/record files,
  and `git status` is clean after commit.

## Workflow follow-up

- Archive `optimize-quality-test-cycle` after review; run
  `graphify update .` (test source changes affect the graph), record the
  required archive-fact corrections if an ADR/fact changed, verify 100% of
  tests in the final full matrix and both coverage tiers remain green, strict
  OpenSpec validation passes, and the committed worktree is clean.
