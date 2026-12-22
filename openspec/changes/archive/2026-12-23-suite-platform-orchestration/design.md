# Design

## Context

See `proposal.md` — Why. The working tree already contains the six-file
settings snapshot contract from the active change
`unify-suite-settings-snapshot`; this design builds on that snapshot rather
than replacing it. Existing subsystem settings mix provider options and
file-sink fields, and the compile-time policies are the only place where sink
kind is known. `nexigen-exec` currently launches only `manifest.apps`; the
examples start `chronod`/`logd`/`metricsd`/`traced` externally. The SM already
has per-group transition graphs and a lightweight state machine with
`RequestFunctionGroupState` actions, but no cross-group guards or
post-confirmation actions.

## Goals / Non-Goals

**Goals:**

- Make `sinks.iceoryx2` the primary, recorder-compatible configuration for
  logging, metrics, and tracing; keep `sinks.file` optional and explicit.
- Keep the settings schema typed and symmetric across the three subsystems while
  preserving legacy flat keys/objects as deprecated aliases.
- Run `chronod` → `recd` → `sm`/`phmd` as ordinary RootFG `apps[]` processes
  with process dependencies and readiness gating.
- Express cross-Function-Group start dependencies in State Management with
  `start_requires` guards and confirmed post-transition `on_state` actions.
- Keep the hot path untouched: all new parsing, guards, and actions are cold
  path/control plane.

**Non-Goals:**

- Dynamic runtime selection between sink kinds inside one process. The policy
  remains compile-time; settings configure the selected sink.
- A separate `daemons[]` manifest section or a new process class in EM.
- Changing AUTOSAR-style Function Group states or adding a generic state-machine
  interpreter beyond the existing LSM.
- Recorder storage format/session schema changes; recorder only gains readiness
  reporting and configuration alignment.
- New network/transport protocols or third-party dependencies.

## Decisions

### D1 — One nested `sinks` object per subsystem file

`logging.json`, `metrics.json`, and `tracing.json` keep provider/core fields at
the top level and use:

```json
"sinks": {
  "iceoryx2": { ... },
  "file": { ... }
}
```

`iceoryx2` is the primary section; `file` is optional. Unknown sink keys are
ignored with the existing unknown-field policy; malformed known sink values
produce best-effort diagnostics while preserving siblings. Serialization always
emits the canonical nested shape. The legacy top-level `sink` object and the
legacy logging flat keys (`log_root_directory`, `max_file_size_bytes`) are
accepted as deprecated aliases for `sinks.file`; explicit nested values win and
diagnostics name the legacy field. This is preferred over suffixing every field
(flat namespace explosion, no multi-sink/typed composition) and over separate
sink files (more paths per app, harder per-app replacement, EM generation
complexity).

### D2 — Sink settings are typed module values; identity stays app-level

Each subsystem owns typed sink-settings values and JSON codecs:

- `logging`: `sinks.file` → `FileSinkSettings` (`log_root_directory`,
  `max_file_size_bytes`); `sinks.iceoryx2` → `Iceoryx2SinkSettings`
  (`service_name`, `throttle`). `LoggerOptions` loses the two file-only fields;
  file logger mapping reads `sinks.file`.
- `metrics`: `sinks.file` → optional `JsonFileMetricSinkConfig` (path, append);
  `sinks.iceoryx2` → `Iceoryx2MetricSinkSettings` (`service_name`,
  `subscriber_max_buffer_size`).
- `tracing`: `sinks.file` → optional `JsonFileTraceSinkConfig` (path, rotation,
  max_spans_per_window, window_ns); `sinks.iceoryx2` →
  `Iceoryx2TraceSinkSettings` (`service_name`,
  `subscriber_max_buffer_depth`). Provider-level rate limits stay top-level and
  remain distinct from file-sink limits.

`app_id` and `background_cpus` are not read from sink sections. Each new value
implements `to_string()`/free `to_string`, `std::formatter`, and non-throwing
ADL JSON under `JSON_NOEXCEPTION=1` (file-per-entity headers). Settings loaders
merge sinks field-by-field with the existing diagnostics semantics.

### D3 — `Iceoryx2Policy` consumes `sinks.iceoryx2` and aligns service names

`Iceoryx2Policy` builds `Iceoryx2LoggerConfig`, `Iceoryx2MetricSinkConfig`, and
`Iceoryx2TraceSinkConfig` from the corresponding `Settings::sinks.iceoryx2`
section (when present) and the runtime `TelemetryIdentity` (`app_id`). When the
section is absent or `service_name` is empty, defaults use
`com::run_scoped_service("Log", "Nexigen/Log/nexigen")`,
`com::run_scoped_service("Metrics", "Nexigen/Metrics/nexigen")`, and
`com::run_scoped_service("Tracing", "Nexigen/Tracing/nexigen")`. The legacy
hardcoded `nexigen/metrics/stream` and `nexigen/trace/stream` names are removed
from the policy and the config defaults align to the recorder's unscoped
defaults. `FilePolicy` reads only `sinks.file`; the typical profile uses
`Iceoryx2Policy` and no file sink.

### D4 — EM snapshot and typical profile

`write_suite_settings` continues to load the six-file snapshot from the
selected source, but preserves nested sink sections and only resolves/emits
`sinks.file` paths when a file sink is explicitly configured. For iceoryx2-only
apps the snapshot contains the preserved `sinks.iceoryx2` settings and no file
sink fields; attempt directory creation does not pre-create
`app.jsonl`/`metrics.jsonl`/`traces.jsonl` (only `stdout.log`/`stderr.log` plus
optional file streams). RootFG-bound processes skip the application settings
snapshot and do not receive automatic `--settings`/`--app-id`/`--app-name` argv;
they receive their manifest `args`/`env` and the reserved `NEXIGEN_*` identity
environment variables (including `NEXIGEN_APP_NAME`, `NEXIGEN_RUN_ID`).

### D5 — RootFG platform daemons and readiness gating

`chronod`, `recd`, `sm`, and `phmd` are ordinary `apps[]` entries with
`function_group: "RootFG"` and identical startup configurations for `Startup`,
`Verify`, `Run`, and `Shutdown` (so `StateClient` keeps them running across
transitions). Dependencies use the existing same-group `dependencies` field:
`recd` depends on `chronod:running`; `sm` and `phmd` depend on
`recd:running`. `chronod` is `time_base.process`; its readiness is represented by
the published time-base segment, and `StateClient::launch_ready_apps` gains the
same `time_base_ready` check the legacy supervisor path already has. `recd`
gains `ApplicationStateReporter` readiness after session/subscriptions/wait-set
initialization; `sm`/`phmd` already report readiness. RootFG Startup confirms
only when all bound RootFG processes are ready; failure prevents application
groups from starting.

The suite supervisor's COM initial-state path requests only `RootFG:Startup`
when `RootFG` is declared. `StateClient` rejects non-off-like transitions of
non-RootFG groups until `RootFG:Run`; `StateManager` keeps the same rule for SM
requests. This removes the current race where `start_suite_apps` queues all
groups' initial states at once.

### D6 — SM group guards and post-transition triggers

`SmManifest::FunctionGroup` gains optional `start_requires` entries
`{group, state}`. Validation checks that non-`RootFG` groups exist, states are
declared, and the group dependency graph is acyclic; `RootFG` is a reserved
reference. `StateManager` and `LsmRuntime` check guards before a non-off-like
target transition and reject with `InvalidGraph` without side effects.

`LightweightStateMachineConfig` gains optional `on_state` entries
`{state, actions}` validated like transitions. Transition action lists keep
their existing semantics; `on_state` actions execute only after the target state
is adopted and, in the LSM runtime, only after the EM acknowledges `Success`.
The runtime tracks the pending post-state action list across `InProgress`
retries and runs it once on `Success`; terminal failure/timeout discards it.
This is preferred over overloading transition actions (which run before target
state adoption/confirmation) and over adding cross-group process dependencies in
EM (which would break same-group validation and duplicate SM policy).

### D7 — Cold-path and concurrency impact

All new structures and operations are cold-path configuration/control-plane
values: JSON parsing, settings merge, guard evaluation, and on-state actions run
only at startup or on state transitions. No hot-path producer/worker code,
SPSC shard sizing, ring-buffer capacity, cache-line layout, or record format
changes. No new atomics, locks, or `alignas(64)` shared structures are
introduced; existing `std::memory_order` choices and shard sizes remain
unchanged. The only added supervision work is a time-base attach check on the
existing dependency evaluation path when a dependency targets
`time_base.process`.

## Risks / Trade-offs

- **Schema migration breaks existing settings files** → accept legacy flat keys
  and `sink` object as deprecated aliases with diagnostics; canonical
  serialization emits `sinks`; update examples/tests in the same change.
- **Recorder readiness can deadlock startup if reported too early/late** →
  report only after session, subscriptions, and wait set are ready; startup
  timeout bounds RootFG Startup and fails visibly.
- **`RootFG` processes with strict CLIs reject EM flags** → skip automatic
  application flags for `FunctionGroup == RootFG`; identity reaches them via
  reserved environment variables and explicit manifest args.
- **SM guard/action ordering across groups** → enforce guards in both
  `StateManager` and `LsmRuntime`; execute `on_state` only after EM confirmation;
  add cycle validation and idempotency tests.
- **Shutdown interactions** (`verify-rt-simulation-result` starts during
  `rt-simulation:Shutdown`) → keep `application_group` semantics explicit and
  cover shutdown sequencing in tests; if verification must outlive a global
  shutdown, mark it non-application and give it its own stop transition.
- **Active settings-snapshot change overlap** → build on the six-file snapshot
  contract from `unify-suite-settings-snapshot`; re-read its diff before
  implementation and avoid reverting its snapshot/argv behavior.

## Migration Plan

1. Introduce typed sink settings and nested JSON parsing/serialization with
   legacy aliases; migrate `LoggerOptions`/`FileLoggerConfig` mapping and tests.
2. Update `Iceoryx2Policy` and service-name defaults; add recorder readiness
   reporting and `--app-name` support.
3. Update EM snapshot generation, RootFG launch flags, RootFG Startup gating,
   `StateClient` time-base gate, and initial-state handling.
4. Add SM `start_requires` and LSM `on_state` validation/runtime semantics.
5. Update specs, docs, examples (`suite.json`/`sm.json`), and run the full
   Debug/Release/TSan/ASan matrix in COM and COM-free configurations.

Rollback: the new schema fields are additive and legacy aliases keep old files
loadable; reverting the change restores the previous flat/sink schema and
external daemon startup without changing recorder session files.
