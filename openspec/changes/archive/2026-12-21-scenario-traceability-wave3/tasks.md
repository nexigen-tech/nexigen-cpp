# Tasks

Run heavy builds/tests/coverage/matrix sequentially with `-j 64`; never run two
heavy jobs concurrently (AGENTS.md). Tests/annotations, ratchet and docs only:
no production code/header/API/behavior changes, no lowering/removing existing
bindings, no comment-only false annotations, no new compiled targets unless
strictly unavoidable (prefer existing suites). Keep test CCN ≤12 target
(≤15 hard). Do not add retries/quarantine or change `quality/test-cycle-budget.tsv`.

## 0. Baseline and mapping

- [x] 0.1 Confirm clean baseline at `HEAD 598e118`: 19 modules, 620 headers
  (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 525 requirements, 4 351 scenarios, 67 ADRs, 350 archived changes; no active
  changes. `quality/scenario-map.tsv` = 433 data rows / 433 unique annotations;
  global share 433/4351 = 9.95 % (floor 9.95), residual 3 918; `quality/ratchet.tsv`
  = 61 gates. Confirm 0 duplicate scenario headings; stop if active changes or
  unexpected dirty files overlap.
- [x] 0.2 Capture exact scenario headings from
  `openspec/specs/<capability>/spec.md` for `exec/app-suite` (134),
  `metrics/metric-provider` (81), `com/event-system` (61),
  `logging/file-logger` (62) = **338**. Build a mapping table
  `capability#scenario -> test file/test function or assertion` and save it in
  ADR 0069/evidence (no raw logs committed). For every heading decide either
  (a) an existing assertion verifies it, or (b) add a focused deterministic
  assertion/test in an existing suite before annotating. Map meta headings
  (`Existing app-suite tests pass unchanged`, `Post-refactor lizard report`)
  only to real deterministic suite/CCN checks; never annotate a comment alone.

## 1. Add truthful wave-3 scenario bindings

- [x] 1.1 Bind all 134 `exec/app-suite` scenarios in existing `tests/exec/`
  suites (`app_suite_test.cpp`, `execution_manager_test.cpp`,
  `suite_control_test.cpp`, `suite_supervisor_control_test.cpp`,
  `state_client_test.cpp`, `registry_test.cpp`, `manifest_accessor_test.cpp`,
  `suite_helpers_test.cpp`, `execution_time_budgets_test.cpp`, `cli_test.sh`,
  etc.): manifest schema/validation, metadata/suite dir, detached launch,
  restart/impact/degrade/not-impact, status/stop, launch settings/log level,
  artifact/attempt dirs, cold-path supervision, serialization/state machine,
  split functions, Function Group config/initial state, platform-control/
  trust/resource-group validation. Add focused deterministic assertions where
  missing; place exact `// @scenario exec/app-suite#<exact heading>` (or shell
  `# @scenario`) beside the checking assertion/test. Preserve existing
  assertions/names; test CCN ≤15.
- [x] 1.2 Bind all 81 `metrics/metric-provider` scenarios in existing
  `tests/metrics/` suites (`metric_provider_test.cpp`, `metrics_daemon_test.cpp`,
  `iceoryx2_metric_sink_test.cpp`, `daemon_components_test.cpp`,
  `meter_test.cpp`, `serialization_test.cpp`, `latency_test.cpp`,
  `compile_surface/meter_*` probes where exact): factory/passkey, registry/
  alignment/capacity, meter creation, harvesting/period/affinity, control plane/
  shutdown, serialization, race/change-detection publishing, concepts,
  quiescence, diagnostics binding/transitions, lookup, declaration/support
  surfaces. Add focused assertions where missing and exact annotations.
- [x] 1.3 Bind all 61 `com/event-system` scenarios in existing `tests/com/`
  suites (`event_system_transport_test.cpp`,
  `event_system_vocabulary_test.cpp`, `event_system_waitset_test.cpp`,
  `event_system_test_support.*`, `event_system_test_main.cpp`): header/
  timestamp/provenance, event payload, channel limits/service sharing, publish/
  notify/epoch/loss detection, waiting/multiplexing/waitset activation,
  hardware gateway, channel factory, diagnostics/serialization and
  multi-publisher sequence tracking. Add focused assertions where missing and
  exact annotations.
- [x] 1.4 Bind all 62 `logging/file-logger` scenarios in existing
  `tests/logging/` suites (`file_logger_test.cpp`, `rotation_test.cpp`,
  `settings_test.cpp`, `async_worker_test.cpp`, `affinity_test.cpp`,
  `logger_core_test.cpp`, `log_frame_test.cpp`, `logging_test_support.*`,
  `iceoryx2_logger_test.cpp` and existing script/example checks where exact):
  JSONL output/batching/throttle/dropped summaries/idle backoff/scheduled and
  size rotation/flush barrier/vocabulary/config/anti-spam/placement/background
  pool. Add focused assertions where missing and exact annotations.
- [x] 1.5 Regenerate `quality/scenario-map.tsv` with `python3
  cmake/gen_scenario_map.py --root .`: verify **771 data rows / 771 unique
  annotations** (exec 227/459, com 134/197, metrics 81/342, logging 62/397;
  global 771/4351 = 17.72 %), all headings recognized, source paths under
  `tests/`, zero duplicate annotation pairs/headings. Run `gen_scenario_map.py
  --self-test` and `--root . --check`; existing 433 bindings preserved.

## 2. Ratchet, ADR and documentation

- [x] 2.1 Update only `traceability.scenario` rows in `quality/ratchet.tsv`
  (61 → 63 gates):
  - global `-` floor `9.95 → 17.72`, target 100.0 dated 2027-03-31, ADR
    `0069-scenario-traceability-wave3.md`;
  - `exec` floor `20.26 → 49.45`, ADR 0069;
  - `com` floor `37.05 → 68.02`, ADR 0069;
  - add `metrics` floor `23.68` and `logging` floor `15.61`, target 100.0
    dated 2027-03-31, ADR 0069;
  - keep `app` 40.82, `core` 8.63, `canopen` 8.10, `hw` 7.29 and `synchro`
    100.0 dateless rows byte-identical. If final counts differ, use actual
    truncated floor and record it in ADR 0069; never lower/remove a row. Run
    `python3 cmake/check_ratchet.py --root .` (63 gates) and
    `gen_scenario_map.py --root . --check`.
- [x] 2.2 Write/finalize `docs/adr/0069-scenario-traceability-wave3.md`
  (Accepted, 2026-12-21): baseline 433/4351=9.95 %, capability/wave table (338
  additions), exact annotation-to-test mapping/evidence, no-false-binding rule,
  ratchet rows/63 gates, residual 3 580 unbound scenarios and next-wave
  candidates (`hw/can/viewer` 96, `chrono/time-base` 57, `exec/logging` 55,
  `recorder/raw-storage` 54, `hub/http-api` 54, etc.), rejected alternatives
  and verification evidence. Keep `.openspec.yaml` `skip_specs: true`; no spec
  delta (main `quality/definition-of-done` requirement already covers staged
  module floors and duplicate-heading rejection).
- [x] 2.3 Update `docs/agents/quality-gates.md` scenario-binding section
  (wave-3: 771/4351 = 17.72 %, floors global 17.72, `app` 40.82, `com` 68.02,
  `exec` 49.45, `metrics` 23.68, `logging` 15.61, `core` 8.63, `canopen` 8.10,
  `hw` 7.29, `synchro` 100.0, residual 3 580; duplicate-heading gate note
  retained), `docs/architecture.md` traceability row, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (+ regenerate
  `docs/project-overview-rus.doc` with `python3 scripts/regenerate-rus-docs.py`),
  `quality/traceability.tsv` `quality/definition-of-done` note/tests and
  `CHANGELOG.md`. Run `check_docs_links.py`, `check_architecture_docs.py
  --root .`, `check_traceability.py`, `check_vocabulary.py`.

## 3. Verification and archive

- [x] 3.1 Run final static gates sequentially: `python3
  cmake/gen_scenario_map.py --self-test`, `python3
  cmake/gen_scenario_map.py --root . --check`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `python3 cmake/report_test_cycle.py
  --self-test`, `openspec validate scenario-traceability-wave3 --strict`, and
  `openspec validate --archived --strict` (350 passed / 0 failed before this
  change is archived).
- [x] 3.2 Run affected suites sequentially in COM and COM-free builds
  (exec/app-suite/suite-control/registry/state-client/CLI; metrics/provider/
  daemon/sink/compile probes; com/event-system transport/waitset/vocabulary;
  logging/file-logger/rotation/settings/affinity/async/core), confirming all
  existing assertions and CTest names/order unchanged and new assertions
  deterministic. Confirm no production/header/source/tool/CMake edits and no
  coverage-exclusion/compile-budget/test-cycle-budget/ratchet-row edits outside
  `traceability.scenario`.
- [x] 3.3 Run canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage`, `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` as required) to verify all floors/exclusions
  stay green; then full sequential eight-cell `scripts/run-test-matrix.sh -j 64`:
  all eight cells PASS, zero failures, only existing named skips. Run `python3
  cmake/report_test_cycle.py --root .` as report-only and record timings in ADR
  0069/CHANGELOG; do not tighten or fail budgets in this change. Do not commit
  generated logs/reports.
- [x] 3.4 Inspect `git diff --name-status` for planned files only (tests/
  annotations, `quality/{scenario-map.tsv,ratchet.tsv,traceability.tsv}`,
  ADR/docs/changelog; no `include/`, `src/`, `tools/`, spec delta, coverage
  exclusions or compile budgets). Run `graphify update .`, archive the change,
  run `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean), verify facts: modules 19, headers 620 (567+53), `source_cpp` 249,
  CLI tools 20, capabilities 198, requirements 1 525, scenarios 4 351 unchanged;
  ADRs 67 → 68, archived changes 350 → 351. Run `--check-change-facts` on the
  archived change and on affected predecessor archives per quality-gates item 7
  (add amendments if their after-facts moved); confirm `openspec list` empty and
  `git status` clean after commit.

## Workflow follow-up

- Residual after wave 3: 3 580 unbound scenarios (17.72 % bound). Next-wave
  candidates (separate changes, same truthful mechanism): `hw/can/viewer` 96,
  `chrono/time-base` 57, `exec/logging` 55, `recorder/raw-storage` 54,
  `hub/http-api` 54, `quality/definition-of-done` 54, `tracing/tracer-provider`
  53, `logview/presentation` 50, `app/command-line` 49, etc. Do not
  bulk-annotate; reuse module-floor ratchet and uniqueness gate.

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
