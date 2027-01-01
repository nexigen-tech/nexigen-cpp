# tracing/record-format Specification

## Purpose

Provides the cold-path JSON serialization bodies for all tracing value types: identifiers (`TraceId`, `SpanId`), `SpanContext`, `SpanAttribute`, `SpanRecord`, `ValidatedTracerProviderConfig`, and `DroppedStats`. Every allocating or nlohmann operation for the record model lives in this unit so that the hot headers remain allocation-free.


Validated construction configs and the registered standalone JSON dialects are specified by `tracing/config-api` (ADR 0116).

## Requirements

### Requirement: Identifier hex format is fixed and round-trips

`TraceId` and `SpanId` SHALL render as exactly 16 zero-padded lowercase hex characters. `from_json` SHALL accept 1..16 hex digits of any case and SHALL leave the value untouched on malformed or non-string input.

#### Scenario: Full 64-bit id renders padded

- **WHEN** a 64-bit id with value `0x1a2b3c` is formatted
- **THEN** the string is `"00000000001a2b3c"`

#### Scenario: Mixed-case hex parses

- **WHEN** the JSON string `"1A2b3C"` is parsed
- **THEN** the resulting id value is `0x1a2b3c`

#### Scenario: Non-string input leaves id unchanged

- **WHEN** `from_json` receives a number or null for an id
- **THEN** the destination id keeps its previous value and no exception is thrown

### Requirement: SpanContext JSON is non-throwing and partial-field safe

`SpanContext` SHALL serialize to a JSON object with `trace_id`, `span_id`, and `sampled` fields. `from_json` SHALL ignore missing or wrong-typed fields and leave the destination's other fields untouched.

#### Scenario: Missing sampled field is ignored

- **WHEN** a `SpanContext` JSON object omits `sampled`
- **THEN** the destination's `sampled` value is preserved

### Requirement: SpanAttribute deserialization is all-or-nothing

`SpanAttribute::from_json` SHALL reject the whole attribute if the key is missing or oversized, the type tag is unknown or not in the canonical case-sensitive vocabulary (`Int64`, `Uint64`, `Double`, `Bool`, `String`), or the value type does not match the tag. A rejected attribute SHALL leave the destination unchanged. A string value that exceeds the inline capacity SHALL be rejected and SHALL be counted through a process-wide diagnostic counter so the loss is visible.

#### Scenario: Int64 attribute round-trips

- **WHEN** a JSON object with `"key"="x"`, `"type"="Int64"`, `"value"=-7` is parsed
- **THEN** the attribute stores key `"x"`, type `Int64`, and value `-7` while a lowercase `"int64"` tag is rejected unchanged

#### Scenario: String longer than inline capacity is rejected whole

- **WHEN** the JSON `value` string exceeds `attribute_inline_text_capacity`
- **THEN** the destination `SpanAttribute` is unchanged and the diagnostic drop counter increments

### Requirement: SpanRecord deserialization delegates to substructure helpers

`SpanRecord::from_json` SHALL compose helpers for headers, name, location and attributes
that ignore missing/wrong-typed fields and never mutate their destination on malformed
input. Empty-key attributes SHALL round-trip and malformed elements SHALL be skipped
without mutation. Locations dropped by a full intern table SHALL count via a diagnostic
counter. Non-array or omitted `attributes` with declared `attribute_count` SHALL clear
slots while preserving `attribute_count`.

#### Scenario: Header helper parses timing fields

- **WHEN** `start_ns` and `end_ns` are present as unsigned numbers
- **THEN** the helper sets `start` and `end` timestamps and leaves other header fields untouched

#### Scenario: Location helper interns file and function strings

- **WHEN** `file` and `function` strings fit the intern table
- **THEN** stable process-static pointers are stored and remain valid for the process lifetime

#### Scenario: Location intern overflow is counted

- **WHEN** more than the intern table capacity of distinct `file`/`function` strings are deserialized
- **THEN** the overflowed locations are dropped and the diagnostic drop counter increments

#### Scenario: Attribute array helper clears stale slots when a reset is declared

- **WHEN** a reused record is deserialized from JSON that declares `attribute_count` without an `attributes` array, or supplies a non-array `attributes` field
- **THEN** the attribute slots are cleared and the declared `attribute_count` is preserved

#### Scenario: Attribute array helper respects the maximum

- **WHEN** the JSON array contains more than `MaxAttributes` elements
- **THEN** only the first `MaxAttributes` are stored and `attribute_count` is set accordingly

#### Scenario: Attribute array helper preserves an empty-key attribute

- **WHEN** a JSON attribute element has `"key"="", "type"="Int64", "value"=42`
- **THEN** the parsed attribute stores the empty key, type `Int64`, and value `42` instead of being dropped

#### Scenario: Attribute array helper skips malformed elements

- **WHEN** the JSON attribute array contains an element that does not parse cleanly (missing key, unknown type, or mismatched value type)
- **THEN** that element is skipped, the remaining valid attributes are stored in order, and `attribute_count` reflects only the valid ones

### Requirement: DroppedStats deserialization is non-throwing and partial-field safe

`DroppedStats::from_json` SHALL ignore missing or non-numeric fields and SHALL only update counters for valid unsigned numbers.

#### Scenario: Partial DroppedStats JSON is accepted

- **WHEN** only `rate_limited` and `buffer_full` are present
- **THEN** those counters are updated and `slot_exhausted` keeps its previous value

### Requirement: All deserialization is exception-free under `JSON_NOEXCEPTION=1`

Every `from_json` overload in this unit SHALL use `is_*` guards and pointer accessors rather than exceptions. A wrong shape SHALL be a silent no-op for the affected fields, not a runtime abort.

#### Scenario: Parsing runs under `-fno-exceptions`

- **WHEN** the unit is compiled with `JSON_NOEXCEPTION=1`
- **THEN** malformed JSON inputs do not throw and the binary links successfully

### Requirement: Serialization helpers do not change hot-path contracts

No function added or modified by this refactor SHALL be placed in a hot header or called from a producer/recording/drain path. The hot headers (`span_context.hpp`, `span_record.hpp`, `tracer_provider.hpp`) SHALL keep their current inline, allocation-free contracts.

#### Scenario: Tracer hot paths remain unchanged

- **WHEN** `start_span`, `set_attribute`, `set_status`, and `enqueue` run in the existing latency benchmarks
- **THEN** they do not include `record_format.cpp` machinery and their gate times are unchanged

### Requirement: Complexity of decomposed functions stays within the project target

Every function introduced or modified by this refactor SHALL have cyclomatic complexity ≤ 15 as measured by lizard. The overall average complexity for `src/tracing/record_format.cpp` SHALL not increase.

#### Scenario: Post-refactor lizard report

- **WHEN** lizard is run over `src/tracing/record_format.cpp`
- **THEN** no function in the file exceeds complexity 15

### Requirement: Validated tracer provider config reads the background pool safely

`ValidatedTracerProviderConfig::from_json` SHALL validate numeric fields against the generated schema and the builder bounds, SHALL read an optional `background_cpus` CPU array into the provider's background pool, and SHALL ignore the legacy `worker_thread` object and `core_mask` value. It SHALL leave unspecified fields at their current values and reject out-of-range values with `InvalidArgument`.

#### Scenario: Background CPU array sets the pool

- **WHEN** `background_cpus` is present as a valid CPU array
- **THEN** the parsed provider config carries that set and other fields keep their current values

#### Scenario: Legacy core_mask is ignored

- **WHEN** only `core_mask` is present as an unsigned number
- **THEN** the background pool stays unchanged instead of deriving CPUs from the mask

#### Scenario: Out-of-range poll interval is clamped

- **WHEN** `worker_poll_interval_us` exceeds `UINT32_MAX`
- **THEN** schema validation rejects the document with `InvalidArgument` before any clamping occurs, and values within the valid range are parsed normally
