# Spec Delta

## MODIFIED Requirements

### Requirement: JsonFileTraceSink JSONL output

`JsonFileTraceSink` SHALL write one JSON object per span per line with monotonic start/end instants, boot token, UTC ISO-8601 instants (`YYYY-MM-DDTHH:MM:SS.nnnnnnnnnZ`) from the time base, zero-padded 16-char hex ids, kind/status names, and key/value attributes; `flush()` SHALL sync the file and surface I/O failures as `SystemError`. Scratch overflow is a counted line discard. Consumers SHALL treat lines lacking `start_mono_ns`, `end_mono_ns` or `boot` as legacy and use their ISO timestamps.

#### Scenario: One parseable JSON object per span per line

- **WHEN** drained records are written and the file is read back line by line and each line parsed as JSON
- **THEN** every line parses to one object carrying the span's ids, parent id, kind, status, thread id, both ISO-8601 timestamps, numeric `start_mono_ns` and `end_mono_ns`, the `boot` token, duration, name, source location, and attributes, and each field round-trips to the original record

#### Scenario: Monotonic instants are the source of truth

- **WHEN** the same span's ISO timestamps and monotonic fields are compared after a UTC calibration change
- **THEN** `start_mono_ns` and `end_mono_ns` are unchanged and the ISO values are derived for those instants

#### Scenario: Legacy lines remain readable

- **WHEN** a consumer parses a line that has no `start_mono_ns`, `end_mono_ns`, or `boot` field
- **THEN** the absence marks the line as the legacy format and the consumer relies on the ISO timestamps alone

#### Scenario: Timestamps render in UTC ISO-8601 shape

- **WHEN** a line's start and end timestamp fields are inspected
- **THEN** each matches `YYYY-MM-DDTHH:MM:SS.nnnnnnnnnZ` with a `Z` suffix and the nine-digit nanosecond remainder

#### Scenario: Attribute values serialize by their packed type

- **WHEN** a record carrying integer, unsigned, double, boolean, and string attributes is written and parsed back
- **THEN** integers and unsigneds are JSON numbers, doubles preserve their value, booleans are JSON booleans, and strings are JSON strings with proper escaping of quotes, backslashes, and control characters

#### Scenario: Open and write failures are visible

- **WHEN** the sink is constructed with an unopenable path, or a write fails mid-stream
- **THEN** the failure surfaces through `start`/`on_span`/`flush` as `SystemError` without emitting an invalid JSON line

#### Scenario: Scratch overflow discards the line and counts it

- **WHEN** a span's rendering exceeds the sink's fixed scratch so the writer's `ok()` goes false
- **THEN** no partial bytes are written, the write reports `core::ErrorCode::BufferFull`, and the sink's discarded-line counter (visible through `to_string()`) is incremented by exactly one per discarded line
