# metrics/observable-counter Specification

## Purpose
Defines `ObservableCounter`, an absolute-observation monotonic counter instrument for external samplers and probe bridges, supporting `uint64_t` and `double` values with factory-only construction and non-throwing serialization.

## Requirements

### Requirement: ObservableCounter absolute observation instrument

`nexigen::metrics::ObservableCounter<ValueType, ConcurrencyPolicy, AccessPolicy>` SHALL support `ValueType` of `std::uint64_t` or `double`, accept absolute values through `observe(ValueType) noexcept`, and expose `MetricKind::ObservableCounter` with cumulative reset semantics. Instruments SHALL be created only through `Meter::create_observable_counter<ValueType>(name, unit, labels)` and counted under `ValidatedMetricProviderConfig::capacity().max_observable_counters`.

#### Scenario: Absolute observations update the current value

- **WHEN** a single-threaded observable counter observes 10 then 25 and is read
- **THEN** it reports the absolute value 25 with `MetricKind::ObservableCounter` and `is_double` selecting the correct scalar representation

#### Scenario: Factory-only creation and capacity

- **WHEN** a caller attempts direct construction or exceeds `max_observable_counters`
- **THEN** direct construction is rejected at compile time and capacity exhaustion returns `BufferFull` without altering existing slots

#### Scenario: Duplicate identity respects labels

- **WHEN** the same observable counter name is created with identical labels twice, or with different labels
- **THEN** the identical identity fails with `InvalidArgument` and different labels succeed as distinct records

#### Scenario: Zero interval harvesting is deterministic

- **WHEN** `collect_now()` harvests an observable counter after `observe()` calls
- **THEN** the emitted batch carries the latest absolute value, identity/labels, and kind

### Requirement: ObservableCounter conversion and diagnostics

`ObservableCounter` and its `StatisticsSnapshot`-independent scalar record SHALL provide member/free `to_string`, `std::formatter`, and write-only non-throwing JSON; `MetricKind::ObservableCounter` SHALL participate in enum name/JSON/formatter conversion and hostile-input handling.

#### Scenario: Diagnostics and JSON render consistently

- **WHEN** member/free `to_string`, `std::format("{}")`, and JSON serialization are applied to uint64 and double observable counters
- **THEN** member and free strings agree, the formatter matches, and JSON carries kind/policy/value without throwing

#### Scenario: Record JSON round-trips

- **WHEN** a `MetricRecord` with `MetricKind::ObservableCounter` is serialized and parsed back
- **THEN** kind, policies, identity/labels, and scalar value survive under `JSON_NOEXCEPTION=1`
