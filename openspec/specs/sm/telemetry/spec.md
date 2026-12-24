# sm/telemetry Specification

## Purpose

Defines the SM's non-blocking audit logging and performance telemetry: a strict chronological transition journal in a lock-free ring buffer flushed by a background thread, and atomic metrics published periodically.

## Requirements

### Requirement: Transition audit log

The SM SHALL journal every state-change request, arbitration result, rejection, and final transition into a pre-allocated lock-free ring buffer in `O(1)` without I/O or mutexes; each record SHALL carry a monotonic timestamp, the Function Group name, old state, new state, requester id, and the result (`Success`, `RejectedByPriority`, `InvalidGraph`, `Timeout`); a low-priority background thread SHALL format and flush the records.

#### Scenario: Transitions are journaled without blocking

- **WHEN** transitions and rejections occur
- **THEN** each is appended to the ring buffer in constant time and the flush thread writes them to the log

### Requirement: Performance metrics

The SM SHALL maintain atomic counters updated by the arbitration thread and
publish them through the low-level metrics provider and transport sink on its
existing tick at the configured `metrics_flush_interval_ms`, without creating a
new RT thread: existing `sm.last_transition_duration_us`,
`sm.arbitration_latency_us`, `sm.rejected_requests_total`,
`sm.emergency_transitions_total`, and `sm.transition_timeouts_total` mapped to
gauges/counters, plus the catalogue in "SM metric catalogue".

#### Scenario: Metrics reflect arbitration behavior

- **WHEN** transitions, rejections, emergencies, and timeouts occur
- **THEN** the published metric frames reflect each event on the next configured tick

### Requirement: Telemetry diagnostics

The audit log and metrics SHALL provide a cold-path `to_string()` member plus free helper and a `std::formatter` specialization reporting the counters.

#### Scenario: Telemetry renders its counters

- **WHEN** `to_string()` and `std::format("{}", telemetry)` are evaluated
- **THEN** the text reports the counters and the formatter output equals the member output

### Requirement: SM telemetry identity, profile, and spool runtime

`nexigen-sm` SHALL be a COM-only executable accepting `--app-id <id>` and `--telemetry-settings <suite-profile>` in addition to its existing options, using the suite logging and metrics profiles without `app::TelemetryCore`. Telemetry workers, metric provider/sink, and spool SHALL be initialized before `configure_realtime`/`mlockall`/RT pinning or assigned explicit background affinity; the WaitSet's 200 ms timeout SHALL bound the minimum metric publication granularity.

#### Scenario: SM stamps its configured identity

- **WHEN** `nexigen-sm` starts with `--app-id SM01` and `--telemetry-settings /run/suite/telemetry`
- **THEN** its audit mirror log frames and metric frames carry `SM01` and use the suite profiles

#### Scenario: Telemetry workers avoid the RT core

- **WHEN** the SM starts with an RT arbitration core and locked memory
- **THEN** logger, metric, and spool workers are created before RT setup or run with background affinity and are not pinned to the RT core

#### Scenario: WaitSet timeout bounds publication granularity

- **WHEN** `metrics_flush_interval_ms` is below the WaitSet tick resolution
- **THEN** publication occurs at the tick granularity and the SM does not create another timer thread

### Requirement: SM audit mirror and final outcomes

The SM SHALL keep its durable text audit log, default `<instance_dir>/sm-audit.log` when `NEXIGEN_INSTANCE_DIR` is set otherwise `/tmp/nexigen-sm-audit.log`, with explicit `--audit-log` winning. Each `TransitionRecord` SHALL be mirrored as a compact `LogFrame` (`event=transition ...`, payload ≤211 bytes, resolved `app_id`) through the logging profile/spool. Audit records SHALL include final `drive_pending` outcomes.

#### Scenario: Transition is durable and mirrored

- **WHEN** a transition request is arbitrated
- **THEN** the audit log gains its durable record and the logging contour receives the compact `event=transition` log frame

#### Scenario: Audit default path follows instance directory

- **WHEN** `NEXIGEN_INSTANCE_DIR` is set and `--audit-log` is omitted
- **THEN** the audit log is written at `<instance_dir>/sm-audit.log`; without the variable it falls back to `/tmp/nexigen-sm-audit.log`

#### Scenario: Pending transition final outcomes are journaled

- **WHEN** `drive_pending` finishes with an EM error, timeout, or forced `SafeState`/`Off`
- **THEN** the audit and mirror record the final outcome of that transition

#### Scenario: Audit overflow or open failure is visible

- **WHEN** the audit ring overflows or the audit file cannot be opened/written
- **THEN** `sm.audit_dropped_total` advances and a warning log is emitted without blocking arbitration

### Requirement: SM lifecycle and spool degradation logs

The SM SHALL emit lifecycle and degradation events through the logging contour: `sm_started`, `sm_stopping`, `em_lifecycle_unavailable`, `audit_open_failed`, `telemetry_mirror_degraded`, and `telemetry_replay_completed`; errors before logger initialization SHALL be written to `stderr` as `OBS-BOOT`. Spool overflow and mirror failures SHALL be logged once per episode and counted.

#### Scenario: Lifecycle events are logged

- **WHEN** the SM starts, stops, loses the EM lifecycle channel, or fails to open the audit log
- **THEN** the logging contour records the corresponding event

#### Scenario: Telemetry degradation is logged once per episode

- **WHEN** the spool overflows or a mirror failure starts
- **THEN** one degradation log and the matching counter appear until recovery/replay

#### Scenario: Boot errors precede the logger

- **WHEN** startup fails before telemetry initialization
- **THEN** the diagnostic is written to `stderr` without requiring a logger

### Requirement: SM metric catalogue

The SM SHALL publish on meter `sm`/`1.0.0` through the low-level provider and sink from the suite `metrics.json`: `sm.last_transition_duration_us`, `sm.arbitration_latency_us`, `sm.rejected_requests_total`, `sm.emergency_transitions_total`, `sm.transition_timeouts_total`, `sm.transition_requests_total`, `sm.transition_failures_total`, `sm.audit_dropped_total`, `sm.telemetry_mirror_failures_total`, `sm.telemetry_spool_dropped_total`, and `sm.telemetry_replay_records_total`.

#### Scenario: Existing metric meanings are preserved

- **WHEN** transitions, rejections, emergencies, or timeouts occur
- **THEN** the corresponding gauge/counter metric frames preserve their existing names and meanings

#### Scenario: New request and failure counters advance

- **WHEN** a transition request is accepted, a transition fails, or an audit record is dropped
- **THEN** `sm.transition_requests_total`, `sm.transition_failures_total`, or `sm.audit_dropped_total` advances

#### Scenario: Telemetry counters advance

- **WHEN** a mirror failure, spool drop, or replay occurs
- **THEN** the corresponding telemetry metric advances

### Requirement: SM spool and replay

`nexigen-sm` SHALL buffer log and metric frames through the common raw-frame spool when `recd` is unavailable, replay them in bounded chunks on its tick after a fresh recorder heartbeat, keep appending new frames during replay, and return to live publication after draining without adding blocking work to arbitration.

#### Scenario: Recorder outage does not block arbitration

- **WHEN** `recd` is absent or its heartbeat is stale
- **THEN** arbitration continues and SM telemetry frames are buffered in the spool

#### Scenario: Replay resumes after recorder readiness

- **WHEN** a fresh `Recording` heartbeat appears while buffered SM frames exist
- **THEN** buffered frames replay in `spool_seq` order in bounded chunks on the tick and live publication follows after drain

### Requirement: SM traces, events, and control-plane boundary

The SM SHALL NOT emit spans in v1 and SHALL ignore `tracing.json` for its own telemetry. It SHALL NOT introduce an `Events` stream for the audit contour; future typed audit events SHALL only use `EventProducer` + `EventHeader` + `SchemaAnnouncer`. Run-scoped SM health, the `SM/Status` state snapshot, TriggerIn, and EM channels SHALL remain control-plane and SHALL NOT be duplicated into observability streams.

#### Scenario: No spans or separate audit events are produced

- **WHEN** the SM handles transitions and health checkpoints
- **THEN** no `SpanFrame` or typed SM `Events` sample is published for those operations

#### Scenario: Control-plane channels stay untouched

- **WHEN** the SM publishes health, state, or receives triggers/EM responses
- **THEN** those messages remain on their control-plane services and are not copied into logs or metrics as events
