# Spec Delta

## MODIFIED Requirements

### Requirement: Harvest change-detection publishing

`MetricProviderConfig` SHALL expose a `publish_unchanged` flag, defaulting to `true`. With `true`, every batch SHALL contain every registered metric. With `false`, a harvest SHALL include only instruments whose value changed since the previous batch and SHALL report per batch how many records were published and how many were omitted as unchanged. Changes to a record's diagnostic counters (`ignored_samples`, `dropped_samples`, or `zero_count`) SHALL count as a change.

#### Scenario: Unchanged instruments are omitted

- **WHEN** change-detection is enabled, a counter is harvested, and then a second harvest runs with no new recording
- **THEN** the second batch omits that counter, and the record count reflects only the instruments that changed

#### Scenario: Changed instruments are published

- **WHEN** change-detection is enabled and a gauge records a new value between two harvests
- **THEN** the next batch includes the gauge with the new value

#### Scenario: Published and omitted counts are reported

- **WHEN** change-detection is enabled and a harvest publishes N records while omitting M occupied instruments
- **THEN** the delivered batch reports N published records and M omitted unchanged instruments

#### Scenario: Default preserves full publication

- **WHEN** `publish_unchanged` is left at its default and instruments are harvested repeatedly without new recordings
- **THEN** every registered metric is present in every batch, exactly as before this change

#### Scenario: Delivery lock contract is preserved

- **WHEN** change-detection is enabled and a sink blocks inside `on_event` while another thread creates a meter or instrument
- **THEN** creation completes without waiting for the sink, and the delivered batch still contains the records snapshotted before the delivery

#### Scenario: Diagnostic counter changes are published

- **WHEN** change-detection is enabled and, between two harvests, an instrument records only samples that update a diagnostic counter (an exponential-histogram zero, or a statistics NaN or dropped sample)
- **THEN** the next batch includes that instrument with the updated counter, and the omitted count does not include it
