# Spec Delta

## ADDED Requirements

### Requirement: Aggregation capacity is explicit

`MetricAggregator` SHALL bound the number of distinct `(app, meter name, metric name)` keys by its configured capacity. When the table is full, a frame for a new key SHALL be rejected and counted as overflow; it SHALL NOT overwrite the latest record of another key. Frames for an already-present key SHALL still update that key.

#### Scenario: New key is rejected when full

- **WHEN** the table holds exactly its capacity of distinct keys and a frame for a new key arrives
- **THEN** the existing keys keep their latest records, the new key is not inserted, and the overflow count grows by one

#### Scenario: Existing key still updates when full

- **WHEN** the table is full and a frame for an existing key arrives
- **THEN** that key's record is replaced and no overflow is counted

#### Scenario: Capacity is reported

- **WHEN** the aggregator is rendered for diagnostics after an overflow
- **THEN** its size never exceeds the capacity and the overflow count is visible
