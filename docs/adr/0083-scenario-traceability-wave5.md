# ADR 0083: Scenario traceability wave 5 — recorder storage, hub HTTP API, tracer provider and command line bound truthfully

- **Status:** Accepted
- **Date:** 2026-12-22
- **Change:** `scenario-traceability-wave5`
- **Decision:** Bind the complete scenario sets of `recorder/raw-storage`
  (54), `hub/http-api` (54), `tracing/tracer-provider` (53) and
  `app/command-line` (49) with truthful `@scenario` annotations in existing
  tests only, raise the global and `app` scenario floors and add module floors
  for `recorder`, `hub` and `tracing` from the measured shares without
  lowering, removing or rewriting any existing row, and sync ADR/docs/map
  records. No production, CMake-target, coverage-exclusion, compile-budget,
  test-cycle-budget or spec requirement/scenario change.
- **Gates:** `openspec validate scenario-traceability-wave5 --strict`,
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`
  (1 280 bindings, 29.26 %, 0 duplicate headings, 67 ratchet gates),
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

Baseline after `public-installable-closeout` archived (2026-12-22): 19
modules, 608 headers (555 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 532 requirements, 4 374 scenarios, 81 ADRs, 365
archived changes. `quality/scenario-map.tsv` held **1 070 data rows / 1 070
unique annotations** at **1 070 / 4 374 = 24.46 %** (global floor 23.92,
residual **3 304**); `quality/ratchet.tsv` held **64 accepted gates**. All
4 374 scenario headings were unique. The preceding change
`public-installable-closeout` had already archived; the wave-5
`expected-facts.tsv` `before` `archived_changes` was rebased 364 → 365
(`after` stays 366), and its `before` `adrs` stayed 81 until ADR 0083 was
added.

### Wave-5 capabilities

| Capability | Module | Scenarios | Baseline bound | Added map rows | Final bound |
|---|---|---:|---:|---:|---:|
| `recorder/raw-storage` | `recorder` | 54 | 0 | 54 | 54 |
| `hub/http-api` | `hub` | 54 | 0 | 54 | 54 |
| `tracing/tracer-provider` | `tracing` | 53 | 0 | 53 | 53 |
| `app/command-line` | `app` | 49 | 0 | 49 | 49 |
| **Total** | | **210** | **0** | **210** | **210** |

Final measured shares and truncated floors (share displayed to two decimals;
floor truncated down to two decimals; target 100.0 dated 2027-03-31):

| Scope | Bound / scenarios | Measured share | Floor |
|---|---:|---:|---:|
| `-` (global) | 1 280 / 4 374 | 29.26 % (29.2638 %) | **29.26** (was 23.92) |
| `app` | 158 / 267 | 59.18 % (59.1760 %) | **59.17** (was 40.82) |
| `recorder` | 54 / 182 | 29.67 % (29.6703 %) | **29.67** (new) |
| `hub` | 54 / 135 | 40.00 % | **40.0** (new) |
| `tracing` | 53 / 271 | 19.56 % (19.5572 %) | **19.55** (new) |
| `com` | 134 / 197 | 68.02 % | 68.02 (unchanged, ADR 0069) |
| `core` | 24 / 278 | 8.63 % | 8.63 (unchanged, ADR 0064) |
| `canopen` | 9 / 111 | 8.11 % | 8.10 (unchanged, ADR 0064) |
| `exec` | 282 / 459 | 61.44 % | 61.43 (unchanged, ADR 0072) |
| `metrics` | 81 / 342 | 23.68 % | 23.68 (unchanged, ADR 0069) |
| `logging` | 120 / 397 | 30.23 % | 30.22 (unchanged, ADR 0072) |
| `chrono` | 57 / 233 | 24.46 % | 24.46 (unchanged, ADR 0072) |
| `hw` | 123 / 370 | 33.24 % | 33.24 (unchanged, ADR 0072) |
| `synchro` | 98 / 98 | 100.0 % | 100.0 (unchanged, ADR 0064) |

Residual unbound scenarios: 4 374 − 1 280 = **3 094**. The ratchet grows from
64 to **67 gates** (three new module rows). `quality/definition-of-done`
(55 unbound scenarios) is deliberately deferred to a dedicated quality-gate
wave because its scenarios span many gate self-tests and CI/matrix contracts;
this wave stays within existing module/tool suites and adds no compiled
targets or CMake edits.

## Decision

### D1. Truthful binding protocol

Every `Scenario:` heading was read from `openspec/specs/<capability>/spec.md`
and mapped to an existing assertion/test or a focused deterministic assertion
added in the same existing suite. `// @scenario <capability>#<exact heading>`
(shell: `# @scenario`) sits immediately above the checking assertion/test
block; one canonical annotation per `(capability, scenario)` pair; no
comment-only bindings; no duplicate headings or duplicate annotations. New
assertions use deterministic fixtures, injected state or bounded event waits,
no new fixed sleeps/retries/quarantine/timeout inflation, no production hooks,
no production/header/`src/`/`tools/` implementation edits and no public API,
CMake target, coverage-exclusion, compile-budget or test-cycle-budget change.
Existing test names, order and assertions were preserved; the existing 1 070
bindings were preserved by capability/scenario pair. Test CCN stays within the
project target (≤15 hard; new focused helpers are small).

Focused deterministic assertions added where existing suites lacked an
explicit verifier:

- **`recorder/raw-storage` (54)** — `tests/recorder/recorder_test.cpp`:
  session triplet/manifest and unclosed-segment visibility, rotation manifest
  updates, capture-time/metadata retention, copy-only portability and embedded
  declaration bytes, index interval bounds and out-of-order time-range
  queries, deterministic allocation counter around the steady-state write
  loop, record rotation without spanning segments, COM/media and converter
  boundary source checks, storage-type/snapshot serialization, path/layout and
  native-domain validation, time-base history/bridge/gap accounting,
  built-in descriptor completeness, run-id round-trip and export metadata
  checks.
- **`hub/http-api` (54)** — existing `tests/hub/` suites
  (`http_server_test.cpp`, `http_routes_test.cpp`, `http_sse_hub_test.cpp`,
  `web_assets_test.cpp`, `streaming_test.cpp`, `discovery_test.cpp`,
  `model_test.cpp`, `hub_cli_test.sh`, `main.cpp`, `hub_test_support.hpp`):
  loopback/IPv6/default-listener CLI checks, JSON endpoint/limits/errors/SSE
  headers/replay/live/tree/heartbeat/slow-client isolation, header-case and
  cursor parsing, malformed/oversized request framing, routing/SSE/transport
  seam source checks, state-file non-modification, client pipeline framing,
  complexity gate invocation in the CLI suite, docs/README/offline asset
  checks and immutable HTTP API test-pass check.
- **`tracing/tracer-provider` (53)** — existing `tests/tracing/` suites
  (`tracer_provider_test.cpp`, `provider_counters_test.cpp`,
  `tracer_concept_test.cpp`, `scoped_span_test.cpp`, `latency_test.cpp`,
  `tracing_test_support.hpp`): factory-only compile pins, quiescence state
  machine, zero-allocation creation/recording, shard/FIFO/32-thread stress,
  pool-exhaustion drops, affinity/high-CPU-visible reports, BestEffort pin
  failures, required-rollback worker seam, idle wake-up ceiling, runtime
  control/sampling, drop causes and meter counters, flush/shutdown barriers,
  diagnostics binding/transitions, provider serialization/compile-time
  non-deserializability, start-span latency gate and source-level CCN≤12
  invocation for `include/nexigen/tracing/tracer.hpp`.
- **`app/command-line` (49)** — existing `tests/app/command_line_test.cpp`
  and `tests/app/telemetry_core_test.cpp`: long/short/identifier/app-name value
  forms, aliases, argv[0], terminator, canonical levels and rejection, CLI
  precedence/default preservation, help/usage, unknown/missing/repeated/
  positional diagnostics, JSON/format serialization and non-object/default
  handling, settings-directory validation/mapping/fixed four paths/trailing
  slash/absence, README flow source check, application identifier validation
  and round-trip, tick-path purity/allocation check.

#### Bounded-evidence notes

- **`tracing/tracer-provider#Required failure rolls back initialization`**:
  the provider config exposes only `CpuSet background_cpus` and constructs
  its worker spec with the default BestEffort mode, so a `Required` attribute
  failure cannot be triggered through `TracerProvider` without a production
  seam. The annotation binds the existing `WorkerThread` Required-rollback
  test (failed `start()`, no `on_start`/`run`, not joinable, failed affinity
  report) plus a source assertion that `TracerProvider::initialize()`
  propagates the failed worker start through `update_delivery_status(status)`
  before sink start/`Started`; the provider-level BestEffort failure path is
  separately covered by `Pin failures are visible without stopping the
  pipeline`.
- **`tracing/tracer-provider#CPU above 63 is supported`**: `TracerProvider`
  carries a 1024-bit `CpuSet`; on hosts where CPU 64 is outside the process
  affinity set the test asserts the provider preserves the CPU above 63 and
  reports the failed affinity attempt instead of silently truncating to the
  legacy 64-bit mask; where CPU 64 is allowed the same test asserts a healthy
  worker and drained span.
- **`hub/http-api#Default listener is localhost`** and **Listen override is
  honored**: the CLI smoke test asserts the documented default
  `127.0.0.1:8080` and the explicit `127.0.0.1` bound address from the real
  binary without binding the fixed default port during parallel tests.
- **`recorder/raw-storage#Build without COM or media`**, **Converter uses the
  same reader**, **Exported metadata lists every field**, **hub routing/SSE
  seams**, **application ticks are untouched**, **Post-refactor lizard
  report** and **transport budgets** use source-level structural assertions
  alongside the corresponding runtime tests, because their observable
  contracts are compile/link/dependency or generator boundaries; the
  scenario-map and quality gates remain the authoritative checks.

### D2. Ratchet rows and map regeneration

Updated only `traceability.scenario` rows in `quality/ratchet.tsv` (64 → 67
gates), keeping all other rows and unchanged module rows byte-identical:

```tsv
traceability.scenario	-	29.26	100.0	2027-03-31	0083-scenario-traceability-wave5.md
traceability.scenario	app	59.17	100.0	2027-03-31	0083-scenario-traceability-wave5.md
traceability.scenario	recorder	29.67	100.0	2027-03-31	0083-scenario-traceability-wave5.md
traceability.scenario	hub	40.0	100.0	2027-03-31	0083-scenario-traceability-wave5.md
traceability.scenario	tracing	19.55	100.0	2027-03-31	0083-scenario-traceability-wave5.md
```

`quality/scenario-map.tsv` regenerated to **1 280 data rows / 1 280 unique
annotations** (1 070 existing plus 210 wave-5 bindings): recorder 54/182, hub
54/135, tracing 53/271, app 158/267; global 1 280/4 374 = 29.26 %, residual
3 094; zero duplicate annotations and zero duplicate scenario headings; all
source paths under `tests/`.

### D3. ADR and active documentation sync

Added this ADR and its `docs/adr/README.md` area/index row; updated
`docs/agents/quality-gates.md` scenario-binding state,
`docs/architecture.md` traceability row, `docs/project-brief.md`,
`docs/project-overview.md`, `docs/project-overview-rus.md` and regenerated
`docs/project-overview-rus.doc` with `scripts/regenerate-rus-docs.py`;
updated `quality/traceability.tsv` active scenario notes and `CHANGELOG.md`;
kept `.openspec.yaml` `skip_specs: true` (no spec delta). Generated facts
were refreshed after archive; predecessor archives carrying
`expected-facts.tsv` received same-commit append-only `amendment.md` entries
for the new ADR/archive counts (`adrs: 82`, `archived_changes: 366`) and
already-present earlier facts (`headers_public: 555`, `headers_detail: 53`,
`adrs: 81`, `archived_changes: 365`).

### D4. Residual, next waves and rejected alternatives

Residual unbound scenarios after wave 5: **3 094** (29.26 % bound). Next-wave
candidates (separate changes, same truthful mechanism):
`quality/definition-of-done` 55, `recorder/telemetry-capture` 47,
`recorder/export` 47, `logging/logging-settings` 47, `canopen/core` 47,
`hw/can/canopen-viewer` 44, etc. Do not bulk-annotate.

Rejected alternatives:

- **Bulk or false annotation** of unbound scenarios — rejected; every binding
  sits beside a real assertion/test and the bounded-evidence notes above are
  recorded rather than hidden.
- **Lowering or removing existing ratchet rows** — rejected; only measured
  truncated floors were raised/added and unchanged rows stay byte-identical.
- **Production seams, new compiled targets or CMake changes** — rejected; the
  wave binds existing suites and uses focused deterministic checks without
  product code changes.
- **Forcing `quality/definition-of-done` into this wave** — rejected; its
  scenarios span quality gate self-tests/CI contracts and need a dedicated
  bounded wave.
- **Spec delta** — none needed; `quality/definition-of-done` already covers
  staged module floors and duplicate-heading rejection; `.openspec.yaml`
  keeps `skip_specs: true`.

### D5. Annotation-to-test mapping

#### `recorder/raw-storage`

##### `tests/recorder/recorder_test.cpp`

- `Settings round-trip` (`:150`)
- `New session creates the triplet and manifest` (`:169`)
- `Rotation updates the manifest` (`:178`)
- `Declarations carry no external references` (`:183`)
- `unscoped session has an empty run_id` (`:188`)
- `Capture time survives storage` (`:193`)
- `Copy session and converter only` (`:200`)
- `Unclosed segment is visible` (`:310`)
- `Missing index is rebuilt` (`:476`)
- `Clean footer validates` (`:533`)
- `Schema change creates a new channel` (`:687`)
- `Circular retention keeps the active segment` (`:899`)
- `CRC uses the accelerated path` (`:1020`)
- `Index entry bounds an interval` (`:1075`)
- `Low disk stops rotation cleanly` (`:1130`)
- `Out-of-order event times are tolerated` (`:1196`)
- `Time-range lookup uses the index` (`:1223`)
- `Buffers are sized at start` (`:1285`)
- `Layout drift fails the build` (`:1500`)
- `Descriptor remains self-contained` (`:1511`)
- `Log and span descriptors match their frames` (`:1540`)
- `Metrics descriptor is complete` (`:1547`)
- `Snapshot schema is self-contained` (`:1583`)
- `Torn record is rejected` (`:1678`)
- `Truncated tail yields a prefix` (`:1703`)
- `Single writer owns the stream` (`:1785`)
- `Missing decoding metadata is an error` (`:1998`)
- `Time calibration travels with the session` (`:2138`)
- `Publisher restart is an epoch` (`:2198`)
- `A segment is self-describing` (`:2267`)
- `UTC is derived, not invented` (`:2494`)
- `Unresolvable instant is reported` (`:2518`)
- `Snapshot resolves a stored event` (`:2545`)
- `Channel declares its native domain` (`:2573`)
- `Session is bound to a boot epoch` (`:2638`)
- `session names its run` (`:2642`)
- `Snapshot is a first-class record` (`:2678`)
- `History travels with the session` (`:2691`)
- `Every change is recorded` (`:2739`)
- `Every second is snapshotted` (`:2742`)
- `Daemon downtime is a gap` (`:2758`)
- `Enums round-trip` (`:2805`)
- `Snapshot round-trip` (`:2942`)
- `Manifest, segment, and declarations round-trip` (`:3002`)
- `run_id round-trips` (`:3092`)
- `Valid nested layout is created` (`:3399`)
- `Header and payload are validated` (`:3603`)
- `Traversal is rejected` (`:3876`)
- `Unknown schema is explicit` (`:3954`)
- `Steady state does not allocate` (`:4446`)
- `Record never spans segments` (`:4496`)
- `Build without COM or media` (`:4521`)
- `Converter uses the same reader` (`:4545`)
- `Exported metadata lists every field` (`:4552`)

#### `hub/http-api`

##### `tests/hub/http_routes_test.cpp`

- `Multiple pipelined requests are processed in order` (`:65`)
- `Request line exceeds its limit` (`:75`)
- `Health reports readiness` (`:91`)
- `Tree is returned` (`:120`)
- `Stream list is returned` (`:126`)
- `Recent records are limited` (`:142`)
- `Unknown stream is not found` (`:158`)
- `Unknown path is not found` (`:177`)
- `Index is served` (`:182`)
- `Assets are served` (`:200`)
- `Request line has no target` (`:241`)
- `HTTP version is unsupported` (`:249`)
- `Unsupported method is rejected` (`:257`)
- `Application ticks are untouched` (`:284`)
- `IPv6 dual-stack binding is isolated` (`:289`)
- `Listen/read/write/error events are dispatched uniformly` (`:294`)
- `Routing seam is socket-free and directly tested` (`:302`)
- `SSE seam owns session protocol without sockets` (`:308`)
- `Transport behavior and budgets are preserved` (`:314`)

##### `tests/hub/http_server_test.cpp`

- `Invalid address fails startup` (`:15`)
- `IPv6 address forms bind AF_INET6` (`:115`)
- `Full-dual-stack wildcard binds both families` (`:147`)
- `Epoll setup failure is reported cleanly` (`:313`)
- `Unsupported method does not change state` (`:399`)
- `URL cannot bypass the request-line limit` (`:501`)
- `Large request line is detected before routing` (`:504`)
- `No control endpoint exists` (`:507`)
- `State files are not modified` (`:511`)
- `Oversized request is rejected` (`:522`)
- `Invalid limit and cursor values are ignored` (`:536`)
- `Invalid percent escape is treated literally` (`:542`)
- `Keep-alive is supported` (`:620`)
- `All streams are available` (`:752`)
- `Lowercase header resumes the stream` (`:850`)
- `Mixed-case header resumes the stream` (`:855`)
- `Header whitespace is tolerated` (`:860`)
- `Invalid cursor is ignored` (`:866`)
- `A similarly named header is not used` (`:870`)
- `Rescan failure is reported` (`:885`)
- `A failing refresh does not stop serving` (`:888`)
- `Stop event cleanly exits the loop` (`:896`)

##### `tests/hub/http_sse_hub_test.cpp`

- `SSE headers are correct` (`:60`)
- `Tree snapshots are streamed` (`:114`)
- `Heartbeat keeps the connection alive` (`:142`)
- `Replay then live` (`:159`)
- `Slow client is closed` (`:257`)

##### `tests/hub/hub_cli_test.sh`

- `Default listener is localhost` (`:17`)
- `Non-loopback bind warns` (`:32`)
- `Loopback classification does not truncate IPv6 literals` (`:49`)
- `Listen override is honored` (`:130`)
- `Post-refactor lizard report` (`:139`)

##### `tests/hub/main.cpp`

- `Existing HTTP API tests pass unchanged` (`:21`)

##### `tests/hub/streaming_test.cpp`

- `Stream sync failure is reported` (`:201`)

##### `tests/hub/web_assets_test.cpp`

- `Assets work offline` (`:23`)

#### `tracing/tracer-provider`

##### `tests/tracing/latency_test.cpp`

- `Start-span latency benchmarks are unchanged` (`:220`)

##### `tests/tracing/provider_counters_test.cpp`

- `Started span increments the counter` (`:55`)
- `Each drop cause has its own counter` (`:97`)
- `Snapshot and counters agree` (`:101`)
- `Rate-limited drops stay in the snapshot` (`:126`)

##### `tests/tracing/scoped_span_test.cpp`

- `Disable and re-enable mid-run` (`:518`)
- `Sampling control is immediate` (`:553`)
- `Sampling is not a drop` (`:569`)
- `Recording runs allocation-free` (`:623`)
- `Control reads need no synchronization` (`:681`)

##### `tests/tracing/tracer_concept_test.cpp`

- `Factory-only construction is pinned at compile time` (`:7`)
- `Live provider objects are not deserializable` (`:18`)

##### `tests/tracing/tracer_provider_test.cpp`

- `Repeated scope names return the same tracer` (`:85`)
- `Handles and snapshots render diagnostics` (`:93`)
- `Distinct scope names return distinct tracers` (`:114`)
- `Dead handles report NotInitialized` (`:141`)
- `Pool exhaustion is surfaced` (`:168`)
- `Provider config round-trips through JSON` (`:194`)
- `Idle consumer wake-ups are bounded by the ceiling` (`:295`)
- `Worker affinity matches the configured mask` (`:328`)
- `Pin failures are visible without stopping the pipeline` (`:435`)
- `CPU above 63 is supported` (`:465`)
- `Up to 32 producer threads get exclusive shards` (`:544`)
- `Per-shard FIFO and fair drain hold` (`:552`)
- `Threads beyond the pool drop visibly` (`:640`)
- `Producers never wait on the worker` (`:669`)
- `Full shards count as buffer_full` (`:681`)
- `The span-rate budget counts rate_limited` (`:723`)
- `Flush waits for durability` (`:753`)
- `Unbound provider stays silent` (`:771`)
- `Repeated initialization notices a dead consumer` (`:789`)
- `Flush fails fast after the consumer stops` (`:795`)
- `Destruction does not lose accepted records` (`:822`)
- `Accepted spans are delivered` (`:863`)
- `Repeated quiescence is harmless` (`:868`)
- `Quiesced hierarchy is closed` (`:874`)
- `Handles stay memory-safe while span starts close` (`:883`)
- `Diagnostics remain available` (`:889`)
- `Quiesced provider is not drained again` (`:896`)
- `Destruction does not drain twice` (`:898`)
- `Spans already in flight` (`:933`)
- `Start is reported once` (`:987`)
- `A failing delivery degrades once` (`:1009`)
- `Status is pollable without I/O` (`:1013`)
- `Recovery is reported` (`:1021`)
- `Quiescence is reported last` (`:1034`)
- `Configuration binding succeeds` (`:1061`)
- `A bound callback receives provider events` (`:1065`)
- `Live rebinding is rejected` (`:1069`)
- `Sealed provider rejects binding` (`:1074`)
- `Required failure rolls back initialization` (`:1103`)
- `Null meter removes counter code` (`:1120`)
- `Post-refactor lizard report` (`:1152`)

#### `app/command-line`

##### `tests/app/command_line_test.cpp`

- `Long options accept both value forms` (`:33`)
- `Omitted level records no override` (`:35`)
- `Multi-character short names are recognized` (`:72`)
- `Short options accept all value forms` (`:87`)
- `Every canonical level is accepted` (`:112`)
- `Unknown level is rejected` (`:123`)
- `Single-letter aliases are rejected` (`:137`)
- `Program name is not parsed` (`:152`)
- `Help alone succeeds` (`:178`)
- `Help wins over invalid arguments` (`:188`)
- `A bare terminator is accepted` (`:200`)
- `Arguments after the terminator are positional` (`:205`)
- `Unknown option is rejected` (`:224`)
- `Missing value is rejected` (`:232`)
- `Repeated option keeps the last value` (`:248`)
- `Positional argument is rejected` (`:257`)
- `Relative directory is accepted` (`:276`)
- `Absolute directory is accepted` (`:284`)
- `Empty directory value is rejected` (`:293`)
- `Legacy pair flags are rejected` (`:306`)
- `No settings directory runs on defaults and environment` (`:320`)
- `Usage text lists the contract` (`:351`)
- `Directory enables the file source` (`:378`)
- `One directory produces four paths` (`:393`)
- `Trailing slash is normalized` (`:403`)
- `Absent directory disables the file source` (`:415`)
- `Absent CLI level preserves the loaded value` (`:430`)
- `Every type renders through to_string and formatter` (`:437`)
- `Diagnostics and errors round-trip through JSON` (`:465`)
- `Missing fields use defaults` (`:479`)
- `Options round-trip through JSON` (`:497`)
- `Non-object JSON is ignored` (`:535`)
- `CLI level wins over files and environment` (`:623`)
- `Documented flow runs without a directory` (`:630`)
- `App identifier accepts all value forms` (`:747`)
- `Identifier is parsed` (`:751`)
- `Identifier is applied to settings` (`:755`)
- `Omitted identifier records nothing` (`:774`)
- `Oversized identifier is rejected` (`:778`)
- `Invalid characters are rejected` (`:786`)
- `Identifier survives a JSON round-trip` (`:807`)
- `Invalid identifier JSON is ignored` (`:812`)
- `Formatter matches the diagnostic text` (`:819`)
- `App name is parsed` (`:828`)
- `App name accepts all value forms` (`:832`)
- `Omitted app name records nothing` (`:856`)
- `App name survives a JSON round-trip` (`:865`)
- `README shows the complete flow` (`:872`)

##### `tests/app/telemetry_core_test.cpp`

- `Tick path is unaffected` (`:710`)

## Verification

- Baseline gates: `gen_scenario_map.py --root . --check` (1 070 bound, 24.46 %,
  64 ratchet gates), `check_traceability.py` (198/198 capabilities), and
  `openspec validate scenario-traceability-wave5 --strict` were green before
  implementation; the map regenerated after each capability verified the
  expected added row counts (54 + 54 + 53 + 49 = 210).
- Targeted suites passed in COM and COM-free builds:
  `nexigen_recorder_tests` (2 793 checks), `nexigen_hub_tests` (1 230 checks)
  plus `hub_cli_test.sh`, `nexigen_tracing_tests` (74 810 COM-free / 74 812
  COM), and `nexigen_app_tests` (1 367 checks), with no failures and only
  existing named skips. The repo-wide complexity gate, scenario-map
  self-test/check, ratchet, traceability, architecture-docs, docs-links,
  vocabulary, report-test-cycle self-test and `scripts/run-quality-gates.sh`
  all passed. The recorder test's allocation hook pairs `operator new` with
  `std::free` through matching `operator delete` overloads so ASan's
  alloc-dealloc check stays clean.
- Canonical coverage tiers passed sequentially with `-j 64`:
  `coverage` 208 s (TOTAL 27 085 / 28 004 = 96.7 %, branches 15 334 / 17 685 =
  86.7 %) and `coverage-com` 346 s (TOTAL 47 498 / 49 712 = 95.5 %, branches
  25 521 / 30 268 = 84.3 %); hub 97.6/97.6, recorder 97.1/97.0, tracing
  95.5/96.9, app 97.8/97.5 line coverage across the two tiers; all floors,
  exclusions and budgets stayed unchanged.
- Full sequential eight-cell `scripts/run-test-matrix.sh -j 64`: all eight
  PASS, zero failures, only existing named skips (`can_vcan_smoke` in every
  cell, `nexigen_install_surface_test` in COM-free cells). Cell wall times:
  debug-nocom 65 s (141/143), debug-com 149 s (249/250), release-nocom 64 s
  (141/143), release-com 145 s (249/250), tsan-nocom 92 s (141/143), tsan-com
  183 s (249/250), asan-nocom 70 s (141/143), asan-com 181 s (249/250); no
  budgets were tightened and no generated logs/reports are committed.
  Verifications were run after the recorder test's allocation hook gained
  matching `std::free` delete overloads for ASan.
- Archive closeout: `graphify update .`, `openspec archive
  scenario-traceability-wave5 --yes --skip-specs`, map regeneration
  (1 280 / 4 374 = 29.26 %), generated facts refresh (second run clean), and
  `docs/project-overview-rus.doc` regeneration passed. Facts: 19 modules, 608
  headers (555 public + 53 detail), `source_cpp` 249, CLI tools 20,
  capabilities 198, requirements 1 532, scenarios 4 374 unchanged; ADRs 82,
  archived changes 366. `openspec validate --specs --strict` (198 passed),
  `openspec validate --archived --strict` (366 passed) and
  `--check-change-facts` over every archive carrying `expected-facts.tsv`
  passed with append-only `amendment.md` corrections (`adrs: 82`,
  `archived_changes: 366` and earlier `headers_public: 555`,
  `headers_detail: 53`, `adrs: 81`, `archived_changes: 365`).
- This change was implemented without a commit request; the tree remains
  uncommitted and the unrelated active change
  `specs-and-requirements-closeout` remains in `openspec list` (its
  `expected-facts.tsv` was rebased for wave-5 facts 82/366 so the shared facts
  gate stays truthful).
