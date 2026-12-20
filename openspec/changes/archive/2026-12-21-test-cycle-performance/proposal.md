# Proposal

## Why

The canonical eight-cell matrix currently takes **2 227 s ≈ 37 min 7 s** of
wall time (`build-matrix/test-matrix-summary.tsv`: `debug-nocom` 181 s,
`debug-com` 311 s, `release-nocom` 103 s, `release-com` 281 s, `tsan-nocom`
275 s, `tsan-com` 528 s, `asan-nocom` 142 s, `asan-com` 406 s). The canonical
coverage tiers add **~343 s** (`coverage`, CTest real 311.89 s) and **~540 s**
(`coverage-com`, CTest real 467.57 s). This slows every architecture wave and
local feedback loop, and fixed sleeps in daemon/e2e smoke fixtures are a
standing flaky-risk surface.

The slowest tests in the current canonical logs are concentrated in a small set
of daemon/e2e/smoke fixtures and a few heavy suites:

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
| 20 | `nexigen_sm_root_lifecycle` | 6.8 s coverage-com | SM lifecycle smoke |

Also notable in sanitizer cells: `nexigen_tracing_tests` 79.0 s tsan-com;
`nexigen_recd_video_smoke` 6.1 s and `nexigen_sm_lifecycle` 5.7 s in
coverage-com. Many of these use fixed `sleep_for`/`sleep 0.1`/`sleep 0.5`/
`sleep 2` startup and teardown waits and repeated daemon/bus restarts. There is
no documented wall-time budget for matrix cells or coverage tiers, so growth is
invisible until a run feels slow.

Baseline on clean `HEAD 56ae8db` (2026-12-20, after
`disambiguate-scenario-headings`): 19 modules, 620 headers (567 public + 53
detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 524
requirements, 4 348 scenarios, 66 ADRs, 346 archived changes. A sibling active
change `disambiguate-remaining-scenario-headings` is present and is spec/docs-
only; refresh `expected-facts.tsv` before archiving if it lands first.

## What Changes

- **Profile the top-20 slowest CTest tests and record the baseline** in
  `docs/adr/0068-test-cycle-performance.md`: per-test times from
  `build-matrix/*/matrix-ctest.log`/`LastTest.log` and coverage logs, plus the
  matrix cell wall times and coverage-tier step times above. Keep the top-20
  ranking and before/after table in the ADR (no generated logs committed).
- **Optimize repeated daemon/e2e smoke fixtures and fixed waits** in existing
  test code/scripts only, preserving test names, assertions, coverage and
  scenario bindings:
  - replace fixed startup/teardown sleeps with bounded readiness polling /
    event-driven waits in `tests/logging/log_daemon_test.cpp`,
    `tests/hw/can/can_virtual_e2e.sh`, `can_decode_smoke.sh`,
    `can_heartbeat_smoke.sh`, `tests/tools/recd_*.sh`, `tests/app/
    quickstart_recorder_smoke.sh`, `tests/exec/cli_test.sh`,
    `tests/hub/hub_cli_test.sh`, `tests/tools/can_tool_cli_test.sh`, and the
    SM/PHM helper scripts/drivers;
  - reuse one daemon/bus/collector instance per script phase where phases are
    independent, remove duplicate starts/restarts, and keep generous bounded
    timeouts (no retries, no quarantine, no timeout inflation);
  - replace fixed waits with `wait_until`/condition/event readiness in
    `tests/exec/app_suite_test.cpp`, `execution_manager_test.cpp`,
    `suite_control_test.cpp`, `state_client_test.cpp`, `tests/hub/
    http_server_test.cpp`, `tests/metrics/{metric_provider,iceoryx2_metric_sink,
    metrics_daemon,daemon_components}_test.cpp`, and SM/PHM helpers where the
    scenario does not specifically test a sleep/timeout path;
  - profile the CPU-heavy suites (`nexigen_metrics_tests`,
    `nexigen_tracing_tests`, `nexigen_architecture_facts_integration_test`) and
    optimize only redundant setup/loop work without reducing assertions,
    coverage, strict latency gates or test matrix semantics; record any
    residual as a measured floor in ADR 0068.
- **Introduce documented report-only wall-time budgets.**
  - Add `quality/test-cycle-budget.tsv` with strict grammar
    `# scope<TAB>budget_s<TAB>target_date<TAB>adr` for the eight matrix cells
    (`debug-nocom` … `asan-com`) and the two coverage tiers (`coverage`,
    `coverage-com`). Initial documented ceilings are the measured baseline
    plus ~15 % headroom (`debug-nocom` 210, `debug-com` 360, `release-nocom`
    120, `release-com` 330, `tsan-nocom` 320, `tsan-com` 610, `asan-nocom`
    170, `asan-com` 470, `coverage` 400, `coverage-com` 630); after the
    optimized remeasure, tighten each row to post-change measured + ~15 %
    headroom and record both in ADR 0068. All rows cite ADR 0068 and
    `target_date` `-`.
  - Add a compiler-free report helper `cmake/report_test_cycle.py` (and CTest
    `nexigen_test_cycle_report_selftest`): parses the budget file, reads
    `build-matrix/test-matrix-summary.tsv` and optional coverage logs, prints
    scope / measured / budget / status, exits 0 with a warning on overrun,
    prints `SKIP`/unknown for missing observations, and exits 2 only on
    malformed budget/usage. It is never wired into a failing gate, release bar
    or matrix exit status.
  - Add a `quality/definition-of-done` spec delta adding the report-only
    wall-time-budget requirement and its overrun/self-test scenarios; add
    ADR 0068, update `docs/agents/quality-gates.md` (full test matrix and
    coverage sections, budget table and report-only rule),
    `docs/architecture.md`, `docs/agents/architecture-rules.md` refinement log,
    project brief/overviews if test-cycle facts are mentioned,
    `quality/traceability.tsv` `quality/definition-of-done` note/tests,
    `CHANGELOG.md`, and regenerate the paired Russian `.doc` if changed.

## Capabilities

### Modified Capabilities

- `quality/definition-of-done`: add the requirement that matrix-cell and
  coverage-tier wall-time budgets are documented in
  `quality/test-cycle-budget.tsv` and enforced only as a report-only warning,
  with a compiler-free self-test and no failure on overrun.

## Impact

- **Files:** affected test sources/scripts under `tests/` and `tests/tools/`
  (wait/readiness and fixture-reuse optimizations only), `cmake/
  report_test_cycle.py`, `quality/test-cycle-budget.tsv`,
  `tests/CMakeLists.txt` (compiler-free self-test CTest entry only),
  `quality/traceability.tsv`, `docs/adr/0068-test-cycle-performance.md`,
  `openspec/changes/test-cycle-performance/specs/quality/definition-of-done/spec.md`,
  `docs/agents/{quality-gates,architecture-rules}.md`, `docs/architecture.md`,
  project brief/overviews (+ paired Russian `.doc` if changed),
  `CHANGELOG.md`.
- **No production edits:** no `include/`, `src/`, `tools/` product code, public
  API, targets, module graph, coverage exclusions, compile budgets, ratchet
  floors or production latency/behavior changes. Test assertions, test names,
  CTest names/order, named skips and coverage floors stay intact; no retries or
  quarantine rows.
- **Gates:** `openspec validate test-cycle-performance --strict`;
  `python3 cmake/report_test_cycle.py --self-test` and report on existing
  summary/coverage logs; `gen_scenario_map.py --self-test/--check`,
  `check_ratchet.py`, `check_traceability.py`, `check_architecture_docs.py`,
  `check_docs_links.py`, `check_vocabulary.py`, `check_complexity.py
  --threshold 15`, `scripts/run-quality-gates.sh`; affected suites in COM and
  COM-free builds; canonical coverage tiers sequentially with `-j 64`; full
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`; archive facts and
  `--check-change-facts`.
- **Expected facts after archive (baseline current):** modules 19, headers 620
  (567 public + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198
  unchanged; requirements 1 524 → 1 525, scenarios 4 348 → 4 350 (new
  report-only-budget requirement with two scenarios), ADRs 66 → 67, archived
  changes 346 → 347. Refresh the baseline if the sibling active change archives
  first.
  Post-archive note (2026-12-21): the follow-up
  `disambiguate-remaining-scenario-headings` raised the tree total to 348
  archived changes; see [amendment.md](amendment.md) for the correction.
