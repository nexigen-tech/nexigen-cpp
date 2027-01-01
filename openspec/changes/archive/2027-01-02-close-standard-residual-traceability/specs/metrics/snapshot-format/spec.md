# Spec Delta

## MODIFIED Requirements

### Requirement: Identity and scalar snapshots round-trip safely

`MetricIdentity::from_json` SHALL copy a string field only when it is non-empty and
at most `max_name_length` bytes; an empty or longer string SHALL be ignored and
leave the destination field unchanged. Missing or non-string fields SHALL also be
ignored. `ScalarValue::from_json` SHALL accept signed/unsigned integers and doubles
with type checks and SHALL update `is_double` only from a boolean field.

#### Scenario: MetricIdentity names are bounded

- **WHEN** a JSON `metric_name` string is `max_name_length` bytes (63), followed by a
  64-byte string
- **THEN** the exact-fit name is copied in full; the 64-byte string is rejected and
  the destination field keeps the previously copied name

#### Scenario: Scalar counter accepts signed and unsigned inputs

- **WHEN** `counter` is present as a positive signed integer or an unsigned integer
- **THEN** `ScalarValue.counter` is set to the magnitude
