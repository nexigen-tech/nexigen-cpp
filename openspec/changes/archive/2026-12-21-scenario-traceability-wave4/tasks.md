# Tasks

Run heavy builds/tests/coverage/matrix sequentially with `-j 64`; never run two
heavy jobs concurrently (AGENTS.md). Tests/annotations, generator scan roots,
ratchet and docs only: no production/header/`src/`/tool implementation/CMake
changes, no lowering/removing existing bindings, no comment-only false
annotations, no new compiled targets unless strictly unavoidable (prefer
existing suites/files). Keep test CCN ≤12 target (≤15 hard). Do not add
retries/quarantine or change `quality/test-cycle-budget.tsv`.

## 0. Baseline and mapping

- [x] 0.1 Confirm clean baseline at `HEAD 2133cc11`: 19 modules, 620 headers
  (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 526 requirements, 4 356 scenarios, 70 ADRs, 354 archived changes; no active
  changes. `quality/scenario-map.tsv` = 776 data rows / 776 unique annotations;
  global share 776/4356 = 17.81 % (floor 17.72), residual 3 580;
  `quality/ratchet.tsv` = 63 gates. All 23 archives with `expected-facts.tsv`
  pass `--check-change-facts`; 0 duplicate scenario headings. Stop if active
  changes or overlapping dirty files exist.
- [x] 0.2 Capture exact scenario headings from
  `openspec/specs/<capability>/spec.md` for `hw/can/viewer` (96),
  `logging/multi-producer` (58), `chrono/time-base` (57), `exec/logging` (55)
  = **266**. Build a mapping table
  `capability#scenario -> test file/test function or assertion` and save it in
  ADR 0072/evidence (no raw logs committed). For every heading decide either
  (a) an existing assertion verifies it, or (b) add a focused deterministic
  assertion/test in an existing suite before annotating. Never annotate a
  comment alone; record bounded-evidence approaches truthfully in ADR 0072.

## 1. Extend scenario-map scanner to tool-local tests

- [x] 1.1 Extend `cmake/gen_scenario_map.py` `annotations(root)` to scan both
  `tests/**` and `tools/*/tests/**` (existing directories only; same
  `.cpp`/`.hpp`/`.sh`/`.py` suffix set, exact annotation/validation/duplicate
  rules, `test_id` and TSV schema unchanged); update the module docstring.
  Extend `gen_scenario_map.py --self-test` with a synthetic
  `tools/nexigen-demo/tests/demo_test.cpp` annotation proving tool-local
  source paths are accepted and recorded; keep existing self-test fixtures
  green.
- [x] 1.2 Update `docs/agents/quality-gates.md` scenario-binding wording to
  state annotations are scanned under `tests/` and tool-local
  `tools/*/tests/` (C++/header `//`, shell/Python `#`). Update
  `quality/traceability.tsv` rows for `hw/can/viewer` and
  `hw/can/viewer-session` to include `nexigen_canview_tests` where it actually
  executes those tests; verify `python3 cmake/check_traceability.py --root .`.
  Run `python3 cmake/gen_scenario_map.py --self-test` and confirm existing
  776 bindings are unchanged before new annotations.

## 2. Add truthful wave-4 scenario bindings

- [x] 2.1 Bind all 96 `hw/can/viewer` scenarios in existing
  `tools/nexigen-canview/tests/` sources/scripts (`capture_test.cpp`,
  `views_test.cpp`, `time_test.cpp`, `heatmap_test.cpp`, `model_test.cpp`,
  `session_test.cpp`, `config_test.cpp`, `cli_test.cpp`, `ring_test.cpp`,
  `resources_test.cpp`, `pane_list_test.cpp`, `canopen_test.cpp`,
  `canopen_presentation_test.cpp`, `acceptance_test.sh`,
  `exit_code_test.sh`, `graceful_shutdown_test.sh`): read-only capture/
  channels/loss classification/history/records/views/clone/export/filter/find/
  time/heatmap/bit-activity/memory/resource guard/UI action/CLI/config/
  failure isolation/shutdown/vocabulary/status/view titles. Add focused
  deterministic assertions in existing test files where missing; preserve
  existing test names/assertions; no production canview changes.
- [x] 2.2 Bind all 58 `logging/multi-producer` scenarios in existing
  `tests/logging/` suites (`producer_test.cpp`, `async_worker_test.cpp`,
  `worker_test.cpp`, `suppression_test.cpp`, `quiescence_test.cpp`,
  `stress_test.cpp`, `throughput_test.cpp`, `logger_core_test.cpp`,
  `log_record_test.cpp`, `spam_protection_test.cpp`, `logging_test_support.*`):
  shard storage/registration/drop accounting/flush barriers/status/idle
  wake/summaries/slot reuse/adoption/live-pool/sink contract/meter counters/
  flush failure bounds. Add focused assertions where missing and exact
  annotations.
- [x] 2.3 Bind all 57 `chrono/time-base` scenarios in existing
  `tests/chrono/` suites (`time_base_test.cpp`, `chrono_test.cpp`,
  `branch_depth_test.cpp`, `provider_counters_test.cpp`): canonical scale/
  domain coefficients/seqlock/status/heartbeat/history/attach/epochs/holdover/
  fail-fast/daemon config/post-hoc resolution/UTC/serialization/any-to-any/
  1 Hz snapshot/RT/hardware modes/diagnostics/certification/jitter probes. Add
  focused assertions where missing and exact annotations.
- [x] 2.4 Bind all 55 `exec/logging` scenarios in existing `tests/exec/` suites
  (`execution_manager_logging_test.cpp`, `app_suite_test.cpp`,
  `em_orchestration_test.cpp`, `suite_control_test.cpp`,
  `suite_supervisor_control_test.cpp`, `cli_test.sh`, `state_client_test.cpp`,
  `instance_io_test.cpp`, `execution_time_budgets_test.cpp`,
  `execution_time_budgets_com_test.cpp`): JSONL diagnostics/location/append/
  affinity/CLI records/lifecycle events/fork safety/best-effort/cold path/
  state-write failures/level resolution/settings/anti-spam. Add focused
  assertions where missing and exact annotations.
- [x] 2.5 Regenerate `quality/scenario-map.tsv` with `python3
  cmake/gen_scenario_map.py --root .`: verify **1 042 data rows / 1 042 unique
  annotations** (hw 123/370, logging 120/397, chrono 57/233, exec 282/459;
  global 1 042/4 356 = 23.92 %), all headings recognized, source paths under
  `tests/` or `tools/*/tests/`, zero duplicate annotation pairs/headings.
  Run `gen_scenario_map.py --self-test` and `--root . --check`; existing 776
  bindings preserved.

## 3. Ratchet, ADR and documentation

- [x] 3.1 Update only `traceability.scenario` rows in `quality/ratchet.tsv`
  (63 → 64 gates):
  - global `-` floor `17.72 → 23.92`, target 100.0 dated 2027-03-31, ADR
    `0072-scenario-traceability-wave4.md`;
  - `hw` floor `7.29 → 33.24`, ADR 0072;
  - `logging` floor `15.61 → 30.22`, ADR 0072;
  - add `chrono` floor **24.46**, target 100.0 dated 2027-03-31, ADR 0072;
  - `exec` floor `49.45 → 61.43`, ADR 0072;
  - keep `app` 40.82, `com` 68.02, `metrics` 23.68, `core` 8.63, `canopen`
    8.10 and `synchro` 100.0 dateless rows byte-identical. If final counts
    differ, use actual truncated floor and record it in ADR 0072; never
    lower/remove a row. Run `python3 cmake/check_ratchet.py --root .` (64
    gates) and `gen_scenario_map.py --root . --check`.
- [x] 3.2 Write/finalize `docs/adr/0072-scenario-traceability-wave4.md`
  (Accepted, 2026-12-21): baseline 776/4356=17.81 %, capability/wave table
  (266 additions), exact annotation-to-test mapping/evidence, tool-local
  scanner decision, ratchet rows/64 gates, residual 3 314 unbound scenarios
  and next-wave candidates (`quality/definition-of-done` 55,
  `recorder/raw-storage` 54, `hub/http-api` 54, `tracing/tracer-provider` 53,
  `logview/presentation` 50, `app/command-line` 49, etc.), rejected
  alternatives and verification evidence. Keep `.openspec.yaml`
  `skip_specs: true`; no spec delta.
- [x] 3.3 Update `docs/agents/quality-gates.md` scenario-binding section
  (wave-4: 1 042/4 356 = 23.92 %, floors global 23.92, `hw` 33.24, `logging`
  30.22, `chrono` 24.46, `exec` 61.43, unchanged `app` 40.82, `com` 68.02,
  `metrics` 23.68, `core` 8.63, `canopen` 8.10, `synchro` 100.0, residual
  3 314, tool-local `tools/*/tests/` scan and duplicate-heading gate note),
  `docs/architecture.md` traceability row, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (+ regenerate
  `docs/project-overview-rus.doc` with `python3 scripts/regenerate-rus-docs.py`),
  `quality/traceability.tsv` `quality/definition-of-done` note/tests and
  `CHANGELOG.md`. Sync stale `771 / 4351 = 17.72 %` active prose to the final
  wave-4 values. Run `check_docs_links.py`, `check_architecture_docs.py
  --root .`, `check_traceability.py`, `check_vocabulary.py`.

## 4. Verification and archive

- [x] 4.1 Run final static gates sequentially: `python3
  cmake/gen_scenario_map.py --self-test`, `python3
  cmake/gen_scenario_map.py --root . --check`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `python3 cmake/report_test_cycle.py
  --self-test`, `openspec validate scenario-traceability-wave4 --strict`, and
  `openspec validate --archived --strict` (354 passed / 0 failed before this
  change is archived).
- [x] 4.2 Run affected suites sequentially in COM and COM-free builds
  (logging/multi-producer, chrono/time-base, exec/logging) and
  `nexigen_canview_tests` in a canview/viewers build (`scripts/validate.sh
  --tier viewers --j 64` or configured `-DNEXIGEN_BUILD_CANVIEW=ON` tree),
  confirming all existing assertions and CTest names/order unchanged and new
  assertions deterministic. Confirm no production/header/source/tool
  implementation/CMake edits and no coverage-exclusion/compile-budget/
  test-cycle-budget/ratchet-row edits outside `traceability.scenario`.
- [x] 4.3 Run canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage`, `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` as required) to verify all floors/exclusions
  stay green; then full sequential eight-cell `scripts/run-test-matrix.sh
  -j 64`: all eight cells PASS, zero failures, only existing named skips. Run
  `python3 cmake/report_test_cycle.py --root .` as report-only and record
  timings in ADR 0072/CHANGELOG; do not tighten or fail budgets in this
  change. Do not commit generated logs/reports.
- [x] 4.4 Inspect `git diff --name-status` for planned files only (tests/
  tool-local tests annotations, `cmake/gen_scenario_map.py`,
  `quality/{scenario-map.tsv,ratchet.tsv,traceability.tsv}`, ADR/docs/
  changelog; no production/CMake/spec delta/coverage exclusions/compile
  budgets). Run `graphify update .`, archive the change, run `python3
  cmake/check_architecture_docs.py --root . --write` twice (second clean),
  verify facts: modules 19, headers 620 (567+53), `source_cpp` 249, CLI tools
  20, capabilities 198, requirements 1 526, scenarios 4 356 unchanged; ADRs
  70 → 71, archived changes 354 → 355. Because the normal gate now enforces
  archived facts, run `--check-change-facts` on the archived change and on all
  23 predecessor archives with `expected-facts.tsv`; add append-only
  `amendment.md` entries (`adrs: 71`, `archived_changes: 355` and any other
  moved actual value) with exact references in the same commit; verify
  `scripts/run-quality-gates.sh` green and confirm `openspec list` empty and
  `git status` clean after commit.

## Workflow follow-up

- Residual after wave 4: 3 314 unbound scenarios (23.92 % bound). Next-wave
  candidates (separate changes, same truthful mechanism): `quality/definition-of-done`
  55, `recorder/raw-storage` 54, `hub/http-api` 54, `tracing/tracer-provider`
  53, `logview/presentation` 50, `app/command-line` 49, `recorder/telemetry-capture`
  47, `recorder/export` 47, `logging/logging-settings` 47, `canopen/core` 47,
  etc. Do not bulk-annotate; reuse module-floor ratchet, uniqueness gate and
  tool-local scanner.
