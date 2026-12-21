# Design

## Context

Baseline `HEAD 598e118` (2026-12-21) is clean with no active changes:
19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 525 requirements, 4 351 scenarios, 67 ADRs, 350
archived changes. `quality/scenario-map.tsv` has **433 data rows** / 433
unique annotations at **433 / 4 351 = 9.95 %** (floor 9.95), residual
**3 918**; `quality/ratchet.tsv` has 61 accepted gates. Duplicate scenario
headings are rejected mechanically by `gen_scenario_map.py` (0 duplicates;
self-test covered).

Selected wave-3 capabilities (all currently 0 bound, total 338 additions):

| Capability | Total | Module | New module bound/total | Measured share | Floor |
|---|---:|---|---|---:|---:|
| `exec/app-suite` | 134 | `exec` | 227 / 459 | 49.46 % (49.4553 %) | **49.45** |
| `metrics/metric-provider` | 81 | `metrics` | 81 / 342 | 23.68 % (23.6842 %) | **23.68** |
| `com/event-system` | 61 | `com` | 134 / 197 | 68.02 % (68.0203 %) | **68.02** |
| `logging/file-logger` | 62 | `logging` | 62 / 397 | 15.62 % (15.6171 %) | **15.61** |
| **Total** | **338** | `-` global | 771 / 4 351 | 17.72 % (17.7201 %) | **17.72** |

Residual unbound scenarios: 4 351 − 771 = **3 580**. Existing rows kept
byte-identical: `app` 40.82 (109/267), `core` 8.63 (24/278), `canopen` 8.10
(9/111), `hw` 7.29 (27/370), `synchro` 100.0 (98/98). Two new module rows
(`metrics`, `logging`) grow the ratchet from 61 to **63 gates**; floors are
measured shares truncated down to two decimals; target 100.0 dated 2027-03-31
except no target=floor rows here.

## Goals / Non-Goals

**Goals:**

- Bind all 338 scenarios of `exec/app-suite`, `metrics/metric-provider`,
  `com/event-system` and `logging/file-logger` with exact truthful annotations
  beside deterministic assertions.
- Raise global/`exec`/`com` floors and add `metrics`/`logging` rows; regenerate
  `quality/scenario-map.tsv` to 771 data rows; add ADR 0069 and sync docs.
- Preserve public API/behavior, existing tests/assertions/CTest names,
  coverage floors/exclusions, compile budgets, test-cycle budgets and all
  non-scenario ratchet rows.

**Non-Goals:**

- No bulk annotation of the remaining 3 580 scenarios; no automatic source
  parsing to infer annotations without assertions; no false/comment-only
  bindings.
- No generator/spec changes (module-scope parsing and duplicate-heading gate
  already exist; main `quality/definition-of-done` requirement already covers
  staged floors; `skip_specs: true`).
- No production/header/`src/`/`tools/` edits, no new compiled target unless
  strictly unavoidable (prefer existing suites), no coverage/compile-surface/
  tidy/mutation/product-backlog work.

## Decisions

### D1. Truthful binding protocol and exact test mapping

For each capability read `openspec/specs/<capability>/spec.md` and map every
`Scenario:` heading to the existing test/assertion that verifies it. Place
`// @scenario <capability>#<exact heading>` (or `# @scenario ...` in a shell
script) immediately above the checking assertion/test block. One canonical
annotation per `(capability, scenario)`; no duplicates (gate rejects duplicate
headings). If no assertion verifies a scenario, add a focused deterministic
assertion or test in the same existing suite/binary (injected clocks/fakes/
temp dirs, event-driven bounded waits; no fixed sleeps/timeout inflation, no
new target unless unavoidable). Preserve existing test names/order/assertions;
test CCN ≤15 (target ≤12).

Target source map (existing files; adjust only after inspecting exact tests):

- **`exec/app-suite` (134)** — `tests/exec/app_suite_test.cpp` (manifest
  schema/validation, metadata/suite dir, detached launch, restarts/failure
  impact/degrade/not-impact, status/stop, launch settings, effective log level,
  artifact/attempt directories, cold-path supervision, serialization, state
  machine, split `start_suite`/`stop_suite`/`suite_status`, Function Group
  config/diagnostics/initial state, platform-control manifest fields, resource
  groups/trusted mappings); `execution_manager_test.cpp`,
  `suite_control_test.cpp`, `suite_supervisor_control_test.cpp`,
  `state_client_test.cpp`, `registry_test.cpp`, `manifest_accessor_test.cpp`,
  `suite_helpers_test.cpp`, `execution_time_budgets_test.cpp`, `cli_test.sh`
  where exact. Meta headings (`Existing app-suite tests pass unchanged`,
  `Post-refactor lizard report`) bind beside the existing deterministic
  suite/CCN check only; never a comment-only annotation.
- **`metrics/metric-provider` (81)** — `tests/metrics/metric_provider_test.cpp`
  (factory hierarchy/passkey, registry/alignment/capacity, meter creation,
  harvesting/period/affinity, control plane/shutdown, serialization, race/
  change-detection publication, concepts, quiescence, diagnostics binding/
  transitions, lookup by name, header declaration surfaces); plus
  `metrics_daemon_test.cpp`, `iceoryx2_metric_sink_test.cpp`,
  `daemon_components_test.cpp`, `meter_test.cpp`, `serialization_test.cpp`,
  `latency_test.cpp` and `compile_surface/meter_*` probes where exact.
- **`com/event-system` (61)** — `tests/com/event_system_transport_test.cpp`,
  `event_system_vocabulary_test.cpp`, `event_system_waitset_test.cpp`,
  `event_system_test_support.*`, `event_system_test_main.cpp` for header/
  timestamp provenance, POD/empty payload, channel limits/service sharing,
  publish/notify/epoch/loss detection, waitset/wake/timeout/exclusivity,
  hardware gateway ingress, channel factory, diagnostics/serialization,
  wait-set activation and multi-publisher sequence tracking.
- **`logging/file-logger` (62)** — `tests/logging/file_logger_test.cpp`,
  `rotation_test.cpp`, `settings_test.cpp`, `async_worker_test.cpp`,
  `affinity_test.cpp`, `logger_core_test.cpp`, `log_frame_test.cpp`,
  `logging_test_support.*`, `iceoryx2_logger_test.cpp` and existing logging
  scripts/examples checks where exact for JSONL output/batching/throttle/
  dropped summaries/idle backoff/scheduled/size rotation/flush barrier/vocab/
  config/anti-spam/placement/background pool scenarios.

No production edits: tests/scripts only; tests are not product coverage
sources, so coverage denominator/floors stay unchanged.

### D2. Ratchet rows and map regeneration

Update only `traceability.scenario` rows in `quality/ratchet.tsv` (keep all
other rows/format dates/ADRs untouched; 61 → 63 gates):

```
traceability.scenario	-	17.72	100.0	2027-03-31	0069-scenario-traceability-wave3.md
traceability.scenario	com	68.02	100.0	2027-03-31	0069-scenario-traceability-wave3.md
traceability.scenario	exec	49.45	100.0	2027-03-31	0069-scenario-traceability-wave3.md
traceability.scenario	metrics	23.68	100.0	2027-03-31	0069-scenario-traceability-wave3.md
traceability.scenario	logging	15.61	100.0	2027-03-31	0069-scenario-traceability-wave3.md
```

Keep existing rows:
`app 40.82` (ADR 0066), `core 8.63`, `canopen 8.10`, `hw 7.29`,
`synchro 100.0 / 100.0 / -` (ADR 0064). Floors are measured share truncated
down to two decimals; if final counts differ by a scenario, use actual
truncated floor and record it in ADR 0069; never lower/remove a row.

Regenerate `quality/scenario-map.tsv` via `python3 cmake/gen_scenario_map.py
--root .`; verify **771 data rows / 771 unique annotations** (exec
+134, metrics +81, com +61, logging +62), all exact scenario names recognized,
all source paths under `tests/`, 0 duplicate `@scenario` pairs and 0 duplicate
scenario headings; `gen_scenario_map.py --self-test` and `--check` green.
No change to `cmake/gen_scenario_map.py` is expected.

### D3. ADR 0069 and documentation sync

- Add `docs/adr/0069-scenario-traceability-wave3.md` (Accepted, 2026-12-21)
  with baseline 433/4351=9.95 %, capability/wave table (338 additions),
  annotation-to-test mapping/evidence, no-false-binding rule, the five ratchet
  rows/63 gates, residual 3 580 unbound scenarios and next-wave candidates
  (`hw/can/viewer` 96, `chrono/time-base` 57, `exec/logging` 55,
  `recorder/raw-storage` 54, `hub/http-api` 54, etc.), rejected alternatives
  (bulk annotation, false bindings, dropping/lowering rows) and verification
  evidence. No spec delta; keep `.openspec.yaml` `skip_specs: true`.
- Update `docs/agents/quality-gates.md` scenario-binding section (wave-3
  current stats 771/4351=17.72 %, floors/rows above, residual 3 580, duplicate
  heading gate remains); `docs/architecture.md` traceability row;
  `docs/project-brief.md`; `docs/project-overview.md`;
  `docs/project-overview-rus.md` (+ regenerate `docs/project-overview-rus.doc`
  with `python3 scripts/regenerate-rus-docs.py`); `quality/traceability.tsv`
  `quality/definition-of-done` note/tests; `CHANGELOG.md`.

### D4. Verification and archive

- `openspec validate scenario-traceability-wave3 --strict`; `python3
  cmake/gen_scenario_map.py --self-test` and `--root . --check`; `python3
  cmake/check_ratchet.py --root .` (63 gates); `check_traceability.py`;
  `check_architecture_docs.py --root .`; `check_docs_links.py`;
  `check_vocabulary.py`; `check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; `report_test_cycle.py --self-test`.
- Affected test suites in COM and COM-free builds (exec/app-suite/suite-control/
  registry/state-client/CLI, metrics/provider/daemon/sink/compile probes,
  com/event-system transport/waitset/vocabulary, logging/file-logger/rotation/
  settings/affinity/async/core) verify all existing assertions/names and new
  deterministic checks pass.
- Canonical coverage tiers sequentially with `-j 64` (`scripts/validate.sh
  --tier coverage`, `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` as required) to confirm all floors/exclusions
  unchanged and green; full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`: all eight PASS, zero failures, only
  existing named skips; run `report_test_cycle.py --root .` report-only and
  record timings in ADR 0069/CHANGELOG (do not tighten/fail budgets in this
  change). No generated logs committed.
- Archive and refresh facts: `graphify update .`, archive,
  `python3 cmake/check_architecture_docs.py --root . --write` twice clean,
  `--check-change-facts` on the archived change and affected predecessor
  archives (apply successor-archive rule item 7; add amendments if the new
  archive changes their after-facts). Expected facts after archive: modules 19,
  headers 620 (567+53), `source_cpp` 249, CLI tools 20, capabilities 198,
  requirements 1 525, scenarios 4 351 unchanged; ADRs 67 → 68, archived changes
  350 → 351.
