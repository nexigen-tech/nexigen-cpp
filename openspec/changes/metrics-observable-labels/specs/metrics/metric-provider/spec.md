# Spec Delta

## ADDED Requirements

### Requirement: Labelled metric creation, uniqueness, and lookup

`Meter` creation methods SHALL accept a trailing optional `MetricLabels` defaulting to an empty set and SHALL store it in the registry slot identity. Instrument uniqueness SHALL be `(meter_name, metric_name, canonical labels)`, and `MetricProvider` SHALL expose a labels-aware `find_metric` overload returning the matching record without allocation. `MetricProviderConfig` SHALL carry `max_observable_counters` with validation, registry sizing, JSON round-trip, and diagnostics.

#### Scenario: Labels distinguish otherwise identical metrics

- **WHEN** a meter creates two gauges with the same metric name but different labels
- **THEN** both creations succeed and each harvest record carries its own canonical labels

#### Scenario: Same name and labels still conflict

- **WHEN** a meter creates an instrument with a name and labels identical to an existing occupied slot
- **THEN** creation returns `InvalidArgument` and the existing instrument stays intact

#### Scenario: Labels-aware lookup finds the exact series

- **WHEN** `find_metric(name, labels)` is called for an occupied series or a non-matching label set
- **THEN** it returns the matching record for the exact labels and `std::nullopt` otherwise without allocating

#### Scenario: ObservableCounter capacity round-trips

- **WHEN** a `MetricProviderConfig` with non-default `max_observable_counters` is serialized, parsed, and validated
- **THEN** the value survives JSON/diagnostics and the registry block validation accounts for that capacity
