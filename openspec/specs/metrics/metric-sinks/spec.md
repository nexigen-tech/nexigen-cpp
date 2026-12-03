# metrics/metric-sinks Specification

## Purpose

Defines the sink contract the provider harvests into, plus the null, console, JSON-file, and composite sink implementations that turn metric batches into diagnostics without virtual dispatch or hot-path allocation.

## Requirements

### Requirement: Metric sink concept

`nexigen::metrics::concepts::MetricSink` SHALL be a C++23 concept satisfied only by types satisfying `core::concepts::Sink<T, MetricBatchSnapshot>`: `on_event(const MetricBatchSnapshot&) noexcept -> core::Status` and `flush() noexcept -> core::Status`, with no virtual functions required.

#### Scenario: Conforming sinks satisfy the concept

- **WHEN** `concepts::MetricSink<T>` is evaluated for `NullMetricSink`, `ConsoleMetricSink`, `JsonFileMetricSink`, and a `CompositeMetricSink` over them
- **THEN** it is `true` in a constant expression

#### Scenario: Missing or wrong member rejects the concept

- **WHEN** a type lacks `on_event`, lacks `flush`, or returns a non-`core::Status` type from either
- **THEN** `concepts::MetricSink<T>` is `false`

#### Scenario: Sink callbacks are allocation-free

- **WHEN** any sink processes a batch under an armed allocation arena
- **THEN** no `operator new`, `delete`, `malloc`, `free`, or dynamic container growth occurs

#### Scenario: Old delivery name is rejected

- **WHEN** a type still exposes `on_batch`
- **THEN** `concepts::MetricSink<T>` is `false`

### Requirement: Null metric sink

`NullMetricSink` SHALL accept every batch and complete with success without reading metric fields, writing output, allocating, or performing system calls, and its `flush()` SHALL return success.

#### Scenario: Null sink is a true no-op

- **WHEN** a provider bound to `NullMetricSink` harvests a non-empty batch
- **THEN** `on_batch` returns success, no bytes are written, and no allocation is observed

#### Scenario: Null sink flush succeeds

- **WHEN** `NullMetricSink::flush()` is called
- **THEN** it returns a successful `core::Status`

#### Scenario: Null sink diagnostics contract

- **WHEN** `to_string()`, the free `to_string`, and `std::format` are applied to a `NullMetricSink`
- **THEN** the member and free results are equal non-empty strings, the formatter renders the same text, and its `to_json`/`from_json` round-trip under `JSON_NOEXCEPTION=1`

### Requirement: Console metric sink

`ConsoleMetricSink` SHALL render each batch as human-readable lines and emit them through raw `::write` to a configured file descriptor (stdout by default), without iostreams or heap allocation. Partial writes and `EINTR` SHALL be retried, and an unrecoverable write error SHALL be returned as `core::ErrorCode::SystemError`.

#### Scenario: Batch is rendered and written

- **WHEN** a batch containing multiple records is passed to a console sink writing to a pipe or temporary file descriptor
- **THEN** the output contains each metric name and its scalar values in readable form, and `on_batch` returns success

#### Scenario: Write failures surface

- **WHEN** the configured descriptor is closed or returns an unrecoverable error
- **THEN** `on_batch` returns `core::ErrorCode::SystemError` and does not abort

#### Scenario: Console sink flush succeeds

- **WHEN** `flush()` is called on a console sink
- **THEN** it returns success after any pending bytes have been written

#### Scenario: Console sink diagnostics contract

- **WHEN** `to_string()`, the free `to_string`, and `std::format` are applied to a `ConsoleMetricSink`
- **THEN** the rendering includes the destination descriptor, the member and free results agree, and its `to_json`/`from_json` round-trip the descriptor under `JSON_NOEXCEPTION=1`

### Requirement: JSON-lines file sink

`JsonFileMetricSink` SHALL be constructed from a configuration carrying a file path and append flag, open the file during initialization, and write one JSON object per batch per line carrying the canonical monotonic instant, the boot token, and a UTC ISO-8601 timestamp derived from the time base. Each line SHALL be valid JSON written with raw `::write`; `flush()` SHALL push pending data to the file and report I/O failures as `core::Status`. Scratch overflow is pinned by its own scenario as a counted, whole-batch discard.

#### Scenario: Batch becomes one JSON line

- **WHEN** a batch is written to a temporary file and read back line by line
- **THEN** the file contains exactly one parseable JSON object for that batch, it carries `timestamp` in the `YYYY-MM-DDTHH:MM:SS.nnnnnnnnnZ` shape, numeric `mono_ns`, a 16-character `boot` token, and a record array matching the batch contents

#### Scenario: Monotonic instant is the source of truth

- **WHEN** the same batch's `timestamp` and `mono_ns` are compared after a UTC calibration change
- **THEN** `mono_ns` is unchanged and `timestamp` is the derived value for that instant

#### Scenario: Legacy lines remain readable

- **WHEN** a reader parses a line that has no `mono_ns` or `boot` field
- **THEN** it treats the line as the legacy format and relies on `timestamp` alone

#### Scenario: JSON strings are escaped

- **WHEN** a metric or meter name contains quotes, backslashes, or control characters
- **THEN** the emitted line remains valid JSON and parses back to the original name

#### Scenario: State records serialize their value

- **WHEN** a batch contains a state record
- **THEN** the emitted record carries `"kind":"State"` and a `"value"` string equal to the recorded state, not a histogram payload

#### Scenario: Multiple batches append

- **WHEN** several batches are written to an append-mode sink
- **THEN** the file contains one line per batch in delivery order, and a fresh process can parse every line independently

#### Scenario: Open and write failures surface

- **WHEN** the path cannot be opened, or a write fails because the descriptor is closed
- **THEN** construction or `on_batch` reports the failure through `core::Status`, and no partial invalid JSON line is reported as success

#### Scenario: Flush persists pending data

- **WHEN** `flush()` is called after batches were written and the file is subsequently read
- **THEN** every delivered line is present in the file, and an I/O failure during flush returns `core::ErrorCode::SystemError`

#### Scenario: Scratch overflow discards the batch and counts it

- **WHEN** a batch's rendering exceeds the sink's fixed scratch so the writer's `ok()` goes false
- **THEN** no partial bytes are written, `on_batch` reports `core::ErrorCode::BufferFull`, and the sink's discarded-batch counter (visible through `to_string()`) is incremented by exactly one per discarded batch

### Requirement: JSON-file records carry the complete metric payload

Every record written by `JsonFileMetricSink` SHALL carry the complete payload of its `MetricRecord`: identity, kind, concurrency, access, reset, and the kind-specific fields. Existing field names SHALL remain stable; new fields are additive. Histogram records SHALL include the bucket edges, bucket counts, zero count, ignored samples, and both configured and effective scale. Statistics records SHALL include ignored and dropped samples. A double gauge value SHALL be written with a decimal point so its `int`/`double` type survives a JSON parse.

#### Scenario: Histogram record is complete

- **WHEN** a batch containing an explicit or exponential histogram is written and parsed back
- **THEN** the record carries its bucket edges and counts, zero count, ignored samples, concurrency, and both scales, and the histogram can be reconstructed from them

#### Scenario: Statistics record is complete

- **WHEN** a batch containing a statistics instrument is written and parsed back
- **THEN** the record carries count, min, max, mean, std, ignored samples, dropped samples, and the policy classification

#### Scenario: Scalar and state records stay compatible

- **WHEN** a batch containing counter, gauge, or state records is written and parsed back
- **THEN** each record carries its value and concurrency alongside the existing fields, and older readers that ignore the added fields still parse the line

#### Scenario: Added fields survive a JSON parse

- **WHEN** every record kind is serialized through the sink and the line is parsed as JSON
- **THEN** every added field is present with the batch value and type: numeric fields are numbers and bucket arrays are arrays of the expected length

#### Scenario: Double gauge preserves its type

- **WHEN** a batch contains a double gauge whose value is a whole number (for example `5.0`)
- **THEN** the record writes that value with a decimal point, so a JSON parse reads it as a float, not an integer

### Requirement: Sink records round-trip through the flat reader

A flat-schema reader, `from_json_sink_record`, SHALL parse a `JsonFileMetricSink` record back into a `MetricRecord`, recovering the identity, the policy classification, and the kind-specific payload. A gauge `value` SHALL be read as `gauge_int` when the JSON number is an integer and as `gauge_double` otherwise, restoring `is_double`.

#### Scenario: Sink record round-trips

- **WHEN** a sink record is parsed with `from_json_sink_record`
- **THEN** the resulting `MetricRecord` matches the original record, including `is_double` for a whole-number double gauge

### Requirement: Metric batches carry the application name

`JsonFileMetricSink` SHALL emit an `"app"` field in every batch JSON line, carrying the application name the sink was configured with. The field SHALL be written once per line alongside `"timestamp"` and `"records"`, escaped as JSON, and rendered from a fixed buffer copied at construction (no per-batch allocation).

#### Scenario: Batch line carries the app field

- **WHEN** a batch is written to a temporary file and read back line by line
- **THEN** each line parses to an object whose `"app"` field equals the configured application name

#### Scenario: Empty app name is omitted or empty

- **WHEN** the sink is configured with an empty application name
- **THEN** the line still parses, with either no `"app"` field or an empty `"app"` value, and no identity is imposed

### Requirement: File sink configuration serialization

`JsonFileMetricSink_config` SHALL implement `to_string() const` plus a free `to_string(const T&)`, non-throwing `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, and a `std::formatter` specialization. It SHALL carry the sink path, append flag, and application name. Sink classes themselves SHALL render diagnostics but SHALL NOT be deserializable, because rebinding a sink performs I/O at construction.

#### Scenario: File sink configuration round-trip

- **WHEN** a `JsonFileMetricSink_config` with a path, append flag, and application name is serialized and parsed back
- **THEN** the path, append flag, and application name survive the round-trip under `JSON_NOEXCEPTION=1`

#### Scenario: File sink configuration diagnostics

- **WHEN** `to_string()`, the free `to_string`, and `std::format` are applied to a `JsonFileMetricSink_config`
- **THEN** the member and free results are equal and non-empty, and the formatter renders the same text

#### Scenario: Rebinding is construction, not deserialization

- **WHEN** a translation unit attempts `from_json` into a `JsonFileMetricSink`
- **THEN** compilation fails because no overload exists

### Requirement: Composite metric sink fan-out

`CompositeMetricSink<Sinks...>` SHALL own a `std::tuple<Sinks...>`, forward every batch to every member without short-circuiting on failure, and provide `get<Index>()` and `get<SinkType>()` accessors guarded so absent types and out-of-range indices fail at compile time. `flush()` SHALL flush every member and return the first non-success status.

#### Scenario: Every sink receives every batch

- **WHEN** a composite of three recording sinks receives one batch
- **THEN** all three members observe that same batch exactly once

#### Scenario: One failing sink does not starve the rest

- **WHEN** the first member returns an error from `on_batch`
- **THEN** the remaining members still receive the batch, and the composite returns the first error

#### Scenario: Typed and indexed access

- **WHEN** `get<0>()` and `get<ConsoleMetricSink>()` are called on a composite containing that sink
- **THEN** both return a reference to the same member, and an absent type or out-of-range index fails to compile

#### Scenario: Composite flush aggregates

- **WHEN** `flush()` is called and one member fails
- **THEN** every member is flushed, the first failure is returned, and a fully successful flush returns success

#### Scenario: Composite diagnostics contract

- **WHEN** `to_string()`, the free `to_string`, and `std::format` are applied to a composite sink
- **THEN** the rendering names its member count, the member and free results agree, `to_json` emits that description, and `from_json` fails at compile time for the variadic type
