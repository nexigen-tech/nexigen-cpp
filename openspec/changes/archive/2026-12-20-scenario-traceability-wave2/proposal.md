# Proposal

## Why

Scenario-level traceability is mechanically enforced, but wave 1 bound only
**173 / 4 348 scenarios = 3.98 %** (global floor 3.97, target 100 dated
2027-03-31). **4 175 scenarios remain unbound**, including the four critical
capabilities named as next-wave candidates by ADR 0064:

| Capability | Scenarios | Why now |
|---|---:|---|
| `com/publish-subscribe` | 73 | core transport contract: loan/send, custom headers, overflow/loss, options, schemas, telemetry, variable payloads |
| `app/application` | 72 | public application facade: initialization, signals, shutdown, infrastructure handles, settings, CLI, telemetry layout |
| `exec/process-supervision` | 78 | process lifecycle, isolation, signals, resource/trust policy, restart/recovery orchestration |
| `app/runtime` | 37 | bootstrap/runtime loop: settings, subscriptions, output, stop reasons, cyclic ticks, thread placement |
| **Total** | **260** | |

The `quality/definition-of-done` main spec already carries the normative
global + staged-module scenario-ratchet requirement from wave 1, and
`cmake/gen_scenario_map.py` already parses/validates module-scoped
`traceability.scenario` rows and exact `@scenario` annotations. Wave 2 is
therefore a truthful-binding and ratchet wave, not a tooling rewrite.

Baseline on clean `HEAD d7819fe` (2026-12-20, after
`quick-hygiene-closeout`):

- Facts: 19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`,
  20 CLI tools, 198 capabilities, 1 524 requirements, 4 348 scenarios,
  64 ADRs, 344 archived changes; no active changes.
- Scenario map: **173 data rows / 173 unique annotations**, global share
  **3.98 %** (floor 3.97); module floors `core` 8.63, `canopen` 8.10,
  `exec` 3.26, `hw` 7.29, `synchro` 100.0.
- Module denominators: `app` 267 scenarios (0 bound), `com` 197 (0 bound),
  `exec` 459 (15 bound via `exec/instance-lifecycle`).

## What Changes

- **Bind all 260 scenarios of the four wave-2 capabilities** in existing
  `tests/` sources only, with exact `@scenario <capability>#<Scenario: heading>`
  annotations placed immediately beside the deterministic assertion/test that
  verifies the heading:
  - `com/publish-subscribe` (73) in existing `tests/com/` suites
    (`com_pubsub_test.cpp`, `com_vocabulary_test.cpp`, `com_e2e_test.cpp`,
    `com_failures_test.cpp`, `com_services_test.cpp`, `latency_test.cpp`,
    metric-counter tests as applicable);
  - `app/application` (72) in existing `tests/app/` suites (`main.cpp`,
    `app_settings_test.cpp`, `command_line_test.cpp`, `policies_test.cpp`,
    `policies_com_test.cpp`, `self_metrics_test.cpp`, `stop_reason_test.cpp`,
    `supervision_channels_test.cpp`, `telemetry_core_test.cpp`,
    `telemetry_layout_test.cpp`, `time_base_e2e_test.cpp`,
    compile-surface/quickstart contract checks where exact);
  - `exec/process-supervision` (78) in existing `tests/exec/` suites
    (`child_process_test.cpp`, `child_setup_test.cpp`,
    `execution_manager_test.cpp`, `execution_manager_logging_test.cpp`,
    `instance_io_test.cpp`, `instance_stop_test.cpp`, `app_suite_test.cpp`,
    `em_orchestration_test.cpp`, `suite_control_test.cpp`,
    `suite_supervisor_control_test.cpp`, `registry_test.cpp`,
    `state_client_test.cpp`, `sys_helpers_test.cpp`, `cli_test.sh`, etc.);
  - `app/runtime` (37) in existing `tests/app/` suites
    (`app_runtime_test.cpp`, `app_settings_test.cpp`, `command_line_test.cpp`,
    `stop_reason_test.cpp`, `supervision_channels_test.cpp`, `main.cpp`,
    quickstart/runtime contract checks, etc.).
  Add a focused deterministic assertion/test in the same existing suite when
  an exact scenario has no verifying check yet. Do not annotate a comment
  alone, do not bulk-annotate, do not remove existing assertions/tests, keep
  test CCN ≤15 (target ≤12) and preserve existing CTest names/order.
- **Raise the global ratchet and add/update module rows** in
  `quality/ratchet.tsv` from measured shares (share truncated down to two
  decimals, target 100.0 dated 2027-03-31, ADR 0066):
  - global: 173 → 433 bound / 4 348 = **9.96 %** (9.9586 %), raise floor
    **3.97 → 9.95**; *(Post-archive amendment: actual closure was 431 / 4 348 =
    9.91 %, floor 9.91; see [amendment.md](amendment.md).)*
  - `app`: new row **109 / 267 = 40.82 %** (40.8240 %), floor **40.82**;
  - `com`: new row **73 / 197 = 37.06 %** (37.0558 %), floor **37.05**;
    *(Post-archive amendment: actual closure was 72 / 197 = 36.55 %, floor
    36.54; follow-up `disambiguate-scenario-headings` reaches 73 / 197 and
    floor 37.05; see [amendment.md](amendment.md).)*
  - `exec`: raise **15 → 93 / 459 = 20.26 %** (20.2614 %), floor **20.26**
    (was 3.26); *(Post-archive amendment: actual closure was 92 / 459 =
    20.04 %, floor 20.04; follow-up reaches 93 / 459 and floor 20.26; see
    [amendment.md](amendment.md).)*
  - keep existing `core` 8.63, `canopen` 8.10, `hw` 7.29 and `synchro` 100.0
    rows unchanged.
  Regenerate `quality/scenario-map.tsv`: **433 data rows**, residual **3 915
  unbound** scenarios. *(Post-archive amendment: actual closure had 431 data
  rows and residual 3 917; follow-up reaches 433 / 3 915; see
  [amendment.md](amendment.md).)* Never lower/remove an existing row; no generator
  change is expected (its module-floor support is already implemented and
  tested).
- **ADR 0066 and documentation sync.** Add
  `docs/adr/0066-scenario-traceability-wave2.md` with baseline, capability
  table, exact annotation-to-test mapping/evidence, no-false-binding rule,
  ratchet rows, residual debt and verification. Update
  `docs/agents/quality-gates.md` scenario section/current wave stats,
  `docs/architecture.md` traceability row, `docs/project-brief.md`, both
  project-overview articles and regenerate `docs/project-overview-rus.doc`,
  update `quality/traceability.tsv` scenario-map note/tests, and
  `CHANGELOG.md`. No spec delta: the main `quality/definition-of-done` spec
  already requires global + staged module scenario shares/floors from wave 1;
  `.openspec.yaml` sets `skip_specs: true`.

## Capabilities

### Modified Capabilities

None. The change adds truthful test annotations and raises scenario-ratchet
rows under the existing `quality/definition-of-done` requirement; no OpenSpec
requirement or scenario text changes, so `skip_specs: true` applies.

## Impact

- **Files:** existing `tests/com/`, `tests/app/`, `tests/exec/` test sources
  and scripts (annotations and focused gap assertions only),
  `quality/{scenario-map.tsv,ratchet.tsv,traceability.tsv}`,
  `docs/adr/0066-scenario-traceability-wave2.md`,
  `docs/agents/quality-gates.md`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview*.md` (+ paired Russian
  `.doc`), `CHANGELOG.md`.
- **No production edits:** no `include/`, `src/`, `tools/`, public/support
  headers, module graph, targets, coverage exclusions, compile budgets,
  analyzer pin or thresholds other than the scenario floors above.
- **Behavior / performance:** test annotations/assertions and quality
  metadata/docs only; no production runtime/API/CLI/compile-surface change.
- **Gates:** `gen_scenario_map.py --self-test` and `--root . --check`,
  `check_ratchet.py --root .`, `check_traceability.py --root .`,
  `check_architecture_docs.py --root .`, `check_docs_links.py --root .`,
  `check_vocabulary.py --root .`, `check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `openspec validate
  scenario-traceability-wave2 --strict`, affected com/app/exec suites in COM
  and COM-free builds, canonical coverage tiers sequentially (`-j 64`) and
  the full sequential eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive (baseline current):** modules 19, headers 620
  (567 public + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198,
  requirements 1 524, scenarios 4 348 unchanged; ADRs 64 → 65, archived
  changes 344 → 345.
