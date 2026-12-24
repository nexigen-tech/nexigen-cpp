# recorder/session-tail Specification

## Purpose

Defines `nexigen::recorder::SessionTail`, a bounded live reader for `.nxrec` sessions with rotation discovery, CRC-32C validation, partial-tail handling, embedded-schema decoding, and explicit gap reporting, while keeping the offline `SessionReader` and converter unchanged.

## Requirements

### Requirement: Session tail types and bounds

`nexigen::recorder` SHALL expose `SessionTailConfig` (`max_records_per_poll` default 256, `max_bytes_per_poll` default 1 MiB, `decode_payloads`, `follow_rotations`), `TailGap` (segment, channel, offset, lost sequence/count, `GapReason`), `SessionTailStatus` (session id, segment, emitted record/gap/byte totals, last commit, pending bytes, closed/corrupt/unavailable flags), and `SessionTail`. All SHALL be cold-path values; config validation SHALL reject zero or unrepresentable bounds.

#### Scenario: Invalid tail configuration is rejected

- **WHEN** `SessionTailConfig` has zero records or zero bytes per poll, or an unrepresentable bound
- **THEN** validation fails with `InvalidArgument` before any file is opened

#### Scenario: Tail gap and status values are bounded and pinned

- **WHEN** `TailGap` and `SessionTailStatus` headers are compiled and populated
- **THEN** their fields are fixed-size, trivially copyable values with no unbounded storage, and the session id is stored in its bounded buffer

### Requirement: Live tail follows records, rotation, and partial tails

`SessionTail` SHALL open a recorded session, read `.nxrec` records incrementally, and discover rotated or added segments through the manifest and segment files. A record SHALL be exposed only after its full header and payload are present and validated; an incomplete tail header or payload SHALL remain pending without producing a record, error, or gap. Clean footers and session close SHALL mark the tail closed; a missing session or unreadable file SHALL be reported unavailable.

#### Scenario: Appended record is read on the next poll

- **WHEN** the writer appends one complete record after the tail reached the previous end of the active segment
- **THEN** the next tail poll returns that record once and advances past it

#### Scenario: Partial tail is withheld until complete

- **WHEN** the active segment ends in a partial record header or payload
- **THEN** the poll returns no record for that tail, retains the pending bytes, and returns the record after the remaining bytes are appended

#### Scenario: Rotation is discovered

- **WHEN** the writer rotates to a new segment while the tail is following the session
- **THEN** the tail finishes reading the closed segment and continues with the new segment in sequence without losing or duplicating records

#### Scenario: Closed or unavailable session is reported

- **WHEN** the session is cleanly closed, or its directory or segment cannot be read
- **THEN** the tail status reports closed or unavailable respectively without blocking or fabricating records

### Requirement: Tail validates CRCs and reports gaps explicitly

`SessionTail` SHALL verify header and payload CRC-32C of every complete record before exposing it. An invalid CRC, truncated/corrupt span, or missing rotated segment SHALL produce an explicit `TailGap` (or the stored `GapMarker`) without decoding or emitting invalid bytes. Stored `GapMarker` records SHALL be exposed in stream order. No synthetic record SHALL be produced for missing or corrupt data.

#### Scenario: Corrupt record becomes an explicit gap

- **WHEN** a complete record fails its header or payload CRC check
- **THEN** the tail does not expose its payload, reports a `TailGap` naming the segment, offset, and reason, and continues at the next recoverable segment boundary

#### Scenario: Stored gap markers preserve order

- **WHEN** a segment contains a `GapMarker` record between two valid records
- **THEN** the tail emits the first record, the gap with its stored reason and lost sequence/count, and the second record in that order

#### Scenario: Missing rotated segment reports a gap and resumes

- **WHEN** rotation skips a segment or a later segment is absent
- **THEN** the tail emits a gap for the missing span and resumes reading the next available valid segment with validated CRC

### Requirement: Tail decodes payloads from the embedded schema registry

`SessionTail` SHALL decode payloads using the session's embedded schema and channel declarations with the same built-in descriptors and self-contained decoding rules as the offline reader, including built-in log/metric/span frames and declared opaque schemas. An unknown or unsupported schema SHALL be reported as an explicit error naming the channel and schema id and SHALL NOT be guessed or silently decoded.

#### Scenario: Built-in frames decode without external schema

- **WHEN** the tail reads a `LogFrame`, `MetricFrame`, or `SpanFrame` record
- **THEN** it decodes the payload with the built-in descriptor and exposes the decoded fields

#### Scenario: Declared opaque schema decodes

- **WHEN** the tail reads a record whose channel references an embedded JSON schema declaration
- **THEN** the payload is exposed using that embedded declaration without reading producer files or an SDK

#### Scenario: Unknown schema is explicit

- **WHEN** a record references a schema id that is not embedded or has an unsupported encoding
- **THEN** the tail reports an error naming the channel and schema id and does not emit a fabricated decoded record

### Requirement: Tail read-through is bounded

`SessionTail` SHALL obey `SessionTailConfig` by reading at most `max_records_per_poll` complete records and `max_bytes_per_poll` bytes per poll, leaving excess data for later polls and keeping memory and per-poll work bounded regardless of session size.

#### Scenario: Per-poll record and byte bounds are enforced

- **WHEN** a session has more records available than `max_records_per_poll` or more bytes than `max_bytes_per_poll`
- **THEN** one poll exposes at most both configured bounds and the next poll resumes at the following unread record without skipping data

#### Scenario: Long session read-through stays bounded

- **WHEN** the tail reads through a multi-segment session larger than memory
- **THEN** memory use and per-poll work stay bounded by the configured limits and no whole-session buffer is created

### Requirement: Tail types provide diagnostics and JSON

`SessionTail`, `SessionTailConfig`, `TailGap`, and `SessionTailStatus` SHALL provide a cold-path `to_string() const` member plus free helper, a `std::formatter` specialization, and non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`; hostile JSON SHALL leave the destination unchanged.

#### Scenario: Tail types round-trip through diagnostics and JSON

- **WHEN** `SessionTailConfig`, `TailGap`, `SessionTailStatus`, and a `SessionTail` diagnostic pass through `to_string()`, `std::format("{}", ...)`, and `to_json`/`from_json`
- **THEN** all fields round-trip or render names and formatter output equals the member output

#### Scenario: Hostile tail JSON is ignored

- **WHEN** `from_json` receives a non-object or wrong-typed field for a tail configuration, gap, status, or tail diagnostic
- **THEN** the destination keeps its previous values and no exception escapes

### Requirement: Offline SessionReader remains separate and converter stays offline

`SessionReader` SHALL remain the offline on-demand reader over completed or closed sessions without live-follow or background behavior, and `nexigen-export` SHALL continue to use it without offering follow, watch, or live conversion. `SessionTail` SHALL NOT change the `.nxrec`/`.nxidx`/`.nxvid` format or `session.json` schema, and opening a tail SHALL NOT modify session files or producer state.

#### Scenario: Export stays offline on completed sessions

- **WHEN** `nexigen-export` converts or inspects a completed session after `SessionTail` is added
- **THEN** it uses `SessionReader`, produces the same output, and creates no background reader or watcher

#### Scenario: Converter still rejects live follow

- **WHEN** a user requests follow or live-tail conversion from the converter
- **THEN** the request is rejected and the converter does not invoke `SessionTail`

#### Scenario: Tail is read-only over the existing format

- **WHEN** `SessionTail` opens and follows an actively written session
- **THEN** the writer's files and manifest remain unchanged by the tail and the on-disk format version is unchanged
