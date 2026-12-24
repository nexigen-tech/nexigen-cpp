# Spec Delta

## ADDED Requirements

### Requirement: Labelled, gap-aware snapshot serialization

`MetricIdentity`, `MetricRecord`, `MetricBatchSnapshot`, and `StatisticsSnapshot` JSON SHALL serialize and parse bounded labels, validity/gap fields, and `last_value` without throwing under `JSON_NOEXCEPTION=1`; hostile or wrong-typed fields SHALL leave destination values unchanged. `MetricRecord` payload selection SHALL recognize `ObservableCounter` and carry its scalar representation.

#### Scenario: Record JSON carries labels and gap metadata

- **WHEN** a `MetricRecord` with labels and a gap validity/reason/bounds/lost count is serialized and parsed back
- **THEN** all labels and gap fields round-trip with the record identity and active payload

#### Scenario: ObservableCounter record parses its scalar

- **WHEN** `MetricRecord` JSON has `kind = ObservableCounter` with integer or double scalar
- **THEN** parsing restores the matching scalar representation and `value()` returns it without touching other payload members

#### Scenario: Statistics last value and hostile input stay safe

- **WHEN** `StatisticsSnapshot` with `last_value` is round-tripped or receives malformed/wrong-typed JSON
- **THEN** valid data preserves `last_value` and hostile input leaves the destination unchanged without throwing
