# Spec Delta

## MODIFIED Requirements

### Requirement: Asynchronous wait-free JSON-lines file output

`FileLogger` SHALL accept records through the shared hot-path pipeline (per-thread
`SpscRingBuffer` shards plus a background writer rendering deferred formats), satisfy
`concepts::Logger`, and append drained records as JSON lines. All ring, path, scratch
and batch storage SHALL be allocated at construction/initialization. The writer MAY
combine complete lines into one write and SHALL drain batches on batch-end, when full,
before rotation, and on `flush()`/`stop()`. A line SHALL never be split.

#### Scenario: Accepted records land in the file

- **WHEN** records enqueued from one or more threads are flushed
- **THEN** the output contains one JSON line per accepted record, each ending with a newline, ordered FIFO within each producing thread

#### Scenario: Producer is never exposed to disk behavior

- **WHEN** the writer thread is stalled mid-`write` or mid-rotation while producers keep logging
- **THEN** producer calls still complete in bounded time (drops counted, not returned) and never block, spin, yield, sleep, or lock

#### Scenario: Batched write keeps every line complete

- **WHEN** several records are appended to one batch before a write
- **THEN** every line remains a complete JSON object ending in a newline, and the batch contains no partial line

### Requirement: Background writer uses the shared idle-backoff policy

`FileLogger`'s background writer SHALL poll its shard rings, and when idle SHALL apply
`nexigen::runtime::WorkerTuning`: a short spin budget, then a sleep doubling from 100 µs
to the configured ceiling (never waking more often than the ceiling), with timer slack
widened to half the ceiling so idle writers pinned to one core coalesce. Producers SHALL
never wait on this; the first record after idle is drained within the backoff floor, and
`flush()` still completes within the poll ceiling.

#### Scenario: Idle writer wake-ups are bounded by the ceiling

- **WHEN** a `FileLogger` runs idle with the default ceiling
- **THEN** its writer thread performs on the order of one wake-up per ceiling interval (≈1 ms), not one per 200 µs

#### Scenario: A raised ceiling reduces wake-ups further

- **WHEN** the ceiling is configured to 20 ms and the logger runs idle
- **THEN** the writer's wake-up rate drops proportionally, and an enqueued record is still flushed within the ceiling

### Requirement: Strict JSON record schema

Each line is one JSON object in order: `timestamp` (`YYYY-MM-DDTHH:MM:SS.nnnnnnnnnZ`
UTC), `mono_ns` (canonical `CLOCK_MONOTONIC_RAW`), `boot`, `level` (lowercase), `app`,
`thread_id`, `message` (`[<basename>:<line>] (<function>) <text>`). Rendering runs on
the writer thread without heap allocation. A line not fitting scratch is counted and
skipped, never partial; the writer latches the loss and next `flush()` SHALL report
`ErrorCode::SystemError`.

#### Scenario: Field order and shape are exact

- **WHEN** a record from `src/app.cpp:42` in `void drive()` at level `Warning`, app `"hil"`, call `warning("bus {}", 3)` is drained
- **THEN** the line parses as JSON with keys in order `timestamp, mono_ns, boot, level, app, thread_id, message`, `level` is `"warning"`, `mono_ns` and `thread_id` are numeric, `boot` is the 16-character boot token, and `message` starts `"[app.cpp:42] (void drive()) bus 3"` (basename only, no directory)

#### Scenario: Monotonic instant is the source of truth

- **WHEN** the same record's `timestamp` and `mono_ns` are compared after a UTC calibration change
- **THEN** `mono_ns` is unchanged and `timestamp` is the derived value for that instant

#### Scenario: Legacy lines remain readable

- **WHEN** a reader parses a line that has no `mono_ns` or `boot` field
- **THEN** it treats the line as the legacy format and relies on `timestamp` alone

#### Scenario: Escaping is correct and allocation-free

- **WHEN** a rendered message contains quotes, backslashes, or control characters
- **THEN** the emitted line is valid JSON with those characters escaped, and the writer performed no allocation

#### Scenario: Non-ASCII payloads are preserved

- **WHEN** a format string or argument contains Cyrillic UTF-8 text
- **THEN** the file line round-trips the same UTF-8 bytes inside valid JSON (no loss or corruption)

#### Scenario: Unrepresentable line is skipped and reported

- **WHEN** the escaped line, including the call-site function name, exceeds the fixed scratch
- **THEN** no partial line is written, the skipped-line count advances, and the next `flush()` returns `ErrorCode::SystemError`

### Requirement: Flush synchronizes the file

`FileLogger::flush()` SHALL deliver every record accepted before the barrier via the
bounded flush target rather than waiting for a refilled ring, flush pending batches, and
`fsync` the descriptor before returning OK or error; it is a control-plane call outside
the never-block guarantee. A line skipped for scratch overflow, or failed segment open
since the previous `flush()`, SHALL make this call return and clear
`ErrorCode::SystemError`. Concurrent callers each receive their own status.

#### Scenario: Flushed data is durable

- **WHEN** records are enqueued and `flush()` returns OK
- **THEN** all previously accepted records are written to the file and synced

#### Scenario: Flush drains the pending batch

- **WHEN** records are still in the batch buffer when `flush()` is called
- **THEN** the batch is written and `fsync`ed before the call returns

#### Scenario: Flush surfaces write failure

- **WHEN** the underlying file/device fails while draining after `flush()` was requested
- **THEN** `flush()` returns a failure `Status` carrying `ErrorCode::SystemError`

#### Scenario: Flush surfaces a skipped line

- **WHEN** a record was skipped because its JSON line exceeded the fixed scratch and no later failure occurs
- **THEN** the next `flush()` returns `ErrorCode::SystemError` and the following flush returns OK

#### Scenario: Flush surfaces a rotation open failure

- **WHEN** a period open or size-segment open fails while the previous descriptor remains usable
- **THEN** the line is still written to the live descriptor, the failure is latched, and the next `flush()` returns `ErrorCode::SystemError`

#### Scenario: Continuous production does not extend the barrier

- **WHEN** a producer keeps enqueueing records while `flush()` is in progress
- **THEN** the records accepted before the barrier are written and synced before the call returns, and records accepted afterwards remain for the next flush

### Requirement: File logger vocabulary diagnostic strings

`ThrottleConfig`, `RotationConfig`, `FileLoggerConfig`, `DroppedStats` SHALL each
provide cold-path `std::string to_string() const` (plus free `to_string(const T&)`)
rendering every field (enabled flag, budgets/windows, schedule/custom period,
app/base_dir/file_name/level/max_file_size_bytes/background_cpus/worker_poll_interval_us,
drop totals) for dumps and tests. `FileLoggerConfig` SHALL also provide non-throwing
JSON round-trip and formatter coverage for its background CPU set.

#### Scenario: Config dump is complete

- **WHEN** `to_string()` is called on a populated `FileLoggerConfig`
- **THEN** the returned string contains the app name, base directory, file name, level name, maximum file size, throttle window, rotation schedule name, background CPU set, and worker poll interval

#### Scenario: Config thread spec round-trips

- **WHEN** a config with a background CPU set is serialized and parsed under `JSON_NOEXCEPTION=1`
- **THEN** the CPU set is recovered and `std::format("{}", config)` equals `to_string()`

#### Scenario: Drop snapshot renders

- **WHEN** `to_string()` is called on a `DroppedStats` with nonzero counters
- **THEN** the string names each cause and count
