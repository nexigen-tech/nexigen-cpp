# Spec Delta

## ADDED Requirements

### Requirement: Histogram snapshots distinguish configured and effective scale

`HistogramSnapshot` SHALL carry both the configured scale and the effective scale in force. The configured scale SHALL be preserved across coarsening and reset, the effective scale SHALL be at most the configured scale, and both fields SHALL participate in the snapshot's diagnostics, formatter, and JSON round-trip.

#### Scenario: Scale fields survive JSON

- **WHEN** a histogram snapshot with configured scale 10 and effective scale 7 is serialized and parsed back under `JSON_NOEXCEPTION=1`
- **THEN** both scale fields survive the round-trip unchanged

#### Scenario: Diagnostics render both scales

- **WHEN** `to_string()`, the free `to_string`, and `std::format` are applied to a coarsened snapshot
- **THEN** the text names both the configured and effective scale
