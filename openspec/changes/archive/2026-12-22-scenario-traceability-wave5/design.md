# Design

## Context

Wave 5 is prepared while `public-installable-closeout` is being applied. It is
a separate change directory and must not edit files owned by that active
change; apply wave 5 only after `public-installable-closeout` archives (or
rebase its `before` facts as described in tasks 0.1).

Expected baseline after `public-installable-closeout` archives: 19 modules,
608 headers (555 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198
capabilities, 1 532 requirements, 4 374 scenarios, 81 ADRs, 365 archived
changes; `quality/scenario-map.tsv` 1 070 / 4 374 = 24.46 % (floor 23.92,
residual 3 304); 64 ratchet gates; all static gates green.

Selected wave-5 capabilities (all currently 0 bound; total **210** additions):

| Capability | Module | Scenarios | Baseline bound | Added | Final bound | Existing test sources |
|---|---|---:|---:|---:|---:|---|
| `recorder/raw-storage` | `recorder` | 54 | 0 | 54 | 54 | `tests/recorder/recorder_test.cpp` |
| `hub/http-api` | `hub` | 54 | 0 | 54 | 54 | `tests/hub/http_server_test.cpp`, `http_routes_test.cpp`, `http_sse_hub_test.cpp`, `web_assets_test.cpp`, `streaming_test.cpp`, `discovery_test.cpp`, `model_test.cpp`, `hub_cli_test.sh` |
| `tracing/tracer-provider` | `tracing` | 53 | 0 | 53 | 53 | `tests/tracing/tracer_provider_test.cpp`, `provider_counters_test.cpp`, `tracer_concept_test.cpp`, `latency_test.cpp`, support headers |
| `app/command-line` | `app` | 49 | 0 | 49 | 49 | `tests/app/command_line_test.cpp`, `telemetry_core_test.cpp`, support headers |

`quality/definition-of-done` has 55 unbound scenarios but is deferred to a
dedicated quality-gate wave: its scenarios span many quality self-tests and
CI/matrix contracts, and binding them cleanly would require a separate
quality test surface. This wave uses existing deterministic module suites and
adds no compiled target/CMake change.

Expected final shares and truncated floors (target 100.0 dated 2027-03-31,
ADR 0083):

| Scope | Bound / scenarios | Measured share | Floor |
|---|---:|---:|---:|
| `-` (global) | 1 280 / 4 374 | 29.26 % (29.2638 %) | **29.26** (was 23.92) |
| `app` | 158 / 267 | 59.18 % (59.1760 %) | **59.17** (was 40.82) |
| `recorder` | 54 / 182 | 29.67 % (29.6703 %) | **29.67** (new) |
| `hub` | 54 / 135 | 40.00 % | **40.0** (new) |
| `tracing` | 53 / 271 | 19.55 % (19.5572 %) | **19.55** (new) |

Keep existing rows byte-identical: `com` 68.02, `core` 8.63, `canopen` 8.10,
`exec` 61.43, `metrics` 23.68, `logging` 30.22, `chrono` 24.46, `hw` 33.24,
`synchro` 100.0. The ratchet grows from 64 to **67 gates** (three new rows).
Residual unbound scenarios: 4 374 − 1 280 = **3 094**.

## Goals / Non-Goals

**Goals:**

- Bind all 210 scenarios of `recorder/raw-storage`, `hub/http-api`,
  `tracing/tracer-provider` and `app/command-line` with exact truthful
  annotations beside deterministic assertions in existing tests.
- Raise the global/`app` floors and add `recorder`/`hub`/`tracing` module
  floors; regenerate `quality/scenario-map.tsv` to 1 280 rows / 29.26 %.
- Add ADR 0083 and sync active documentation (scenario stats, floors, 67
  gates, residual 3 094, next candidates) plus generated facts/paired `.doc`.
- Preserve existing tests/names/order/assertions, public API/behavior,
  coverage floors/exclusions, compile budgets, test-cycle budgets and all
  non-scenario ratchet rows.

**Non-Goals:**

- No bulk annotation of remaining 3 094 scenarios; no comment-only or
  unverifying bindings; no production fault points or new APIs.
- No production/header/`src/`/`tools` implementation, CMake target or new
  compiled-test-target changes; no new test files/targets unless an existing
  suite cannot host a required deterministic assertion (prefer existing
  files).
- No change to scenario-map schema, `test_id`, duplicate-heading rules,
  annotation suffix set or scanner roots.
- No change to `quality/definition-of-done` requirement text; no spec delta
  (`.openspec.yaml` has `skip_specs: true`).

## Decisions

### D1. Truthful binding protocol

For every selected capability read `openspec/specs/<capability>/spec.md` and
map each `Scenario:` heading to the existing assertion/test or a focused
deterministic assertion added to the same existing suite. Place
`// @scenario <capability>#<exact heading>` (shell/Python: `# @scenario`)
immediately above the checking assertion/test block. One canonical annotation
per `(capability, scenario)` pair; no comment-only bindings, no duplicate
annotations or headings. New tests/assertions use injected clocks/fakes/temp
dirs/bounded event waits, no fixed sleeps, retries, quarantine, timeout
inflation or production hooks; preserve existing test names, order and
assertions; keep test CCN ≤12 target (≤15 hard). If a scenario is not
observable without a production seam, record the truthful bounded-evidence
caveat in ADR 0083 rather than adding a false annotation.

Target suites and focus:

- **`recorder/raw-storage` (54)** — `tests/recorder/recorder_test.cpp`:
  session manifest/segment triplet, preallocated allocation-free write path,
  record framing/CRC-32C, sparse timestamp index, embedded schema/channel
  registry, self-contained portability, time/sequence mapping, rotation/
  retention, crash recovery, COM-free storage boundary, storage-type
  serialization, safe identifiers/paths, time-base history persistence,
  `TimeSnapshot`, built-in frame descriptors and run identity. Add focused
  assertions in the same file for missing checks; do not touch production
  recorder code.
- **`hub/http-api` (54)** — `tests/hub/http_server_test.cpp`,
  `http_routes_test.cpp`, `http_sse_hub_test.cpp`, `web_assets_test.cpp`,
  `streaming_test.cpp`, `discovery_test.cpp`, `model_test.cpp`,
  `hub_cli_test.sh`: loopback/IPv6 listen rules, JSON endpoints, SSE
  replay/live/heartbeat/backpressure, bounded parsing/errors, web assets,
  observation-only boundary, cold-path/refresh failure behavior, header case
  handling, malformed requests, setup-phase split, client read layering,
  run-loop stepper, behavior-preservation, complexity metascenario and
  routing/SSE/transport seams. Bind `Post-refactor lizard report` beside a
  real deterministic complexity check (existing check or focused check in
  the owning suite), never as a comment-only annotation.
- **`tracing/tracer-provider` (53)** — `tests/tracing/tracer_provider_test.cpp`,
  `provider_counters_test.cpp`, `tracer_concept_test.cpp`, `latency_test.cpp`
  and support headers: provider/tracer factory hierarchy, preallocated
  memory, per-thread shards, CPU-pinned worker, dynamic runtime control, drop
  visibility, shutdown/flush barrier, serialization surfaces, meter counters,
  explicit quiescence, diagnostics binding/transitions, start-path latency
  and complexity metascenario. Bind latency/complexity metascenarios beside
  real deterministic checks; no timing-only flaky assertions.
- **`app/command-line` (49)** — `tests/app/command_line_test.cpp` (and
  existing `telemetry_core_test.cpp`/support headers): long/short forms,
  app name, terminator, canonical log levels, CLI override precedence, help
  short-circuit, error handling, serialization, defaults, cold-path
  contract, README flow, app identifier validation/round-trip, settings
  directory shape/optionality and four fixed settings paths. Add focused
  assertions in the same suite where missing.

No production edits: tests/scripts and scenario-map/ratchet/docs only; tests
are not product coverage sources, so coverage denominator/floors stay
unchanged.

### D2. Ratchet rows and map regeneration

Update only `traceability.scenario` rows in `quality/ratchet.tsv` (keep all
other rows/format/dates/ADRs untouched; 64 → 67 gates):

```tsv
traceability.scenario	-	29.26	100.0	2027-03-31	0083-scenario-traceability-wave5.md
traceability.scenario	app	59.17	100.0	2027-03-31	0083-scenario-traceability-wave5.md
traceability.scenario	recorder	29.67	100.0	2027-03-31	0083-scenario-traceability-wave5.md
traceability.scenario	hub	40.0	100.0	2027-03-31	0083-scenario-traceability-wave5.md
traceability.scenario	tracing	19.55	100.0	2027-03-31	0083-scenario-traceability-wave5.md
```

Keep existing rows byte-identical: `com` 68.02 (ADR 0069), `core` 8.63 and
`canopen` 8.10 (ADR 0064), `exec` 61.43, `logging` 30.22, `chrono` 24.46,
`hw` 33.24 (ADR 0072), `metrics` 23.68 (ADR 0069), `synchro` 100.0 (ADR 0064).
Floors are measured shares truncated down to two decimals; if final counts
differ, use actual truncated floors and record them in ADR 0083; never lower
or remove a row. Regenerate `quality/scenario-map.tsv` via
`python3 cmake/gen_scenario_map.py --root .` and verify **1 280 data rows /
1 280 unique annotations** (recorder +54, hub +54, tracing +53, app +49),
global 1 280/4 374 = 29.26 %, residual 3 094; all source paths under
`tests/`; 0 duplicate annotation pairs and 0 duplicate scenario headings;
existing 1 070 bindings preserved.

### D3. ADR 0083 and documentation sync

- Add `docs/adr/0083-scenario-traceability-wave5.md` (Accepted, 2026-12-22)
  with baseline, capability table (210 additions), truthful
  annotation-to-test mapping/evidence, new floors/67 gates, residual 3 094,
  deferred next-wave candidates (`quality/definition-of-done` 55,
  `recorder/telemetry-capture` 47, `recorder/export` 47,
  `logging/logging-settings` 47, `canopen/core` 47,
  `hw/can/canopen-viewer` 44, etc.), rejected alternatives (bulk/false
  annotation, lowering rows, production seams/targets, forcing
  `quality/definition-of-done` into this wave) and verification. Add its row
  to `docs/adr/README.md` and the ADR index; keep existing ADRs untouched.
- Update `docs/agents/quality-gates.md` scenario-binding section (1 280 /
  4 374 = 29.26 %, floors, 67 gates, residual 3 094), `docs/architecture.md`
  traceability row, `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md` (+ regenerate `docs/project-overview-rus.doc`
  via `python3 scripts/regenerate-rus-docs.py`), `quality/traceability.tsv`
  `quality/definition-of-done` note if needed, and `CHANGELOG.md`. Sync any
  stale active-prose scenario numbers to the final values.
- Closeout ordering: `expected-facts.tsv` currently has `before` 81 ADRs /
  364 archived changes (matching the active `public-installable-closeout`
  tree before its archive) and `after` 82 / 366. When
  `public-installable-closeout` archives, update wave-5 `before`
  `archived_changes` 364 → 365 (after stays 366) before running pre-archive
  static gates. Add ADR 0083 and its index/README/docs links in the wave-5
  archive closeout after pre-archive gates; if added earlier, rebase
  `expected-facts.tsv` `before` `adrs` to 82 (after stays 82).

### D4. Verification and archive

- Run targeted/static checks sequentially: `openspec validate
  scenario-traceability-wave5 --strict` (`skip_specs` accepted); `python3
  cmake/gen_scenario_map.py --self-test` and `--root . --check`; `python3
  cmake/check_ratchet.py --root .` (67 gates); `check_traceability.py`;
  `check_architecture_docs.py --root .`; `check_docs_links.py`;
  `check_vocabulary.py`; `check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; `report_test_cycle.py --self-test`.
- Run affected suites in COM and COM-free builds (`nexigen_recorder_tests`,
  `nexigen_hub_tests`, `nexigen_hub_cli_tests` or `hub_cli_test.sh`,
  `nexigen_tracing_tests`, `nexigen_app_tests`, plus tracing latency/complexity
  checks), then canonical coverage tiers sequentially with `-j 64` and the
  full sequential eight-cell `scripts/run-test-matrix.sh -j 64`; all eight
  PASS, zero failures, existing named skips only; record timings in ADR
  0083/CHANGELOG (do not tighten/fail budgets in this change).
- Archive and refresh facts: `graphify update .`; archive; regenerate
  `quality/scenario-map.tsv` (1 280 / 4 374 = 29.26 %); refresh generated
  facts regions twice with `check_architecture_docs.py --root . --write`;
  verify facts (19 modules, 608 headers = 555 public + 53 detail,
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 532,
  scenarios 4 374, ADRs 82, archived changes 366); regenerate
  `docs/project-overview-rus.doc`; append same-commit `amendment.md` entries
  to predecessor archives with `expected-facts.tsv` for changed actual facts
  (`adrs: 82`, `archived_changes: 366`; and ensure the active-change archive
  amendments for 555/53/81/365 are present) with exact references where
  missing; verify with `--check-change-facts`; confirm `docs/adr/README.md`
  lists all 82 ADRs and `openspec list` is empty.

## Risks / Trade-offs

- **Active-change overlap**: `public-installable-closeout` is editing
  packaging tests, `tests/CMakeLists.txt`, docs and facts. Do not apply wave 5
  in parallel; apply after it archives and rebase the `before`
  `archived_changes` fact as noted. The wave-5 test files are disjoint from
  packaging tests.
- **Truthful annotations**: some selected scenarios are metascenarios
  (`Existing HTTP API tests pass unchanged`, `Post-refactor lizard report`,
  `Start-span latency benchmarks are unchanged`, `README shows the complete
  flow`). Bind only beside real deterministic checks/assertions; add focused
  checks in existing suites where missing; never annotate a scenario that
  needs a production seam.
- **Large annotation diff**: 210 annotations across four suites; preserve
  existing test names/order/assertions and keep line shifts only where
  focused assertions are added. Use exact headings from specs and run
  `gen_scenario_map.py --self-test/--check` after each capability.
- **Floor truncation**: floors use truncated measured shares; if final
  annotation counts differ due to duplicate headings (verified none for these
  four capabilities), use actual truncated floors and record in ADR 0083;
  never lower/remove rows.
- **Archive fact amendments**: new ADR and archive count change predecessor
  actual facts; add append-only `amendment.md` entries in the same commit and
  verify `--check-change-facts` for all affected archives.

## No production concurrency/atomic component

No production C++ behavior, concurrency, atomic layout, telemetry or OBS
changes. Only test annotations/focused deterministic test assertions,
ratchet/map records, ADR and docs.
