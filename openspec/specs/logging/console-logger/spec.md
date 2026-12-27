# logging/console-logger Specification

## Purpose

Provides an asynchronous console sink: accepted records are handed to a bounded wait-free queue by the producer thread and printed by a dedicated background writer thread, so terminal speed or tty backpressure can never stall the real-time hot path. Validated logger configs and the registered `console-logger-config` schema are covered by `logging/validated-config` and ADR 0113.

## Requirements

### Requirement: Asynchronous wait-free console output

`ConsoleLogger` SHALL accept records through the shared hot-path pipeline (an array of per-thread `nexigen::runtime::SpscRingBuffer` shards of `LogRecord` plus a background `std::jthread` writer that renders deferred formats), SHALL satisfy `concepts::Logger`, and SHALL obey the wait-free enqueue, zero-allocation, and latency guarantees of the record pipeline. All shard storage and the line/scratch buffers are created during initialization; capacities are fixed for the logger's lifetime.

#### Scenario: Producer never waits on the console

- **WHEN** records are logged from several threads while the background writer is busy or paused (for example a slow tty)
- **THEN** each producer call still returns immediately (drops are counted in `dropped()`), and no thread blocks

#### Scenario: Records reach the console in FIFO order

- **WHEN** a series of records from one thread is accepted and the logger is flushed
- **THEN** the writer emits one line per record in that thread's enqueued order, each terminated by a newline

### Requirement: Background writer uses the shared idle-backoff policy

`ConsoleLogger`'s background writer SHALL poll its shard rings, and when idle SHALL apply `nexigen::runtime::WorkerTuning`: a short spin budget, then a sleep that doubles from 100 µs up to the configured ceiling, with its timer slack widened to half the ceiling. Producers SHALL never wait on this, and `flush()` still completes within the poll ceiling.

#### Scenario: Idle console writer wake-ups are bounded by the ceiling

- **WHEN** a `ConsoleLogger` runs idle with the default ceiling
- **THEN** its writer thread performs on the order of one wake-up per ceiling interval (≈1 ms), not one per 200 µs

### Requirement: Console logger config exposes the poll ceiling

`ValidatedConsoleLoggerConfig` SHALL carry `worker_poll_interval_us` (default `1000`) naming the ceiling of the writer's idle sleep, clamped to `[50, 100000]` by the worker.

#### Scenario: Config dump renders the ceiling

- **WHEN** `to_string()` is called on a `ValidatedConsoleLoggerConfig` with a non-default `worker_poll_interval_us`
- **THEN** the string contains the `worker_poll_interval_us` field and its value

### Requirement: Stream routing by severity

`ConsoleLogger` SHALL write records of level `Verbose`, `Debug`, and `Info` to standard output and records of level `Warning`, `Error`, and `Fatal` to standard error.

#### Scenario: Ordinary messages go to stdout

- **WHEN** an `Info` record is drained
- **THEN** its line appears on standard output and not on standard error

#### Scenario: Problems go to stderr

- **WHEN** a `Warning` (or `Error`/`Fatal`) record is drained
- **THEN** its line appears on standard error and not on standard output

### Requirement: Console line content

Each console line SHALL contain the record's timestamp, lowercase severity name, source location (file name and line), function name, and the message rendered by the record's deferred formatting callback on the writer thread, so the line is self-descriptive, and SHALL be produced without heap allocation on the writer thread.

#### Scenario: Line is self-descriptive

- **WHEN** a record from `app.cpp:42` in `drive()` with level `Info` and call `info("ready in {} ms", 7)` is drained
- **THEN** the printed line includes the timestamp, `info`, `app.cpp:42`, `drive()`, and `ready in 7 ms`

#### Scenario: Enum and float arguments render in the line

- **WHEN** `logger.debug("Прямой вызов метода debug. Давление: {:.4f}", 0.0025);` is drained to the console at `Debug` level
- **THEN** the line's message text shows the Cyrillic sentence with `0.0025`, and formatting happened entirely on the writer thread

### Requirement: Flush drains asynchronously-accepted records

`ConsoleLogger::flush()` SHALL wait until every record accepted before the barrier is
written and both streams synchronized before returning OK; it SHALL NOT wait for later
records. `flush` is a control-plane call outside the never-block hot-path guarantee. A
write failure since the previous `flush()` SHALL make this call return and clear
`ErrorCode::SystemError`; closed stdout/stderr SHALL NOT terminate the process.
Concurrent callers SHALL each receive their own status.

#### Scenario: Flush returns after the last record is visible

- **WHEN** records are enqueued and `flush()` is called
- **THEN** every previously accepted record has been written to its stream when `flush` returns

#### Scenario: Flush on an idle logger succeeds immediately

- **WHEN** `flush()` is called with an empty ring
- **THEN** it returns OK without error

#### Scenario: Destruction does not lose accepted records

- **WHEN** a `ConsoleLogger` is destroyed with records still pending
- **THEN** the worker drains what fits, joins, and no accepted-and-not-yet-written record is silently discarded without trace

#### Scenario: A write failure is reported by the next flush

- **WHEN** the console stream is closed and the worker's write fails
- **THEN** the next `flush()` returns `SystemError`, no record blocks the
  producer, and the process keeps running

#### Scenario: The failure report is cleared

- **WHEN** a `flush()` reported a write failure and no later write fails
- **THEN** the following `flush()` returns OK

#### Scenario: Continuous production does not extend the barrier

- **WHEN** a producer keeps enqueueing records while `flush()` is in progress
- **THEN** the records accepted before the barrier are written before the call
  returns, and records accepted afterwards remain for the next flush

### Requirement: Console logger diagnostic strings

`ConsoleLogger::Config` and `ConsoleLogger` SHALL each provide a cold-path `std::string to_string() const` (plus the matching free `to_string(const T&)`): the Config dump names its initial level, worker thread spec, and worker poll interval; the logger dump reports level, shard capacity, aggregated pending records, and drop totals as a third-thread snapshot. The config SHALL provide non-throwing JSON round-trip and formatter support for the thread spec.

#### Scenario: Config and logger render

- **WHEN** `to_string()` is called on a `ConsoleLogger::Config` at `Debug` and on its running logger
- **THEN** the Config string names `debug`, the worker spec, and any non-default poll interval, and the logger string names the level, capacity, pending, and dropped counters

#### Scenario: Config JSON and formatter preserve the worker spec

- **WHEN** a config with a named worker on a CPU above 63 is serialized and parsed under `JSON_NOEXCEPTION=1`
- **THEN** the worker spec round-trips and `std::format("{}", config)` equals the config's `to_string()`

### Requirement: Runnable console logger example

The project SHALL provide an `ex_console_logger` executable that initializes a default `ConsoleLogger`, logs from multiple `std::jthread` producers through the six variadic convenience methods, flushes, prints diagnostics, and exits 0.

#### Scenario: Multi-threaded console logging completes

- **WHEN** the example starts several worker threads that each log messages at every severity and then flushes
- **THEN** initialization and flush report success without using `.value()`, every accepted message is emitted by the writer, and the process exits 0

#### Scenario: Runtime level filtering is visible

- **WHEN** the example raises the threshold with `set_level()` and then logs below and at the new threshold
- **THEN** records below the threshold produce no line, records at or above it are printed, and the logger reports the new level

#### Scenario: Levels format directly

- **WHEN** the example formats a `LogLevel` value with `std::format` and logs it as an argument
- **THEN** the output contains the canonical lowercase severity name

#### Scenario: Console diagnostics render

- **WHEN** the example prints `dropped().to_string()` and the logger's `to_string()` after flushing
- **THEN** the text reports the drop counters and the logger's level, capacity, pending count, and drop totals

### Requirement: Console writer accepts a thread specification

`ValidatedConsoleLoggerConfig` SHALL expose nested `policy()` and `worker_thread()` accessors configured through its nested `Builder`, with no `background_cpus`. The spec applies before draining without changing routing, backoff or flush: empty inherits, CPU-only expresses the pool, `Required` prevents output, `BestEffort` reports and continues. Invalid specs fail with `InvalidArgument`; JSON/`to_string` include it and accept legacy `background_cpus` without explicit CPUs.

#### Scenario: Console writer applies valid attributes

- **WHEN** a console config supplies `worker_thread` with a name, CPUs, and FIFO/RR attributes
- **THEN** their application follows the common required/best-effort contract before the first console line

#### Scenario: Default console behavior is unchanged

- **WHEN** no worker thread spec is supplied
- **THEN** the console writer starts with inherited attributes and performs no new steady-state work

#### Scenario: Background pool fills missing CPUs

- **WHEN** legacy JSON supplies `background_cpus` while `worker_thread` requests name/mode without CPUs
- **THEN** `from_json` maps the legacy pool into `worker_thread`, and explicit `worker_thread` CPUs override the pool

#### Scenario: Required failure prevents console output

- **WHEN** a required worker attribute cannot be applied or the spec is invalid
- **THEN** console initialization fails and its writer does not enter the output loop

#### Scenario: Console config serializes the worker spec

- **WHEN** a `ValidatedConsoleLoggerConfig` with `worker_thread` passes through JSON and `to_string()`/formatter under `JSON_NOEXCEPTION=1`
- **THEN** every worker field round-trips and formatter output equals `to_string()`

### Requirement: Console configuration carries the anti-spam policy

`ValidatedConsoleLoggerConfig::policy()` (`LoggerPolicyConfig`) SHALL carry `spam_protection`
(default `SpamProtectionConfig`) alongside the level and worker poll settings.
`ConsoleLogger::initialize` SHALL publish that policy to the producer before the
writer starts, so repeat suppression, the token bucket, and the bypass level
take effect for console output. The field SHALL participate in `to_string()`,
`std::formatter`, and non-throwing `nlohmann::json` serialization.

#### Scenario: Default console config uses the default anti-spam policy

- **WHEN** a `ValidatedConsoleLoggerConfig` is default-built
- **THEN** `policy.spam_protection` equals a default `SpamProtectionConfig`

#### Scenario: Console logger applies the configured policy

- **WHEN** a console logger is initialized with repeat suppression enabled and
  the same message is logged repeatedly
- **THEN** only the first record reaches the console and the suppressed total
  advances

#### Scenario: Console config diagnostics include anti-spam fields

- **WHEN** `to_string()` is called on a populated `ValidatedConsoleLoggerConfig`
- **THEN** the text names the anti-spam fields and `std::format("{}", cfg)`
  equals `to_string()`

#### Scenario: Console config JSON round-trips the policy

- **WHEN** a `ValidatedConsoleLoggerConfig` with a non-default anti-spam policy passes
  through `to_json` then `from_json` under `JSON_NOEXCEPTION=1`
- **THEN** every policy field is recovered without throwing

### Requirement: Console truncation is counted and reported

When the rendered message or assembled line fills the fixed console buffers,
`ConsoleSink` SHALL write the truncated line, increment its skipped-record count,
and latch the loss so the next `flush()` returns `ErrorCode::SystemError` and
clears the report. The writer SHALL NOT allocate.

#### Scenario: Long message is written truncated and reported once

- **WHEN** a record's rendered message exceeds the console message scratch and a
  flush barrier follows
- **THEN** the truncated line is written, `skipped_records()` grew by one, the
  next `flush()` returns `SystemError`, and the following flush returns OK

#### Scenario: Long line is counted without blocking the producer

- **WHEN** the assembled line fills the console line buffer while producers keep
  logging
- **THEN** producers never block, `skipped_records()` grows, and the loss is
  reported by the next flush

### Requirement: Console truncation preserves UTF-8 boundaries

When a fixed console buffer truncates a rendered message or assembled line,
`ConsoleSink` SHALL cut at a UTF-8 code-point boundary, write the prefix, and
still count and report the loss. It SHALL NOT append a partial multi-byte
sequence.

#### Scenario: Cyrillic message is cut at a code-point boundary

- **WHEN** a long UTF-8 message fills the console message or line buffer
- **THEN** the written prefix ends at a complete code point, the skipped counter
  grows, and the next flush reports the loss

#### Scenario: Truncated metadata does not split a sequence

- **WHEN** a long file/function field fills the line buffer
- **THEN** the appended prefix ends at a complete code point and the truncation
  is counted once for the record
