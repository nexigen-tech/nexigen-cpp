# Tasks

## 0. Baseline, clean measurement and triage

- [x] 0.1 Confirm the clean baseline (`HEAD 45079629`, `skip_specs: true`):
  facts are 18 modules, 534 headers (480 public + 54 detail), 276 `source_cpp`,
  22 CLI, 249 capabilities, 1 913 requirements, 5 880 scenarios, 136 ADRs and
  428 archived changes; `quality/test-cycle-budget.tsv` has the ADR 0080
  ceilings (68/166/67/163/98/203/80/195 and 208/327); the last all-PASS matrix
  evidence has five COM scopes `OVER` and wall sum 1307 s, while the latest
  local `build-matrix/` run records an `asan-com` `FAIL` in
  `nexigen_can_client_tests` (`nexigen/hw/can/can0/status` connection
  collision / `BufferFull` assertion). Clear stale runtime processes/iceoryx2
  services and establish a clean all-PASS sequential matrix run before any
  budget decision.
- [x] 0.2 If the `asan-com` `nexigen_can_client_tests` failure reproduces,
  diagnose whether it is stale-service residue, an unlocked CAN peer
  collision or test-local isolation defect; fix the root cause in test
  isolation/scheduling without weakening assertions, changing test contracts
  or inflating timeouts, and record the diagnosis in ADR 0138. Never record a
  matrix summary or budget from a failing cell.
- [x] 0.3 Profile CTest costs from the clean matrix/coverage logs and compare
  to the ADR 0080 baseline: isolate the seam-added
  `nexigen_test_mutual_exclusion(nexigen_packaging_tests)` (~16 s) and
  `nexigen_com_tests` (~3 s) on the shared `nexigen-heavy-com` chain, the
  new `nexigen_com_transport_backend_test` (~3 s all cells), legitimate
  test-count growth (141/248 → 191/341 tests per COM mode) and host noise.
  Record the triage table (scope, old budget, measured, seam contribution,
  remaining growth) in ADR 0138.

## 1. Scheduling optimization without weakening contracts

- [x] 1.1 Remove `nexigen_test_mutual_exclusion(nexigen_packaging_tests)` from
  `tests/CMakeLists.txt` after verifying that its configure/stub-smoke work
  uses isolated temporary directories and no raw COM services; keep its
  test name, labels, timeout, coverage and assertions. Keep the
  `nexigen_com_tests` lock unless repeated parallel runs prove it safe; do not
  alter other `RESOURCE_LOCK`/`RUN_SERIAL` assignments, the timing/affinity
  allowlist, timeouts, named skips, retries or quarantine policy.
- [x] 1.2 Repeat `-j 64` Debug COM and COM-free CTest soak runs after the
  scheduling change (at least three consecutive clean runs each) proving no
  new flakes, service collisions or wall-time regression from overlapping
  packaging stub builds. If contention appears, fall back to a dedicated
  non-shared lock or reduce only the nested stub-smoke build parallelism/target
  scope while preserving all stub-smoke assertions; record the chosen option
  in ADR 0138.

## 2. Fresh measurements, ADR and record synchronization

- [x] 2.1 On the optimized clean tree run the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` and both sequential coverage tiers
  (`scripts/validate.sh --tier coverage --j 64` and
  `scripts/validate.sh --tier coverage-com --j 64`); verify all eight cells
  and both tiers PASS with only pre-existing named skips and fresh logs.
  Record measured wall times (matrix `wall_s`, coverage last `Total Test time
  (real)`), CTest cost/critical-path evidence and host-repeat observations.
- [x] 2.2 For the final measured values update all ten rows of
  `quality/test-cycle-budget.tsv` to `ceil(measured_s × 1.15)` (positive
  integer seconds; matrix scopes from final `wall_s`, coverage scopes from
  final CTest real) with ADR column `0138-test-cycle-budget-triage.md`. Add
  accepted ADR `docs/adr/0138-test-cycle-budget-triage.md` (2026-12-30)
  recording triage table, seam-regression/lock decision, `asan-com`
  diagnosis, final measured/old/new ceilings, report-only semantics and
  rejected alternatives (skip/delete tests, weaken assertions,
  retries/quarantine/timeout inflation, enforced gates/release-bar rows,
  leaving stale ceilings). Keep `cmake/report_test_cycle.py` grammar,
  self-test, warning-only exit-0 behavior and gate wiring unchanged.
- [x] 2.3 Synchronize docs/records/tests with the final values: update
  `docs/agents/quality-gates.md` budget table/prose and test-cycle evidence,
  `docs/project-overview.md` and `docs/project-overview-rus.md` (regenerate
  paired `docs/project-overview-rus.doc` using the existing generator),
  `README.md` test-cycle line, `TODO.md` (mark the test-cycle budget item
  `[x]` with final measured/budget summary), `docs/adr/README.md`,
  `AGENTS.md`, `openspec/config.yaml`, `CHANGELOG.md`, and the
  architecture-rules refinement log; refresh
  `quality/traceability-risk.tsv`/`quality/traceability.tsv` notes if they
  carry old ADR 0080 budget wording. Update pinned active-test expectations
  (`tests/quality/documentation_integrity_test.py` TODO/test-cycle tokens and
  stale list, `tests/quality/quick_architecture_hygiene_test.py` unchecked
  TODO count 1 → 0 and ADR 0138 references, and any quality/docs tests
  asserting the budget table/README values), keeping test files <=500 lines
  and existing scenario annotations intact. Confirm no production `include/`
  header is modified, so Doxygen comments (`/// @brief`, `@param`, `@return`,
  `@tparam`) need no update; no architecture diagram change is expected
  because no production target/layer/concurrency behavior changes.

## 3. Verification and closeout

- [x] 3.1 Run targeted checks sequentially: `python3
  cmake/report_test_cycle.py --root .` (recorded final matrix/coverage evidence
  is 10/10 `within` against the new ADR 0138 ceilings), `python3
  cmake/report_test_cycle.py --self-test`, `python3
  cmake/check_test_scheduling.py --root .` and `--self-test`, `python3
  tests/quality/test_scheduling_policy_test.py`, `python3
  tests/quality/com_transport_backend_test.py`, `python3
  tests/quality/documentation_integrity_test.py`, `python3
  tests/quality/quick_architecture_hygiene_test.py`, `python3
  tests/quality/quality_gates_docs_gate_test.py`, `python3
  tests/quality/spec_consistency_test.py`, `python3
  cmake/check_docs_links.py --root .`, `python3
  cmake/check_quality_gates_docs.py --root .`, `python3
  cmake/check_architecture_docs.py --root .`, `python3
  cmake/check_ratchet.py --root .`, `python3 cmake/gen_scenario_map.py
  --root . --check`, `scripts/run-quality-gates.sh` and strict OpenSpec
  validations (`openspec validate test-cycle-budget-triage --strict`,
  `--specs --strict`, `--archived --strict`).
- [x] 3.2 Compile and pass 100% of unit tests under Debug, Release
  (`-O3 -march=native -flto` with latency gates), ThreadSanitizer
  (`-DNEXIGEN_ENABLE_TSAN=ON`), and AddressSanitizer
  (`-DNEXIGEN_ENABLE_ASAN=ON`) sequentially with `-j 64` (the canonical
  eight-cell `scripts/run-test-matrix.sh -j 64` and repeated Debug COM /
  COM-free soak runs); verify zero failures, only pre-existing named skips,
  unchanged test names/counts/assertions/timeouts, no production header,
  source, target, API, schema, budget or floor changes, and fresh coverage
  logs/evidence.
- [x] 3.3 Refresh generated facts/docs regions and records; verify facts
  remain 18/534/480/54/276/22/249/1913/5880 with ADRs 136 → 137 and archived
  changes 428 → 429. Archive `test-cycle-budget-triage` with one final ledger
  closeout wave for successor `test-cycle-budget-triage`/date `2026-12-30`
  (97 final snapshots, 1 180 → 1 277 data rows, zero preflight, all
  successors resolving), run `graphify update .`, rerun strict post-archive
  validations/static checks and verify the committed worktree is clean.
