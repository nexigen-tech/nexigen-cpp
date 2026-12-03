# Spec Delta

## ADDED Requirements

### Requirement: MetricRecord exposes type-safe payload accessors

`MetricRecord` SHALL expose `scalar_value()`, `statistics_value()`, `histogram_value()`, and `state_value()` accessors, each returning a reference to the corresponding union member, and each SHALL reject access when `kind` does not select that member. A uniform `value()` accessor SHALL return a `MetricValue` holding the active member's value. The `MetricRecord` SHALL remain trivially copyable and fixed-size.

#### Scenario: Typed accessors match the kind

- **WHEN** a `MetricRecord` whose `kind` is `Counter` or `Gauge` is read through `scalar_value()`
- **THEN** the call returns the scalar payload, and `statistics_value()`, `histogram_value()`, and `state_value()` reject the access

#### Scenario: value() returns the active member

- **WHEN** `value()` is called on a record of any kind
- **THEN** it returns a `MetricValue` holding the active member's value

### Requirement: MetricValue is the uniform value type

`MetricValue` SHALL be a user-defined value type over a `std::variant` of the possible instrument values: counter (`std::uint64_t`), gauge integer (`std::int64_t`), gauge double (`double`), statistics (`StatisticsSnapshot`), histogram (`HistogramSnapshot`), and state (`StateValue`). It SHALL support `std::visit`/`std::get` and provide `to_string()` plus a free `to_string`, non-throwing `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, and a `std::formatter` specialization.

#### Scenario: MetricValue round-trips

- **WHEN** a `MetricValue` holding each alternative is serialized and parsed back
- **THEN** the alternative and its value survive the round-trip

#### Scenario: MetricValue diagnostics render

- **WHEN** `to_string()` and `std::format` are applied to a `MetricValue`
- **THEN** they name the held alternative and its value
