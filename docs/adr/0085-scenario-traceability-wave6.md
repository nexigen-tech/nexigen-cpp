# ADR 0085: Scenario traceability wave 6 — recorder capture, logging settings, CANopen core and viewer bound truthfully

- **Status:** Accepted
- **Date:** 2026-12-22
- **Change:** `scenario-traceability-wave6`
- **Decision:** Bind the complete scenario sets of `recorder/telemetry-capture`
  (47), `logging/logging-settings` (47), `canopen/core` (47) and
  `hw/can/canopen-viewer` (44) with truthful `@scenario` annotations in existing
  tests only, raise the global and four existing module scenario floors from the
  measured truncated shares without lowering, removing or rewriting any
  existing row, and sync ADR/docs/map records. No production, CMake-target,
  coverage-exclusion, compile-budget, test-cycle-budget or spec
  requirement/scenario change.
- **Gates:** `openspec validate scenario-traceability-wave6 --strict`,
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`
  (1 465 bindings, 33.49 %, 0 duplicate headings, 67 ratchet gates),
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `python3 cmake/report_test_cycle.py --self-test`,
  `scripts/run-quality-gates.sh`, affected suites in COM and COM-free builds,
  canonical `coverage`/`coverage-com` tiers sequentially with `-j 64`, the
  full sequential eight-cell `scripts/run-test-matrix.sh -j 64`, and
  `--check-change-facts` over the new archive and every predecessor archive
  carrying `expected-facts.tsv`.

## Context

### Baseline

Baseline after `specs-and-requirements-closeout` archived (2026-12-22): 19
modules, 608 headers (555 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 532 requirements, 4 374 scenarios, 83 ADRs, 367
archived changes. `quality/scenario-map.tsv` held **1 280 data rows / 1 280
unique annotations** at **1 280 / 4 374 = 29.26 %** (global floor 29.26,
residual **3 094**); `quality/ratchet.tsv` held **67 accepted gates**. All
4 374 scenario headings were unique.

### Wave-6 capabilities

| Capability | Module | Scenarios | Baseline bound | Added map rows | Final bound |
|---|---|---:|---:|---:|---:|
| `recorder/telemetry-capture` | `recorder` | 47 | 0 | 47 | 47 |
| `logging/logging-settings` | `logging` | 47 | 0 | 47 | 47 |
| `canopen/core` | `canopen` | 47 | 0 | 47 | 47 |
| `hw/can/canopen-viewer` | `hw` | 44 | 0 | 44 | 44 |
| **Total** | | **185** | **0** | **185** | **185** |

Final measured shares and truncated floors (share displayed to two decimals;
floor truncated down to two decimals; target 100.0 dated 2027-03-31):

| Scope | Bound / scenarios | Measured share | Floor |
|---|---:|---:|---:|
| `-` (global) | 1 465 / 4 374 | 33.49 % (33.4934 %) | **33.49** (was 29.26) |
| `recorder` | 101 / 182 | 55.49 % (55.4945 %) | **55.49** (was 29.67) |
| `logging` | 167 / 397 | 42.07 % (42.0655 %) | **42.06** (was 30.22) |
| `canopen` | 56 / 111 | 50.45 % (50.4505 %) | **50.45** (was 8.10) |
| `hw` | 167 / 370 | 45.14 % (45.1351 %) | **45.13** (was 33.24) |

Unchanged rows stay byte-identical: `app` 59.17, `hub` 40.0, `tracing` 19.55,
`com` 68.02, `core` 8.63, `exec` 61.43, `metrics` 23.68, `chrono` 24.46 and
`synchro` 100.0. Residual unbound scenarios: 4 374 − 1 465 = **2 909**.

Deferred candidates: `quality/definition-of-done` (55, dedicated quality-gate
wave), `logview/presentation` (50, viewer/Xvfb wave) and `recorder/export`
(47, its CLI assertions live in `tools/nexigen-export/export_cli_test.cpp`,
outside the scanner roots `tests/` and `tools/*/tests/`; a later
tooling/scanner step can bring it in). Next candidates: `canopen/observability`
(43), `hw/can/viewer-session` (41), `core/thread-management` (39),
`tracing/iceoryx2-trace-sink` (38), `hw/can/bus` (38), etc.

## Decision

### D1. Truthful binding protocol

Every `Scenario:` heading was read from `openspec/specs/<capability>/spec.md`
and mapped to an existing assertion/test or a focused deterministic assertion
added in the same existing suite. `// @scenario <capability>#<exact heading>`
(shell/Python: `# @scenario`) sits immediately above the checking assertion/test
block; one canonical annotation per `(capability, scenario)` pair; no
comment-only bindings; no duplicate headings or duplicate annotations. New
assertions use deterministic fixtures, injected state or bounded event waits,
no new fixed sleeps/retries/quarantine/timeout inflation, no production hooks,
no production/header/`src/`/`tools/` implementation edits and no public API,
CMake target, coverage-exclusion, compile-budget or test-cycle-budget change.
Existing test names, order and assertions were preserved; the existing 1 280
bindings remain by capability/scenario pair. Test CCN stays within the project
target (≤15 hard; new focused helpers are small).

#### Capability mapping and evidence

- **`recorder/telemetry-capture` (47)** — `tests/recorder/recorder_test.cpp`,
  `tests/tools/recd_smoke.sh`, `tests/tools/recd_cli_test.sh`,
  `tests/tools/recd_schema_smoke.sh`, `tests/app/quickstart_recorder_smoke.sh`,
  `tests/metrics/com_endpoint_counters_test.cpp` and existing test-only
  `tests/tools/recd_producer.cpp`. Added focused assertions for frame payload
  size/byte-verbatim storage, span start event index, same-schema channel
  reuse, schema-change new channel, component counter payloads and publisher
  epoch restart, one gap per backpressure span, collector configuration
  defaults, malformed/legacy capacity/worker-settings and the settings example
  source contract. The collector smoke now verifies two-application/session
  sharing, per-application channels, restart reuse, listable log/metric/trace
  datasets, extract-from-copy, drop-delta gap position/count/reason, transport
  gap count 3/reason `IoxRingOverflow` via `GAP3`, contiguous metric gaps=0,
  `--no-traces` omission, missing event service survival and SIGKILL
  `clean=false` visibility. Bounded-evidence notes: `Span event time is the
  span start` asserts the writer index receives `frame.start_ns` (and the
  collector source passes it); `Rotation keeps UTC resolvable` asserts a
  session `TimeSync` record and the collector's periodic sync source contract,
  not a separate post-rotation record injection; `Crash is visible` asserts the
  manifest/index `clean=false` and `verify` clean=false output after SIGKILL
  (the current verify command reports clean=false rather than a non-zero exit
  for an unclosed segment). Source-level collector contracts are deterministic
  assertions over `tools/nexigen-recd/main.cpp` for disabled-stream wake-up
  attachments, no idle polling (`wait_and_process` + 100 ms interval, no
  `sleep_for`), no synthetic counters, run-scoped services and service-only
  record filtering.
- **`logging/logging-settings` (47)** — `tests/logging/settings_test.cpp` plus
  existing `tests/logging/worker_test.cpp`, `console_logger_test.cpp`,
  `file_logger_test.cpp`, `iceoryx2_logger_test.cpp` and
  `producer_test.cpp`. Added focused checks for positive environment message
  capacity, environment-only merged fields with `loaded=false`, failure-status
  valid fields, explicit/rejected/default message-capacity presence, fitting
  explicit and default smaller-logger capacities, absent anti-spam defaults,
  and the runnable `ex_logging_settings_simple` source/CMake contract (its
  CTest execution remains the runtime check). Settings serialization,
  file/environment precedence, diagnostic rendering/JSON, uniform logger
  initialization, iceoryx2 identity preservation and producer cold-path
  allocation checks are annotated directly.
- **`canopen/core` (47)** — `tests/canopen/canopen_core_test.cpp` plus existing
  shared `tests/canopen/decode_test.cpp` (shared immutable dictionary) and
  `tests/canopen/decode_golden_test.cpp` (viewer-compatibility golden).
  Added focused assertions for interleaved per-node SDO downloads completing
  with their own payloads, explicit timeout/rejection no-completed-write
  behavior, conflict kept/rejected slots and IDs, plain-dictionary PDO
  defaults, monitor diagnostics (binding/route/epoch), core link/include
  independence and dirty-name diagnostics. All EDS/PDO/SDO/routing/protocol,
  EMCY/abort names, monitor state, serialization and allocation-free checks are
  annotated beside their assertions.
- **`hw/can/canopen-viewer` (44)** — existing
  `tools/nexigen-canview/tests/canopen_test.cpp`, `session_test.cpp`,
  `tests/canopen/decode_test.cpp`, `decode_edges_test.cpp` and
  `decode_golden_test.cpp`. Added focused assertions for shared dictionary
  bindings, default/custom absolute COB-ID routing, malformed line diagnostic
  text, byte-aligned/bit-packed PDO signals, unknown-object alongside known
  signal, EDS memory budget retaining cached dictionaries, SDO overflow not
  affecting another node, NMT/service enum JSON/format round-trips, binding
  path/hash/colour round-trip, PDO signal round-trip and stronger inspector
  content. Bounded-evidence note: `Unknown object` checks
  `UnknownObject`/`Unknown` status and inline `index:sub` text alongside the
  decoded known signal; the synthetic `CoSignal::name` pointer copy is not
  read after the signal leaves its local storage.

### D2. Ratchet rows and map regeneration

Updated only `traceability.scenario` rows in `quality/ratchet.tsv`
(**67 gates unchanged**), keeping all other rows and unchanged module rows
byte-identical:

```tsv
traceability.scenario	-	33.49	100.0	2027-03-31	0085-scenario-traceability-wave6.md
traceability.scenario	recorder	55.49	100.0	2027-03-31	0085-scenario-traceability-wave6.md
traceability.scenario	logging	42.06	100.0	2027-03-31	0085-scenario-traceability-wave6.md
traceability.scenario	canopen	50.45	100.0	2027-03-31	0085-scenario-traceability-wave6.md
traceability.scenario	hw	45.13	100.0	2027-03-31	0085-scenario-traceability-wave6.md
```

`quality/scenario-map.tsv` regenerated via
`python3 cmake/gen_scenario_map.py --root .` to **1 465 data rows / 1 465
unique annotations** at **1 465 / 4 374 = 33.49 %** (measured 33.4934 %),
residual **2 909**; +47 recorder, +47 logging, +47 canopen, +44 hw; 0
duplicate annotation pairs and 0 duplicate headings; existing 1 280 rows
preserved; all new paths under `tests/` or `tools/nexigen-canview/tests/`.

### D3. ADR and documentation sync

Added this ADR and its rows to `docs/adr/README.md`; updated
`docs/agents/quality-gates.md` scenario-binding section (1 465 / 4 374 =
33.49 %, floors, 67 gates, residual 2 909, deferred candidates),
`docs/architecture.md` traceability row, `docs/project-brief.md`,
`docs/project-overview.md`, `docs/project-overview-rus.md` (+ regenerated
`docs/project-overview-rus.doc` via `scripts/regenerate-rus-docs.py`),
`CHANGELOG.md` and `quality/traceability.tsv` notes. `.openspec.yaml` keeps
`skip_specs: true`; no spec delta.

### Rejected alternatives

- Bulk or comment-only annotations without a checking assertion — rejected;
  every heading is bound to a deterministic verifier or a recorded
  bounded-evidence structural check.
- Lowering, removing or rewriting existing ratchet rows — rejected; floors are
  raised from measured truncated shares only.
- Production seams, new test hooks or new compiled targets to make UI-only
  behavior observable — rejected; UI presentation/offline checks remain in
  existing headless suites and bounded evidence is recorded above.
- Forcing `quality/definition-of-done`, `logview/presentation` or
  `recorder/export` into this wave or adding scanner roots here — rejected and
  deferred with explicit reasons.

## Verification and archive closeout

Final verification (run sequentially during closeout): `openspec validate
scenario-traceability-wave6 --strict`; `gen_scenario_map.py --self-test` and
`--root . --check` (1 465 rows / 33.49 % / 67 gates); `check_ratchet.py --root .`
(67 gates); `check_traceability.py --root .` (198 capabilities);
`check_architecture_docs.py --root .`; `check_docs_links.py --root .`;
`check_vocabulary.py --root .`; `check_complexity.py --threshold 15`;
`report_test_cycle.py --self-test`; `scripts/run-quality-gates.sh` (green);
affected suites in COM-free and COM builds (`nexigen_recorder_tests` 3 921 /
0 failed, `nexigen_logging_tests` 4 679 / 0 failed, `nexigen_canopen_tests`
0 failures, `nexigen_canopen_decode_tests` 446 + 190 checks + golden ok,
`nexigen_canview_tests` all checks passed); canonical coverage tiers
sequentially with `-j 64`: `coverage` 213 s (TOTAL 27 088 / 28 003 = 96.7 %,
branches 15 340 / 17 684 = 86.7 %), `coverage-com` 347 s (TOTAL 47 503 / 49 712
= 95.6 %, branches 25 529 / 30 267 = 84.3 %); full sequential eight-cell
`scripts/run-test-matrix.sh -j 64` (all eight PASS, zero failures; cell wall
times 59/147/58/143/94/187/80/182 s; 144 tests in COM-free cells with 142
passed + existing skips `can_vcan_smoke` and `nexigen_install_surface_test`,
251 tests in COM cells with 250 passed + existing skip `can_vcan_smoke`);
`graphify update .`; archive; facts refresh twice;
`docs/project-overview-rus.doc` regeneration; and
`--check-change-facts` over the new archive and every predecessor archive with
`expected-facts.tsv` after append-only same-commit `amendment.md` corrections
(all passed; the new archive is `2026-12-22-scenario-traceability-wave6`).
Verified facts after archive: modules 19, headers 608 (555 public + 53 detail),
`source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 532, scenarios
4 374, ADRs **84**, archived changes **368**.
