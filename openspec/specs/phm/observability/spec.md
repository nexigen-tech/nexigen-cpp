# phm/observability Specification

## Purpose
Defines how `nexigen-phmd` participates in suite observability: its identity and telemetry profile, durable fault log and log mirror, metric catalogue, fail-open spool/replay, and the boundary to PHM control-plane channels.

## Requirements

### Requirement: PHM telemetry identity and spool configuration

`nexigen-phmd` SHALL be a COM-only executable accepting `--app-id <id>` and `--telemetry-settings <suite-profile>` in addition to `--manifest`, `--manifest-sha256`, `--fault-log`, `--app-name`, `--core`, `--priority`, and `--verify-fault-log`. `PhmManifest` SHALL carry `telemetry_spool_path` (empty resolves to `<instance_dir>/telemetry-spool`) and `telemetry_spool_max_bytes` (default 16 MiB), round-tripping through JSON and diagnostics; invalid budgets SHALL be rejected.

#### Scenario: Daemon receives identity and profile

- **WHEN** the EM launches `phmd` with `--app-id PHMD` and `--telemetry-settings /run/suite/telemetry`
- **THEN** fault mirror logs and metric frames carry `PHMD` and use the suite logging/metrics profile

#### Scenario: Spool fields round-trip and reject invalid values

- **WHEN** a manifest sets a spool path and budget, or sets a non-positive budget
- **THEN** valid values round-trip through JSON and `to_string()`/`std::format`, while a non-positive budget fails manifest validation

#### Scenario: Verify mode uses no telemetry

- **WHEN** `nexigen-phmd --verify-fault-log <path>` runs
- **THEN** it scans the log and exits with its verification result without opening telemetry transports or spool files

### Requirement: Durable fault log path and log mirror

`nexigen-phmd` SHALL keep its CRC-32C/sequence text fault log as the primary durable artifact and mirror every `FaultRecord` as a standard `LogFrame` with `app_id` `PHMD` carrying `event=fault kind=... process_index=... checkpoint_id=... timestamp_ns=...` through the logging profile and common spool/replay. Default path SHALL be `<instance_dir>/phmd-faults.log` when `NEXIGEN_INSTANCE_DIR` is non-empty, otherwise `/tmp/nexigen-phmd-faults.log`; explicit `--fault-log` SHALL win.

#### Scenario: Fault is written durably and mirrored

- **WHEN** a supervision violation records a `FaultRecord`
- **THEN** the text fault log gains its intact CRC-verified line and the logging contour receives the matching `event=fault` log frame

#### Scenario: Default path follows instance directory

- **WHEN** `NEXIGEN_INSTANCE_DIR` is set and `--fault-log` is omitted
- **THEN** the fault log is created at `<instance_dir>/phmd-faults.log`

#### Scenario: Fallback and explicit override paths

- **WHEN** `NEXIGEN_INSTANCE_DIR` is unset or `--fault-log` is supplied
- **THEN** the daemon uses `/tmp/nexigen-phmd-faults.log` or the explicit path respectively

#### Scenario: Open failure is visible

- **WHEN** the fault log cannot be opened or a write fails
- **THEN** the daemon logs a warning, continues supervision, and increments `phmd.fault_log_write_failures_total`

#### Scenario: Dropped fault records are visible

- **WHEN** the fault storage queue overflows
- **THEN** `phmd.faults_dropped_total` advances and a warning log is emitted

### Requirement: PHM log catalogue and boot-time errors

`nexigen-phmd` SHALL write lifecycle and degradation events through the suite logging profile/spool; pre-logger errors SHALL go to `stderr` as `OBS-BOOT`. The catalogue SHALL include start/stop, manifest rejection, process expiration, recovery dispatch/rejection/ack timeout, watchdog trigger/device unavailable, fault-log open failure, security-event failure, and telemetry mirror/replay events.

#### Scenario: Lifecycle and recovery events are logged

- **WHEN** the daemon starts, stops, rejects a manifest, expires a process, dispatches or rejects recovery, times out an acknowledgement, or triggers the watchdog
- **THEN** the logging contour records the corresponding event name with relevant process fields

#### Scenario: Boot errors occur before the logger

- **WHEN** manifest loading fails before telemetry initialization
- **THEN** the diagnostic is written to `stderr` as a boot error and no logger is required

### Requirement: PHM metric catalogue

`nexigen-phmd` SHALL publish low-cardinality metrics on meter `phmd`/`1.0.0` via the low-level provider/sink from suite `metrics.json`, harvested synchronously on the alive tick without a new RT thread: supervision, process, checkpoint, fault (total and per-kind), fault-log, recovery, watchdog, security-event, and telemetry counters.

#### Scenario: Supervision and checkpoint counters advance

- **WHEN** an alive tick completes, a checkpoint is accepted or rejected, or a process expires
- **THEN** `phmd.supervision_ticks_total`, `phmd.checkpoints_accepted_total`, `phmd.checkpoint_rejections_total`, and the process gauges reflect the change

#### Scenario: Fault counters are split by kind

- **WHEN** an Alive, Logical, Deadline, or unknown-group fault occurs
- **THEN** `phmd.faults_total` and the matching `phmd.faults_alive_total`, `faults_logical_total`, `faults_deadline_total`, or `faults_unknown_group_total` advance

#### Scenario: Recovery and watchdog counters advance

- **WHEN** recovery is dispatched, fails, is rejected, or times out, or the watchdog is fed or triggered
- **THEN** `phmd.recovery_dispatches_total`, `recovery_failures_total`, `recovery_rejected_total`, `recovery_ack_timeouts_total`, `watchdog_feeds_total`, or `watchdog_triggers_total` advance accordingly

#### Scenario: Security and telemetry counters advance

- **WHEN** a security event is published or fails, or the mirror/spool degrades or replays
- **THEN** `phmd.security_events_total`, `phmd.security_event_publish_failures_total`, `phmd.telemetry_mirror_failures_total`, `phmd.telemetry_spool_dropped_total`, or `phmd.telemetry_replay_records_total` advance

### Requirement: PHM telemetry initialization and spool replay

`nexigen-phmd` SHALL initialize telemetry, including the schema announcer worker, before `configure_realtime` or give those workers explicit `bg_thread`/background affinity; `FaultStorage` SHALL keep `effective_thread_spec(fault_storage_thread, bg_thread)`. Log and metric frames SHALL use the common spool/replay contour on the alive tick. Failed `configure_realtime` RT setup SHALL abort startup before supervision begins.

#### Scenario: Telemetry workers stay off the RT core

- **WHEN** `phmd` starts with a configured core mask and RT priority
- **THEN** logger, metric, spool, and schema-announcer workers run with background affinity and the monitoring thread runs on the configured RT core

#### Scenario: Recorder outage keeps supervision running

- **WHEN** `recd` is unavailable while `phmd` supervises processes
- **THEN** supervision, fault logging, and security handling continue and log/metric frames buffer in the spool for ordered replay

#### Scenario: Replay drains after readiness

- **WHEN** a fresh recorder heartbeat appears with buffered frames
- **THEN** buffered frames replay in `spool_seq` order in bounded chunks on the alive tick and live publication follows

#### Scenario: RT setup failure remains fatal

- **WHEN** RT core pinning or the configured scheduler priority cannot be applied
- **THEN** startup fails before supervision begins

### Requirement: PHM traces, events, and control-plane boundary

`nexigen-phmd` SHALL NOT emit spans in v1 and SHALL ignore `tracing.json` for its own telemetry. Its only observability `Events` stream payload SHALL be `SecurityEvent` through `EventProducer<SecurityEvent>`; run-scoped claim and recovery/ack channels, EM state commands, `ExecutionState` subscriptions, and the watchdog device SHALL remain control-plane channels and SHALL NOT be duplicated into logs, metrics, or events.

#### Scenario: No spans are produced

- **WHEN** `phmd` runs a supervision loop
- **THEN** no `SpanFrame` is published under the `PHMD` identifier

#### Scenario: Control-plane traffic is not duplicated

- **WHEN** claims, recovery requests/acknowledgements, lifecycle updates, or watchdog feeds occur
- **THEN** they remain on their control-plane channels/services and are not mirrored as observability events

#### Scenario: Security event is the only typed event

- **WHEN** a claim is rejected
- **THEN** the only typed observability event emitted by `phmd` is `SecurityEvent` on the run-scoped events channel with an announced schema
