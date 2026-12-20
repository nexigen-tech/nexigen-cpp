# Tasks

Run heavy builds/tests/coverage/matrix sequentially with `-j 64`; never run two
heavy jobs concurrently (AGENTS.md). Test/scripts/tooling/docs only: no
production code/header/API/behavior changes, no test removal/relaxation, no
coverage floor/exclusion/compile-budget/ratchet changes, no retries/quarantine
or timeout inflation. Budget comparison is report-only and must never fail a
cell/tier/gate/release bar.

## 0. Baseline and top-20 slow-test capture

- [x] 0.1 Confirm baseline at `HEAD 56ae8db`: 19 modules, 620 headers (567
  public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 524 requirements, 4 348 scenarios, 66 ADRs, 346 archived changes. Note the
  sibling active change `disambiguate-remaining-scenario-headings` is
  spec/docs-only; coordinate before archive and refresh facts if it archives
  first. Stop if the tree has overlapping dirty files.
- [x] 0.2 Capture canonical timing baseline without editing:
  - `build-matrix/test-matrix-summary.tsv` per-cell `wall_s` (sum 2 227 s) and
    `matrix-ctest.log` `Total Test time (real)` per cell;
  - `build-coverage/validate-coverage.log` / `validate-coverage-com.log` CTest
    real times (311.89 s / 467.57 s) and coverage step wall times (~343 s /
    ~540 s);
  - top-20 slowest tests per representative cell from `matrix-ctest.log` /
    `Testing/Temporary/LastTest.log` and coverage logs (expected leaders:
    `nexigen_metrics_tests`, `nexigen_architecture_facts_integration_test`,
    `nexigen_logging_com_daemon_tests`, `nexigen_run_cli_tests`,
    `nexigen_app_suite_tests`, `nexigen_hub_tests`, `nexigen_sm_em_ack`,
    `nexigen_exec_tests`, `ex_app_cli_settings`, `can_virtual_e2e`,
    `nexigen_sm_trigger`, `nexigen_phmd_safety_sections`,
    `can_fault_seed_smoke`, `nexigen_phmd_safety_loop`, `nexigen_phmd_cli`,
    `nexigen_app_runtime_com_tests`, `nexigen_recd_smoke`,
    `nexigen_logging_tests`, `can_heartbeat_smoke`,
    `nexigen_sm_root_lifecycle`; sanitizer outlier `nexigen_tracing_tests`
    79.0 s tsan-com).
  Record the exact table and sources in ADR 0068 draft; do not commit raw logs.

## 1. Optimize slow fixtures and fixed waits

- [x] 1.1 In `tests/logging/log_daemon_test.cpp` replace fixed
  startup/rotation/publish waits (`sleep_for(500/200/100/50 ms)` loops) with
  bounded readiness polling/event waits (early exit on condition, generous
  timeout, e.g. 5–10 s); keep explicit timeout/expiry tests and all scenario
  assertions/names unchanged. Measure `nexigen_logging_com_daemon_tests`
  before/after in debug-com and asan-com.
- [x] 1.2 In the CAN/recorder/quickstart/CLI smoke scripts
  (`tests/hw/can/can_virtual_e2e.sh`, `can_decode_smoke.sh`,
  `can_heartbeat_smoke.sh`, `tests/tools/recd_smoke.sh`,
  `recd_schema_smoke.sh`, `recd_video_smoke.sh`, `recd_cli_test.sh`,
  `tests/app/quickstart_recorder_smoke.sh`, `tests/exec/cli_test.sh`,
  `tests/hub/hub_cli_test.sh`, `tests/tools/can_tool_cli_test.sh`):
  replace fixed sleeps with bounded readiness helpers (poll 20 ms, timeout
  10 s, process-alive check) matching `can_fault_seed_smoke.sh`; reuse one
  virtual bus/daemon/collector per phase where safe and remove redundant
  restarts; keep every assertion, failure message, skip code and scenario
  annotation; keep explicit timeout-path scenarios controlled. Measure each
  script test before/after.
- [x] 1.3 Replace fixed sleeps with bounded `wait_until`/condition/event waits
  in `tests/exec/app_suite_test.cpp`, `execution_manager_test.cpp`,
  `suite_control_test.cpp`, `state_client_test.cpp`,
  `suite_supervisor_control_test.cpp`, `tests/hub/http_server_test.cpp`,
  `tests/metrics/{metric_provider_test,iceoryx2_metric_sink_test,
  metrics_daemon_test,daemon_components_test}.cpp`; keep tests that assert a
  specific timeout/expiry path and preserve every assertion/coverage branch.
- [x] 1.4 In SM/PHM helpers (`tests/tools/phmd_safety_loop_helper.cpp`,
  `phmd_identity_helper.cpp`, `sm_em_mock.cpp`, `sm_recovery_helper.cpp`,
  `sm_trigger_helper.cpp`) replace fixed warmup/drain sleeps with event-driven
  readiness where the scenario is not testing sleep/timeout semantics; keep
  protocol order, safety semantics and assertions unchanged.
- [x] 1.5 Profile CPU-heavy suites `nexigen_metrics_tests`,
  `nexigen_tracing_tests`, `nexigen_architecture_facts_integration_test` and
  optimize only redundant setup/work (e.g. shared fixture copy per class,
  duplicate loop-invariant checks) without reducing assertions, coverage,
  strict latency gates, test counts or CTest names. If no safe reduction is
  proven, record the measured residual floor in ADR 0068. Do not add sleeps,
  retries, skips or relax assertions.

## 2. Report-only wall-time budgets and tooling

- [x] 2.1 Add `quality/test-cycle-budget.tsv` with strict grammar
  `# scope<TAB>budget_s<TAB>target_date<TAB>adr` and rows for all eight matrix
  cells plus `coverage` and `coverage-com`; initial ceilings baseline + ~15 %
  (`debug-nocom` 210, `debug-com` 360, `release-nocom` 120, `release-com` 330,
  `tsan-nocom` 320, `tsan-com` 610, `asan-nocom` 170, `asan-com` 470,
  `coverage` 400, `coverage-com` 630), `target_date` `-`, adr
  `0068-test-cycle-performance.md`. After the final remeasure tighten each row
  to post-change measured + ~15 % headroom (integer seconds rounded up) and
  record before/after in ADR 0068.
- [x] 2.2 Add `cmake/report_test_cycle.py` (compiler-free) per design D3:
  parse budget TSV strictly, read matrix summary `wall_s` and coverage logs'
  `Total Test time (real)`, print scope/measured/budget/status, report overrun
  as a warning but exit 0, print `SKIP`/unknown for missing observations, exit
  2 only on malformed budget/usage; `--self-test` covers grammar/unknown
  scope/duplicates/missing observations/overrun exit 0. Register CTest
  `nexigen_test_cycle_report_selftest` in `tests/CMakeLists.txt` (no new
  compiled target) and update `quality/traceability.tsv`
  `quality/definition-of-done` tests/note. Do not wire the helper into
  `run-quality-gates.sh`, release bar, matrix exit code or any failing gate.
- [x] 2.3 Add spec delta
  `openspec/changes/test-cycle-performance/specs/quality/definition-of-done/spec.md`
  (ADDED requirement "Test-cycle wall-time budgets are documented and
  report-only" + two scenarios: overrun reported without failing; self-test
  without a build). Add `docs/adr/0068-test-cycle-performance.md` (Accepted,
  2026-12-20) with baseline/top-20, optimizations/before-after, budgets,
  report-only rule, residual floors, rejected alternatives and verification.
  Update `docs/agents/quality-gates.md` (full test matrix and coverage
  sections: budget table, report command, no timing gate),
  `docs/architecture.md` quality-gates note,
  `docs/agents/architecture-rules.md` refinement log, project brief/overviews
  if test-cycle facts are mentioned, `quality/traceability.tsv`, and
  `CHANGELOG.md`; regenerate `docs/project-overview-rus.doc` if Russian
  changed. Run `check_docs_links.py`, `check_architecture_docs.py --root .`,
  `check_traceability.py`, `check_vocabulary.py`.

## 3. Verification, measurements and archive

- [x] 3.1 Run `openspec validate test-cycle-performance --strict`,
  `python3 cmake/report_test_cycle.py --self-test`, report helper on existing
  logs (verify report-only output and exit 0), `python3
  cmake/gen_scenario_map.py --self-test/--check`, `python3
  cmake/check_ratchet.py --root .`, `python3 cmake/check_traceability.py
  --root .`, `python3 cmake/check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, and `openspec validate --archived --strict`.
- [x] 3.2 Run affected suites sequentially in COM and COM-free builds; confirm
  identical CTest names/counts, existing named skips only, no retries or
  quarantine rows, no coverage/exclusion/compile-budget/ratchet edits, and
  production diff empty. Record targeted before/after test times in ADR 0068.
- [x] 3.3 Run canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage`, `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` as required) and full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; verify all floors green, zero failures,
  existing named skips only. Record before/after per-cell wall times, coverage
  tier times and top-20 reductions in ADR 0068/CHANGELOG; tighten
  `quality/test-cycle-budget.tsv` to post-change measured + ~15 % headroom and
  run the report helper (must exit 0 even for any `OVER`). Do not commit
  generated logs/reports.
- [x] 3.4 Inspect `git diff --name-status` for planned files only (tests/
  scripts, `cmake/report_test_cycle.py`, `quality/test-cycle-budget.tsv`,
  `tests/CMakeLists.txt` self-test entry, `quality/traceability.tsv`, spec
  delta, ADR/docs/changelog; no `include/`, `src/`, `tools/` product edits,
  coverage exclusions or compile/ratchet budget changes). Run `graphify update
  .`, archive the change, run `python3 cmake/check_architecture_docs.py --root
  . --write` twice (second clean), verify facts: modules 19, headers 620
  (567+53), `source_cpp` 249, CLI tools 20, capabilities 198 unchanged;
  requirements 1 524 → 1 525, scenarios 4 348 → 4 350, ADRs 66 → 67, archived
  changes 346 → 347 (refresh baseline if sibling active change archived first).
  Run `--check-change-facts` on archived change. Confirm `openspec list` empty
  and `git status` clean after commit.
  Post-archive note (2026-12-21): the follow-up
  `disambiguate-remaining-scenario-headings` raised the tree total to 348
  archived changes; see [amendment.md](amendment.md) for the correction.

## Workflow follow-up

- After this change, use `python3 cmake/report_test_cycle.py --root .` after
  matrix/coverage runs to see measured vs report-only budgets; budgets are
  planning ceilings and must never become a timing gate. Next cycle-time work
  (separate change) can tackle remaining CPU-bound suites or CI cache reuse if
  the measured residual still dominates.
