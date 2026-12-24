# metrics/metric-labels Specification

## Purpose
Defines the bounded generic label vocabulary carried by metric identities and frames, including named layout capacities, canonical ordering, reserved canonical identity keys, validation, and non-throwing serialization.

## Requirements

### Requirement: Bounded metric label vocabulary

`nexigen::contracts::MetricLabels` SHALL be a fixed, trivially copyable value using named constants `max_metric_labels = 8`, `max_metric_label_key_length = 15`, `max_metric_label_value_length = 127`, and derived `+1` capacities. It stores count plus fixed key/value arrays without magic padding. Validation enforces sorted unique keys, non-empty bounded values, and rejects reserved canonical keys `app`, `meter`, `metric`, `version`, `pid`, `unit` from a named table.

#### Scenario: Empty labels are valid by default

- **WHEN** a default-constructed `MetricLabels` is validated and used in metric creation
- **THEN** it has `count == 0` and existing label-free metrics remain valid

#### Scenario: Bounds and canonical order are enforced

- **WHEN** labels contain an over-long key/value, duplicate or unsorted keys, or a reserved canonical key
- **THEN** validation rejects the set without partial writes and reports `InvalidArgument`

#### Scenario: Labels round-trip through the conversion set

- **WHEN** a populated `MetricLabels` passes through member/free `to_string`, `std::formatter`, and JSON `to_json`/`from_json` under `JSON_NOEXCEPTION=1`
- **THEN** key/value pairs and canonical order survive and formatter output equals `to_string()`

#### Scenario: Hostile labels JSON leaves the target unchanged

- **WHEN** `from_json` receives an array, wrong-typed entries, too many labels, or out-of-range strings
- **THEN** it returns without throwing and the destination keeps its previous labels

### Requirement: Labels in metric identity

`MetricIdentity` SHALL embed `MetricLabels` after `unit`; identity diagnostics and JSON SHALL include the label set, and label-aware creation SHALL report labels in every harvested record while preserving the empty-label default for existing callers.

#### Scenario: Harvest preserves identity labels

- **WHEN** an instrument is created with labels and harvested
- **THEN** its `MetricRecord` identity carries the same canonical labels as the creation request

#### Scenario: Identity JSON round-trips labels

- **WHEN** a `MetricIdentity` with labels is serialized and parsed back under `JSON_NOEXCEPTION=1`
- **THEN** meter/metric/unit fields and labels round-trip unchanged and hostile JSON preserves the previous value
