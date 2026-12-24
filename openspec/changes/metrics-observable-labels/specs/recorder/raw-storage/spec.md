# Spec Delta

## ADDED Requirements

### Requirement: Breaking format version 4 and labelled metric schema

The raw session format SHALL use `kFormatVersion = 4`; session manifests with versions below 4 SHALL be rejected with `UnsupportedFormat` and SHALL have no legacy metric-frame decode or video fallback path. The built-in `nexigen.metrics.MetricFrame` descriptor SHALL have version 2 and enumerate the labelled/gap `MetricFrame` layout, including label count/keys/values, validity, gap reason/bounds/lost count, and `StatisticsSnapshot::last_value`.

#### Scenario: Old session version is rejected

- **WHEN** a session manifest declares a format version below 4
- **THEN** validation/opening returns `UnsupportedFormat` and no dataset is decoded from the old metric layout

#### Scenario: Metric descriptor covers the new fields

- **WHEN** the built-in `nexigen.metrics.MetricFrame` schema table is inspected
- **THEN** it has version 2 and fields for label count/keys/values, validity, gap reason/start/end/lost count, and statistics last value with offsets pinned to the C++ layout

#### Scenario: Export reads only the new layout

- **WHEN** `nexigen-export`/`SessionReader`/`SessionTail` decodes a metric record from a version-4 session
- **THEN** labels, gap metadata, and statistics last value are exposed and a legacy 4488-byte payload is rejected as incompatible
