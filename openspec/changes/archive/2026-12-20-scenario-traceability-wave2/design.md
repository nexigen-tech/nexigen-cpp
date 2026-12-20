# Design

## Context

Baseline is `HEAD d7819fe` (2026-12-20) with no active changes. Wave 1
(ADR 0064) implemented truthful `@scenario` bindings for seven capabilities
(173 / 4 348 = 3.98 %) and extended `cmake/gen_scenario_map.py` with staged
module-scoped `traceability.scenario` rows; the `quality/definition-of-done`
main spec already states the global + per-module requirement. Current ratchet
rows: global floor 3.97; `core` 8.63, `canopen` 8.10, `exec` 3.26, `hw` 7.29,
`synchro` 100.0. Current module totals: `app` 267 (0 bound), `com` 197
(0 bound), `exec` 459 (15 bound), total 4 348.

Wave 2 selects four complete capabilities with 260 scenarios and real existing
test suites:

| Capability | Scenarios | Module | Module total before | Module bound before |
|---|---:|---|---:|---:|
| `com/publish-subscribe` | 73 | `com` | 197 | 0 |
| `app/application` | 72 | `app` | 267 | 0 |
| `exec/process-supervision` | 78 | `exec` | 459 | 15 |
| `app/runtime` | 37 | `app` | 267 | 0 |
| **Total** | **260** | | | |

Expected final shares (measured share displayed to 2 decimals; floor truncated
down to 2 decimals, matching ADR 0064):

| Scope | Bound / total | Measured | Floor | Target |
|---|---:|---:|---:|---|
| `-` global | 433 / 4 348 | 9.96 % (9.9586 %) | **9.95** | 100.0 @ 2027-03-31; post-archive amendment: actual closure 431 / 4 348 = 9.91 %, floor 9.91, follow-up restores 433 and floor 9.95; see [amendment.md](amendment.md) |
| `app` | 109 / 267 | 40.82 % (40.8240 %) | **40.82** | 100.0 @ 2027-03-31 |
| `com` | 73 / 197 | 37.06 % (37.0558 %) | **37.05** | 100.0 @ 2027-03-31; post-archive amendment: actual closure 72 / 197 = 36.55 %, floor 36.54, follow-up restores 73 / 197 and floor 37.05; see [amendment.md](amendment.md) |
| `exec` | 93 / 459 | 20.26 % (20.2614 %) | **20.26** | 100.0 @ 2027-03-31; post-archive amendment: actual closure 92 / 459 = 20.04 %, floor 20.04, follow-up restores 93 / 459 and floor 20.26; see [amendment.md](amendment.md) |

Residual unbound scenarios: 4 348 − 433 = **3 915**. *(Post-archive amendment: actual closure residual was 3 917; follow-up reaches 3 915; see [amendment.md](amendment.md).)*

## Goals / Non-Goals

**Goals:**

- Bind all 260 scenarios of `com/publish-subscribe`, `app/application`,
  `exec/process-supervision` and `app/runtime` with exact truthful
  `@scenario` annotations beside deterministic assertions.
- Raise the global `traceability.scenario` floor 3.97 → 9.95, add `app`
  40.82 and `com` 37.05 rows, raise `exec` 3.26 → 20.26, keep every other
  row unchanged; all new/raised rows cite ADR 0066. *(Post-archive
  amendment: actual closure raised global to 9.91, com to 36.54 and exec to
  20.04; follow-up restores 9.95 / 37.05 / 20.26; see
  [amendment.md](amendment.md).)*
- Regenerate `quality/scenario-map.tsv` to 433 data rows; add ADR 0066 and
  sync quality/architecture/overview docs + Russian `.doc` + traceability +
  CHANGELOG. *(Post-archive amendment: actual closure map had 431 rows;
  follow-up reaches 433; see [amendment.md](amendment.md).)*
- Preserve production code/headers/API/behavior, existing tests/assertions,
  CTest names/order, coverage floors/exclusions, compile budgets and all
  non-scenario ratchet rows.

**Non-Goals:**

- No bulk annotation of the remaining 3 915 scenarios; no automatic source
  parsing to infer annotations without assertions; no annotation allowlist or
  false/comment-only bindings. *(Post-archive amendment: actual closure
  residual was 3 917; follow-up reaches 3 915; see
  [amendment.md](amendment.md).)*
- No generator rewrite (module-scope support and `--self-test` already exist);
  no spec delta (main spec already carries the requirement).
- No production edits under `include/`, `src/`, `tools/`, no new compiled
  target unless strictly unavoidable (prefer existing suites), no coverage/
  compile-surface/tidy/mutation/product-backlog changes.

## Decisions

### D1. Truthful binding protocol and test placement

For each selected capability, read
`openspec/specs/<capability>/spec.md`, list every exact `Scenario:` heading,
and locate the existing test in `tests/<module>/` that actually exercises it.
Place `// @scenario <capability>#<exact heading>` (or `# @scenario ...` in a
shell test) immediately above the checking assertion/test block. One
annotation may cover a test function/block with multiple assertions; keep only
one canonical annotation per `(capability, scenario)` pair (no duplicates).
When no assertion verifies a scenario, add a focused deterministic assertion or
test in the same existing suite/binary (injected clocks/fakes/temp dirs,
event-driven waits; no fixed sleeps/timeout inflation, no new target unless
unavoidable). Preserve existing test names/order/assertions and keep test CCN
≤15 (target ≤12); helpers split where needed.

Target source map (existing files; adjust only after inspecting exact tests):

- **`com/publish-subscribe` (73)** — `tests/com/com_pubsub_test.cpp`,
  `com_vocabulary_test.cpp`, `com_e2e_test.cpp`, `com_failures_test.cpp`,
  `com_services_test.cpp`, `com_test_main.cpp`, `latency_test.cpp` and
  `tests/metrics/com_endpoint_counters_test.cpp` where exact:
  loan/send/release/header/POD/aliasing, subscriber/gap/identity/schema,
  options/limits/JSON round-trip, overflow/loss, telemetry/counters, variable
  payloads/service naming.
- **`app/application` (72)** — `tests/app/main.cpp`, `app_settings_test.cpp`,
  `command_line_test.cpp`, `policies_test.cpp`, `policies_com_test.cpp`,
  `self_metrics_test.cpp`, `stop_reason_test.cpp`,
  `supervision_channels_test.cpp`, `telemetry_core_test.cpp`,
  `telemetry_layout_test.cpp`, `time_base_e2e_test.cpp`, compile-surface
  probes/quickstart contract checks where exact: initialization/rollback,
  signals/masks/shutdown, policy/factory/infrastructure handles, settings/CLI,
  examples/telemetry/layout/counters.
- **`exec/process-supervision` (78)** — `tests/exec/child_process_test.cpp`,
  `child_setup_test.cpp`, `execution_manager_test.cpp`,
  `execution_manager_logging_test.cpp`, `instance_io_test.cpp`,
  `instance_stop_test.cpp`, `app_suite_test.cpp`, `em_orchestration_test.cpp`,
  `suite_control_test.cpp`, `suite_supervisor_control_test.cpp`,
  `registry_test.cpp`, `state_client_test.cpp`, `sys_helpers_test.cpp`,
  `cli_test.sh`, time-budget/control tests where exact: session/environment/
  argv/affinity/stdout-stderr/truncation, SIGTERM/SIGKILL/timeout, PID
  identity/anchors/handshake/zombies, dependencies/restart/recovery, trust/
  UID/GID/capability gates, protocol answers and budget accounting.
- **`app/runtime` (37)** — `tests/app/app_runtime_test.cpp`,
  `app_settings_test.cpp`, `command_line_test.cpp`, `stop_reason_test.cpp`,
  `supervision_channels_test.cpp`, `main.cpp`, quickstart/runtime contract
  checks and compile-surface probes where exact: shutdown drain/second App/
  settings failures, identity/external base/embedded mode, counters/
  subscriptions/limits/output/stop callbacks, SIGHUP/SIGPIPE/exit codes,
  mode vocabulary/state/diagnostics, cyclic tick, supervision env and thread
  pool placement.

Meta/verification scenarios (for example `Post-refactor lizard report`,
`Existing execution_manager supervision tests pass unchanged`) still require a
real checking site: bind them beside the existing deterministic check/test or
script assertion that verifies that exact claim; never annotate a comment
alone or invent a false binding.

No production edits: tests under `tests/` only; no coverage denominator
changes (tests are not product sources; any existing tool-colocated test
classification stays as-is).

### D2. Ratchet rows and map regeneration

Update `quality/ratchet.tsv` `traceability.scenario` rows only (preserve all
other 53 ratchet rows and all dates/format rules):

```
traceability.scenario	-	9.95	100.0	2027-03-31	0066-scenario-traceability-wave2.md  # post-archive amendment: actual closure floor 9.91; see amendment.md
traceability.scenario	app	40.82	100.0	2027-03-31	0066-scenario-traceability-wave2.md
traceability.scenario	com	37.05	100.0	2027-03-31	0066-scenario-traceability-wave2.md  # post-archive amendment: actual closure floor 36.54; follow-up restores 37.05; see amendment.md
traceability.scenario	exec	20.26	100.0	2027-03-31	0066-scenario-traceability-wave2.md  # post-archive amendment: actual closure floor 20.04; follow-up restores 20.26; see amendment.md
```

Keep existing `core` 8.63, `canopen` 8.10, `hw` 7.29 and `synchro` 100.0
rows byte-identical (their ADR stays 0064). Floors are the measured share
truncated down to two decimals; if final counts differ by a scenario, use the
actual truncated two-decimal share and record it in ADR 0066. No row is
lowered or removed; `check_ratchet.py` must accept all 59 gates (53 + 6
traceability rows). Regenerate `quality/scenario-map.tsv` via
`python3 cmake/gen_scenario_map.py --root .`; verify 433 data rows, 173+260
annotations with no duplicates, exact scenario names recognized, all source
paths under `tests/`. No `cmake/gen_scenario_map.py` change is expected; keep
its self-test green (extend only if a genuine gap is found, without changing
the map schema or weakening validation). *(Post-archive amendment: actual
closure map had 431 rows; follow-up reaches 433; see
[amendment.md](amendment.md).)*

### D3. ADR 0066, spec and docs

- Add `docs/adr/0066-scenario-traceability-wave2.md` (Accepted, 2026-12-20)
  with baseline, capability/wave table, annotation-to-test mapping/evidence,
  no-false-binding rule, ratchet rows, residual 3 915 scenarios and next-wave
  candidates (remaining `logging`, `metrics`, `hw/can/viewer`,
  `exec/app-suite`, `chrono`, etc.), rejected alternatives (bulk annotation,
  false bindings, lowering floors) and verification evidence. *(Post-archive
  amendment: actual closure residual was 3 917 and ADR 0066 recorded 431;
  follow-up reaches 433 / 3 915; see [amendment.md](amendment.md).)*
- No spec delta: the main `quality/definition-of-done` spec already carries
  the five-scenario global+module requirement merged by wave 1; `.openspec.yaml`
  uses `skip_specs: true`.
- Update `docs/agents/quality-gates.md` scenario section (wave 2 stats:
  433/4 348 = 9.96 %, floors 9.95 / app 40.82 / com 37.05 / exec 20.26,
  residual 3 915), `docs/architecture.md` traceability row,
  `docs/project-brief.md`, `docs/project-overview.md` and paired
  `docs/project-overview-rus.md` (+ regenerate `.doc` with `python3
  scripts/regenerate-rus-docs.py`), `quality/traceability.tsv` scenario-map
  note/tests, `CHANGELOG.md`. *(Post-archive amendment: actual closure stats
  were 431 / 4 348 = 9.91 %, floors 9.91 / app 40.82 / com 36.54 / exec
  20.04, residual 3 917; follow-up reaches 433 / floors 9.95 / 37.05 / 20.26
  and residual 3 915; see [amendment.md](amendment.md).)*

### D4. Verification and archive

- `openspec validate scenario-traceability-wave2 --strict`; `gen_scenario_map.py
  --self-test` and `--root . --check`; `check_ratchet.py --root .`;
  `check_traceability.py --root .`; `check_complexity.py --threshold 15`;
  `check_architecture_docs.py --root .`, `check_docs_links.py --root .`,
  `check_vocabulary.py --root .`, `scripts/run-quality-gates.sh`.
- Affected suites in COM and COM-free builds (com/event, app, app runtime,
  exec/supervision, related probes/scripts); confirm all existing assertions
  and CTest names unchanged and new assertions deterministic.
- Canonical coverage tiers sequentially with `-j 64` (`scripts/validate.sh
  --tier coverage`, `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` as required) to confirm all floors/exclusions
  stay green; full sequential eight-cell `scripts/run-test-matrix.sh -j 64`
  all eight PASS, zero failures, existing named skips only; record counts/times
  in ADR 0066/CHANGELOG; do not commit generated logs.
- Archive and refresh facts: `graphify update .`, archive the change,
  `python3 cmake/check_architecture_docs.py --root . --write` twice clean,
  `--check-change-facts` on the archived change. Expected facts after archive:
  modules 19, headers 620 (567+53), `source_cpp` 249, CLI tools 20,
  capabilities 198, requirements 1 524, scenarios 4 348 unchanged; ADRs 64 →
  65, archived changes 344 → 345.
