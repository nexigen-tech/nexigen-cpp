# Design

## Context

Baseline on clean `HEAD a271eb3f` after `public-installable-closeout`,
`scenario-traceability-wave5` and `specs-and-requirements-closeout`:
19 modules, 608 headers (555 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 532 requirements, 4 374 scenarios, 83 ADRs,
367 archived changes. `quality/scenario-map.tsv` holds **1 280 data rows /
1 280 unique annotations** at **1 280 / 4 374 = 29.26 %** (global floor
29.26, residual 3 094); `quality/ratchet.tsv` holds **67 accepted gates**;
all 4 374 scenario headings are unique and duplicate headings fail
`gen_scenario_map.py`.

Selected wave-6 capabilities (all currently 0 bound; total **185** additions):

| Capability | Module | Scenarios | Baseline bound | Added | Final bound | Existing test sources |
|---|---|---:|---:|---:|---:|---|
| `recorder/telemetry-capture` | `recorder` | 47 | 0 | 47 | 47 | `tests/recorder/recorder_test.cpp` (and existing recorder support) |
| `logging/logging-settings` | `logging` | 47 | 0 | 47 | 47 | `tests/logging/settings_test.cpp` (and existing logging support) |
| `canopen/core` | `canopen` | 47 | 0 | 47 | 47 | `tests/canopen/canopen_core_test.cpp` (and existing canopen support) |
| `hw/can/canopen-viewer` | `hw` | 44 | 0 | 44 | 44 | `tools/nexigen-canview/tests/canopen_test.cpp`, `canopen_presentation_test.cpp` (and existing tool-local suite) |

Expected final shares and truncated floors (target 100.0 dated 2027-03-31,
ADR 0085):

| Scope | Bound / scenarios | Measured share | Floor |
|---|---:|---:|---:|
| `-` (global) | 1 465 / 4 374 | 33.49 % (33.4934 %) | **33.49** (was 29.26) |
| `recorder` | 101 / 182 | 55.49 % (55.4945 %) | **55.49** (was 29.67) |
| `logging` | 167 / 397 | 42.07 % (42.0655 %) | **42.06** (was 30.22) |
| `canopen` | 56 / 111 | 50.45 % (50.4505 %) | **50.45** (was 8.10) |
| `hw` | 167 / 370 | 45.14 % (45.1351 %) | **45.13** (was 33.24) |

Keep existing rows byte-identical: `app` 59.17, `com` 68.02, `core` 8.63,
`exec` 61.43, `metrics` 23.68, `chrono` 24.46, `tracing` 19.55, `synchro`
100.0. No new module rows are needed; the ratchet stays **67 gates** (global
and four existing module rows raised). Residual unbound scenarios:
4 374 − 1 465 = **2 909**.

Deferred candidates and reasons:

- `quality/definition-of-done` (55): spans quality gate self-tests/CI/matrix
  contracts; better as a dedicated quality-gate wave.
- `logview/presentation` (50): needs viewer/Xvfb presentation checks; better
  as a dedicated logview wave.
- `recorder/export` (47): CLI assertions live in
  `tools/nexigen-export/export_cli_test.cpp`, outside current scanner roots
  (`tests/` and `tools/*/tests/`); a later scanner/tooling step can bring it
  in without false annotations.
- Next candidates after these: `canopen/observability` (43),
  `hw/can/viewer-session` (41), `core/thread-management` (39),
  `tracing/iceoryx2-trace-sink` (38), `hw/can/bus` (38), etc.

## Goals / Non-Goals

**Goals:**

- Bind all 185 scenarios of `recorder/telemetry-capture`,
  `logging/logging-settings`, `canopen/core` and `hw/can/canopen-viewer` with
  exact truthful annotations beside deterministic assertions in existing
  scanned suites.
- Raise the global and four existing module ratchet rows; regenerate
  `quality/scenario-map.tsv` to 1 465 rows / 33.49 % (67 gates unchanged).
- Add ADR 0085 and sync active documentation (scenario stats, floors,
  residual 2 909, deferred candidates) plus generated facts/paired `.doc`.
- Preserve existing tests/names/order/assertions, public API/behavior,
  coverage floors/exclusions, compile budgets, test-cycle budgets and all
  non-scenario ratchet rows.

**Non-Goals:**

- No bulk annotation of remaining 2 909 scenarios; no comment-only or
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
annotations or headings. New assertions use deterministic fixtures/injected
state/bounded event waits, no new fixed sleeps, retries, quarantine, timeout
inflation or production hooks; preserve existing test names, order and
assertions; keep test CCN ≤12 target (≤15 hard). If a scenario is not
observable without a production seam, record the truthful bounded-evidence
caveat in ADR 0085 rather than adding a false annotation.

Target suites and focus:

- **`recorder/telemetry-capture` (47)** — `tests/recorder/recorder_test.cpp`
  (and existing recorder support): suite-wide single-writer capture,
  per-application channel identity, byte-verbatim frame storage, loss/gap
  records, no fabricated loss coverage, session time binding/calibration,
  lifecycle/clean shutdown, opt-in configuration, export compatibility,
  collector configuration serialization, event channel capture,
  instrumentation counters, blocking collection without polling, suite-scoped
  capture and schema-carrying event capture. Keep wave-5
  `recorder/raw-storage` annotations intact.
- **`logging/logging-settings` (47)** — `tests/logging/settings_test.cpp`
  (and existing logging test support/related suites): environment overrides,
  best-effort invalid input, serializable diagnostics, status/presence
  semantics, merged settings application to logger configs, uniform logger
  initialization, explicit compile-time capacity checks, default capacities,
  message-capacity presence, cold-path loading, explicit settings source,
  file→environment merge precedence and the runnable single-file example.
- **`canopen/core` (47)** — `tests/canopen/canopen_core_test.cpp` (and
  existing canopen fixtures/support): EDS/DCF immutable dictionaries,
  bit-exact PDO unpacking, SDO expedited/segmented/abort/timeout/oversized,
  COB-ID routes/defaults/overrides/conflicts, canonical vocabulary and JSON,
  transport/UI independence, PDO configuration following OD writes, NMT/
  heartbeat/EMCY/SYNC decoding, EMCY/SDO abort names, passive monitor state
  and canonical serialization of new protocol values.
- **`hw/can/canopen-viewer` (44)** — existing tool-local canview suite
  `tools/nexigen-canview/tests/canopen_test.cpp`,
  `canopen_presentation_test.cpp` (and existing tool-local tests as needed):
  shared EDS dictionaries/bindings, per-channel COB-ID routing, NMT state,
  EMCY/SDO/PDO decoding, dynamic PDO remapping, binding reindex, explicit
  presentation, bounded CANopen state, reproducible offline decoding and
  diagnosable/serializable vocabulary. Keep wave-4 `hw/can/viewer`
  annotations intact.

No production edits: tests/scripts and scenario-map/ratchet/docs only; tests
are not product coverage sources, so coverage denominator/floors stay
unchanged.

### D2. Ratchet rows and map regeneration

Update only `traceability.scenario` rows in `quality/ratchet.tsv` (keep all
other rows/format/dates/ADRs untouched; **67 gates unchanged**):

```tsv
traceability.scenario	-	33.49	100.0	2027-03-31	0085-scenario-traceability-wave6.md
traceability.scenario	recorder	55.49	100.0	2027-03-31	0085-scenario-traceability-wave6.md
traceability.scenario	logging	42.06	100.0	2027-03-31	0085-scenario-traceability-wave6.md
traceability.scenario	canopen	50.45	100.0	2027-03-31	0085-scenario-traceability-wave6.md
traceability.scenario	hw	45.13	100.0	2027-03-31	0085-scenario-traceability-wave6.md
```

Keep existing rows byte-identical: `app` 59.17, `com` 68.02, `core` 8.63,
`exec` 61.43, `metrics` 23.68, `chrono` 24.46, `tracing` 19.55, `synchro`
100.0. Floors are measured shares truncated down to two decimals; if final
counts differ, use actual truncated floors and record them in ADR 0085; never
lower or remove a row. Regenerate `quality/scenario-map.tsv` via
`python3 cmake/gen_scenario_map.py --root .` and verify **1 465 data rows /
1 465 unique annotations** (recorder +47, logging +47, canopen +47, hw +44),
global 1 465/4 374 = 33.49 %, residual 2 909; all source paths under
`tests/` or `tools/nexigen-canview/tests/`; 0 duplicate annotation pairs and
0 duplicate scenario headings; existing 1 280 bindings preserved.

### D3. ADR 0085 and documentation sync

- Add `docs/adr/0085-scenario-traceability-wave6.md` (Accepted, 2026-12-22)
  with baseline, capability table (185 additions), truthful
  annotation-to-test mapping/evidence, updated floors/67 gates, residual
  2 909, deferred next-wave candidates/reasons and rejected alternatives
  (bulk/false annotation, lowering rows, production seams/targets, forcing
  quality/logview/export into this wave, adding scanner roots here) and
  verification. Add its row to `docs/adr/README.md` (area map and ADR index);
  keep existing ADRs untouched.
- Update `docs/agents/quality-gates.md` scenario-binding section (1 465 /
  4 374 = 33.49 %, floors, 67 gates, residual 2 909, deferred candidates),
  `docs/architecture.md` traceability row, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (+ regenerate
  `docs/project-overview-rus.doc` via `scripts/regenerate-rus-docs.py`),
  `quality/traceability.tsv` notes if needed, and `CHANGELOG.md`. Sync any
  stale active-prose scenario numbers to final wave-6 values.
- Closeout ordering: `expected-facts.tsv` is `before` 83 ADRs / 367 archived
  changes, `after` 84 / 368. Add ADR 0085 and its index/README/docs links in
  the wave-6 archive closeout after pre-archive static gates; if added
  earlier, rebase `expected-facts.tsv` `before` `adrs` from 83 to 84 (after
  stays 84).

### D4. Verification and archive

- Run targeted/static checks sequentially: `openspec validate
  scenario-traceability-wave6 --strict` (`skip_specs` accepted); `python3
  cmake/gen_scenario_map.py --self-test` and `--root . --check`; `python3
  cmake/check_ratchet.py --root .` (67 gates); `check_traceability.py`;
  `check_architecture_docs.py --root .`; `check_docs_links.py`;
  `check_vocabulary.py`; `check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; `report_test_cycle.py --self-test`.
- Run affected suites in COM and COM-free builds (`nexigen_recorder_tests`,
  `nexigen_logging_tests`, `nexigen_canopen_decode_tests` /
  `nexigen_canopen_core_tests` or the registered canopen test binary, and
  `nexigen_canview_tests` in a canview/viewers build), then canonical
  coverage tiers sequentially with `-j 64` and the full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all eight PASS, zero failures, existing
  named skips only; record timings in ADR 0085/CHANGELOG (do not
  tighten/fail budgets in this change).
- Archive and refresh facts: `graphify update .`; archive; regenerate
  `quality/scenario-map.tsv` (1 465 / 4 374 = 33.49 %); refresh generated
  facts regions twice with `check_architecture_docs.py --root . --write`;
  verify facts (19 modules, 608 headers = 555 public + 53 detail,
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 532,
  scenarios 4 374, ADRs 84, archived changes 368); regenerate
  `docs/project-overview-rus.doc`; append same-commit `amendment.md` entries
  to predecessor archives with `expected-facts.tsv` for changed actual facts
  (`adrs: 84`, `archived_changes: 368`; ensure `public-installable-closeout`
  and earlier corrections `headers_public: 555`, `headers_detail: 53`,
  `adrs: 81/82/83`, `archived_changes: 365/366/367` are present) with exact
  references where missing; verify with `--check-change-facts`; confirm
  `docs/adr/README.md` lists all 84 ADRs and `openspec list` is empty.

## Risks / Trade-offs

- **Large annotation diff**: 185 annotations across four suites; preserve
  existing test names/order/assertions and keep line shifts only where
  focused assertions are added. Use exact headings from specs and run
  `gen_scenario_map.py --self-test/--check` after each capability.
- **Tool-local canview suite**: `hw/can/canopen-viewer` assertions live under
  `tools/nexigen-canview/tests/`; scanner already accepts `tools/*/tests/`
  (wave 4). Validate `nexigen_canview_tests` in a canview/viewers build; do
  not add GUI-only assumptions to headless tests and do not annotate a
  scenario without a real assertion/bounded-evidence check.
- **Floor truncation**: floors use truncated measured shares; if final
  annotation counts differ due to duplicate headings (verified none for these
  four capabilities), use actual truncated floors and record in ADR 0085;
  never lower/remove rows.
- **Archive fact amendments**: new ADR and archive count change predecessor
  actual facts; add append-only `amendment.md` entries in the same commit and
  verify `--check-change-facts` for all affected archives.
- **Deferred capabilities**: `quality/definition-of-done`, `logview/presentation`
  and `recorder/export` remain unbound by design; do not add false
  annotations or scanner changes here.

## No production concurrency/atomic component

No production C++ behavior, concurrency, atomic layout, telemetry or OBS
changes. Only test annotations/focused deterministic test assertions,
ratchet/map records, ADR and docs.
