# Spec Delta

## MODIFIED Requirements

### Requirement: JsonFileTraceSink JSONL output

`JsonFileTraceSink` SHALL write one complete JSON object per span per line with
canonical monotonic start/end instants, boot token, UTC ISO-8601 instants from the time
base (`YYYY-MM-DDTHH:MM:SS.nnnnnnnnnZ` from `nexigen::chrono`), zero-padded 16-character
hex identifiers, kind/status canonical names, and typed key/value attributes; `flush()`
SHALL synchronize the file, surfacing I/O failures as `SystemError`. Scratch overflow is
pinned by its own scenario as a counted whole-line discard.

#### Scenario: One parseable JSON object per span per line

- **WHEN** drained records are written and the file is read back line by line and each line parsed as JSON
- **THEN** every line parses to one object carrying the span's ids, parent id, kind, status, thread id, both ISO-8601 timestamps, numeric `start_mono_ns` and `end_mono_ns`, the `boot` token, duration, name, source location, and attributes, and each field round-trips to the original record

#### Scenario: Monotonic instants are the source of truth

- **WHEN** the same span's ISO timestamps and monotonic fields are compared after a UTC calibration change
- **THEN** `start_mono_ns` and `end_mono_ns` are unchanged and the ISO values are derived for those instants

#### Scenario: Legacy lines remain readable

- **WHEN** a reader parses a line that has no `start_mono_ns`, `end_mono_ns`, or `boot` field
- **THEN** it treats the line as the legacy format and relies on the ISO timestamps alone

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

### Requirement: JsonFileTraceSink rotation and rate limiting

`JsonFileTraceSink` SHALL support hourly/daily rotation: when the UTC window changes, it
closes the current file and opens the next named by configured path prefix plus UTC hour
or date. It SHALL support an output rate limit (max spans per window): excess spans are
not written and are counted, and a drop summary line with exact count is emitted at the
window boundary before further records. Only written spans SHALL consume budget; scratch
overflow or failed writes SHALL NOT consume a token.

#### Scenario: Rotation files are named by their UTC window

- **WHEN** spans are drained under the `Hourly` policy, and separately under the `Daily` policy
- **THEN** the active file's name embeds the current UTC hour (and date) for `Hourly`, and the current UTC date for `Daily`, and spans continue into a new file after the window changes

#### Scenario: Rotation can be disabled

- **WHEN** the rotation policy is `None`
- **THEN** all spans land in the single configured file for the sink's lifetime

#### Scenario: Rate limiting drops with an exact summary

- **WHEN** a burst exceeding the configured per-window budget is drained and the window then rolls over
- **THEN** only the budgeted spans are written as JSON lines, the excess is not written, and the file contains a drop summary line naming the exact dropped count before any subsequent window's records

#### Scenario: A failed write does not consume rate budget

- **WHEN** a span overflows the JSONL scratch and the next span fits the per-window budget
- **THEN** the overflowing span is discarded without consuming a token, the next span is written, and only a following span is rate-limited

#### Scenario: Unthrottled sinks write everything

- **WHEN** no rate limit is configured
- **THEN** every drained span lands in the file and no summary lines appear
