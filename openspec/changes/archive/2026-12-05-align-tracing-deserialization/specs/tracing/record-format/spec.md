# Spec Delta

## MODIFIED Requirements

### Requirement: SpanRecord deserialization delegates to substructure helpers

`SpanRecord::from_json` SHALL be composed of helpers that deserialize logical substructures: header fields (`trace_id`, `span_id`, `parent_span_id`, `kind`, `status`, `flags`, `attribute_count`, `thread_id`, `start_ns`, `end_ns`), name, location fields (`file`, `function`, `line`, `column`), and the attribute array. Each helper SHALL ignore missing or wrong-typed fields and SHALL not mutate the destination on malformed input for its own fields. A valid attribute with an empty key SHALL round-trip, and a malformed attribute element SHALL be skipped without mutating the destination. A location string that cannot be interned because the intern table is full SHALL be dropped and SHALL be counted through a process-wide diagnostic counter. When the `attributes` field is a non-array, or the `attributes` array is omitted while `attribute_count` is declared, the attribute slots SHALL be cleared while the declared `attribute_count` is preserved.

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
