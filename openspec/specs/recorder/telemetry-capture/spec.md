# recorder/telemetry-capture Specification

## Purpose
Records the logs, metrics, traces, and `com` events that applications of a suite publish to the
configured services into one recorder session, so a single artifact holds a correlated timeline
that `nexigen-export` can decode without new format support.

## Requirements

### Requirement: Suite-wide single-writer capture

The collector SHALL subscribe to the configured log, metric, trace, and event services and write
every received frame or event of an enabled stream into one session with exactly one writer. Frames
from different applications SHALL share that session. At least one stream SHALL be enabled for a
session to start.

#### Scenario: Two applications share one session

- **WHEN** two applications publish frames on the same log service and log capture is enabled
- **THEN** both applications' records appear in the single session created by the collector

#### Scenario: Disabled stream produces no dataset

- **WHEN** trace capture is disabled and metric and log capture are enabled
- **THEN** the session contains log and metric datasets and no trace dataset

#### Scenario: No enabled stream is rejected

- **WHEN** the collector is started with every stream disabled
- **THEN** it exits with a usage error and creates no session directory

### Requirement: Per-application channel identity

For every observed `(application code, stream)` pair the collector SHALL declare the stream's
schema and a channel before the first record that uses it. The channel topic SHALL name the stream
and the application code, and the publisher process id SHALL remain in the frame payload rather
than in the channel metadata.

#### Scenario: Each application gets its own channel

- **WHEN** frames from application codes `LIDR` and `ADAS` arrive on the log service
- **THEN** the session declares two log channels whose topics identify `LIDR` and `ADAS`

#### Scenario: Restart does not fragment the dataset

- **WHEN** an application restarts with the same code and schema and publishes again
- **THEN** the collector reuses the existing channel and no duplicate dataset appears

#### Scenario: Different payload schema gets a new channel

- **WHEN** a stream's frame schema changes within one session
- **THEN** the collector declares a new channel before the first record with the new schema

### Requirement: Byte-verbatim frame storage

The collector SHALL store each accepted frame as its exact POD bytes under the frame's record type,
with no re-serialization. The record event time SHALL be the frame's native monotonic timestamp
(`LogFrame::timestamp_ns`, `MetricFrame::timestamp_ns`, `SpanFrame::start_ns`), and the commit time
SHALL be the collector's write-time reading of `CLOCK_MONOTONIC_RAW`.

#### Scenario: Payload length equals the frame size

- **WHEN** a 256-byte log frame is recorded
- **THEN** the stored record's payload size is exactly 256 bytes and the exporter decodes it as a
  `LogFrame`

#### Scenario: Span event time is the span start

- **WHEN** a span with `start_ns` earlier than its `publish_ts_ns` is recorded
- **THEN** the dataset's event time is the span start, not the publish or commit time

### Requirement: Loss becomes a gap record

Frame-reported drops and transport gaps SHALL both produce a `GapMarker` at the receiving position:
accumulated `LogFrame::dropped_counter` per `(application code, process id)` as
`GapReason::StreamDiscontinuity`, and the transport header's missing sequence count as
`GapReason::IoxRingOverflow`. A zero delta SHALL write no gap record.

#### Scenario: Drop delta produces a gap at its position

- **WHEN** a log frame reports two dropped records and a later frame from the same publisher is
  appended
- **THEN** a gap record with count 2 appears immediately before that later frame's record

#### Scenario: Transport gap produces a gap

- **WHEN** the transport header reports three missed samples before a metric frame
- **THEN** a gap record with count 3 and reason `IoxRingOverflow` appears before that frame's record

#### Scenario: Zero delta writes no gap

- **WHEN** a frame reports no dropped records and its sequence is contiguous
- **THEN** no gap record is written before it

#### Scenario: Recovery writes the gap once

- **WHEN** an append fails and later succeeds for the same channel
- **THEN** the session contains one gap record for the failed span of records, not one per failure

### Requirement: No fabricated loss coverage

The collector SHALL NOT infer loss from idle time, frame cadence, or missing frame classes. Only
frame-reported counters and sequence gaps reported by the transport header SHALL produce a gap
record.

#### Scenario: Idle publisher is not a gap

- **WHEN** an application publishes nothing for several seconds and then resumes
- **THEN** no gap record is written for the idle interval

#### Scenario: Contiguous metric frames report nothing

- **WHEN** metric frames arrive with consecutive transport sequences
- **THEN** the session contains no gap record

#### Scenario: First sample after connect is not a gap

- **WHEN** the collector starts while publishers are already running
- **THEN** the first sample from each publisher starts a baseline and writes no gap record

### Requirement: Session time binding and calibration

The session SHALL declare the `MonotonicRaw` time domain and SHALL carry the current boot token and
boot UUID and the time-base epoch when a time base is attached. The collector SHALL append a
`TimeSync` record at session start and after every segment rotation.

#### Scenario: Session names its boot

- **WHEN** a session is opened
- **THEN** its manifest carries the 16-hex boot token for the running kernel boot

#### Scenario: Rotation keeps UTC resolvable

- **WHEN** the segment rotates during recording
- **THEN** the new segment is preceded or followed by a `TimeSync` record that keeps the whole
  session convertible to UTC

### Requirement: Session lifecycle and clean shutdown

The collector SHALL apply the configured rotation and retention limits, finalize the active segment
with its footer and closed state on SIGTERM or SIGINT, and leave an unclosed segment that
`nexigen-export verify` reports when the process dies without shutdown.

#### Scenario: SIGTERM closes the session

- **WHEN** the collector receives SIGTERM while draining frames
- **THEN** it drains what is queued, writes the footer, and the manifest reports a cleanly closed
  segment

#### Scenario: Crash is visible

- **WHEN** the collector process is killed without shutdown
- **THEN** the manifest reports the segment as not cleanly closed and verification fails

#### Scenario: Retention deletes only closed segments

- **WHEN** the retention limit is reached while the active segment is still open
- **THEN** only closed segments are deleted

### Requirement: Opt-in configuration without changing existing defaults

Recording SHALL be opt-in. The collector SHALL accept the service name, session root, per-stream
enable flags, rotation, and retention limits, and SHALL NOT change the defaults of
`nexigen-logd`, `nexigen-metricsd`, `nexigen-traced`, or any producer.

#### Scenario: Defaults stay untouched

- **WHEN** the collector is not started
- **THEN** log, metric, and trace daemons behave exactly as before

#### Scenario: Custom service names are honoured

- **WHEN** the collector is configured with a non-default log service name
- **THEN** it subscribes only to that service and records frames from it

### Requirement: Export compatibility

Recorded log, metric, and span datasets SHALL appear in the exporter's dataset listing and SHALL be
extractable to JSONL, Perfetto, and MCAP using the built-in descriptors, with no collector-specific
decoder.

#### Scenario: Three datasets are listable

- **WHEN** a session recorded one log, one metric, and one span dataset
- **THEN** `nexigen-export list` reports all three with their byte and time ranges

#### Scenario: Extract needs only the session

- **WHEN** `nexigen-export extract` runs on a copied session with no collector binary present
- **THEN** it decodes and writes the selected datasets

### Requirement: Collector configuration serialization

The collector's configuration type SHALL provide a cold-path `to_string()`, a `std::formatter` specialization, and non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, including its run scope and service names. Hostile or absent JSON fields SHALL leave the destination unchanged.

#### Scenario: Configuration round-trips

- **WHEN** a configuration is rendered to JSON and parsed back
- **THEN** every consumed field, including `run_id` and service names, holds its original value

#### Scenario: Hostile JSON is non-throwing

- **WHEN** a field has the wrong type or a stream flag is not a boolean
- **THEN** parsing leaves that field unchanged and does not throw

### Requirement: Event channel capture

The collector SHALL record `com` event channels as `ComPayload` records without a compile-time
payload type. Each record SHALL carry the event header followed by the payload bytes, and its
channel SHALL name the application code from the header when it is non-empty, otherwise the service
name, plus the payload type and payload size. A new producer epoch SHALL start a fresh sequence
baseline.

#### Scenario: Event is recorded with header and payload

- **WHEN** an application publishes an event with a 32-byte payload
- **THEN** the session stores one `ComPayload` record whose payload is the event header followed
  by the 32 payload bytes

#### Scenario: Channel names the payload type

- **WHEN** events of the type `CameraFrame` are recorded
- **THEN** the channel metadata names `CameraFrame` and its payload size

#### Scenario: Channel names the application

- **WHEN** two applications with codes `LIDR` and `ADAS` publish on one event service
- **THEN** the session declares two event channels whose topics identify `LIDR` and `ADAS`

#### Scenario: Missing application code falls back to the service

- **WHEN** an event arrives with an empty application code
- **THEN** its channel topic names the service instead

#### Scenario: Epoch change is not a gap

- **WHEN** an event producer restarts and its producer epoch changes
- **THEN** the collector starts a new baseline and writes no gap record for the reset sequence

#### Scenario: Event transport gap is recorded

- **WHEN** event sequences skip three values within one producer epoch
- **THEN** a gap record with count 3 and reason `IoxRingOverflow` precedes the next event

#### Scenario: Unknown event service is skipped

- **WHEN** a configured event service does not exist
- **THEN** the collector reports it and continues recording the remaining streams

### Requirement: Instrumentation counters are recorded as metrics

The collector SHALL record the counters published by telemetry components as ordinary metric
frames. It SHALL NOT derive loss counters from frame or header fields. Counters for published,
received, lost, failed, evicted, accepted, and dropped messages or spans SHALL appear in the
session as metric records with their meter and metric names preserved.

#### Scenario: Component counters appear in the session

- **WHEN** applications publish endpoint, logger, tracer, or chrono counters through their metric
  sink
- **THEN** the session contains those counters as metric records under their original meter and
  metric names

#### Scenario: Collector does not synthesize counters

- **WHEN** a stream carries no component counters
- **THEN** the collector records no loss counter of its own for that stream

#### Scenario: Counter values survive a publisher restart

- **WHEN** an application restarts and its counters start again from zero
- **THEN** the session shows the new counter series as a new source rather than a negative or
  fabricated delta

#### Scenario: Counters are visible without a session

- **WHEN** metrics are published and a metrics subscriber is connected
- **THEN** the endpoint counters are readable through `nexigen-metricsd` without opening the session

### Requirement: Blocking collection without polling

The collector SHALL block in a `com::WaitSet` until a stream notification or the periodic
maintenance interval fires, and SHALL NOT poll the transport on a fixed short cycle. Each enabled
log, metric, and trace service SHALL have a wake-up listener on its companion `<service>Event`
service; each event service SHALL use its own channel notification. The maintenance interval SHALL
drive `TimeSync` and bound shutdown latency.

#### Scenario: Idle collector does not poll

- **WHEN** no producer publishes for several maintenance intervals
- **THEN** the collector wakes only on the maintenance interval, writes no records, and does not
  busy-poll the streams

#### Scenario: Publication wakes the collector

- **WHEN** a producer publishes a log frame and notifies the companion event service
- **THEN** the blocked collector wakes and records the frame before the next maintenance interval

#### Scenario: Disabled stream has no attachment

- **WHEN** trace capture is disabled
- **THEN** the collector does not attach a trace wake-up listener

#### Scenario: SIGTERM stops within one interval

- **WHEN** SIGTERM arrives while the collector is blocked
- **THEN** it drains queued records, writes the footer, and exits within one maintenance interval

### Requirement: Suite-scoped capture

In suite mode the collector SHALL require a non-empty valid `run_id`. With a run id it SHALL derive log, metric, trace, event, schema, and video services under `Nexigen/<run_id>/...` (including companion `...Event` services) and subscribe only to them, with no fallback on empty or invalid run id. Without a suite run id, a standalone collector MAY use explicit unscoped services. Records SHALL be accepted only from subscribed services, so one session holds one run's timeline.

#### Scenario: run_id selects the run's services

- **WHEN** the collector is configured with `run_id` `run-42` and log capture enabled
- **THEN** it subscribes to `Nexigen/run-42/Log` and records log frames from it, not from the default `Nexigen/Log/nexigen`

#### Scenario: empty run_id in suite mode is rejected

- **WHEN** a suite-launched recorder has an empty or unsafe `run_id`
- **THEN** startup fails without creating a session and without falling back to configured unscoped service names

#### Scenario: empty run_id keeps the defaults

- **WHEN** a standalone collector without a suite run id is configured with default service names
- **THEN** it subscribes to those configured default names as before

#### Scenario: Standalone explicit service names are accepted

- **WHEN** a standalone collector without a suite run id or `NEXIGEN_RUN_ID` configures explicit service names
- **THEN** startup accepts those names unchanged

#### Scenario: records come only from subscribed services

- **WHEN** two suites publish on `Nexigen/run-42/Log` and `Nexigen/run-7/Log`
- **THEN** the collector for `run-42` records only the `run-42` frames

#### Scenario: schema and companion event services are run-scoped

- **WHEN** event capture and video discovery are enabled for `run-42`
- **THEN** the recorder uses `Nexigen/run-42/Events`, `Nexigen/run-42/Schema`, and `Nexigen/run-42/LogEvent`, `Nexigen/run-42/MetricsEvent`, `Nexigen/run-42/TracingEvent` wake services

### Requirement: Schema-carrying event capture

Every event payload type SHALL carry its schema: the producer SHALL announce the type's schema descriptor on a companion schema channel, and the collector SHALL embed it as a `SchemaDeclare` and declare a channel referencing that schema before the first record of the type. Every dataset SHALL therefore be schema-decodable, and the collector SHALL NOT record an opaque dataset for a type whose schema it has embedded. The collector needs no compile-time knowledge of the payload types.

#### Scenario: schema arrives before the first record

- **WHEN** an application publishes a `CanFrame` event and announces its schema
- **THEN** the session embeds the `CanFrame` schema and declares a channel referencing it before any `CanFrame` record

#### Scenario: every dataset is schema-decodable

- **WHEN** a session captures events of several announced types (`CameraFrame`, `CanFrame`, `Diagnostics`)
- **THEN** each type's dataset references an embedded schema and no dataset is opaque

#### Scenario: payloads decode into fields

- **WHEN** `nexigen-export` extracts a `CanFrame` dataset whose schema is embedded
- **THEN** the records decode into the schema's fields without the producer SDK

### Requirement: Collector reports readiness after session initialization

The collector SHALL accept an application name from `--app-name` or
`NEXIGEN_APP_NAME` and, when a name is supplied, report `Running` readiness to
the Execution Manager only after the recorder session is created, every enabled
stream subscription is open, and the wait set is ready. Before that report the
process SHALL remain in the starting state. A session, subscription, or wait-set
initialization failure SHALL exit non-zero without reporting readiness.

#### Scenario: Readiness follows complete initialization

- **WHEN** the collector starts with `--app-name recd` and initializes the session, enabled stream subscriptions, and wait set successfully
- **THEN** it reports `Running` for `recd` to the EM after initialization completes

#### Scenario: Readiness is not reported before streams are ready

- **WHEN** the collector is still creating the session or opening a configured stream
- **THEN** no readiness report is sent and the EM keeps the process in `Starting`

#### Scenario: Initialization failure does not report readiness

- **WHEN** the collector cannot create the session or open a required stream
- **THEN** it exits non-zero without sending a readiness report

#### Scenario: Missing application name disables reporting

- **WHEN** neither `--app-name` nor `NEXIGEN_APP_NAME` is supplied
- **THEN** the collector starts without sending a readiness report

### Requirement: Recorder status channels have no global fallback

In suite mode `nexigen-recd` SHALL publish `RecorderStatus` and `RecorderStatusEvent` only on `Nexigen/<run_id>/RecorderStatus` and `Nexigen/<run_id>/RecorderStatusEvent`; it SHALL NOT open, probe, or fall back to `Nexigen/RecorderStatus` or `Nexigen/RecorderStatusEvent`. Suite consumers SHALL subscribe only to the run-scoped pair. Standalone operation without a suite run id may use explicitly configured status service names.

#### Scenario: Suite recorder status is published only under the run prefix

- **WHEN** `nexigen-recd` runs in a `run-42` suite and publishes its heartbeat
- **THEN** status samples appear on `Nexigen/run-42/RecorderStatus` and wakes on `Nexigen/run-42/RecorderStatusEvent`

#### Scenario: Legacy recorder status services are never created

- **WHEN** `nexigen-recd` runs in a `run-42` suite
- **THEN** it creates and publishes on no `Nexigen/RecorderStatus` or `Nexigen/RecorderStatusEvent` service

#### Scenario: Suite consumers ignore legacy status

- **WHEN** only `Nexigen/RecorderStatus` carries a heartbeat while a suite runs with `run_id` `run-42`
- **THEN** suite consumers do not treat the recorder as ready and keep their spool/replay behavior until the scoped heartbeat appears

### Requirement: Recorder daemon carries runtime placement settings

`RecorderDaemonConfig` SHALL carry `main_thread` and `bg_thread` (`nexigen::runtime::ThreadSpec`) plus `lock_memory` (`bool`), all defaulting to empty specs and `false` to preserve current placement and memory-lock behavior. All fields SHALL participate in JSON round-trip, `to_string()`, and `std::format`; `load_recorder_daemon_config` and validation SHALL reject invalid specs such as priority 200 with `InvalidArgument`, and hostile JSON SHALL leave existing values unchanged.

#### Scenario: Defaults apply when omitted

- **WHEN** a `RecorderDaemonConfig` omits `main_thread`, `bg_thread`, and `lock_memory`
- **THEN** both specs request no attributes and `lock_memory` is `false`

#### Scenario: Placement and lock fields round-trip and render

- **WHEN** a config sets `main_thread` to CPU 5 FIFO priority 70 required, `bg_thread` to CPUs 6 and 7 RR priority 20, and `lock_memory: true`
- **THEN** JSON parsing recovers every field, `to_string()` names both thread specs and `lock_memory`, and `std::format("{}", config)` equals `to_string()`

#### Scenario: Invalid placement config is rejected

- **WHEN** `--config` names a file whose `main_thread` or `bg_thread` has priority 200 or an invalid policy/priority pair
- **THEN** loading returns `InvalidArgument`, the daemon exits 1, and no session directory is created

#### Scenario: Hostile placement JSON leaves values unchanged

- **WHEN** `from_json` receives a non-object or wrong-typed `main_thread`, `bg_thread`, or `lock_memory` under `JSON_NOEXCEPTION=1`
- **THEN** the destination keeps its previous values and no exception escapes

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
