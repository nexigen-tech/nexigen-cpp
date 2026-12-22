# Spec Delta

## MODIFIED Requirements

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

`LogDaemonConfig` carries service name, log directory, file/archive limits, storage
level, flush interval and worker affinity. Config SHALL parse via a status-returning
entry point rejecting malformed documents and naming the field; malformed
fields/non-object documents SHALL fail startup with a diagnostic; invalid values SHALL
be rejected. `max_file_size_mb` SHALL be the ceiling in MiB (`0` disables rotation);
`max_archive_files` SHALL be numbered archives per hour (`0` = unlimited).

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
