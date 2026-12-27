# logging/file-logger Specification

## Purpose

Provides the persistent sink: an asynchronous wait-free file logger that emits strict single-line JSON records with nanosecond UTC timestamps, written by a CPU-pinned background thread that owns all formatting, throttled-drop accounting, and scheduled directory rotation, so disk behavior can never hitch the producer.

## Requirements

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

### Requirement: Hot-path rate limiting

`FileLogger` SHALL support a configurable rate limit (maximum accepted records per time window), enforced per producer shard from lock-free state and the monotonic clock in O(1). A call exceeding the limit SHALL be dropped immediately without blocking and SHALL increment that shard's rate-limited drop counter; ring-full drops SHALL keep their own buffer-full counter. The two drop causes SHALL be counted separately and exposed through `dropped()`.

#### Scenario: Over-limit burst is throttled

- **WHEN** more than the configured maximum records arrive from one thread inside one window
- **THEN** the excess calls return immediately having enqueued nothing, the rate-limited counter grows, and neither the ring nor the file grows for them

#### Scenario: Within-limit traffic passes

- **WHEN** records arrive below the configured rate
- **THEN** every call is accepted and enqueued

#### Scenario: Throttle adds no lock or loop

- **WHEN** the throttle check executes on an accepted call
- **THEN** it performs only shard-local reads and monotonic-time comparisons — no mutex, no spin, no shared atomic RMW, no syscall beyond the record's own timestamping

### Requirement: Automatic dropped-record summary

Whenever records have been dropped (by throttling or ring overflow) and logging resumes in the next allowed window, `FileLogger` SHALL automatically emit a warning-level diagnostic line into the file reporting the exact counts dropped since the previous summary, distinguishing rate-limited from buffer-full drops. The summary consumes no rate-limit allowance of the following window's user traffic and adds no measurable latency to the call that triggers it.

#### Scenario: Drops are announced on resume

- **WHEN** 1,000 records from a thread exceed the throttle window, the window resets, and a new record arrives
- **THEN** the file contains a warning diagnostic naming the exact dropped count before or adjacent to the resumed record, and the counters reset for the next window

#### Scenario: No drops means no summary

- **WHEN** logging proceeds with zero drops
- **THEN** no diagnostic lines are emitted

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

### Requirement: File logger config exposes the poll ceiling

`ValidatedFileLoggerConfig` SHALL expose `worker_poll_interval_us` (default `1000`) naming the idle-sleep ceiling, clamped to `[50, 100000]` by the worker. The immutable value is built through its nested `Builder`, validated `from_json` or `make_validated_file_logger_config`; `FileLogger::initialize` accepts it directly, while the retained `initialize(const Settings&)` convenience validates internally through the factory. `file-logger-config` is registered (ADR 0113/0120).

#### Scenario: Config dump renders the ceiling

- **WHEN** `to_string()` is called on a `ValidatedFileLoggerConfig` with a non-default `worker_poll_interval_us`
- **THEN** the string contains the `worker_poll_interval_us` field and its value

### Requirement: Hitch-free scheduled directory rotation

`FileLogger` SHALL support scheduled rotation — Hourly, Daily, or a custom duration. At each boundary the background writer thread alone SHALL create the next target directory (pre-allocated path buffers), open the new file, and switch the active descriptor; producer threads SHALL observe no freeze, stall, or extra latency across any rotation, and no accepted record SHALL be lost at the switch.

#### Scenario: Rotation switches at the boundary

- **WHEN** an hourly schedule crosses into the next hour while records stream continuously
- **THEN** subsequent JSON lines appear in the new period's directory/file, and lines before the boundary remain complete in the old one

#### Scenario: Producers feel nothing at rotation

- **WHEN** producers run a latency benchmark across a rotation boundary
- **THEN** their enqueue latencies show no rotation-attributable spike (bounded by the normal full/empty behavior)

#### Scenario: Zero allocation during rotation

- **WHEN** a directory is created and the descriptor switched at runtime
- **THEN** the writer thread performs no heap allocation (fixed path/scratch buffers only)

### Requirement: Size-based file rotation

`FileLogger` SHALL support an optional maximum active-file size. When `max_file_size_bytes` is non-zero and the active file has reached that size, the background writer alone SHALL open the next numbered segment in the same period directory, write subsequent records there, and close the previous segment without losing or splitting an accepted record.

#### Scenario: Limit reached starts the next segment

- **WHEN** the active segment reaches `max_file_size_bytes` while records keep arriving
- **THEN** subsequent records are written to the next segment in the same directory, and every earlier segment ends with complete JSON lines

#### Scenario: Segment naming preserves the extension

- **WHEN** the configured file name is `app.jsonl` and a second segment is needed
- **THEN** the new file is named `app.1.jsonl`, the following one `app.2.jsonl`, and the first segment keeps the configured `app.jsonl` name

#### Scenario: Zero disables size-based rotation

- **WHEN** `max_file_size_bytes` is `0`
- **THEN** the logger writes a single file per period exactly as before and never creates numbered segments

#### Scenario: Pre-existing content counts toward the limit

- **WHEN** the logger opens a file that already contains data
- **THEN** the existing file size is read at open and counts toward the limit before the first new record is judged

#### Scenario: Producers observe no size-rotation hitch

- **WHEN** producers run a latency benchmark across a size-based segment switch
- **THEN** enqueue latencies show no segment-switch-attributable spike, and the switch performs no heap allocation

#### Scenario: Flush covers the active segment

- **WHEN** `flush()` returns OK after one or more size-based switches
- **THEN** the active segment has been drained and synced; previously closed segments remain complete and durable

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

### Requirement: Nanosecond UTC timestamps via calibrated clocks

`FileLogger` SHALL render the UTC ISO-8601 value from the UTC offset the time base publishes for that instant, and SHALL NOT sample the wall clock itself. When no calibration covers the record's instant the writer SHALL still emit `mono_ns` and mark the base as uncalibrated rather than inventing a UTC value. Conversion SHALL happen on the writer thread using `nexigen::chrono` formatting, without calling `CLOCK_REALTIME` on any path.

#### Scenario: File timestamps track wall time

- **WHEN** a record is written shortly after a known `CLOCK_REALTIME` reading and a calibrated base
- **THEN** its JSON timestamp differs from that wall reading only by the expected drain/format latency (sub-millisecond tolerance on an idle system)

#### Scenario: Order within file matches monotonic order

- **WHEN** consecutive records are drained
- **THEN** their `mono_ns` values are non-decreasing and their formatted timestamps are non-decreasing

#### Scenario: Uncalibrated instant is explicit

- **WHEN** the time base publishes no UTC calibration covering a record's instant
- **THEN** the line still carries `mono_ns` and `boot`, and no fabricated UTC value is emitted

#### Scenario: Sink does not sample the wall clock

- **WHEN** the writer formats a record in steady state
- **THEN** it performs no `CLOCK_REALTIME` read and no heap allocation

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

### Requirement: Rotation schedule vocabulary

`RotationSchedule` (`detail::Rotation_kind`) SHALL provide, in its namespace: `[[nodiscard]] constexpr std::string_view to_string(RotationSchedule) noexcept` naming each enumerator (`"none"`, `"hourly"`, `"daily"`, `"custom"`); `from_string` accepting those spellings; ADL `to_json`/`from_json` (from_json non-throwing under `JSON_NOEXCEPTION=1`, leaving the target unchanged on invalid input); and a `std::formatter` specialization delegating to `std::string_view`.

#### Scenario: Schedule round-trips through JSON

- **WHEN** each `RotationSchedule` enumerator passes through `to_json` then `from_json`
- **THEN** the JSON is the lowercase name string and the recovered value is the original enumerator

#### Scenario: Invalid schedule JSON is rejected silently

- **WHEN** `from_json` reads `{"kind": 7}` or `{"kind": "weekly"}` into a `RotationSchedule` pre-set to `Hourly`
- **THEN** the call returns normally and the value remains `Hourly`

#### Scenario: Schedule formats directly

- **WHEN** `std::format("rotate={}", RotationSchedule::Daily)` is evaluated
- **THEN** it yields `"rotate=daily"`

### Requirement: File logger vocabulary diagnostic strings

`ThrottleConfig`, `RotationConfig`, `ValidatedFileLoggerConfig`, `DroppedStats` SHALL each
provide cold-path `std::string to_string() const` (plus free `to_string(const T&)`)
rendering every field through `LoggerPolicyConfig`/`FileLogPolicy` (app/base/file
names, level, poll interval, size/retention/rotation, throttle, spam policy,
worker spec, drop totals). `ValidatedFileLoggerConfig`, declared in `file_logger.hpp`, SHALL
also provide non-throwing JSON round-trip and formatter coverage.

#### Scenario: Config dump is complete

- **WHEN** `to_string()` is called on a populated `ValidatedFileLoggerConfig`
- **THEN** the returned string contains the app name, base directory, file name, level name, maximum file size, throttle window, rotation schedule name, worker thread spec, anti-spam policy and worker poll interval

#### Scenario: Config thread spec round-trips

- **WHEN** a config with nested policy/file fields and a worker spec is serialized and parsed under `JSON_NOEXCEPTION=1`
- **THEN** the fields are recovered and `std::format("{}", config)` equals `to_string()`

#### Scenario: Drop snapshot renders

- **WHEN** `to_string()` is called on a `DroppedStats` with nonzero counters
- **THEN** the string names each cause and count

### Requirement: Runnable file logger example

The project SHALL provide an `ex_file_logger` executable that builds a complete `ValidatedFileLoggerConfig` through its nested `Builder` (application name, base directory `/tmp/nexigen-examples-logs`, file name, hourly rotation, a pinned worker CPU set, and an enabled throttle budget), initializes a `FileLogger`, logs through the variadic API, flushes, and exits 0.

#### Scenario: Configured JSONL file is produced

- **WHEN** the example logs accepted records and flushes successfully
- **THEN** a JSON-lines file exists under the configured base directory in the current hourly period directory and contains one complete JSON object per accepted record

#### Scenario: Configuration is inspectable

- **WHEN** the example renders `ValidatedFileLoggerConfig::to_string()`
- **THEN** the text names the application, base directory, file name, initial level, throttle policy, rotation schedule, and worker thread spec

#### Scenario: Affinity outcome is reported

- **WHEN** initialization starts the writer with the configured worker CPU set
- **THEN** the example reports the writer's effective mask or start failure code without hiding pinning problems

#### Scenario: UTF-8 messages survive the pipeline

- **WHEN** the example logs `logger.debug("Прямой вызов метода debug. Давление: {:.4f}", 0.0025);` and flushes
- **THEN** the file contains the rendered Cyrillic sentence with `0.0025` intact and valid JSON escaping

#### Scenario: Cold-path read-back verification

- **WHEN** the example has flushed and reopens the produced file
- **THEN** it verifies the expected records and message text are present, reports a mismatch on failure, and exits 0 only when verification succeeds

### Requirement: File configuration carries the anti-spam policy independently of the throttle

`ValidatedFileLoggerConfig::policy().spam_protection` SHALL carry `SpamProtectionConfig`
(default) independently of `throttle`. `FileLogger::initialize`
SHALL publish it before the writer starts; the throttle keeps its own window
and `dropped.rate_limited`, while suppression contributes
`suppressed_repeat_total` and `suppressed_rate_total`. Settings-driven
construction sets only `spam_protection`. Both fields participate in
diagnostics and non-throwing JSON.

#### Scenario: Default file config uses the default anti-spam policy

- **WHEN** a `ValidatedFileLoggerConfig` is default-built
- **THEN** `policy.spam_protection` equals a default `SpamProtectionConfig` and
  `throttle.enabled` is false

#### Scenario: File logger applies the configured policy

- **WHEN** a file logger is initialized with repeat suppression enabled and the
  same message is logged repeatedly
- **THEN** only the first record occupies a ring slot and the suppressed total
  advances

#### Scenario: Anti-spam and throttle stay independent

- **WHEN** a file config enables both policies and traffic exceeds each limit
- **THEN** each policy rejects through its own path and only its own counters
  advance

#### Scenario: File config diagnostics include anti-spam fields

- **WHEN** `to_string()` is called on a populated `ValidatedFileLoggerConfig`
- **THEN** the text names the anti-spam fields and `std::format("{}", cfg)`
  equals `to_string()`

#### Scenario: File config JSON round-trips the policy

- **WHEN** a `ValidatedFileLoggerConfig` with a non-default anti-spam policy passes
  through `to_json` then `from_json` under `JSON_NOEXCEPTION=1`
- **THEN** every policy field is recovered without throwing

### Requirement: Default file config matches the shared size default

A default-built `ValidatedFileLoggerConfig` SHALL request
`file.max_file_size_bytes == 104857600`, matching `LoggerOptions`. An explicit `0`
SHALL remain the unlimited-size request.

#### Scenario: Default config requests 100 MiB

- **WHEN** a `ValidatedFileLoggerConfig` is default-built
- **THEN** `file.max_file_size_bytes` is `104857600` and `to_string()` reports that
  value

#### Scenario: Explicit zero remains unlimited

- **WHEN** `file.max_file_size_bytes` is explicitly set to `0`
- **THEN** size-based segmentation stays disabled for that logger

### Requirement: File writer placement uses the canonical worker spec

`ValidatedFileLoggerConfig` SHALL expose only `worker_thread()` for placement alongside `policy()` and `file()` accessors configured through its nested `Builder`, with no `background_cpus`. The writer applies the canonical spec before opening and draining: CPU-only expresses the pool, empty inherits. Invalid specs fail with `InvalidArgument`; `Required` failures stop startup, while `BestEffort` failures stay visible and the writer continues.

#### Scenario: Pinned writer reports the configured mask

- **WHEN** a logger is configured with a valid CPU-only `worker_thread` spec
- **THEN** the writer applies it before its first file write and its startup report records the result

#### Scenario: CPU above 63 is supported

- **WHEN** the canonical `worker_thread` CPU set contains a permitted CPU above 63
- **THEN** that CPU is applied without conversion to a uint64 mask

#### Scenario: Best-effort failure remains non-fatal and visible

- **WHEN** a requested affinity or worker attribute operation is rejected in `BestEffort` mode
- **THEN** `writer_start_code()`/the thread report exposes the failure and the writer continues draining with inherited placement

#### Scenario: No scheduler request is made

- **WHEN** a CPU-only `worker_thread` spec requests affinity with no scheduler fields
- **THEN** the writer keeps the time-sharing scheduler and its inherited priority

#### Scenario: Unpinned configuration is valid

- **WHEN** no worker thread spec is configured
- **THEN** the logger starts with inherited affinity and no pinning call is required to succeed

#### Scenario: Worker spec applies requested attributes

- **WHEN** `ValidatedFileLoggerConfig` carries a valid `worker_thread` with name, CPUs, policy/priority and mode
- **THEN** the writer applies them before opening the sink and before its drain loop, with record, rotation, and JSON format semantics unchanged

#### Scenario: Worker spec CPU fallback and override

- **WHEN** legacy JSON supplies `background_cpus` while `worker_thread` omits CPUs, or both request CPUs
- **THEN** `from_json` maps the legacy pool into `worker_thread`; explicit `worker_thread` CPUs override the legacy pool and canonical `to_json` emits only `worker_thread`

#### Scenario: Invalid or required worker spec fails startup

- **WHEN** `worker_thread` is malformed or a `Required` attribute application fails during initialization
- **THEN** initialization returns an error before the writer enters its drain loop and no records are accepted

### Requirement: Logging files carry no background placement

The removed `worker_thread` settings object and the legacy file-logger affinity
inputs (`core_mask`, `flush_cpu_affinity`, `NEXIGEN_LOG_CPU_AFFINITY`) SHALL NOT
pin the file writer.

#### Scenario: Legacy affinity is ignored by the file writer

- **WHEN** `NEXIGEN_LOG_CPU_AFFINITY=0,2` is set
- **THEN** the library `FileLogger` writer starts with inherited placement and issues no pinning request

#### Scenario: Worker thread settings object is ignored

- **WHEN** a settings file still supplies a `worker_thread` object with CPUs
- **THEN** the file writer keeps inherited placement and the object pins nothing

#### Scenario: Background pool pins the file writer

- **WHEN** the application configures a CPU-only `worker_thread` spec with an explicit CPU list
- **THEN** the library `FileLogger` writer applies that CPU set

### Requirement: Bounded file retention configuration

`ValidatedFileLoggerConfig::file()` (`FileLogPolicy`) SHALL carry `std::uint32_t max_files` (default `0`) and `std::uint64_t max_total_bytes` (default `0`), where `0` disables each limit and the limits include the active file. Both fields SHALL participate in `to_string()`, free `to_string`, `std::formatter`, and non-throwing JSON; malformed values reject the whole document unchanged.

#### Scenario: Defaults disable retention

- **WHEN** a `ValidatedFileLoggerConfig` is default-built
- **THEN** `file.max_files == 0` and `file.max_total_bytes == 0`, retention is disabled, and both values appear in `to_string()`/formatter output

#### Scenario: Retention config round-trips

- **WHEN** a `ValidatedFileLoggerConfig` with non-zero `file().max_files` and `file().max_total_bytes` plus a worker spec passes through `to_json` then `from_json` under `JSON_NOEXCEPTION=1`
- **THEN** both limits and every worker field are recovered without throwing and `std::format("{}", config) == config.to_string()`

#### Scenario: Malformed retention values reject the config

- **WHEN** `max_files` or `max_total_bytes` has a wrong type, negative value, or out-of-range value
- **THEN** `from_json` leaves the whole target config unchanged and applies no sibling field

### Requirement: Bounded file retention deletes oldest log files

`FileSink` SHALL enforce retention on its writer thread at `start()` and after a rotated file or period closes. It SHALL delete the oldest closed regular files matching the configured file-name/segment pattern (recognized period directories for scheduled rotation) until `max_files` and `max_total_bytes` hold or only the active file remains; the active file SHALL never be deleted, and foreign files, directories, and symlinks SHALL be ignored.

#### Scenario: Startup prunes stale files

- **WHEN** a logger starts with pre-existing matching files exceeding `max_files` or `max_total_bytes`
- **THEN** the oldest closed matching files are removed before steady state and the active file remains available

#### Scenario: Size rotation triggers oldest-first pruning

- **WHEN** repeated size-based segment rotation exceeds `max_files` or `max_total_bytes`
- **THEN** the oldest closed segment matching the configured file-name pattern is removed on the writer thread and the newly active segment is never deleted

#### Scenario: Scheduled rotation prunes across period directories

- **WHEN** a logger with scheduled rotation moves to a new period directory and retention caps are exceeded
- **THEN** the oldest closed matching files across recognized period directories are removed while unrecognized directories remain untouched

#### Scenario: Active file alone over cap is kept

- **WHEN** the active file by itself exceeds `max_total_bytes` or `max_files` would remove it
- **THEN** the active file is kept and pruning re-runs after the next rotation closes it

#### Scenario: Foreign files and symlinks are untouched

- **WHEN** the log directory contains unrelated files, similar-prefix names, subdirectories, or symlinks
- **THEN** retention removes none of them and only deletes exact logger-owned segment names

### Requirement: Retention pruning is writer-thread safe and reported

Retention pruning SHALL use fixed buffers without explicit heap allocation, SHALL never run on producer threads, and SHALL treat scan/deletion errors as non-fatal while latching `pending_write_error_` so the next `flush()` returns `ErrorCode::SystemError` without losing records. When both limits are `0`, pruning SHALL be a no-op.

#### Scenario: Zero limits preserve legacy behavior

- **WHEN** both `max_files` and `max_total_bytes` are `0`
- **THEN** no retention scan or deletion occurs and rotation/output behavior is unchanged

#### Scenario: Retention errors latch on next flush

- **WHEN** a matching closed file cannot be removed because the scan or unlink fails
- **THEN** the writer keeps running without losing records and the next `flush()` returns `ErrorCode::SystemError`

#### Scenario: Producers observe no retention work

- **WHEN** retention prunes files after a rotation while producers keep logging
- **THEN** producer enqueue calls perform no retention scan/allocation and show no retention-attributable stall
