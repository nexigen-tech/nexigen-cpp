# Proposal

## Why

The suite telemetry profile is still file-oriented and internally inconsistent:
logging keeps file-sink fields in its common options, metrics and tracing expose
a single file-sink object, and the compile-time policy chooses the sink while the
settings schema pretends a file sink exists. At the same time the intended
platform profile is iceoryx2 as the primary sink with `nexigen-recd` writing
logs, metrics, traces, and data into one recorder session.

Infrastructure startup is also split across shell scripts: `nexigen-exec` does
not launch `chronod`, `recd`, `sm`, or `phmd`, and inter-Function-Group
dependencies (`rt-simulation` after `RootFG:Run`, a verification group after
`rt-simulation:Shutdown`) cannot be expressed at all. The EM can start
application groups before `RootFG` reaches `Run`, and the COM control path does
not apply the time-base gate to RootFG dependencies. This change establishes
one coherent platform profile aligned with AUTOSAR Adaptive's MachineFG model:
platform daemons are ordinary processes bound to `RootFG`, and cross-group
ordering is a State Management concern.

## What Changes

- **Nested typed sink settings.** `logging.json`, `metrics.json`, and
  `tracing.json` keep provider/core options at the top level and move
  sink-specific fields into `sinks.<kind>` objects. `sinks.iceoryx2` is the
  primary section; `sinks.file` remains optional for local debugging. Legacy
  flat keys and the old `sink` object are accepted as deprecated aliases.
- **Iceoryx2 primary profile.** `Iceoryx2Policy` consumes `sinks.iceoryx2`
  (`service_name`, throttle/buffer fields), uses run-scoped service names that
  match `nexigen-recd`, and preserves the manifest/CLI application identity.
  The typical suite profile uses iceoryx2 only: the EM does not generate
  `sinks.file`, `app.jsonl`/`metrics.jsonl`/`traces.jsonl` sinks, or file-sink
  paths unless a file sink is explicitly configured.
- **Recorder as a RootFG process.** `nexigen-recd` reports readiness to the EM
  after the session, streams, and wait set are initialized. Platform daemons
  (`chronod`, `recd`, `sm`, `phmd`, and any optional telemetry daemons) are
  ordinary `apps[]` entries with `function_group: "RootFG"`; their startup
  order is expressed with same-group process dependencies
  (`chronod` → `recd` → `sm`/`phmd`). RootFG processes are launched without
  application-specific `--settings`/`--app-id` injection.
- **RootFG startup gate.** `RootFG:Startup` confirms only when every RootFG
  foundation process is ready; the COM control path honours the time-base gate
  for dependencies on `time_base.process`. Application Function Groups do not
  leave `Off` before `RootFG:Run`, enforced by both SM and EM/StateClient.
- **Function-Group state dependencies.** `SmManifest` gains declarative
  `start_requires` guards and post-transition `on_state` actions. A group can
  require another group's state before starting (`rt-simulation` requires
  `RootFG:Run`) and another group's transition into a state can trigger a
  group transition after EM confirmation (`verify-rt-simulation-result` starts
  when `rt-simulation` enters `Shutdown`). Guards and triggers are validated
  for unknown groups/states and cycles.
- **Docs, examples, and specs** move the suite examples to the RootFG
  infrastructure model and the nested sink schema; the `rt-simulation` /
  verification scenario is documented as the canonical group-dependency
  example.

## Capabilities

### New Capabilities

_None._

### Modified Capabilities

- `logging/logging-settings`: nested `sinks.iceoryx2` and optional
  `sinks.file`; file-only fields move out of common logger options; legacy
  aliases and merge/diagnostics behavior.
- `logging/logger-options`: `LoggerOptions` carries only provider/core options;
  file-sink path and size limit move to the file-sink configuration.
- `metrics/metrics-settings`: nested `sinks.iceoryx2` and optional
  `sinks.file`; legacy `sink` alias; provider fields remain top-level.
- `tracing/tracing-settings`: nested `sinks.iceoryx2` and optional
  `sinks.file`; provider-level rate limit separated from file-sink limits;
  legacy aliases.
- `app/policies`: `Iceoryx2Policy` consumes `sinks.iceoryx2` and uses
  run-scoped recorder-compatible service names; `FilePolicy` consumes
  `sinks.file`; missing primary sink settings are handled deterministically.
- `metrics/iceoryx2-metric-sink`: default service naming matches the
  run-scoped recorder contract; settings override is carried through the sink
  config.
- `tracing/iceoryx2-trace-sink`: default service naming matches the run-scoped
  recorder contract; settings override is carried through the sink config.
- `recorder/telemetry-capture`: collector reports readiness to the EM after
  session/streams initialization and records on the canonical run-scoped
  services.
- `exec/app-suite`: RootFG foundation processes are ordinary manifest apps;
  RootFG launch flags omit app-only settings/identity; EM snapshot emits nested
  sink sections and no file sink in the typical profile; EM does not auto-start
  application groups before RootFG Run.
- `exec/root-function-group`: RootFG startup confirmation requires all bound
  foundation processes ready; application-group transitions are gated on
  `RootFG:Run` in the EM path.
- `exec/state-client`: COM control path applies the time-base readiness gate to
  dependencies and rejects non-off-like application-group transitions before
  `RootFG:Run`.
- `sm/manifest`: `FunctionGroup.start_requires` and post-transition `on_state`
  declarations with validation of groups, states, and cycles.
- `sm/state-machine`: start guards are enforced before non-off-like group
  transitions; `RootFG` is a reserved reference for guards.
- `sm/lightweight-state-machine`: post-transition/on-enter actions execute only
  after EM confirmation; guard failures are distinguishable.
- `sm/lsm-runtime`: action sink waits for EM confirmation before on-state
  actions and enforces `start_requires` guards consistently with StateManager.

## Impact

- **Performance / latency / allocation:** cold-path configuration and control
  plane only. JSON parsing, nested sink settings, guard evaluation, and
  post-transition actions run at startup or on state transitions; no hot-path
  allocation, locking, or record-format change. RootFG dependency readiness is
  checked on the existing supervision tick; no new per-record work.
- **Code:** settings headers/sources for `logging`, `metrics`, `tracing`;
  `app` policies and Iceoryx2 config defaults; `exec` manifest, launch plan,
  settings snapshot, control host/StateClient, RootFG validation;
  `sm` manifest, state manager, LSM runtime; `tools/nexigen-recd` readiness
  reporting and examples.
- **Compatibility:** nested sink sections replace the current flat/`sink`
  schema; legacy keys remain accepted with diagnostics during migration. Suite
  manifests that declare `RootFG` processes or SM guards gain behavior only
  when the new fields are present. Existing suites without `RootFG` keep their
  current behavior.
- **Tests/build:** unit and integration tests in `tests/{logging,metrics,tracing,app,exec,sm}`,
  recorder and tool tests, example scripts; full Debug/Release/TSan/ASan
  matrix and COM/COM-free builds.
