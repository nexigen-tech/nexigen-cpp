# ADR 0068: Test-cycle performance and report-only wall-time budgets

- **Status:** Accepted
- **Date:** 2026-12-20
- **Change:** `test-cycle-performance`
- **Decision:** Profile the canonical test matrix and coverage tiers, remove
  fixed startup/teardown sleeps and redundant fixture restarts from test
  code/scripts only, optimize redundant heavy-suite setup without changing
  assertions or coverage, and document report-only wall-time budgets for the
  eight matrix cells and two coverage tiers. Budget overruns warn but never
  fail a cell, tier, gate, release bar or matrix exit status.
- **Gates:** `openspec validate test-cycle-performance --strict`,
  `python3 cmake/report_test_cycle.py --self-test` and report on existing
  logs, `python3 cmake/gen_scenario_map.py --self-test/--check`,
  `python3 cmake/check_ratchet.py --root .`, `python3 cmake/check_traceability.py
  --root .`, `python3 cmake/check_complexity.py --threshold 15`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `scripts/run-quality-gates.sh`, affected suites in COM and COM-free builds,
  canonical coverage tiers and the full sequential eight-cell matrix with
  `-j 64`.

## Context

Baseline on clean `HEAD 56ae8db` (2026-12-20, 19 modules, 620 headers, 249
`src/` `.cpp` files, 20 CLI tools, 198 capabilities, 1 524 requirements, 4 348
scenarios, 66 ADRs, 346 archived changes):

- Matrix wall time (`build-matrix/test-matrix-summary.tsv`): `debug-nocom`
  181 s, `debug-com` 311 s, `release-nocom` 103 s, `release-com` 281 s,
  `tsan-nocom` 275 s, `tsan-com` 528 s, `asan-nocom` 142 s, `asan-com` 406 s;
  sum **2 227 s ≈ 37 min 7 s**.
- Coverage tiers (`scripts/validate.sh`): `coverage` step ~343 s with CTest
  real **311.89 s**; `coverage-com` step ~540 s with CTest real **467.57 s**.
- Top-20 slow tests from the canonical matrix/coverage logs:

| Rank | Test | Representative time | Category |
|---:|---|---:|---|
| 1 | `nexigen_metrics_tests` | 51.6 s debug-com / 146.4 s coverage-com / 155.5 s tsan-com / 207.3 s coverage non-COM | CPU-heavy unit suite |
| 2 | `nexigen_architecture_facts_integration_test` | 26.0 s | Python integration fixture |
| 3 | `nexigen_logging_com_daemon_tests` | 24.2 s debug-com / 35.0 s asan-com | daemon e2e |
| 4 | `nexigen_run_cli_tests` | 20.5 s | CLI/exec smoke |
| 5 | `nexigen_app_suite_tests` | 19.5 s | process supervision suite |
| 6 | `nexigen_hub_tests` | 18.8 s | HTTP/hub suite |
| 7 | `nexigen_sm_em_ack` | 18.1 s | SM/EM smoke helper |
| 8 | `nexigen_exec_tests` | 17.7 s | process supervision |
| 9 | `ex_app_cli_settings` | 15.1 s | example/CLI |
| 10 | `can_virtual_e2e` | 12.0 s | CAN virtual-bus e2e |
| 11 | `nexigen_sm_trigger` | 11.6 s | SM trigger smoke |
| 12 | `nexigen_phmd_safety_sections` | 11.4 s | PHM safety smoke |
| 13 | `can_fault_seed_smoke` | 11.1 s | CAN fault smoke |
| 14 | `nexigen_phmd_safety_loop` | 10.4 s | PHM safety loop |
| 15 | `nexigen_phmd_cli` | 10.4 s | PHM CLI |
| 16 | `nexigen_app_runtime_com_tests` | 8.9 s coverage-com | app runtime |
| 17 | `nexigen_recd_smoke` | 8.7 s coverage-com | recorder e2e |
| 18 | `nexigen_logging_tests` | 8.3 s coverage-com | logging suite |
| 19 | `can_heartbeat_smoke` | 8.2 s | CAN heartbeat e2e |
| 20 | `nexigen_sm_root_lifecycle` | 6.8 s | SM lifecycle smoke |

Sanitizer outlier in the baseline: `nexigen_tracing_tests` 79.0 s tsan-com.
The repeated pattern was fixed startup/teardown sleeps (`sleep 0.1/0.4/0.5/
1.5/2/3/7`), polling with `sleep_for`, repeated daemon/service restarts, and
test-only sleeps inside fixtures that only waited for readiness. There was no
documented wall-time budget for matrix cells or coverage tiers.

## Decision

### D1. Baseline and top-20 measurement

Recorded the baseline above from the canonical `build-matrix/*/matrix-ctest.log`
and coverage logs; raw logs stay uncommitted. The top-20 table and baseline
wall times are the reference for every optimization below.

### D2. Test-only fixture and wait optimizations

No production source/header/API, target, module graph, coverage exclusion,
ratchet floor, compile budget, test name/order/count, assertion or scenario
binding changed.

- **Daemon/e2e scripts:** replaced fixed startup/teardown sleeps with bounded
  readiness polling (20 ms poll, 10 s timeout, process-alive checks) in
  `tests/hw/can/can_virtual_e2e.sh`, `can_decode_smoke.sh`,
  `can_heartbeat_smoke.sh`, `tests/tools/recd_smoke.sh`,
  `recd_schema_smoke.sh`, `recd_video_smoke.sh`, `recd_cli_test.sh`,
  `tests/app/quickstart_recorder_smoke.sh`, `tests/exec/cli_test.sh`,
  `tests/hub/hub_cli_test.sh` and `tests/tools/can_tool_cli_test.sh`.
  Recorder readiness waits for the real session directory and opened
  iceoryx2 service files; log/producer helpers print an explicit `ready`
  marker; collector tests reuse one recorder instance per phase where safe
  and keep explicit timeout-path scenarios controlled. Shell wrappers for
  SM/PHM helpers in `tools/nexigen-sm/*_test.sh` and
  `tools/nexigen-phmd/*_test.sh` got the same readiness polling and fast
  test-manifest tick/startup budgets where the scenario is not asserting a
  sleep.
- **C++ daemon/e2e tests:** replaced fixed `sleep_for` waits with bounded
  readiness predicates and event waits in `tests/logging/log_daemon_test.cpp`
  (startup hour-dir readiness, log-content polling, one live publisher per
  flow, bounded batches instead of fixed repetition intervals; explicit
  timeout/rotation-failure asserts retained),
  `tests/exec/app_suite_test.cpp`, `execution_manager_test.cpp` (waits for
  ignored SIGTERM via `/proc/<pid>/status` instead of a fixed 250 ms),
  `suite_control_test.cpp`, `state_client_test.cpp`,
  `suite_supervisor_control_test.cpp`, `tests/hub/http_server_test.cpp`
  (`wait_until` poll interval) and
  `tests/metrics/{metric_provider_test,iceoryx2_metric_sink_test,
  metrics_daemon_test,daemon_components_test}.cpp` where readiness is
  observable; timing-window tests stay controlled.
- **SM/PHM helpers:** reduced fixed warmup/drain windows in
  `tests/tools/phmd_safety_loop_helper.cpp` and polling intervals in
  `phmd_identity_helper.cpp`, `sm_recovery_helper.cpp`; SM/PHM events keep
  their protocol order and safety semantics.
- **Heavy suites:** in `tests/metrics/serialization_test.cpp`, the
  abort-accessor child installs a SIGABRT handler that exits with a sentinel
  instead of letting the host core-dump helper sleep ~1 s per abort (still
  proving each mismatched accessor raises SIGABRT; all checks retained); the
  `state_gauge` writer spin yields between sets so the 200 000 read checks
  still race two writers without starving every read, preserving the same
  torn-read race. `nexigen_tracing_tests` and
  `nexigen_architecture_facts_integration_test` have no further safe
  reduction without removing assertions or scenarios; their measured
  residual is recorded below.

Measured targeted before/after times (debug-com unless noted; baseline from
the logs above, after from the same CTest commands after the change):

| Test | Before | After |
|---|---:|---:|
| `nexigen_metrics_tests` | 51.61 s debug-com / 146.4 s coverage-com / 207.3 s coverage | 2.69 s debug-com / 64.29 s coverage-com / 64.14 s coverage (CPU-bound residue below) |
| `nexigen_architecture_facts_integration_test` | 26.0 s | 25.35 s debug-com residual |
| `nexigen_logging_com_daemon_tests` | 24.22 s debug-com / 35.0 s asan-com | 1.55 s debug-com / 2.43 s asan-com |
| `nexigen_run_cli_tests` | 20.61 s | 20.54 s |
| `nexigen_app_suite_tests` | 19.45 s | 18.28 s |
| `nexigen_hub_tests` | 18.78 s | 18.74 s |
| `nexigen_sm_em_ack` | 18.1 s | 2.08 s |
| `nexigen_exec_tests` | 17.73 s | 17.38 s |
| `ex_app_cli_settings` | 15.1 s | 15.15 s |
| `can_virtual_e2e` | 11.98 s | 4.77 s |
| `nexigen_sm_trigger` | 11.6 s | 1.50 s |
| `nexigen_phmd_safety_sections` | 11.4 s | 0.73 s |
| `can_fault_seed_smoke` | 11.1 s | 11.17 s |
| `nexigen_phmd_safety_loop` | 10.4 s | 4.29 s |
| `nexigen_phmd_cli` | 10.4 s | 0.12 s |
| `nexigen_app_runtime_com_tests` | 8.9 s coverage-com | 8.90 s coverage-com |
| `nexigen_recd_smoke` | 8.61 s | 4.42 s |
| `nexigen_logging_tests` | 8.3 s coverage-com | 8.07 s coverage-com |
| `can_heartbeat_smoke` | 8.23 s | 2.34 s |
| `nexigen_sm_root_lifecycle` | 6.8 s | 0.62 s |
| `nexigen_recd_video_smoke` | 6.08 s | 3.13 s |
| `nexigen_sm_lifecycle` | 5.69 s | 0.81 s |
| `quickstart_recorder_smoke` | 5.67 s | 1.17 s |
| `nexigen_phmd_identity` | 5.38 s | 4.49 s |
| `can_decode_smoke` | 5.01 s | 1.70 s |
| `nexigen_can_tool_cli` | 3.94 s | 3.04 s |
| `nexigen_recd_schema_smoke` | ~3 s | 1.67 s |
| `nexigen_hub_cli_tests` | 0.56 s | 0.16 s |
| `nexigen_tracing_tests` | 2.7 s debug / 79.0 s tsan-com | 2.70 s debug / 2.74 s tsan-com |

### D3. Report-only wall-time budgets

`quality/test-cycle-budget.tsv` uses strict grammar
`# scope<TAB>budget_s<TAB>target_date<TAB>adr` with all eight matrix cells
and both coverage tiers. Ceilings started at baseline + ~15 % headroom and
were tightened after the final remeasure to the post-change measured wall time
+ ~15 % integer headroom (see the budget table below and the final matrix /
coverage evidence in Verification).

`cmake/report_test_cycle.py` is a compiler-free stdlib helper:

- CLI: `--root DIR` (default `.`), `--budget PATH`, `--matrix-summary PATH`,
  `--coverage-log PATH`, `--coverage-com-log PATH`, `--self-test`.
- Strict budget parsing: exact header, four tab-separated fields, known scope
  set, positive integer budgets, no duplicates, ISO date or `-`, ADR `-` or an
  existing `docs/adr/<file>.md`.
- Observations: matrix summary `config`/`wall_s` rows and coverage logs'
  last `Total Test time (real) = N sec`; missing files/rows print
  `unknown`/`SKIP` and keep exit 0.
- Output: `scope<TAB>measured_s<TAB>budget_s<TAB>status` (`within`, `OVER`,
  `SKIP`), plus a report-only warning naming every overrun; exit **0** even
  with `OVER`; exit **2** only on malformed budget or usage.
- `--self-test` covers grammar, unknown scope, duplicate/malformed rows,
  missing observations, within/OVER output and exit-0 overrun via temporary
  fixtures; CTest registers it as the compiler-free
  `nexigen_test_cycle_report_selftest`. The helper is never called from
  `scripts/run-quality-gates.sh`, `release_bar.py`, the matrix runner's exit
  status or any failing gate.

### D4. Spec delta and documentation

Added `openspec/changes/test-cycle-performance/specs/quality/definition-of-done/spec.md`
with the report-only wall-time-budget requirement and two scenarios. Updated
this ADR, `docs/agents/quality-gates.md` (full matrix and coverage sections),
`docs/architecture.md`, `docs/agents/architecture-rules.md` refinement log,
`docs/project-brief.md`, `docs/project-overview.md`,
`docs/project-overview-rus.md` (+ regenerated paired `.doc`),
`quality/traceability.tsv` `quality/definition-of-done` tests/note and
`CHANGELOG.md`.

### D5. Residual floors

- `nexigen_metrics_tests` residual is real CPU-bound instrument work after
  removing the 19.3 s serialization abort-dump overhead and the state-gauge
  read starvation: ~0.9 s for 32×1M counter increments, ~0.3–0.4 s each for
  the explicit/exponential MT histogram sweeps, ~0.6 s daemon components and
  ~1.6 s state-gauge race checks in debug-com; sanitizer/coverage tiers scale
  this work proportionally (measured 2.69 s debug-com, 18.27–19.57 s TSan,
  64.14–64.29 s coverage).
- `nexigen_tracing_tests` residual is the intentional 2×500 ms idle-wakeup
  measurement windows (plus 100 ms backoff settle) and the 64 single-core
  mask probes; reducing the window would weaken the wake-up assertion.
- `nexigen_architecture_facts_integration_test` (~24 s) copies a small repo
  fixture per scenario (~0.27 s each) and runs the actual
  `run-quality-gates.sh` / `validate.sh` / git-hook entrypoints; the ~6 s per
  entrypoint is the full static-gate ladder itself (23 Python gates + map and
  vocabulary steps), not test setup, so it stays as measured floor.
- CLI process-startup suites (`nexigen_run_cli_tests`, `nexigen_app_suite_tests`,
  `nexigen_exec_tests`, `nexigen_hub_tests`) are limited by the number of real
  process spawns and daemon/suite lifecycle checks; their readiness polls no
  longer add fixed sleep tails.

## Report-only budget table

Initial ceilings (baseline + ~15 %) are kept in `quality/test-cycle-budget.tsv`
and tightened to the final remeasure; see the file for the authoritative
current rows. The initial table was:

| Scope | Initial budget_s | Final measured_s | Final budget_s |
|---|---:|---:|---:|
| `debug-nocom` | 210 | 87 | 101 |
| `debug-com` | 360 | 168 | 194 |
| `release-nocom` | 120 | 87 | 101 |
| `release-com` | 330 | 165 | 190 |
| `tsan-nocom` | 320 | 115 | 133 |
| `tsan-com` | 610 | 195 | 225 |
| `asan-nocom` | 170 | 99 | 114 |
| `asan-com` | 470 | 195 | 225 |
| `coverage` | 400 | 166.70 | 192 |
| `coverage-com` | 630 | 268.22 | 309 |

Final matrix wall-time sum: 87 + 168 + 87 + 165 + 115 + 195 + 99 + 195 =
**1 111 s ≈ 18 min 31 s** (baseline **2 227 s**, −1 116 s / −50.1 %).
Coverage-tier step wall times dropped from ~343 s to **190 s** (`coverage`) and
~540 s to **323 s** (`coverage-com`), with CTest real 311.89 → **166.70 s** and
467.57 → **268.22 s**. The final budget column is
`ceil(final measured_s × 1.15)`; `report_test_cycle.py` reports all ten rows
`within` and exits 0.

Values are planning/reference ceilings only; an `OVER` is a warning and never
a timing assertion or failure.

## Alternatives rejected

- **Enforced wall-time gates / release-bar rows** — a shared-runner noise
  spike or scheduler jitter would fail an otherwise green commit; timing is
  not a correctness contract. Budgets stay report-only.
- **CTest retries, `--repeat until-pass` or quarantine rows** — hide flaky
  fixtures and violate the flake policy; waits instead became bounded
  readiness checks.
- **Removing/skipping assertions or lowering coverage/ratchet floors** — not
  acceptable; checks, CTest names/order/counts, named skips, scenario bindings
  and coverage floors stay intact.
- **Parallelizing matrix cells or coverage tiers** — forbidden by the machine
  memory/parallelism rule and would change measurement semantics.
- **Changing production code or raising timeouts** — no production behavior,
  API or target changes; timeouts were not inflated, only readiness polls
  replaced fixed sleeps.

## Verification

- `openspec validate test-cycle-performance --strict` passes; archived
  validation passes after close-out.
- `python3 cmake/report_test_cycle.py --self-test` (28 checks) and the report
  over the existing summary/coverage logs exit 0, printing `unknown`/`SKIP`
  for absent observations and report-only warnings for any overrun.
- `python3 cmake/gen_scenario_map.py --self-test/--check`,
  `check_ratchet.py --root .`, `check_traceability.py --root .`,
  `check_complexity.py --threshold 15`, `check_architecture_docs.py --root .`,
  `check_docs_links.py --root .`, `check_vocabulary.py --root .` and
  `scripts/run-quality-gates.sh` pass.
- Affected suites pass in COM and COM-free builds with identical test
  names/counts, existing named skips only, no retries/quarantine, no
  coverage-exclusion/compile-budget/ratchet edits and empty production diff.
  Final matrix counts: 135/133 passed/2 skipped (COM-free cells) and
  242/241 passed/1 skipped (COM cells), zero failures, existing named skips
  only.
- Final canonical coverage tiers and the full sequential eight-cell matrix
  (`-j 64`) pass with all floors green: `coverage` CTest real 166.70 s
  (step 190 s), `coverage-com` CTest real 268.22 s (step 323 s), and all
  eight matrix cells `PASS` with wall times 87/168/87/165/115/195/99/195 s
  (sum 1 111 s, −50.1 % from 2 227 s). These measured values tighten the
  budget rows and are recorded in `CHANGELOG.md` and the table above.
- After archive: modules 19, headers 620 (567 + 53), `source_cpp` 249, CLI
  tools 20, capabilities 198 unchanged; requirements 1 524 → 1 525, scenarios
  4 348 → 4 350, ADRs 66 → 67, archived changes 346 → 347 (sibling active
  change accounted for when refreshing facts).
