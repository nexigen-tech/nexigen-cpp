# logging/log-daemon Specification

## Purpose

Defines the central log aggregation daemon that subscribes to `LogFrame` events from the platform's `Iceoryx2Logger` instances, formats a final JSON line from the frame's metadata, and writes it to disk with rotation — removing per-process formatting and disk I/O from client processes and consolidating the platform's log storage in one place.

## Requirements

### Requirement: Daemon subscribes and drains log frames

The `LogDaemon` SHALL open a `Subscriber<LogFrame>` on the configured iceoryx2 service and process incoming frames through a `WaitSet` drain loop without busy polling: the daemon thread SHALL sleep in the kernel until a frame arrives or a batch-flush timer fires. The loop SHALL consume the listener activation that woke it before draining the subscriber.

#### Scenario: Frame arrives and is processed

- **WHEN** an `Iceoryx2Logger` publishes a frame
- **THEN** the daemon's subscriber receives it within one backoff window and the frame is handed to the formatter

#### Scenario: Real daemon receives a published frame end-to-end

- **WHEN** a producer publishes through the real iceoryx2 transport and the daemon is running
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

The daemon SHALL render each received `LogFrame` into one complete, valid JSON
line. The monotonic `timestamp_ns` SHALL be formatted as an ISO8601 UTC date
(or `null` when no calibration covers the instant), `app_id` as a string,
`log_level` as a canonical name, and `payload` as the message text. The line
SHALL carry `timestamp`, `mono_ns`, `boot`, `app`, `level`, `thread_id`, `pid`
and `message`, matching the `FileSink` schema so `nexigen-hub` can read
daemon-written files without modification.

`app` and `message` SHALL be escaped with the shared `core::FixedWriter` JSON
policy: `"` and `\` use two-character forms, `\b` `\t` `\n` `\f` `\r` use short
forms, other bytes below `0x20` use `\u00XX`, and UTF-8 passes through verbatim.
A truncated or unrepresentable line SHALL be counted and skipped rather than
emitted as invalid JSON.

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

The daemon SHALL write each formatted JSON line to
`<log_directory>/<YYYY-MM-DDTHH>/nexigen.jsonl`, selecting the hour from the
frame's UTC timestamp rather than from the wall clock at write time. Incoming
frames SHALL be batched in the existing pre-allocated buffer and flushed when
the buffer fills or the batch timer expires.

Before an hour change or a size switch, the daemon SHALL flush and `fsync` the
pending batch, then close the old descriptor and open the replacement; no
accepted line may be lost, reordered, or written into the next hour's file. When
`max_file_size_mb` is non-zero and adding a line would exceed the active file
size, the daemon SHALL rotate the active file to a numbered archive
`nexigen.<n>.jsonl` in the same hour directory and start a fresh
`nexigen.jsonl`. `max_archive_files` SHALL retain the newest numbered archives
(0 = unlimited) and delete older ones; archive rotation and retention SHALL run
only on the daemon thread.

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

`LogDaemonConfig` SHALL carry the service name to subscribe to, the output log
directory, file size and archive limits, the minimum storage log level, the
batch flush interval, and the background worker thread affinity. The config
SHALL be parsed through a status-returning entry point that rejects a malformed
document and names the offending field; a malformed known field SHALL fail
startup with a visible diagnostic instead of running with defaults. A
non-object document SHALL also fail startup instead of silently using defaults.
Semantic invalid values SHALL be rejected at startup.

`max_file_size_mb` SHALL be the active-file ceiling in MiB (`0` disables size
rotation). `max_archive_files` SHALL be the maximum number of numbered archives
retained per hour directory (`0` means unlimited).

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

The daemon SHALL report open, write, rename and `fsync` failures with a
`nexigen-logd: storage: ...` diagnostic on stderr, including the affected path
and the errno text. It SHALL increment a storage-error counter and continue
draining frames rather than silently discarding them or aborting. A zero-byte
write SHALL be treated as a failure. Repeated failures for the same path may be
reported once per path to avoid flooding stderr.

After the final flush and close, graceful shutdown SHALL return a non-zero exit
status when the storage-error counter is non-zero and zero when it is zero. The
final `stopped (storage_errors=..., skipped_lines=...)` summary SHALL still report
both counters.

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

The `LogDaemon` SHALL provide a cold-path `to_string()` member plus free helper and a `std::formatter` specialization reporting the subscription service and the active output directory.

#### Scenario: Daemon renders its state

- **WHEN** `to_string()` and `std::format("{}", daemon)` are evaluated
- **THEN** the text names the service and the output directory, and the formatter output equals the member output

### Requirement: LogDaemon main thread applies a configurable spec

`LogDaemonConfig` SHALL carry a `main_thread` spec. When it is empty, the daemon SHALL derive a spec from the existing `bg_cpu_affinity` CPU set; when non-empty, it SHALL use the explicit spec. The daemon SHALL apply the effective spec on its own main thread before opening the subscriber and drain loop. A `Required` application failure SHALL exit non-zero before any port is created. The field SHALL participate in the config JSON round-trip.

#### Scenario: Default derives affinity from the legacy field

- **WHEN** `main_thread` is empty and `bg_cpu_affinity` names a CPU
- **THEN** the daemon main thread is pinned to that CPU

#### Scenario: Explicit spec adds scheduler attributes

- **WHEN** `main_thread` requests a CPU, policy, and priority
- **THEN** the main thread applies all of them before the first drain

#### Scenario: Required failure stops startup

- **WHEN** a required attribute in the effective spec is rejected
- **THEN** the daemon exits non-zero before creating its subscriber

#### Scenario: Main spec round-trips through JSON

- **WHEN** a config with a non-empty `main_thread` is serialized and parsed back
- **THEN** the recovered spec equals the original
