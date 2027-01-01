# logging/log-daemon Specification

## Purpose

Defines the central log aggregation daemon that subscribes to `LogFrame` events from the platform's `ComLogger` instances, formats a final JSON line from the frame's metadata, and writes it to disk with rotation — removing per-process formatting and disk I/O from client processes and consolidating the platform's log storage in one place. Validated daemon config and the registered `log-daemon-config` schema are covered by `logging/validated-config` and ADR 0113.

## Requirements

### Requirement: Daemon subscribes and drains log frames

The `LogDaemon` SHALL open a `Subscriber<LogFrame>` on the configured COM service and process incoming frames through a `WaitSet` drain loop without busy polling: the daemon thread SHALL sleep in the kernel until a frame arrives or a batch-flush timer fires. The loop SHALL consume the listener activation that woke it before draining the subscriber.

#### Scenario: Frame arrives and is processed

- **WHEN** a `ComLogger` publishes a frame
- **THEN** the daemon's subscriber receives it within one backoff window and the frame is handed to the formatter

#### Scenario: Real daemon receives a published frame end-to-end

- **WHEN** a producer publishes through the real COM transport and the daemon is running
- **THEN** the daemon writes the formatted frame to its output file

#### Scenario: Idle daemon costs zero CPU

- **WHEN** no frames are published for an extended period
- **THEN** the daemon's service-core utilization is 0% (WaitSet sleep, no polling)

#### Scenario: Notification activation is consumed

- **WHEN** the listener wakes the wait set with no queued frame
- **THEN** the callback drains the activation and the wait set blocks again instead of spinning

### Requirement: Daemon opens the log service with the shared capacity options

When the daemon is the first participant, it SHALL create the log publish-subscribe service with the shared log-service options: 4 subscribers, 64 publishers, 64 nodes, a 16 384-sample subscriber depth, history 4, and safe overflow enabled. A late publisher or subscriber SHALL observe the same shape. An existing service with incompatible options SHALL be rejected with a diagnostic.

#### Scenario: Daemon installs the shared service shape

- **WHEN** the daemon starts before any logging application and creates the service
- **THEN** the service reports the shared capacities and a later publisher connects successfully

#### Scenario: Late subscriber sees the same depth

- **WHEN** a viewer subscribes after the daemon created the service
- **THEN** the subscriber's maximum buffer depth is 16 384 without recreating the service

#### Scenario: Incompatible live service is rejected

- **WHEN** the daemon starts against a live service created with a 2-sample buffer
- **THEN** startup fails with a diagnostic naming the required and existing depths instead of degrading silently

### Requirement: Daemon formats a final JSON line

The daemon renders each `LogFrame` into one valid JSON line: `timestamp_ns` as ISO8601
UTC (or `null` without calibration), `app_id` string, `log_level` canonical, `payload`
message. It carries `timestamp`, `mono_ns`, `boot`, `app`, `level`, `thread_id`, `pid`,
`message` matching `FileSink` schema. `app`/`message` SHALL escape via
`core::FixedWriter` JSON policy (`"`/`\` two-char, `\b`/`\t`/`\n`/`\f`/`\r` short,
sub-`0x20` as `\u00XX`, UTF-8 verbatim). Truncated lines are counted and skipped.

#### Scenario: Frame renders to the canonical JSON line

- **WHEN** a frame with `timestamp_ns=123456789`, `app_id="LIDR"`, `log_level=Warning`, `thread_id=7`, `pid=42`, `payload="calibration lost"` is formatted
- **THEN** the output line contains `"app":"LIDR"`, `"level":"warning"`,
  `"timestamp":"<ISO8601>"`, `"thread_id":7`, `"pid":42`, and
  `"message":"calibration lost"`

#### Scenario: Hostile payload still produces valid JSON

- **WHEN** the payload contains `q"bs\ tab\tnl\nct\x01` or Cyrillic UTF-8 text
- **THEN** the output line is valid JSON, quotes and backslashes are escaped,
  control bytes use `\u00XX` or short forms, and the UTF-8 text round-trips
  unchanged

### Requirement: Daemon writes to disk with rotation

Daemon SHALL write JSON lines to `<log_directory>/<YYYY-MM-DDTHH>/nexigen.jsonl` by
frame UTC hour, flushing when full or on timer. Before an hour/size switch it SHALL
flush, `fsync`, close the old descriptor and open the replacement; no accepted line may
be lost, reordered or written to the next hour. When `max_file_size_mb` is non-zero and
a line exceeds it, it SHALL rotate to `nexigen.<n>.jsonl` and start fresh
`nexigen.jsonl`; `max_archive_files` retains newest archives (`0` = unlimited).

#### Scenario: Log file is written to the configured directory

- **WHEN** the daemon receives frames with `app_id="LIDR"` at UTC 2026-11-11T14:30
- **THEN** a file appears at `<log_directory>/2026-11-11T14/nexigen.jsonl` and
  subsequent frames land in the same file until the next hour boundary

#### Scenario: Rotation follows the frame timestamp

- **WHEN** a delayed frame with a previous-hour UTC timestamp is written after
  the wall clock crossed the hour boundary
- **THEN** the line is written to the directory for the frame's UTC hour, not
  the current wall-clock hour

#### Scenario: Buffered lines do not cross a rotation boundary

- **WHEN** the pending buffer contains lines and the daemon switches hour or
  rotates by size
- **THEN** those lines are flushed and `fsync`ed to the old file before the
  descriptor changes, and the new file starts with the next line

#### Scenario: Size rotation keeps the configured archives

- **WHEN** `max_file_size_mb` is non-zero and the next line would exceed it, and
  `max_archive_files` is `N > 0`
- **THEN** the active file becomes `nexigen.<n>.jsonl`, a fresh
  `nexigen.jsonl` is opened, and at most `N` numbered archives remain in that
  hour directory

#### Scenario: Flush empties the buffer on shutdown

- **WHEN** the daemon receives a `SIGTERM` or a stop request
- **THEN** all buffered lines are flushed to disk and `fsynced` before the
  daemon exits

### Requirement: LogDaemon configuration

`ValidatedLogDaemonConfig` carries service name, log directory, file/archive limits, storage level, flush interval and canonical `main_thread`. Config SHALL parse via a status-returning entry point rejecting malformed documents and naming the field; malformed known fields (including legacy `bg_cpu_affinity`) and non-objects fail startup diagnostically. `max_file_size_mb` is the MiB ceiling (`0` disables rotation); `max_archive_files` is per-hour archives (`0` = unlimited).

#### Scenario: Config loads from file

- **WHEN** a valid config file is parsed
- **THEN** the daemon opens the subscription, creates the output directory if
  needed, and starts processing

#### Scenario: Size and archive limits are applied

- **WHEN** a valid config sets `max_file_size_mb` and `max_archive_files`
- **THEN** the daemon uses those values for size rotation and retention rather
  than ignoring them

#### Scenario: Invalid config is rejected

- **WHEN** the service name is empty, or the log directory is not an absolute path
- **THEN** the daemon exits with a visible error before creating any thread or
  subscriber

#### Scenario: Malformed field names the offending field

- **WHEN** a known field has a wrong type, an unknown storage level, a malformed
  CPU array or a malformed main thread spec
- **THEN** the daemon exits non-zero before creating any thread or subscriber and
  stderr names the field and the problem

#### Scenario: Non-object config is rejected

- **WHEN** the config file parses as an array, number or string instead of an object
- **THEN** the daemon exits non-zero with a visible diagnostic instead of
  starting with default paths

### Requirement: Daemon reports storage failures

The daemon SHALL report open, write, rename and `fsync` failures with a `nexigen-logd:
storage: ...` stderr diagnostic naming path and errno text. It SHALL increment a
storage-error counter and continue draining; a zero-byte write SHALL be a failure.
Repeated failures for a path MAY report once. After final flush/close, shutdown SHALL
return non-zero when the storage-error counter is non-zero, else zero; `stopped
(storage_errors=..., skipped_lines=...)` SHALL report both counters.

#### Scenario: Unwritable output path is visible

- **WHEN** the configured output directory cannot be created or opened
- **THEN** the daemon prints a storage diagnostic naming the path and does not
  crash or silently continue as if writes succeeded

#### Scenario: Write failure is not silent

- **WHEN** a write to the active file fails
- **THEN** a storage diagnostic is emitted, the error counter advances, and the
  daemon keeps draining subsequent frames

#### Scenario: Storage failure makes graceful shutdown non-zero

- **WHEN** at least one storage failure occurred and the daemon stops through its
  graceful SIGTERM path
- **THEN** the final summary reports the non-zero storage-error counter and the
  process exits with a non-zero status

#### Scenario: Clean shutdown remains zero

- **WHEN** no storage failure occurred and the daemon stops through its graceful
  SIGTERM path
- **THEN** the process exits with status 0

#### Scenario: Skipped lines alone keep the clean status

- **WHEN** the only loss is one or more skipped oversized lines and the
  storage-error counter is zero
- **THEN** the summary reports the skipped lines and the process exits with
  status 0

### Requirement: LogDaemon diagnostics

The `nexigen-logd` executable SHALL report its subscription service and active output directory in a cold-path startup line, and report the terminal storage-error and skipped-line counters in its stop summary. It does not expose a `LogDaemon` value type, free helper or formatter.

#### Scenario: Daemon renders its state

- **WHEN** `nexigen-logd` starts and later stops through its graceful SIGTERM path
- **THEN** the startup line names the service and the output directory and the stop summary reports the storage-error and skipped-line counters

### Requirement: LogDaemon main thread applies a configurable spec

`ValidatedLogDaemonConfig` SHALL carry canonical `main_thread` as its only placement field (no `bg_cpu_affinity`) and apply it on its main thread before opening the subscriber and drain loop. `from_json` SHALL map legacy `bg_cpu_affinity` into `main_thread` when no CPUs are explicit; explicit `main_thread` CPUs win and `to_json` emits only `main_thread`. A `Required` failure exits non-zero before any port is created; the field round-trips in JSON.

#### Scenario: Default derives affinity from the legacy field

- **WHEN** legacy JSON `bg_cpu_affinity` names a CPU and `main_thread` requests no CPUs
- **THEN** `from_json` maps it into canonical `main_thread` and the daemon main thread is pinned to that CPU

#### Scenario: Explicit spec adds scheduler attributes

- **WHEN** `main_thread` requests a CPU, policy, and priority
- **THEN** the main thread applies all of them before the first drain

#### Scenario: Required failure stops startup

- **WHEN** a required attribute in the effective spec is rejected
- **THEN** the daemon exits non-zero before creating its subscriber

#### Scenario: Main spec round-trips through JSON

- **WHEN** a config with a non-empty `main_thread` is serialized and parsed back
- **THEN** the recovered spec equals the original
