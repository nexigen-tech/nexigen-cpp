# Spec Delta

## ADDED Requirements

### Requirement: Recorder self-log records lifecycle and degradation

`nexigen-recd` SHALL write a durable JSONL self-log at `<session_dir>/recorder.jsonl` for lifecycle, error, and degradation events, opened after session creation; `SessionWriter` SHALL expose the session directory. Pre-session failures SHALL go to `stderr` as `OBS-BOOT`. Counters stay inside the recorder; no self `MetricFrame` stream is published; crashes stay visible via `session.json::clean_close=false` and `nexigen-export verify`.

#### Scenario: Session start writes a self-log

- **WHEN** a recorder session starts successfully
- **THEN** `<session_dir>/recorder.jsonl` exists with the session-created record and subsequent lifecycle or error events appended as JSON objects

#### Scenario: Pre-session failure stays on stderr

- **WHEN** the recorder cannot create its session
- **THEN** the diagnostic is written to `stderr` and no self-log is created outside the session directory

#### Scenario: Crash remains visible without the self-log

- **WHEN** the collector dies without shutdown
- **THEN** `session.json` reports `clean_close` false and `nexigen-export verify` reports the unclosed segment

#### Scenario: No self metric stream is published

- **WHEN** the collector records a session
- **THEN** no `MetricFrame` with the recorder's own app identifier is published by `nexigen-recd` for its self-observability

### Requirement: Recorder status vocabulary and serialization

`nexigen::recorder` SHALL define a `core::Message` POD `RecorderStatus` and `RecorderState` (`Starting`, `Recording`, `Degraded`, `Stopped`). `RecorderState` SHALL provide `to_string`/`from_string`, ADL JSON, and formatter; `RecorderStatus` SHALL carry version, state, session id, heartbeat sequence, start time, stream mask, records/duplicates/gaps/IO counters, time-base flag, with `to_string`, formatter, and JSON round-trip.

#### Scenario: Recorder state round-trips

- **WHEN** every `RecorderState` value passes through `to_string`, `from_string`, JSON, and `std::format`
- **THEN** every canonical name round-trips and hostile JSON leaves the target unchanged

#### Scenario: Recorder status round-trips and renders

- **WHEN** a populated `RecorderStatus` passes through JSON, `to_string()`, and `std::format`
- **THEN** every field is recovered and the formatter output equals `to_string()`

#### Scenario: Hostile status JSON is ignored

- **WHEN** `from_json` receives an array or wrong-typed status fields
- **THEN** the destination keeps its previous values without throwing

### Requirement: Recorder heartbeat and ready publication

In suite mode (`--config` with a verified non-empty `run_id`), `nexigen-recd` SHALL publish `RecorderStatus` and its companion event only on `Nexigen/<run_id>/RecorderStatus` and `Nexigen/<run_id>/RecorderStatusEvent` (`max_subscribers=4`, `history_size=1`); standalone no-config keeps unscoped defaults. First `Recording` follows session, subscriptions, WaitSet readiness, and TimeSync; heartbeat 500 ms, TTL 2 s. EM readiness stays `ApplicationStateReporter`.

#### Scenario: First Recording follows complete initialization

- **WHEN** the recorder creates its session, opens enabled subscriptions, prepares its WaitSet, and records initial TimeSync
- **THEN** the first status published reports `Recording` and carries the session id and stream mask

#### Scenario: Heartbeat advances monotonically

- **WHEN** the recorder runs normally
- **THEN** heartbeat status samples appear every 500 ms with increasing `heartbeat_seq` and fresh counters

#### Scenario: Missing heartbeat is observable

- **WHEN** no status sample is observed for more than 2 s
- **THEN** a consumer treats the recorder as unavailable and its own fail-open spool buffers telemetry

#### Scenario: Readiness still uses the EM reporter

- **WHEN** the recorder finishes initialization with `--app-name`
- **THEN** it reports `Running` through `ApplicationStateReporter` as before, independent of status subscribers

### Requirement: Recorder configuration loader and CLI precedence

`nexigen-recd` SHALL accept `--config <path>` loading `RecorderDaemonConfig` from JSON with precedence "config file then CLI overrides". `RecorderDaemonConfig` SHALL gain `time_base_segment` (empty disables late attach). Invalid config values, a missing explicit config, or an explicit config whose resolved `run_id` is empty SHALL fail startup without creating a session. The existing JSON serialization and diagnostics SHALL include `time_base_segment`.

#### Scenario: Config file supplies recorder settings

- **WHEN** `--config` names a valid JSON file with session root, run id, stream flags, and time-base segment
- **THEN** the recorder starts with those values and generated run-scoped service names

#### Scenario: CLI overrides the config file

- **WHEN** the config file sets a stream flag or limit and the CLI supplies the corresponding flag
- **THEN** the CLI value wins for that field

#### Scenario: Missing or invalid config starts nothing

- **WHEN** the explicit config file is unreadable, malformed, or contains an invalid value
- **THEN** `nexigen-recd` exits non-zero and creates no session directory

#### Scenario: Time-base segment serializes

- **WHEN** a `RecorderDaemonConfig` with `time_base_segment` is serialized and parsed or rendered
- **THEN** the value survives JSON round-trip and appears in diagnostics

### Requirement: Late time-base binding into the common session

After the time base is published, `nexigen-recd` SHALL attach through `TimeBaseReader` and write `TimeBase`/`TimeSnapshot` records into the same session via `TimeBaseSessionBridge` on its existing 100 ms tick, without using `TimeBaseClientConfig`. At the first successful attachment it SHALL update `session.json::time_base_epoch` through `SessionWriter::bind_time_base_epoch`. When no segment is configured the recorder SHALL continue without time-base records.

#### Scenario: Recorder attaches after chronod publishes

- **WHEN** the recorder opened its session before chronod published and `time_base_segment` is configured
- **THEN** once the segment becomes available the recorder appends time-base history and snapshots to the existing session and records the time-base epoch in `session.json`

#### Scenario: Missing segment does not fail capture

- **WHEN** the configured time-base segment never appears
- **THEN** the recorder keeps capturing enabled streams and reports time-base attachment absence in its status

### Requirement: Frame sequence deduplication and gap accounting

The collector SHALL track `(stream_kind, publisher_id)` sequences from `TransportHeader::sequence`: first sample is baseline, `sequence <= last` is skipped and counted in `duplicates_skipped`, `sequence > last+1` writes an `IoxRingOverflow` gap before the frame. `RecordHeader.sequence` SHALL equal transport sequence; `LogFrame::dropped_counter` remains `StreamDiscontinuity`; replay preserves original `publisher_id`/`sequence`.

#### Scenario: Duplicate replay frame is skipped

- **WHEN** a frame with an already-seen `(stream_kind, publisher_id, sequence)` arrives after replay
- **THEN** the collector writes no record for it and advances `duplicates_skipped`

#### Scenario: Sequence gap writes IoxRingOverflow

- **WHEN** the previous sequence for a publisher is 10 and the next received frame has sequence 13
- **THEN** a `GapMarker` with lost count 3 and reason `IoxRingOverflow` precedes that frame's record

#### Scenario: First sample establishes a baseline

- **WHEN** the collector starts while publishers are already running or a publisher restarts with a new `publisher_id`
- **THEN** the first sample from that publisher starts a baseline and writes no gap or duplicate marker

#### Scenario: Log dropped counter stays StreamDiscontinuity

- **WHEN** a `LogFrame` reports a non-zero `dropped_counter` delta
- **THEN** it produces a `StreamDiscontinuity` gap independent of transport sequence gaps

#### Scenario: Record header stores transport sequence

- **WHEN** a frame with `TransportHeader::sequence = 42` is stored
- **THEN** the stored record header's sequence field equals 42

#### Scenario: lost_before is not a gap source

- **WHEN** a frame carries a non-zero legacy `lost_before()` value without a transport sequence gap
- **THEN** the collector writes no gap marker from `lost_before()`

### Requirement: Typed event channel ingestion contract

Event ingestion SHALL follow the schema-bearing `EventProducer`/`EventHeader`/`SchemaAnnouncer` contract: verbatim `ComPayload` with the announced schema embedded before the first record; legacy envelopes only under the generic schema with one warning. Dedup/gaps SHALL be tracked per `(service, app_id, producer_epoch)`, `event_ns` SHALL use canonical projection or `ingest_timestamp_ns`, and short headers SHALL be skipped without aborting drain.

#### Scenario: Schema-bearing event is stored verbatim

- **WHEN** an event arrives after its payload schema was announced on the schema channel
- **THEN** the collector declares the schema and channel before the first record and stores the event payload bytes verbatim with the announced schema

#### Scenario: Legacy envelope warns once

- **WHEN** an event type has no announced schema
- **THEN** the collector records it under the generic envelope schema and writes a single warning naming the payload type

#### Scenario: Event duplicate is skipped per producer epoch

- **WHEN** a sample repeats or goes backwards within one `(service, app_id, producer_epoch)`
- **THEN** the collector skips it and counts it as a duplicate

#### Scenario: New producer epoch resets the baseline

- **WHEN** an event arrives with a different `producer_epoch` for the same service and app id
- **THEN** the collector starts a fresh sequence baseline and writes no gap for the reset

#### Scenario: Typed event transport gap is recorded

- **WHEN** sequences skip three values within one producer epoch
- **THEN** a `GapMarker` with count 3 and reason `IoxRingOverflow` precedes the next event

#### Scenario: Event time uses canonical projection when present

- **WHEN** an event header carries a canonical projection
- **THEN** the stored record's event time equals that projection, otherwise it equals `ingest_timestamp_ns`

#### Scenario: Malformed short header is skipped

- **WHEN** a raw event sample has a user header shorter than `EventHeader`
- **THEN** the collector skips that sample and continues draining subsequent events

### Requirement: Events capture is enabled by default with an opt-out

`RecorderDaemonConfig::events` SHALL default to `true` (and the suite `recorder.events` default SHALL be `true`). `nexigen-recd` SHALL accept `--no-events` to disable event capture, extending its CLI flag options appropriately. Documentation and tests covering "no enabled stream" and schema subscriptions SHALL reflect the new default.

#### Scenario: Events enabled without an explicit flag

- **WHEN** `nexigen-recd` runs with default configuration
- **THEN** event capture is enabled alongside logs, metrics, and traces

#### Scenario: --no-events disables event capture

- **WHEN** `--no-events` is supplied
- **THEN** the collector opens no event subscriptions and creates no `Events` dataset while other enabled streams continue

#### Scenario: All streams disabled still fails

- **WHEN** logs, metrics, traces, events, and video are all disabled
- **THEN** the collector exits with a usage error and creates no session directory
