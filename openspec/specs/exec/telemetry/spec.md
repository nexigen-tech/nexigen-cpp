# exec/telemetry Specification

## Purpose
Defines the execution manager's own observability contract beyond its durable log: its metrics identity, expanded metric catalogue, early metrics spool with replay, and explicit boundaries for traces and events.

## Requirements

### Requirement: Execution manager telemetry profile and identity

The suite supervisor SHALL configure its execution-manager metrics transport on the run-scoped service `Nexigen/<run_id>/Metrics`, using the manifest `exec_manager` identifier (default `exec_manager`) as the `app_id`, while generating the suite `metrics.json` profile for RootFG daemons. Single-instance CLI commands SHALL keep the existing `<cwd>/.nexigen-exec/` fallback settings path and default execution-manager identity without a suite metrics transport. The meter SHALL remain `exec`/`1.0.0`.

#### Scenario: Suite profile selects metrics transport

- **WHEN** a suite starts with a typical iceoryx2 suite telemetry profile
- **THEN** the execution manager's metrics are published on the run-scoped metrics service with `app_id` equal to the resolved `exec_manager` value

#### Scenario: Custom execution manager identifier is stamped

- **WHEN** the manifest sets `exec_manager` to `EM_SUITE_A`
- **THEN** the execution manager's metric frames carry `EM_SUITE_A`

#### Scenario: Single-instance command keeps fallback profile

- **WHEN** a single-instance `start` runs without a suite manifest
- **THEN** it keeps the existing `<cwd>/.nexigen-exec/` fallback settings path and default execution-manager identity without a suite metrics transport

### Requirement: Execution manager metric catalogue

The execution manager SHALL preserve `exec.cpu.throttled_usec.<group>` and `exec.supervisor.tick_jitter_us` and SHALL expose aggregate counters `exec.app_launch_total`, `exec.app_exit_total`, `exec.app_failure_total`, `exec.app_restart_scheduled_total`, `exec.state_transition_total`, `exec.state_transition_failure_total`, `exec.suite_restart_total`, `exec.suite_fail_total`, `exec.telemetry_mirror_failures_total`, and `exec.telemetry_spool_dropped_total`.

#### Scenario: Existing instruments keep their names

- **WHEN** a budgeted resource group is throttled and a supervisor tick is measured
- **THEN** `exec.cpu.throttled_usec.<group>` and `exec.supervisor.tick_jitter_us` are published with their existing meanings

#### Scenario: Application lifecycle counters advance

- **WHEN** applications are launched, exit, fail, are scheduled for restart, or whole-suite restarts occur
- **THEN** the matching aggregate counters advance by one per event

#### Scenario: State transition and telemetry degradation counters advance

- **WHEN** a Function Group transition succeeds or fails, or the telemetry mirror/spool drops work
- **THEN** the matching aggregate counter advances

### Requirement: Execution manager metrics capacities stay fail-fast

The execution manager provider SHALL reserve capacities for all registered instruments before opening the control transport. Registration SHALL preserve zero-interval, single-threaded harvesting across `fork`, and any exhausted capacity or failed registration SHALL fail startup naming the offending instrument.

#### Scenario: Instrument registration precedes transport

- **WHEN** the suite supervisor starts with all budgeted groups and the full catalogue enabled
- **THEN** every instrument is registered before the control transport opens and synchronous harvest publishes the batch

#### Scenario: Exhausted capacity fails startup with the instrument name

- **WHEN** provider capacity is insufficient for one aggregate counter
- **THEN** startup fails with a registration diagnostic naming that counter and no partially instrumented supervisor runs

#### Scenario: Fork keeps single-threaded harvesting

- **WHEN** the suite supervisor forks an application
- **THEN** no metrics harvester thread exists to be inherited across the fork and synchronous harvest continues in the parent

### Requirement: Early execution manager metrics spool and replay

Before the recorder is ready the execution manager SHALL spool its metric frames in `<artifacts_path>/<suite_id>/exec_manager-metrics.spool` using the common raw-frame spool format (16 MiB default, `app_id` = resolved `exec_manager`). After a fresh recorder heartbeat it SHALL replay the spool in chunks and then publish live; overflow and failures SHALL be counted and logged.

#### Scenario: Early metrics survive an unavailable recorder

- **WHEN** the execution manager emits metrics before the recorder becomes ready
- **THEN** the metric frames are written to `exec_manager-metrics.spool` with their original transport headers

#### Scenario: Spool is replayed after recorder readiness

- **WHEN** the recorder publishes a fresh `Recording` heartbeat while the metrics spool has entries
- **THEN** the execution manager replays them in `spool_seq` order in bounded chunks and then switches to live publication

#### Scenario: Spool overflow is visible

- **WHEN** early metrics exceed the spool budget
- **THEN** oldest entries are discarded, `exec.telemetry_spool_dropped_total` increases, and a degradation log is written

### Requirement: Execution manager traces and events boundary

The execution manager SHALL NOT emit spans in v1 and SHALL ignore `tracing.json` for its own telemetry. It SHALL NOT introduce its own `Events` stream; `ProcessLifecycleEvent` on the run-scoped `Nexigen/<run_id>/PHM/ExecutionState` SHALL remain a PHM control-plane channel and SHALL NOT be duplicated into observability events.

#### Scenario: No spans are produced

- **WHEN** the suite supervisor runs a suite
- **THEN** no `SpanFrame` is published under the execution manager identifier

#### Scenario: Lifecycle events stay on the control plane

- **WHEN** an application changes lifecycle state
- **THEN** `ProcessLifecycleEvent` is published on the control channel and no execution-manager `Events` channel is created
