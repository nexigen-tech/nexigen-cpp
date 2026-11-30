# Spec Delta

## MODIFIED Requirements

### Requirement: Strict JSON record schema

Each file line SHALL be a single JSON object with exactly this schema and field order:

`{"timestamp":"<ISO-8601 UTC, nanoseconds>","mono_ns":<canonical nanoseconds>,"boot":"<boot token>","level":"<lowercase level>","app":"<configured app name>","thread_id":<int>,"message":"[<file basename>:<line>] (<function_name>) <rendered message>"}`

timestamp format `YYYY-MM-DDTHH:MM:SS.nnnnnnnnnZ`; `mono_ns` is the record's canonical `CLOCK_MONOTONIC_RAW` instant; `boot` is the boot token; `<rendered message>` produced by the record's deferred formatting callback on the writer thread into a pre-allocated buffer, without heap allocation.

A record whose complete line cannot be represented in the fixed scratch SHALL be counted and skipped without writing a partial line; the writer SHALL latch the loss and the next `flush()` SHALL report it as `ErrorCode::SystemError`.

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

`FileLogger::flush()` SHALL request the writer to drain the ring and `fsync` the active descriptor, waiting for completion before returning OK or an error status; as a control-plane call it sits outside the never-block guarantee that binds `log` and the convenience methods. A line skipped for scratch overflow, or a failed period-open or size-segment open since the previous `flush()`, SHALL make this `flush()` return `ErrorCode::SystemError`; that report SHALL clear the pending failure for the next call.

#### Scenario: Flushed data is durable

- **WHEN** records are enqueued and `flush()` returns OK
- **THEN** all previously accepted records are written to the file and synced

#### Scenario: Flush surfaces write failure

- **WHEN** the underlying file/device fails while draining after `flush()` was requested
- **THEN** `flush()` returns a failure `Status` carrying `ErrorCode::SystemError`

#### Scenario: Flush surfaces a skipped line

- **WHEN** a record was skipped because its JSON line exceeded the fixed scratch and no later failure occurs
- **THEN** the next `flush()` returns `ErrorCode::SystemError` and the following flush returns OK

#### Scenario: Flush surfaces a rotation open failure

- **WHEN** a period open or size-segment open fails while the previous descriptor remains usable
- **THEN** the line is still written to the live descriptor, the failure is latched, and the next `flush()` returns `ErrorCode::SystemError`
