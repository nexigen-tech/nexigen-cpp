# Proposal

## Why

Scenario traceability is at **776 / 4 356 = 17.81 %** (global floor 17.72,
target 100 dated 2027-03-31), leaving **3 580** unbound scenarios. The mechanism
is mature: truthful annotations, staged module floors, duplicate-heading
rejection, and — after `enforce-archived-facts` — automatic archive-fact
validation. The next wave should bind the next largest unbound capabilities
rather than add more governance work.

Selected wave-4 capabilities (all currently 0 bound):

| Capability | Scenarios | Module | Why now |
|---|---:|---|---|
| `hw/can/viewer` | 96 | `hw` | full canview capture/model/time/heatmap/session/UI-contract surface |
| `logging/multi-producer` | 58 | `logging` | sharded producers, flush barriers, drop summaries, slot reuse, flush failures |
| `chrono/time-base` | 57 | `chrono` | domain map, seqlock publication, clients, holdover, serialization, hardware/daemon paths |
| `exec/logging` | 55 | `exec` | ExecutionManager diagnostics, affinity, lifecycle logging, settings, best-effort paths |
| **Total** | **266** | | |

Expected result: **1 042 / 4 356 = 23.92 %** (1 042/4 356 = 23.9210 %, share
truncated down to 23.92), residual **3 314** unbound scenarios. New/raised
module floors (share truncated down to two decimals; target 100.0 dated
2027-03-31, ADR 0072):

| Scope | Bound / scenarios | Measured share | Floor |
|---|---:|---:|---:|
| `-` global | 1 042 / 4 356 | 23.92 % (23.9210 %) | **23.92** (was 17.72) |
| `hw` | 123 / 370 | 33.24 % (33.2432 %) | **33.24** (was 7.29) |
| `logging` | 120 / 397 | 30.23 % (30.2267 %) | **30.22** (was 15.61) |
| `chrono` | 57 / 233 | 24.46 % (24.4635 %) | **24.46** (new) |
| `exec` | 282 / 459 | 61.44 % (61.4379 %) | **61.43** (was 49.45) |

Keep existing `app` 40.82, `com` 68.02, `metrics` 23.68, `core` 8.63,
`canopen` 8.10 and `synchro` 100.0 rows byte-identical. Ratchet grows 63 → **64
gates** (new `chrono` row).

Baseline on clean `HEAD 2133cc11` (2026-12-21, after `enforce-archived-facts`):
19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 526 requirements, 4 356 scenarios, 70 ADRs,
354 archived changes; no active changes. All 23 archived changes with
`expected-facts.tsv` pass `--check-change-facts` (normal gate enforces them);
`quality/scenario-map.tsv` has 776 data rows / 776 unique annotations;
all 4 356 scenario headings are unique and duplicate headings fail
`gen_scenario_map.py`.

## What Changes

- **Bind all 266 scenarios of the four wave-4 capabilities** with exact,
  truthful `@scenario <capability>#<Scenario: heading>` annotations in existing
  test sources only, placed beside deterministic assertions that verify the
  heading:
  - `hw/can/viewer` (96) in the existing tool-local headless suite
    `tools/nexigen-canview/tests/` (`capture_test.cpp`, `views_test.cpp`,
    `time_test.cpp`, `heatmap_test.cpp`, `model_test.cpp`,
    `session_test.cpp`, `config_test.cpp`, `cli_test.cpp`, `ring_test.cpp`,
    `resources_test.cpp`, `pane_list_test.cpp`, `canopen_test.cpp`,
    `canopen_presentation_test.cpp`, and existing `*_test.sh` scripts);
  - `logging/multi-producer` (58) in existing `tests/logging/` suites
    (`producer_test.cpp`, `async_worker_test.cpp`, `worker_test.cpp`,
    `suppression_test.cpp`, `quiescence_test.cpp`, `stress_test.cpp`,
    `throughput_test.cpp`, `logger_core_test.cpp`, etc.);
  - `chrono/time-base` (57) in existing `tests/chrono/` suites
    (`time_base_test.cpp`, `chrono_test.cpp`, `branch_depth_test.cpp`,
    `provider_counters_test.cpp`);
  - `exec/logging` (55) in existing `tests/exec/` suites
    (`execution_manager_logging_test.cpp`, `app_suite_test.cpp`,
    `em_orchestration_test.cpp`, `suite_control_test.cpp`,
    `suite_supervisor_control_test.cpp`, `cli_test.sh`, `state_client_test.cpp`,
    `instance_io_test.cpp`, `execution_time_budgets_test.cpp`,
    `execution_time_budgets_com_test.cpp`, etc.).
  Add a focused deterministic assertion/test in the same existing suite when a
  scenario has no verifying check; preserve existing test names/order/assertions;
  test CCN ≤12 target (≤15 hard); no fixed sleeps, retries, quarantine, timeout
  inflation or production hooks. No production/header/`src/`/tool implementation
  edits and no new compiled targets or CMake changes.
- **Extend the scenario-map scanner to tool-local tests:** because
  `hw/can/viewer` assertions live under `tools/nexigen-canview/tests/`, extend
  `cmake/gen_scenario_map.py` annotations scanning from `tests/` to
  `tests/` plus `tools/*/tests/` (same `.cpp`/`.hpp`/`.sh`/`.py` suffix set,
  same exact annotation/capability/scenario validation, same duplicate rules
  and `test_id`/schema). Add a self-test fixture proving a tool-local annotation
  is accepted and its source path is recorded; update the scenario-binding
  wording in `docs/agents/quality-gates.md`. Update `quality/traceability.tsv`
  rows for `hw/can/viewer`/`hw/can/viewer-session` to include
  `nexigen_canview_tests` where it actually executes those tests.
- **Raise the global and module ratchet rows** in `quality/ratchet.tsv` from
  the measured shares above (63 → 64 gates):
  - global `-`: floor 17.72 → **23.92**, ADR 0072;
  - `hw`: floor 7.29 → **33.24**, ADR 0072;
  - `logging`: floor 15.61 → **30.22**, ADR 0072;
  - add `chrono` floor **24.46**, ADR 0072;
  - `exec`: floor 49.45 → **61.43**, ADR 0072;
  - keep `app` 40.82, `com` 68.02, `metrics` 23.68, `core` 8.63, `canopen`
    8.10 and `synchro` 100.0 rows byte-identical. Never lower/remove a row.
  Regenerate `quality/scenario-map.tsv`: **1 042 data rows / 1 042 unique
  annotations**, global **1 042 / 4 356 = 23.92 %**, residual **3 314**.
- **ADR 0072 and documentation sync.** Add
  `docs/adr/0072-scenario-traceability-wave4.md` (Accepted, 2026-12-21) with
  baseline, capability table, truthful annotation-to-test mapping/evidence,
  tool-local scanner decision, new floors, residual 3 314, next-wave candidates
  and verification. Update `docs/agents/quality-gates.md` scenario-binding
  section (wave-4 stats, floors, tool-local `tools/*/tests/` scanning),
  `docs/architecture.md` traceability row, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (+ regenerate
  `docs/project-overview-rus.doc` with `python3 scripts/regenerate-rus-docs.py`),
  `quality/traceability.tsv` `quality/definition-of-done` note/tests, and
  `CHANGELOG.md`. Sync the currently stale `771 / 4351 = 17.72 %` active prose
  to the final wave-4 values. No spec delta: the main
  `quality/definition-of-done` requirement already covers staged module floors
  and duplicate-heading rejection; `.openspec.yaml` sets `skip_specs: true`.

## Capabilities

### Modified Capabilities

None. The change adds truthful test annotations/tool-local scan support and
raises scenario-ratchet floors under the existing
`quality/definition-of-done` requirement; no OpenSpec requirement or scenario
text changes (`skip_specs: true`).

## Impact

- **Tests only in product tree:** existing `tests/logging/`, `tests/chrono/`,
  `tests/exec/` suites and existing `tools/nexigen-canview/tests/` test sources
  (annotations and focused gap assertions only; no production tool code).
- **Tooling:** `cmake/gen_scenario_map.py` (tool-local test scan + self-test),
  `quality/scenario-map.tsv` (1 042 rows), `quality/ratchet.tsv` (only
  `traceability.scenario` rows; 64 gates), `quality/traceability.tsv` rows/note.
- **Docs/records:** `docs/adr/0072-scenario-traceability-wave4.md`,
  `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (+ paired `.doc`), `CHANGELOG.md`, and the
  generated facts regions refreshed after archive.
- **No production/API/behavior changes:** no `include/`, `src/`,
  `tools/nexigen-canview/{model,backend,ui,cli,...}` production files, CMake
  targets, coverage exclusions, compile/test-cycle budgets, or analyzer pins.
- **Gates:** `openspec validate scenario-traceability-wave4 --strict`;
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`
  (1 042 bindings, 23.92 %, 0 duplicate headings, all 64 ratchet gates);
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; affected suites in COM and COM-free builds
  plus `nexigen_canview_tests` in a canview/viewers build; canonical coverage
  tiers sequentially with `-j 64`; full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; archive-fact check/amendments for all
  affected predecessor archives.
- **Expected facts after archive (baseline current):** modules 19, headers 620
  (567 public + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198,
  requirements **1 526** and scenarios **4 356** unchanged; ADRs **70 → 71**,
  archived changes **354 → 355**.
