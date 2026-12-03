# Spec Delta

## ADDED Requirements

### Requirement: Lookup instrument by name

`MetricProvider` SHALL expose `find_metric(name)` that returns the current `MetricRecord` of the instrument whose metric name is `name`, or `std::nullopt` when no occupied instrument has that name. Lookup SHALL be a cold-path operation serialized with publication and SHALL NOT allocate.

#### Scenario: Existing instrument is found

- **WHEN** an instrument with a given metric name exists and `find_metric(name)` is called
- **THEN** the call returns a `MetricRecord` whose metric name matches, carrying the instrument's current value

#### Scenario: Missing instrument is reported

- **WHEN** `find_metric(name)` is called with a name that no occupied instrument has
- **THEN** the call returns `std::nullopt`
