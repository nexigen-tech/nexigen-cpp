# Spec Delta

## MODIFIED Requirements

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
