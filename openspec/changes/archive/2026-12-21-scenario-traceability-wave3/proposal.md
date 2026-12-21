# Proposal

## Why

Scenario traceability is at **433 / 4 351 = 9.95 %** (floor 9.95, target 100
dated 2027-03-31), leaving **3 918** unbound scenarios. The mechanism is now
solid: wave 1 added truthful annotations and staged module floors, wave 2
raised the floors with four complete capabilities, `disambiguate-*` cleaned
duplicate headings, and `quick-hygiene-closeout-wave2` made duplicate
`Scenario:` headings a hard gate failure. The next wave should bind the largest
remaining high-value capability sets without waiting for more governance work.

Selected wave-3 capabilities (all currently 0 bound):

| Capability | Scenarios | Module | Why now |
|---|---:|---|---|
| `exec/app-suite` | 134 | `exec` | suite manifest, launch, restart/impact rules, status/stop, Function Groups |
| `metrics/metric-provider` | 81 | `metrics` | provider factory, registry, harvest/change detection, diagnostics, quiescence |
| `com/event-system` | 61 | `com` | event transport, loss detection, waitset multiplexing, hardware ingress, sequence tracking |
| `logging/file-logger` | 62 | `logging` | JSONL file output, throttling, rotation, flush barriers, error paths, config |
| **Total** | **338** | | |

Expected result: **771 / 4 351 = 17.72 %** (771/4351 = 17.7201 %, share
truncated down to 17.72), residual **3 580** unbound scenarios. New/raised
module floors (share truncated down to two decimals; target 100.0 dated
2027-03-31, ADR 0069):

| Scope | Bound / scenarios | Measured share | Floor |
|---|---:|---:|---:|
| `-` global | 771 / 4 351 | 17.72 % (17.7201 %) | **17.72** (was 9.95) |
| `exec` | 227 / 459 | 49.46 % (49.4553 %) | **49.45** (was 20.26) |
| `com` | 134 / 197 | 68.02 % (68.0203 %) | **68.02** (was 37.05) |
| `metrics` | 81 / 342 | 23.68 % (23.6842 %) | **23.68** (new) |
| `logging` | 62 / 397 | 15.62 % (15.6171 %) | **15.61** (new) |

Keep existing `app` 40.82, `core` 8.63, `canopen` 8.10, `hw` 7.29 and
`synchro` 100.0 rows byte-identical. Ratchet grows 61 → **63 gates** (two new
module rows).

Baseline on clean `HEAD 598e118` (2026-12-21, after
`archive-amendment-closeout`): 19 modules, 620 headers (567 public + 53
detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 525 requirements,
4 351 scenarios, 67 ADRs, 350 archived changes; no active changes.
`quality/scenario-map.tsv` has 433 data rows / 433 unique annotations; all
4 351 scenario headings have unique `(capability, scenario)` keys and duplicate
headings fail `gen_scenario_map.py`.

## What Changes

- **Bind all 338 scenarios of the four wave-3 capabilities** with exact,
  truthful `@scenario <capability>#<Scenario: heading>` annotations in
  existing `tests/` sources only, placed beside deterministic assertions that
  verify the heading:
  - `exec/app-suite` (134) in existing `tests/exec/` suites
    (`app_suite_test.cpp`, `execution_manager_test.cpp`,
    `suite_control_test.cpp`, `suite_supervisor_control_test.cpp`,
    `state_client_test.cpp`, `registry_test.cpp`,
    `manifest_accessor_test.cpp`, `suite_helpers_test.cpp`,
    `execution_time_budgets_test.cpp`, `cli_test.sh`, etc.);
  - `metrics/metric-provider` (81) in existing `tests/metrics/` suites
    (`metric_provider_test.cpp`, `metrics_daemon_test.cpp`,
    `iceoryx2_metric_sink_test.cpp`, `daemon_components_test.cpp`,
    `meter_test.cpp`, `serialization_test.cpp`, `latency_test.cpp`,
    `compile_surface/meter_*` probes, etc.);
  - `com/event-system` (61) in existing `tests/com/` suites
    (`event_system_transport_test.cpp`, `event_system_vocabulary_test.cpp`,
    `event_system_waitset_test.cpp`, `event_system_test_support.*`, etc.);
  - `logging/file-logger` (62) in existing `tests/logging/` suites
    (`file_logger_test.cpp`, `rotation_test.cpp`, `settings_test.cpp`,
    `log_daemon_test.cpp`? use only where exact, `async_worker_test.cpp`,
    `affinity_test.cpp`, `logger_core_test.cpp`, `log_frame_test.cpp`,
    `logging_test_support.*`, etc.).
  Add a focused deterministic assertion/test in the same existing suite when a
  scenario has no verifying check; keep existing test names/order/assertions,
  test CCN ≤15 (target ≤12), and use injected clocks/fakes/temp dirs/event
  waits (no fixed sleeps, retries, quarantine or timeout inflation). No
  production, header, `src/`, `tools/` or public API edits.
- **Raise the global ratchet and add/update module rows** in
  `quality/ratchet.tsv` from the measured shares above:
  - global `-`: floor 9.95 → **17.72**, target 100.0 dated 2027-03-31, ADR
    0069;
  - `exec`: floor 20.26 → **49.45**;
  - `com`: floor 37.05 → **68.02**;
  - add `metrics` floor **23.68** and `logging` floor **15.61**;
  - keep `app` 40.82, `core` 8.63, `canopen` 8.10, `hw` 7.29 and `synchro`
    100.0 rows unchanged. Never lower/remove an existing row.
  Regenerate `quality/scenario-map.tsv`: **771 data rows / 771 unique
  annotations**, global **771 / 4 351 = 17.72 %**, residual **3 580**.
- **ADR 0069 and documentation sync.** Add
  `docs/adr/0069-scenario-traceability-wave3.md` with baseline, capability
  table, truthful annotation-to-test mapping/evidence, no-false-binding rule,
  new floors, residual 3 580 unbound scenarios and verification. Update
  `docs/agents/quality-gates.md` scenario-binding section (wave-3 stats,
  module rows, residual), `docs/architecture.md` traceability row,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (+ regenerate `.doc`),
  `quality/traceability.tsv` `quality/definition-of-done` note/tests, and
  `CHANGELOG.md`. No spec delta: the main `quality/definition-of-done`
  requirement already covers global + staged module scenario floors/duplicate
  heading rejection; `.openspec.yaml` sets `skip_specs: true`. No generator
  changes (duplicate-heading gate and module-scope parsing already exist).

## Capabilities

### Modified Capabilities

None. The change adds truthful test annotations and raises scenario-ratchet
floors under the existing `quality/definition-of-done` requirement; no
OpenSpec requirement or scenario text changes (`skip_specs: true`).

## Impact

- **Files:** existing test sources/scripts under `tests/exec/`, `tests/metrics/`,
  `tests/com/`, `tests/logging/` (annotations and focused gap assertions only),
  `quality/{scenario-map.tsv,ratchet.tsv,traceability.tsv}`,
  `docs/adr/0069-scenario-traceability-wave3.md`,
  `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview*.md` (+ paired Russian
  `.doc`), `CHANGELOG.md`.
- **No production edits:** no `include/`, `src/`, `tools/`, public/support
  headers, module graph, targets, coverage exclusions, compile budgets,
  `quality/test-cycle-budget.tsv`, or analyzer pin changes.
- **Gates:** `openspec validate scenario-traceability-wave3 --strict`;
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`
  (771 bindings, 17.72 %, 0 duplicate headings, all 63 ratchet gates);
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; affected exec/metrics/com/logging suites in
  COM and COM-free builds; canonical coverage tiers sequentially with `-j 64`;
  full sequential eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive (baseline current):** modules 19, headers 620
  (567 public + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198,
  requirements 1 525, scenarios 4 351 unchanged; ADRs 67 → 68, archived
  changes 350 → 351.

**Post-archive amendment:** the later `tidy-critical-burndown` archive raised `archived_changes` to 352; see [amendment.md](amendment.md).
