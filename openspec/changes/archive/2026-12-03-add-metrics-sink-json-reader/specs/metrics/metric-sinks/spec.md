# Spec Delta

## MODIFIED Requirements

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

## ADDED Requirements

### Requirement: Sink records round-trip through the flat reader

A flat-schema reader, `from_json_sink_record`, SHALL parse a `JsonFileMetricSink` record back into a `MetricRecord`, recovering the identity, the policy classification, and the kind-specific payload. A gauge `value` SHALL be read as `gauge_int` when the JSON number is an integer and as `gauge_double` otherwise, restoring `is_double`.

#### Scenario: Sink record round-trips

- **WHEN** a sink record is parsed with `from_json_sink_record`
- **THEN** the resulting `MetricRecord` matches the original record, including `is_double` for a whole-number double gauge
