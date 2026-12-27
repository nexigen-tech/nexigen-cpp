# com/telemetry-spool Specification

## Purpose
Defines the bounded binary raw-frame spool that lets platform telemetry producers keep operating when the suite recorder is absent or restarting, and replay the buffered frames with their original transport identity once the recorder is ready again.

## Requirements

### Requirement: Bounded binary raw-frame spool format

The spool SHALL be a file-backed ring journal storing, for every frame, a magic/version header, stream kind, monotonic `spool_seq`, the original 40-byte `TransportHeader`, payload size, payload CRC-32C, and the raw payload bytes. It SHALL enforce a configurable maximum byte budget (default 16 MiB) by overwriting the oldest records and counting each overwritten record as dropped.

#### Scenario: Frame record carries its transport identity

- **WHEN** a `LogFrame` or `MetricFrame` is appended to the spool
- **THEN** the stored record preserves its stream kind, `spool_seq`, original `TransportHeader` (`app_id`, `pid`, `publisher_id`, `sequence`), payload size, payload CRC-32C, and raw bytes

#### Scenario: Spool budget is bounded

- **WHEN** appended records exceed the configured `max_bytes`
- **THEN** the oldest records are discarded, the spool stays within its budget, and the dropped counter increases by the number of discarded records

#### Scenario: Truncated or corrupt tail is not replayed as valid

- **WHEN** the spool ends in a partial or CRC-invalid record
- **THEN** replay stops at the previous valid record and reports the skipped bytes without returning corrupt payload

### Requirement: Optional wait-free capture tap for telemetry sinks

`Iceoryx2Logger` and `Iceoryx2MetricSink` SHALL accept an optional borrowed `com::TelemetrySpool` tap on the cold path. The tap SHALL offer frames to the spool without allocating, locking, formatting, or virtual dispatch, and a null tap SHALL preserve existing behavior unchanged.

#### Scenario: Tapped frame is offered with its stamped header

- **WHEN** a logger or metric sink worker publishes a frame while the spool is buffering
- **THEN** the spool receives the exact frame bytes and the stamped `TransportHeader` before or alongside live publication

#### Scenario: Live mode skips spool I/O

- **WHEN** the spool is in live mode with a fresh recorder heartbeat
- **THEN** the tap returns without writing to the spool and the frame is published live as before

#### Scenario: Null tap keeps existing path

- **WHEN** a logger or metric sink is created without a spool tap
- **THEN** initialization, publication, and flush behave as before with no spool file created

#### Scenario: Tap capacity stays fixed

- **WHEN** the tap is invoked from the logger or metric sink worker under an armed allocation trap
- **THEN** no heap allocation, lock, or dynamic container growth occurs

### Requirement: Fail-open recorder availability state machine

The spool SHALL operate in live, buffering, and replaying modes driven by the recorder heartbeat (`Recording` within a 2 s TTL). Without a fresh heartbeat it SHALL buffer produced frames instead of dropping them; when the heartbeat appears it SHALL replay buffered frames in `spool_seq` order, keep appending new frames to the spool during replay, and switch to live only after the buffered records are drained.

#### Scenario: Missing recorder switches to buffering

- **WHEN** the recorder heartbeat is absent or older than 2 s
- **THEN** subsequent frames are appended to the spool and production continues without blocking or failing

#### Scenario: Recorder appearance triggers ordered replay

- **WHEN** a fresh `Recording` heartbeat appears while buffered records exist
- **THEN** the spool replays records in ascending `spool_seq` order and counts replayed records

#### Scenario: Frames arriving during replay are not lost

- **WHEN** producers emit new frames while replay is draining older records
- **THEN** the new frames are appended to the spool and replay continues until the spool is caught up before returning to live mode

#### Scenario: Heartbeat loss during replay returns to buffering

- **WHEN** the recorder heartbeat becomes stale during replay
- **THEN** replay pauses, frames remain in the spool, and replay resumes in `spool_seq` order after a fresh heartbeat returns

#### Scenario: Recorder outage does not gate time base or supervision

- **WHEN** no recorder is available
- **THEN** the owning daemon continues its primary loop and publishes its primary output without waiting for telemetry transport

### Requirement: Replay preserves original frame sequences

Replayed frames SHALL be published with the stored `TransportHeader` unchanged, including original `publisher_id` and `sequence`, so the recorder can deduplicate repeats and detect gaps. Replay SHALL use the owning sink's normal typed transport service and notify subscribers once per replay chunk.

#### Scenario: Replayed frame keeps publisher and sequence

- **WHEN** a buffered frame is replayed after a recorder restart
- **THEN** the recorder observes the original `publisher_id` and `sequence`, not a new replay-only sequence

#### Scenario: Duplicate replay is skipped downstream

- **WHEN** a previously recorded frame is replayed again
- **THEN** the recorder's sequence rule can discard it as a duplicate without altering the dataset

#### Scenario: Replay chunk coalesces wake-ups

- **WHEN** a replay chunk publishes one or more frames
- **THEN** subscribers are notified at most once for that chunk

### Requirement: Spool diagnostics and serialization

`TelemetryStreamKind` SHALL provide `to_string`/`from_string`, ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, and a `std::formatter` specialization. `TelemetrySpoolConfig` SHALL provide member and free `to_string()`, ADL JSON round-trip, and `std::formatter`; hostile JSON SHALL leave the destination unchanged. `ValidatedTelemetrySpoolConfig` SHALL provide the immutable factory-backed counterpart, and `telemetry-spool-config` SHALL be the registered structural schema.

#### Scenario: Stream kind round-trips

- **WHEN** every `TelemetryStreamKind` value passes through `to_string`, `from_string`, `to_json`, `from_json`, and `std::format`
- **THEN** every canonical name round-trips and the formatter renders the name

#### Scenario: Spool config round-trips and renders

- **WHEN** a `TelemetrySpoolConfig` with a path and non-default budget passes through JSON and `to_string`/`std::format`
- **THEN** every field is recovered and the formatter output equals `to_string()`

#### Scenario: Hostile spool JSON is ignored

- **WHEN** `from_json` receives an array or wrong-typed fields
- **THEN** the target keeps its previous values and no exception escapes

### Requirement: Spool counters are observable by the owning daemon

The spool SHALL expose monotonic counters for appended, replayed, and dropped records plus buffer/replay state so the owning daemon can publish its `telemetry_spool_dropped_total` and `telemetry_replay_records_total` metrics and emit degradation logs.

#### Scenario: Dropped records are visible

- **WHEN** the spool overwrites oldest records because its budget is exhausted
- **THEN** `dropped()` increases and the owning daemon can publish the delta

#### Scenario: Replay completion is visible

- **WHEN** replay drains the buffered records
- **THEN** `replayed()` increases by the number of published replayed records and the daemon can log completion

### Requirement: Spool worker placement

`TelemetrySpoolConfig` SHALL accept optional `worker_thread` (`nexigen::runtime::ThreadSpec`, empty = inherited) for the spool background writer. The writer SHALL apply name, CPU affinity, scheduling policy/priority, and apply mode before its drain/replay loop; invalid specs fail `open` before worker start; `Required` apply failure fails `open` and `BestEffort` reports a warning; JSON, `to_string`, and formatter include it; existing spool semantics remain unchanged.

#### Scenario: Worker spec applies before drain and replay

- **WHEN** `open()` is called with a valid `worker_thread` CPU/scheduler/name spec
- **THEN** the spool writer applies the spec before its loop, and buffering/replay ordering and original transport headers remain unchanged

#### Scenario: Empty worker spec preserves inherited behavior

- **WHEN** `worker_thread` is omitted or empty
- **THEN** the worker preserves inherited affinity/scheduling and existing live/buffering/replaying behavior

#### Scenario: Invalid or failed worker spec is bounded

- **WHEN** `worker_thread` has invalid names/CPU ids/policy/priority/mode or `Required` application fails
- **THEN** `open()` fails before the worker starts; `BestEffort` failure logs/reports a warning and the spool continues

#### Scenario: Spool config serialization includes worker spec

- **WHEN** a `TelemetrySpoolConfig` with `worker_thread` round-trips through JSON and `to_string`/formatter
- **THEN** every worker field is recovered and formatter output equals `to_string()`
