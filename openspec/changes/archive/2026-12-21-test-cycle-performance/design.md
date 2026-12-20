# Design

## Context

Baseline is `HEAD 56ae8db` (2026-12-20) with no completed active change; the
sibling `disambiguate-remaining-scenario-headings` change is spec/docs-only and
does not touch test tooling. Current measured wall times:

- Matrix (`build-matrix/test-matrix-summary.tsv`): `debug-nocom` 181 s,
  `debug-com` 311 s, `release-nocom` 103 s, `release-com` 281 s, `tsan-nocom`
  275 s, `tsan-com` 528 s, `asan-nocom` 142 s, `asan-com` 406 s; sum 2 227 s
  (~37 min 7 s).
- Coverage tiers (`scripts/validate.sh`): `coverage` step ~343 s (CTest real
  311.89 s), `coverage-com` step ~540 s (CTest real 467.57 s).
- Top-20 slow tests: `nexigen_metrics_tests` (51.6 s debug-com, 146.4 s
  coverage-com, 155.5 s tsan-com, 207.3 s coverage non-COM),
  `nexigen_architecture_facts_integration_test` 26.0 s,
  `nexigen_logging_com_daemon_tests` 24.2 s, `nexigen_run_cli_tests` 20.5 s,
  `nexigen_app_suite_tests` 19.5 s, `nexigen_hub_tests` 18.8 s,
  `nexigen_sm_em_ack` 18.1 s, `nexigen_exec_tests` 17.7 s,
  `ex_app_cli_settings` 15.1 s, `can_virtual_e2e` 12.0 s,
  `nexigen_sm_trigger` 11.6 s, `nexigen_phmd_safety_sections` 11.4 s,
  `can_fault_seed_smoke` 11.1 s, `nexigen_phmd_safety_loop` 10.4 s,
  `nexigen_phmd_cli` 10.4 s, `nexigen_app_runtime_com_tests` 8.9 s
  (coverage-com), `nexigen_recd_smoke` 8.7 s, `nexigen_logging_tests` 8.3 s,
  `can_heartbeat_smoke` 8.2 s, `nexigen_sm_root_lifecycle` 6.8 s. Sanitizer
  outlier: `nexigen_tracing_tests` 79.0 s tsan-com.

The repeated pattern is fixed startup/teardown sleeps (`sleep 0.1/0.4/0.5/
1.5/2/3/7`), polling with `sleep_for`, and per-phase daemon/bus restarts.
`can_fault_seed_smoke.sh` already demonstrates the desired pattern: bounded
readiness polling with `WAIT_TIMEOUT=10`, `POLL_INTERVAL=0.02`, and no fixed
startup sleeps.

## Goals / Non-Goals

**Goals:**

- Record a reproducible top-20 slow-test and matrix/coverage baseline in ADR
  0068.
- Remove fixed sleeps and redundant daemon/bus/collector starts in the top
  daemon/e2e/smoke fixtures while preserving every test name, assertion,
  scenario binding and coverage branch.
- Add documented report-only wall-time budgets for all 8 matrix cells and both
  coverage tiers, with a compiler-free report/self-test helper; never fail a
  cell/tier/gate/release bar on a budget overrun.
- Demonstrate measurable cycle-time reduction in the final coverage/matrix
  reruns and record before/after per-cell and per-test evidence.

**Non-Goals:**

- No production code/header/API/behavior change, no new targets, no test
  removal/relaxation, no coverage-floor/exclusion/compile-budget/ratchet change.
- No retries, no `--repeat until-pass`, no quarantine rows, no blanket timeout
  inflation, no enforced wall-time timing gate, no parallelization of matrix
  cells or heavy tiers.
- No bulk rewrite of CPU-bound unit suites that would reduce assertions,
  coverage or strict latency gates; optimize only redundant setup/loops and
  record the honest residual.

## Decisions

### D1. Baseline and top-20 measurement

Before edits, capture from the canonical logs:

1. Matrix summary `wall_s` per cell and total sum from
   `build-matrix/test-matrix-summary.tsv`; CTest `Total Test time (real)` per
   cell from `matrix-ctest.log`.
2. Coverage tier step wall times and CTest real times from
   `build-coverage/validate-coverage.log` and
   `build-coverage-com/validate-coverage-com.log` (record the source and date).
3. Top-20 slowest tests per representative cell (`debug-com`, `release-com`,
   `tsan-com`, `asan-com`, and coverage logs), using the `Test #... Passed N
   sec` lines / `LastTest.log`; record the table in ADR 0068. Keep raw logs
   uncommitted.

### D2. Fixture and wait optimizations

Apply test-only edits, starting with the slowest repeated fixtures:

- **Daemon/collector/smoke scripts:** replace fixed startup/teardown sleeps with
  bounded readiness polling (e.g. `wait_for_log`/`wait_for_file` helpers with
  timeout 10 s and 20 ms poll, matching `can_fault_seed_smoke.sh`):
  `tests/hw/can/can_virtual_e2e.sh`, `can_decode_smoke.sh`,
  `can_heartbeat_smoke.sh`, `tests/tools/recd_smoke.sh`,
  `recd_schema_smoke.sh`, `recd_video_smoke.sh`, `recd_cli_test.sh`,
  `tests/app/quickstart_recorder_smoke.sh`, `tests/exec/cli_test.sh`,
  `tests/hub/hub_cli_test.sh`, `tests/tools/can_tool_cli_test.sh`.
  Reuse one virtual bus / daemon / collector per script phase where phases do
  not require a fresh identity; remove duplicate starts and redundant teardown
  sleeps. Keep every assertion and failure message; keep `exit 77` skips
  unchanged.
- **C++ daemon/e2e/process tests:** replace fixed `sleep_for` waits with bounded
  `wait_until`/condition/event polling in
  `tests/logging/log_daemon_test.cpp` (startup/rotation/publish waits; keep the
  explicit timeout-path tests intact), `tests/exec/app_suite_test.cpp`,
  `execution_manager_test.cpp`, `suite_control_test.cpp`,
  `state_client_test.cpp`, `suite_supervisor_control_test.cpp`,
  `tests/hub/http_server_test.cpp` and `tests/metrics/{metric_provider_test,
  iceoryx2_metric_sink_test, metrics_daemon_test, daemon_components_test}.cpp`.
  Use generous deadlines (e.g. 5–10 s) with early exit on readiness; do not
  change production timeouts or test semantics; preserve timeout-path coverage
  by keeping dedicated tests for expired deadlines.
- **SM/PHM helpers:** in `tests/tools/phmd_safety_loop_helper.cpp`,
  `phmd_identity_helper.cpp`, `sm_em_mock.cpp`, `sm_recovery_helper.cpp` and
  `sm_trigger_helper.cpp`, replace fixed warmup/drain sleeps with event-driven
  readiness where the scenario is not asserting a sleep; keep protocol timing
  and safety semantics unchanged.
- **Heavy CPU-bound suites:** profile `nexigen_metrics_tests`,
  `nexigen_tracing_tests` and `nexigen_architecture_facts_integration_test`.
  Optimize only redundant setup/work (for example repeated expensive fixture
  initialization or duplicate checks of loop invariants) without reducing
  checks, coverage, latency gates or test count; if no safe reduction exists,
  record the measured floor in ADR 0068.
- **Invariants:** CTest names/order/counts, named skips, scenario annotations,
  coverage floors/exclusions and all production code stay unchanged. Test CCN
  stays ≤15 (target ≤12). No `sleep` is removed from a scenario whose contract
  is specifically timeout/expiry; those tests keep their controlled timing.

### D3. Report-only wall-time budgets

Create `quality/test-cycle-budget.tsv` with strict grammar:

```
# scope	budget_s	target_date	adr
debug-nocom	210	-	0068-test-cycle-performance.md
debug-com	360	-	0068-test-cycle-performance.md
release-nocom	120	-	0068-test-cycle-performance.md
release-com	330	-	0068-test-cycle-performance.md
tsan-nocom	320	-	0068-test-cycle-performance.md
tsan-com	610	-	0068-test-cycle-performance.md
asan-nocom	170	-	0068-test-cycle-performance.md
asan-com	470	-	0068-test-cycle-performance.md
coverage	400	-	0068-test-cycle-performance.md
coverage-com	630	-	0068-test-cycle-performance.md
```

Initial values are baseline + ~15 % headroom (rounded up). After the optimized
remeasure, tighten each row to the post-change measured value + ~15 % headroom
(integer seconds, rounded up), and record before/after in ADR 0068. Values are
planning/reference ceilings only.

Add `cmake/report_test_cycle.py`:

- `--root DIR` (default `.`), optional `--matrix-summary PATH` (default
  `build-matrix/test-matrix-summary.tsv`), `--coverage-log PATH` (default
  `build-coverage/validate-coverage.log`), `--coverage-com-log PATH` (default
  `build-coverage-com/validate-coverage.log`), `--budget PATH` (default
  `quality/test-cycle-budget.tsv`), `--self-test`.
- Strictly parse the budget TSV: header exactly
  `# scope\tbudget_s\ttarget_date\tadr`, positive integer budgets, known scopes
  (the 8 matrix cell names + `coverage` + `coverage-com`), no duplicates, date
  `-` or ISO, adr `-` or existing `docs/adr/` file mentioning the scope/gate
  (or simply existing ADR name; keep validation simple and documented).
- Read matrix summary `config`/`wall_s` rows and coverage logs' `Total Test
  time (real) = N sec`; for missing files/rows print `SKIP`/`unknown` and
  continue (no failure on missing build artifacts).
- Print a table `scope measured_s budget_s status` (`within`, `OVER`, `SKIP`).
  Exit 0 even when any scope is `OVER`, printing a clear report-only warning;
  exit 2 only on malformed budget/usage. Never called from a failing gate,
  release bar, matrix exit code or `run-quality-gates.sh` failure path.
- `--self-test` uses temporary fixtures to prove parsing, unknown scope,
  duplicate/malformed rows, missing observations, within/OVER reporting and
  that an overrun exits 0. Register compiler-free CTest
  `nexigen_test_cycle_report_selftest` invoking `python3
  cmake/report_test_cycle.py --self-test`; update `quality/traceability.tsv`
  `quality/definition-of-done` tests/note.

### D4. Spec delta, ADR and docs

- Add `openspec/changes/test-cycle-performance/specs/quality/definition-of-done/spec.md`
  with the ADDED requirement "Test-cycle wall-time budgets are documented and
  report-only" and two scenarios (overrun reported without failing; self-test
  validates the contract without a build).
- Add `docs/adr/0068-test-cycle-performance.md` (Accepted, 2026-12-20):
  baseline top-20 and matrix/coverage times, fixture/wait optimizations and
  measured before/after, budget table/policy (report-only, no timing gate),
  residual floors and rejected alternatives (enforced wall-time gate, retries,
  removing tests, parallel matrix).
- Update `docs/agents/quality-gates.md` full test matrix/coverage sections with
  the budget table, report command and report-only rule;
  `docs/architecture.md` quality-gates note; `docs/agents/architecture-rules.md`
  refinement log; project brief/overviews only if test-cycle facts change;
  `CHANGELOG.md`; regenerate paired Russian `.doc` if Russian changed.

### D5. Verification

- `openspec validate test-cycle-performance --strict`;
  `python3 cmake/report_test_cycle.py --self-test`; report helper on existing
  summary/coverage logs; `python3 cmake/check_architecture_docs.py --root .`,
  `check_docs_links.py`, `check_traceability.py`, `check_vocabulary.py`,
  `check_complexity.py --threshold 15`, `check_ratchet.py`,
  `gen_scenario_map.py --self-test/--check`, `scripts/run-quality-gates.sh`.
- Affected test suites in COM and COM-free builds; verify identical test
  names/counts, named skips only, no new retries/quarantine, coverage floors
  unchanged.
- Canonical coverage tiers sequentially with `-j 64` and full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`; record before/after per-cell
  and coverage-tier wall times and top-20 reductions in ADR 0068/CHANGELOG; no
  generated logs committed.
- Archive: `graphify update .`, archive, `check_architecture_docs.py --root .
  --write` twice clean, `--check-change-facts` archived. Expected facts:
  modules 19, headers 620 (567+53), `source_cpp` 249, CLI tools 20,
  capabilities 198 unchanged; requirements 1 524 → 1 525, scenarios 4 348 →
  4 350, ADRs 66 → 67, archived changes 346 → 347 (refresh baseline if sibling
  active change archives first).
  Post-archive note (2026-12-21): the follow-up
  `disambiguate-remaining-scenario-headings` raised the tree total to 348
  archived changes; see [amendment.md](amendment.md) for the correction.
