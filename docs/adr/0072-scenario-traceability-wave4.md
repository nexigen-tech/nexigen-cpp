# ADR 0072: Scenario traceability wave 4 — four capabilities bound truthfully, tool-local test scan and staged module floors raised

- **Status:** Accepted
- **Date:** 2026-12-21
- **Change:** `scenario-traceability-wave4`
- **Decision:** Bind the complete scenario sets of `hw/can/viewer`,
  `logging/multi-producer`, `chrono/time-base` and `exec/logging` with truthful
  `@scenario` annotations in existing tests only, extend the scenario-map
  scanner to tool-local `tools/*/tests/` directories, and raise/add the
  `traceability.scenario` global and module floors to the actual measured
  shares without lowering or removing any existing row.
- **Gates:** `python3 cmake/gen_scenario_map.py --self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check` (and `--root .` map
  regeneration), `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `openspec validate
  scenario-traceability-wave4 --strict`, affected suites in COM and COM-free
  builds plus `nexigen_canview_tests` in a canview/viewers build, canonical
  coverage tiers (`--tier coverage` / `--tier coverage-com`) and the full
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`.

## Context

### Baseline

Baseline on clean `HEAD 2133cc11` (2026-12-21, after
`enforce-archived-facts`): 19 modules, 620 headers (567 public + 53 detail),
249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 526 requirements, 4 356
scenarios, 70 ADRs, 354 archived changes. `quality/scenario-map.tsv` held
**776 data rows / 776 unique annotations** at **776 / 4 356 = 17.81 %**
(global floor 17.72), residual **3 580**; `quality/ratchet.tsv` held **63
accepted gates**. All 23 archived changes with `expected-facts.tsv` passed
`--check-change-facts`; all 4 356 scenario headings were unique and duplicate
headings fail `gen_scenario_map.py`.

### Wave-4 capabilities

| Capability | Module | Scenarios | Baseline bound | Added map rows | Final bound |
|---|---|---:|---:|---:|---:|
| `hw/can/viewer` | `hw` | 96 | 0 | 96 | 96 |
| `logging/multi-producer` | `logging` | 58 | 0 | 58 | 58 |
| `chrono/time-base` | `chrono` | 57 | 0 | 57 | 57 |
| `exec/logging` | `exec` | 55 | 0 | 55 | 55 |
| **Total** | | **266** | **0** | **266** | **266** |

Final measured shares and truncated floors (share displayed to two decimals;
floor truncated down to two decimals; target 100.0 dated 2027-03-31):

| Scope | Bound / scenarios | Measured share | Floor |
|---|---:|---:|---:|
| `-` (global) | 1 042 / 4 356 | 23.92 % (23.9210 %) | **23.92** (was 17.72) |
| `hw` | 123 / 370 | 33.24 % (33.2432 %) | **33.24** (was 7.29) |
| `logging` | 120 / 397 | 30.23 % (30.2267 %) | **30.22** (was 15.61) |
| `chrono` | 57 / 233 | 24.46 % (24.4635 %) | **24.46** (new) |
| `exec` | 282 / 459 | 61.44 % (61.4379 %) | **61.43** (was 49.45) |
| `app` | 109 / 267 | 40.82 % | 40.82 (unchanged, ADR 0066) |
| `com` | 134 / 197 | 68.02 % | 68.02 (unchanged, ADR 0069) |
| `metrics` | 81 / 342 | 23.68 % | 23.68 (unchanged, ADR 0069) |
| `core` | 24 / 278 | 8.63 % | 8.63 (unchanged, ADR 0064) |
| `canopen` | 9 / 111 | 8.11 % | 8.10 (unchanged, ADR 0064) |
| `synchro` | 98 / 98 | 100.0 % | 100.0 (unchanged, ADR 0064) |

Residual unbound scenarios: 4 356 − 1 042 = **3 314**. The ratchet grows from
63 to **64 gates** (one new `chrono` row).

## Decision

### D1. Truthful binding protocol

Every `Scenario:` heading was read from `openspec/specs/<capability>/spec.md`
and mapped to an existing assertion/test or a focused deterministic test in an
existing suite. `// @scenario <capability>#<exact heading>` (shell:
`# @scenario`) sits immediately above the checking assertion/test block; one
canonical annotation per `(capability, scenario)` pair; no comment-only
bindings; no duplicate headings or duplicate annotations. New tests use injected
clocks/fakes/temp dirs/event waits, no fixed sleeps, retries, quarantine,
timeout inflation or production/header/`src/`/tool implementation/CMake edits,
and keep test CCN ≤12 target (≤15 hard). Existing test names, order and
assertions were preserved; existing 776 bindings were preserved by pair and
source path (line numbers shifted only where tests were added).

Focused deterministic tests/assertions added where existing suites lacked an
explicit verifier:

- **`hw/can/viewer` (96):** extended the existing tool-local suite
  `tools/nexigen-canview/tests/` (`capture_test.cpp`, `views_test.cpp`,
  `time_test.cpp`, `heatmap_test.cpp`, `model_test.cpp`, `session_test.cpp`,
  `config_test.cpp`, `ring_test.cpp`, `resources_test.cpp`, `canopen_test.cpp`,
  `acceptance_test.sh`, `exit_code_test.sh`, `graceful_shutdown_test.sh`).
  New focused tests cover eight-channel subscriptions, service names/no-tx,
  virtual-bus batch capture/loss, hardware-sequence and ingress-overflow
  records, capture restart, find navigation/zero matches, incremental rebuild
  budget, same-named clone distinctness, per-ID delta, fabricated-timestamp
  refusal, overwrite find/selection, default/shared time-base modes, divergent
  clocks, BusIdle visibility, estimated load without BusIdle, no runtime growth,
  synthetic record typing, invalid-frame retention, default workspace, status
  history/reindex/memory visibility, and shell exit/config contracts.
- **`logging/multi-producer` (58):** extended `producer_test.cpp`,
  `async_worker_test.cpp`, `logger_counters_test.cpp`, `logger_core_test.cpp`,
  `quiescence_test.cpp`, `stress_test.cpp`, `suppression_test.cpp`,
  `spam_protection_test.cpp` and `logging_test_support.hpp`. New focused tests
  cover static shard storage/SPSC layout, distinct shards, TLS cache exhaustion,
  registration-once, multi-shard snapshot aggregation, summary accumulation/
  reset/reporting, failed owner push retry, pool/slot exhaustion and reuse,
  draining-not-claimable, sequential thread churn, stale TLS/destroyed pool
  safety, >64 live pools, registry-free steady path, empty barrier event wait,
  foreign-thread flush isolation, batch-boundary counts, throttled/drop-cause/
  snapshot counters and failing-meter initialization, lifecycle event order,
  FIFO stress delivery, suppression counter isolation and adoption.
- **`chrono/time-base` (57):** extended `tests/chrono/time_base_test.cpp`.
  New focused tests cover enum round-trips, multiple hardware domains, post-hoc
  resolution through the existing `src/recorder/time_base_resolver.cpp` unit,
  and required daemon failure; strengthened layout, seqlock/segment, daemon
  config, client attach/holdover/epoch/recovery, publisher history/gap/snapshot
  generation, hardware missing/snapshot/manual rows, history restart, enum
  traits, diagnostics transitions, runtime affinity/masks, TSC jitter and
  affinity restoration.
- **`exec/logging` (55):** extended `execution_manager_logging_test.cpp`,
  `app_suite_test.cpp`, `suite_supervisor_control_test.cpp` and
  `cli_test.sh`. New focused tests cover append-only re-init, app/EM log
  separation, legacy/missing/empty metadata affinity, inherited logger
  affinity, fork-safe suspend/fork/resume, instance-exit warning and quiet
  success, suite state/exit write warnings, runtime log-rotation failure
  continuation and the execution-manager writer boundary; strengthened
  settings/env/defaults, validation/partial/scheduler diagnostics, suite
  lifecycle/restart/exit logging, forced stop, app hot-path purity, fallback
  logging and CLI command/error/level records.

### D2. Tool-local test scan

`hw/can/viewer` assertions live in `tools/nexigen-canview/tests/`, not under
`tests/`. `cmake/gen_scenario_map.py` now scans both existing `tests/**` and
existing `tools/*/tests/**` with the same `.cpp`/`.hpp`/`.sh`/`.py` suffix set,
recording repo-relative source paths exactly as before. Capability/scenario
validation, duplicate-heading rejection, canonical-pair deduplication,
`test_id`, TSV schema and ratchet semantics are unchanged. The `--self-test`
now also writes a synthetic `tools/nexigen-demo/tests/demo_test.cpp`
annotation and proves the tool-local source path is accepted and recorded while
all existing fixtures remain green. `docs/agents/quality-gates.md` states the
expanded scan roots; `quality/traceability.tsv` `hw/can/viewer` and
`hw/can/viewer-session` rows include `nexigen_canview_tests`.

### D3. Ratchet rows and map regeneration

Updated only `traceability.scenario` rows in `quality/ratchet.tsv` (63 → 64
gates), keeping all other rows and unchanged module rows byte-identical:

```tsv
traceability.scenario	-	23.92	100.0	2027-03-31	0072-scenario-traceability-wave4.md
traceability.scenario	chrono	24.46	100.0	2027-03-31	0072-scenario-traceability-wave4.md
traceability.scenario	exec	61.43	100.0	2027-03-31	0072-scenario-traceability-wave4.md
traceability.scenario	hw	33.24	100.0	2027-03-31	0072-scenario-traceability-wave4.md
traceability.scenario	logging	30.22	100.0	2027-03-31	0072-scenario-traceability-wave4.md
```

`quality/scenario-map.tsv` regenerated to **1 042 data rows / 1 042 unique
annotations** (776 existing plus 266 wave-4 bindings): hw 123/370, logging
120/397, chrono 57/233, exec 282/459; global 1 042/4 356 = 23.92 %, residual
3 314; source paths under `tests/` or `tools/*/tests/`; zero duplicate
annotations and zero duplicate scenario headings.

### D4. Bounded-evidence and truthfulness notes

Two `hw/can/viewer` scenarios and two `logging/multi-producer` scenarios use
bounded observable evidence rather than an unlinked GUI or internal-seam hook:

- `hw/can/viewer#Default mode`: the headless test verifies default
  `assume_shared_timebase == false` and unavailable cross-channel delta/T0;
  production `HeatmapWindow::init`/UI rebuild currently defaults the heatmap
  axis to `SharedHardware`, not `HardwareLanes` — that production mismatch can
  only be asserted truthfully after a production change.
- `hw/can/viewer#Divergent clocks warning`: the test verifies divergent
  per-channel session starts (>1 s) while shared mode remains enabled; the
  warning display itself lives in unlinked GUI code
  (`canview_trace_ui.cpp::check_shared_timebase`) and is not observable by the
  headless test binary without a production test seam.
- `logging/multi-producer#Steady-state path never contends`: the measured
  multi-producer loop verifies accepted-record conservation, stable slots and
  zero allocation, relying on TSan for race freedom; checking CAS/mutex
  instruction absence would require a production seam.
- `logging/multi-producer#Producer steady state stays registry-free`: steady
  logging is exercised under concurrent live-pool registry churn with
  conservation, slot stability and zero allocation plus TSan; direct
  observation of registry-lock absence is not exposed publicly.
- `exec/logging` forced-stop terminal state is written to `suite-exit.json`
  rather than an `execution_manager.jsonl` line; the annotation binds the
  forced-stop terminal record assertion while normal stop logging is exercised
  separately.

### D5. Annotation-to-test mapping

### `hw/can/viewer`

#### `tools/nexigen-canview/tests/acceptance_test.sh`

- `Corrupted configuration` (`:35`)

#### `tools/nexigen-canview/tests/canopen_test.cpp`

- `Same node number on two channels` (`:281`)

#### `tools/nexigen-canview/tests/capture_test.cpp`

- `Ninth live channel is rejected` (`:236`)
- `Duplicate profile is rejected` (`:247`)
- `One channel fails` (`:295`)
- `All channels fail` (`:334`)
- `Driver drop` (`:419`)
- `Eight live channels` (`:574`)
- `Service name derives from the channel name` (`:609`)
- `No transmit service` (`:614`)
- `Publisher appears later` (`:653`)
- `Mismatched channel id is rejected` (`:655`)
- `Sequence status is not double-counted` (`:658`)
- `Missing publisher is not a failure` (`:661`)
- `Hardware-sequence gap` (`:701`)
- `Ingress overflow` (`:730`)
- `Restart` (`:771`)

#### `tools/nexigen-canview/tests/config_test.cpp`

- `Default workspace` (`:325`)
- `Overload is visible` (`:398`)
- `Rebuild is visible` (`:421`)
- `Memory is visible` (`:427`)

#### `tools/nexigen-canview/tests/exit_code_test.sh`

- `Help` (`:9`)
- `Invalid argument` (`:17`)
- `Empty configuration` (`:29`)

#### `tools/nexigen-canview/tests/graceful_shutdown_test.sh`

- `SIGTERM` (`:6`)

#### `tools/nexigen-canview/tests/heatmap_test.cpp`

- `Measured bus load` (`:115`)
- `Click-to-record` (`:143`)
- `Column cap` (`:159`)
- `Missing bitrate` (`:177`)
- `Classic key` (`:203`)
- `Sparse window` (`:213`)
- `FD key` (`:232`)
- `BusIdle is stored but hidden by default` (`:269`)
- `Estimated bus load` (`:302`)

#### `tools/nexigen-canview/tests/model_test.cpp`

- `View and time enums` (`:64`)
- `Record and gap enums` (`:69`)
- `Channel configuration` (`:86`)
- `Overwrite key` (`:103`)
- `Remote frame with requested length` (`:223`)
- `Default history capacity` (`:256`)
- `Large history capacity` (`:258`)
- `Capacity from budget` (`:263`)
- `Sixteen MiB mode` (`:278`)
- `Invalid frame is retained` (`:308`)

#### `tools/nexigen-canview/tests/resources_test.cpp`

- `CPU pressure` (`:29`)
- `Recovery` (`:42`)
- `Storm` (`:48`)
- `View allocation failure` (`:67`)

#### `tools/nexigen-canview/tests/ring_test.cpp`

- `Eviction keeps identity` (`:85`)
- `Synthetic record is not a frame` (`:121`)
- `No runtime growth` (`:142`)

#### `tools/nexigen-canview/tests/session_test.cpp`

- `Export during shutdown` (`:279`)
- `All frames for selected keys` (`:589`)

#### `tools/nexigen-canview/tests/time_test.cpp`

- `Anchor jump` (`:96`)
- `Time base available` (`:106`)
- `Time base unavailable` (`:119`)
- `T0 is channel-bound` (`:189`)
- `Cross-channel delta is not fabricated` (`:208`)
- `Shared mode` (`:212`)
- `Period statistics` (`:278`)
- `Gap resets statistics` (`:304`)
- `Row capacity is bounded` (`:371`)
- `Latest state per key` (`:412`)
- `Changed bytes fade` (`:416`)
- `Selection survives a new frame` (`:440`)
- `Per-ID delta` (`:483`)
- `No fabricated timestamp` (`:517`)
- `Overwrite find` (`:565`)
- `Select all visible` (`:610`)
- `Default mode` (`:647`)
- `Divergent clocks warning` (`:679`)

#### `tools/nexigen-canview/tests/views_test.cpp`

- `Identifier mask` (`:145`)
- `ID filter does not hide gaps` (`:148`)
- `Errors-only` (`:153`)
- `Unbound frames` (`:188`)
- `Channel scopes are isolated` (`:316`)
- `Two time columns` (`:331`)
- `Manual scroll disables following` (`:370`)
- `Pause focused view` (`:375`)
- `Auto-scroll follows new records` (`:385`)
- `Ninth LIVE view` (`:423`)
- `Node view is scope-bound` (`:467`)
- `Orphaned node view` (`:509`)
- `Clone clipping` (`:567`)
- `PAUSED clone is isolated` (`:621`)
- `Seventeenth PAUSED view` (`:647`)
- `Rename keeps view state and docking` (`:684`)
- `Empty title is rejected` (`:694`)
- `Clone with a custom title` (`:712`)
- `No focus` (`:750`)
- `Left-panel shortcut` (`:755`)
- `Trace find` (`:900`)
- `Cyclic navigation` (`:906`)
- `Zero matches` (`:912`)
- `Incremental rebuild` (`:944`)
- `Same-named clones stay distinct` (`:996`)

### `logging/multi-producer`

#### `tests/logging/async_worker_test.cpp`

- `Sink is checked at compile time` (`:18`)
- `Flush-time summary content is unchanged` (`:231`)
- `Reported counters are not re-reported` (`:240`)
- `Slot exhaustion is reported once` (`:315`)
- `Owner and worker summaries do not double-report` (`:375`)
- `Consumer is the only resetter of reported cells` (`:377`)
- `Sink event failure is surfaced by the next flush` (`:455`)
- `Failure report is cleared and draining continues` (`:458`)
- `Flush uses the shared name` (`:493`)
- `Batch-aware sink receives the batch boundary` (`:612`)
- `One failure reaches one caller` (`:735`)
- `A later clean barrier is OK` (`:741`)
- `Records after the barrier do not extend it` (`:818`)
- `Sustained production does not starve the barrier` (`:878`)
- `Idle flush does not wait for the poll ceiling` (`:909`)
- `Stop wakes an idle worker` (`:919`)
- `Timeout is reported and then cleared` (`:965`)
- `A busy caller is bounded by its deadline` (`:1021`)
- `A newer barrier supersedes an abandoned target` (`:1151`)
- `Sink failure is named` (`:1186`)
- `An empty barrier completes immediately` (`:1306`)
- `Foreign-thread flush never touches another shard's ring` (`:1414`)

#### `tests/logging/logger_core_test.cpp`

- `Null meter removes counter code` (`:26`)

#### `tests/logging/logger_counters_test.cpp`

- `Accepted record increments the counter` (`:84`)
- `Throttled drops are a separate audited cause` (`:125`)
- `Each drop cause has its own counter` (`:161`)
- `Snapshot and counters agree` (`:196`)
- `Counter creation failure fails initialization` (`:216`)

#### `tests/logging/producer_test.cpp`

- `Each shard keeps SPSC wait-free layout` (`:15`)
- `Two threads get two distinct shards` (`:250`)
- `Full shard drops only that shard's producer` (`:264`)
- `One busy shard does not stall another` (`:276`)
- `Pool exhaustion counts drops instead of aborting` (`:291`)
- `Steady-state path never contends` (`:398`)
- `Shards are static storage` (`:403`)
- `TLS cache exhaustion drops without burning registration slots` (`:435`)
- `Registration happens once per thread` (`:458`)
- `Snapshot aggregates all shards` (`:495`)
- `Drops accumulating after a summary reach the next summary` (`:537`)
- `Failed owner push retries the same counts` (`:559`)
- `Thread beyond capacity loses records safely` (`:602`)
- `Freed shard is reusable` (`:637`)
- `No record crosses a slot reuse` (`:691`)
- `Draining shard is not claimable before it is drained` (`:712`)
- `Sequential thread churn beyond the slot count keeps logging` (`:749`)
- `Stale cache entry never adopts another pool's slot` (`:766`)
- `Destructor after pool destruction is a no-op` (`:796`)
- `More than 64 live pools keep slot release` (`:824`)
- `A destroyed pool is never touched by a stale TLS entry` (`:849`)
- `Producer steady state stays registry-free` (`:884`)
- `No drops means no summary` (`:1020`)

#### `tests/logging/quiescence_test.cpp`

- `Start and stop are part of the contract` (`:234`)
- `Delivery uses on_event` (`:237`)

#### `tests/logging/spam_protection_test.cpp`

- `Unreported throttled drops survive adoption` (`:181`)

#### `tests/logging/stress_test.cpp`

- `All threads' records reach the sink` (`:97`)

#### `tests/logging/suppression_test.cpp`

- `Multi-threaded producers count without a race` (`:310`)
- `New owner is not suppressed by the previous owner's repeats` (`:344`)
- `Suppression causes have their own counters` (`:366`)

### `chrono/time-base`

#### `tests/chrono/time_base_test.cpp`

- `Map converts a native instant` (`:262`)
- `Reverse map converts a hub instant` (`:265`)
- `Validity is expressed in both domains` (`:269`)
- `Diagnostics are deterministic` (`:301`)
- `Value structs round-trip` (`:309`)
- `Snapshot serializes losslessly` (`:360`)
- `Late reader gets the current block` (`:471`)
- `Readers never observe a torn block` (`:511`)
- `Single writer is enforced` (`:579`)
- `Invalid configuration is rejected before publication` (`:748`)
- `Ready with no hardware` (`:822`)
- `Canonical row is always present` (`:825`)
- `Incoherent counters are rejected` (`:848`)
- `Coherent counter is published` (`:860`)
- `Host cycle counter is an ordinary domain` (`:869`)
- `Non-positive scale is rejected` (`:881`)
- `Any pair resolves through the hub` (`:1208`)
- `Same domain is the identity` (`:1215`)
- `Invalid interval is unresolved` (`:1231`)
- `Recovery inside the window is silent` (`:1249`)
- `Stale heartbeat is observable` (`:1252`)
- `Holdover is bounded` (`:1254`)
- `Restart with unchanged epochs is transparent` (`:1259`)
- `Non-required degradation does not stop the client` (`:1264`)
- `Epoch change fails fast` (`:1274`)
- `Scheduling jitter is not counter skew` (`:1341`)
- `Certification preserves the caller's affinity` (`:1428`)
- `Host-only configuration is valid` (`:1553`)
- `No hardware domains is a valid configuration` (`:1568`)
- `Snapshot references the map generation` (`:1574`)
- `Every change is appended` (`:1604`)
- `Downtime is a gap` (`:1624`)
- `Snapshot carries every domain` (`:1915`)
- `Manual pair for legacy modules` (`:1961`)
- `Declared domain is expected` (`:1985`)
- `Declared but absent domain degrades` (`:1989`)
- `History survives a daemon restart` (`:2136`)
- `PHC cross-timestamp` (`:2279`)
- `Latched register pair` (`:2345`)
- `Publication cadence does not drift` (`:2604`)
- `RT setup is observable` (`:2747`)
- `Enums round-trip` (`:3102`)
- `Multiple hardware domains` (`:3217`)
- `All declared domains are processed` (`:3245`)
- `Native hardware instant resolves` (`:3303`)
- `Unknown interval stays unresolved` (`:3322`)
- `UTC is derived last` (`:3326`)
- `Required failure stops startup` (`:3369`)
- `Attach requires a published base` (`:3408`)
- `Attach failure reaches the bootstrap channel` (`:3410`)
- `Silent attach remains available` (`:3419`)
- `Binding a healthy client reports Started` (`:3469`)
- `Holdover degrades once` (`:3479`)
- `Loss degrades once` (`:3488`)
- `Recovery is reported once` (`:3497`)
- `Conversion never reports` (`:3509`)
- `Unbound client stays silent` (`:3521`)

### `exec/logging`

#### `tests/exec/app_suite_test.cpp`

- `Settings level applies when the manifest omits it` (`:1819`)
- `Application level does not affect the execution_manager` (`:1973`)
- `Whole-suite restart is recorded` (`:2249`)
- `Application exit is recorded` (`:2250`)
- `Pre-restart records are durable` (`:2267`)
- `Explicit suite level wins` (`:2511`)
- `Control thread is pinned` (`:2523`)
- `Applications keep their own affinity` (`:2540`)
- `Final records survive process exit` (`:2546`)
- `Suite run writes execution_manager.jsonl` (`:2551`)
- `ExecutionManager identity is not overridden by the file` (`:2553`)
- `Required control or logger failure aborts initialization` (`:2595`)
- `Applications are not affected by a failed pin` (`:2632`)
- `Stop and forced stop are recorded` (`:2699`)
- `Retry and failure decisions are recorded` (`:3474`)
- `Failed suite state write is recorded` (`:4327`)
- `Failed suite exit write is recorded` (`:4359`)
- `Runtime write failure does not stop supervision` (`:4399`)
- `Only execution_manager processes write the execution_manager log` (`:4448`)
- `Application hot paths are untouched` (`:4491`)

#### `tests/exec/cli_test.sh`

- `Valid manifest selects the suite artifact directory` (`:59`)
- `Successful suite start is recorded` (`:61`)
- `Stop and status are recorded` (`:81`)
- `Both locations fail without changing outcome` (`:115`)
- `Suite directory selects the recorded artifact path` (`:150`)
- `Missing manifest uses the working-directory fallback` (`:161`)
- `Successful single-instance start is recorded` (`:373`)
- `Command failure is recorded` (`:385`)
- `Unreadable suite metadata uses the fallback` (`:398`)
- `Invalid settings file is non-fatal` (`:711`)
- `Suite directory uses recorded settings` (`:731`)

#### `tests/exec/execution_manager_logging_test.cpp`

- `Records are append-only` (`:205`)
- `Application logs stay separate` (`:229`)
- `Operational fields are applied` (`:282`)
- `Legacy affinity remains readable` (`:310`)
- `Environment-only operational fields apply` (`:360`)
- `Environment level applies without a settings file` (`:375`)
- `Missing settings file keeps execution_manager defaults` (`:395`)
- `Missing settings fall through to info` (`:411`)
- `Anti-spam settings do not become a file throttle` (`:454`)
- `Logger worker is pinned` (`:555`)
- `Suite directory reproduces affinity` (`:593`)
- `Legacy suite metadata remains readable` (`:619`)
- `Missing execution_manager lists mean no pinning` (`:645`)
- `Empty lists mean no pinning` (`:664`)
- `Logger falls back to global affinity` (`:676`)
- `Restart does not inherit a logger thread` (`:691`)
- `Successful writes stay quiet` (`:745`)
- `Failed instance exit write is recorded` (`:755`)
- `Kernel rejection is ignored` (`:841`)
- `Scheduler rejection is reported by attribute` (`:847`)
- `Partial application is reported accurately` (`:851`)
- `Invalid logger CPU is ignored` (`:880`)
- `Invalid control CPU is ignored` (`:978`)

#### `tests/exec/suite_supervisor_control_test.cpp`

- `Unwritable primary path falls back` (`:644`)

### D6. Residual, next waves and rejected alternatives

Residual unbound scenarios after wave 4: **3 314** (23.92 % bound). Next-wave
candidates (separate changes, same truthful mechanism): `quality/definition-of-done`
55, `recorder/raw-storage` 54, `hub/http-api` 54, `tracing/tracer-provider` 53,
`logview/presentation` 50, `app/command-line` 49, `recorder/telemetry-capture`
47, `recorder/export` 47, `logging/logging-settings` 47, `canopen/core` 47.
Do not bulk-annotate; reuse the module-floor ratchet, uniqueness gate and
tool-local scanner.

Rejected alternatives:

- **Bulk or false annotation** of unbound scenarios — rejected; every binding
  sits beside a real assertion/test and the bounded-evidence cases are recorded
  above.
- **Moving canview tests into `tests/` or editing production tools** — rejected;
  the tests are tool-local and the scanner extension is smaller and truthful.
- **Lowering or removing existing ratchet rows** — rejected; only measured
  floors were raised/added, keeping unchanged rows byte-identical.
- **Scanning non-test production sources** — rejected; only existing `tests/`
  and `tools/*/tests/` directories are scanned with the existing suffix set.
- **Spec delta** — none needed; the main `quality/definition-of-done`
  requirement already covers staged module floors and duplicate-heading
  rejection. `.openspec.yaml` keeps `skip_specs: true`.

## Verification

- `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`:
  1 042 bound scenarios, 23.92 % global, all 64 ratchet gates accepted, zero
  duplicate headings/annotations.
- `python3 cmake/check_ratchet.py --root .`, `check_traceability.py`,
  `check_architecture_docs.py`, `check_docs_links.py`, `check_vocabulary.py`,
  `check_complexity.py --threshold 15`, `scripts/run-quality-gates.sh`,
  `report_test_cycle.py --self-test`, `openspec validate
  scenario-traceability-wave4 --strict` and archived validation were run after
  implementation (timings and matrix results recorded in `CHANGELOG.md`).
- Affected suites in COM and COM-free builds plus all 19 `nexigen_canview_*`
  tests in a canview/viewers build passed with existing test names/order and
  new deterministic assertions. Canonical coverage tiers were green with
  floors/exclusions unchanged: `coverage` 212 s (report 179.98 s / 192 s
  budget; total 27 077 / 27 999 = 96.7 %, branches 15 327 / 17 681 = 86.7 %),
  `coverage-com` 372 s (report 282.23 s / 309 s budget).
- Full sequential eight-cell `scripts/run-test-matrix.sh -j 64`: all eight
  PASS, zero failures, only existing named skips (`can_vcan_smoke`;
  `nexigen_install_surface_test` in COM-free cells). Cell wall times:
  debug-nocom 103 s (133/135), debug-com 183 s (241/242), release-nocom 101 s
  (133/135), release-com 180 s (241/242), tsan-nocom 128 s (133/135), tsan-com
  213 s (241/242), asan-nocom 121 s (133/135), asan-com 215 s (241/242).
  Report-only `report_test_cycle.py --root .` warns only for debug-nocom
  (103 s > 101 s budget) and asan-nocom (121 s > 114 s); no budgets were
  tightened. No generated logs/reports were committed.
- Archive facts: modules 19, headers 620 (567 + 53), `source_cpp` 249, CLI tools
  20, capabilities 198, requirements 1 526, scenarios 4 356 unchanged; ADRs
  70 → 71, archived changes 354 → 355. `graphify update .` and
  `check_architecture_docs.py --root . --write` refreshed generated facts;
  `--check-change-facts` passed on the archived change and all 23 predecessor
  archives after append-only `amendment.md` updates.

## Follow-up (2026-12-21)

ADR 0074 resolves the two `hw/can/viewer` bounded-evidence caveats recorded in
D4: the heatmap default is now `HardwareLanes` (shared-timebase mode selects
`SharedHardware` through `default_heatmap_axis` and rebuilds preserve the
selected `state.heatmap.axis()`), and shared-timebase divergence detection moved
to the model-level `TimeContext::shared_timebase_diverges` covered by the
headless canview tests. The `logging/multi-producer` and `exec/logging`
bounded-evidence caveats above remain unchanged.
