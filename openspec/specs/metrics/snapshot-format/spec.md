# metrics/snapshot-format Specification

## Purpose

Provides the cold-path JSON serialization bodies for metric snapshot value types (`MetricIdentity`, `ScalarValue`, `StatisticsSnapshot`, `HistogramSnapshot`, `StateValue`, `MetricRecord`, `MetricBatchSnapshot`) and for validated `ValidatedMetricProviderConfig`. Every allocating or nlohmann operation for the snapshot model lives in this unit so that the recording and harvesting paths remain allocation-free.

## Requirements

### Requirement: Identity and scalar snapshots round-trip safely

`MetricIdentity::from_json` SHALL copy a string field only when it is non-empty and
at most `max_name_length` bytes; an empty or longer string SHALL be ignored and
leave the destination field unchanged. Missing or non-string fields SHALL also be
ignored. `ScalarValue::from_json` SHALL accept signed/unsigned integers and doubles
with type checks and SHALL update `is_double` only from a boolean field.

#### Scenario: MetricIdentity names are bounded

- **WHEN** a JSON `metric_name` string is `max_name_length` bytes (63), followed by a
  64-byte string
- **THEN** the exact-fit name is copied in full; the 64-byte string is rejected and
  the destination field keeps the previously copied name

#### Scenario: Scalar counter accepts signed and unsigned inputs

- **WHEN** `counter` is present as a positive signed integer or an unsigned integer
- **THEN** `ScalarValue.counter` is set to the magnitude

### Requirement: Statistics and histogram snapshots use typed numeric readers

`StatisticsSnapshot::from_json` and `HistogramSnapshot::from_json` SHALL read each numeric field through helpers that check the JSON type (`is_number`, `is_number_unsigned`, `is_number_integer`) and ignore missing or incompatible fields. Histogram bucket arrays SHALL be bounded by `bucket_count` and `max_snapshot_buckets`.

#### Scenario: Histogram bucket arrays are capped

- **WHEN** the JSON `buckets_lower` array is longer than `bucket_count`
- **THEN** only the first `bucket_count` entries are written

#### Scenario: p99.9 field maps to `p999`

- **WHEN** the JSON field `p99.9` is present as a number
- **THEN** `HistogramSnapshot.p999` is updated

### Requirement: Histogram snapshots distinguish configured and effective scale

`HistogramSnapshot` SHALL carry both the configured scale and the effective scale in force. The configured scale SHALL be preserved across coarsening and reset, the effective scale SHALL be at most the configured scale, and both fields SHALL participate in the snapshot's diagnostics, formatter, and JSON round-trip.

#### Scenario: Scale fields survive JSON

- **WHEN** a histogram snapshot with configured scale 10 and effective scale 7 is serialized and parsed back under `JSON_NOEXCEPTION=1`
- **THEN** both scale fields survive the round-trip unchanged

#### Scenario: Diagnostics render both scales

- **WHEN** `to_string()`, the free `to_string`, and `std::format` are applied to a coarsened snapshot
- **THEN** the text names both the configured and effective scale

### Requirement: MetricRecord deserialization selects the union member by kind

`MetricRecord::from_json` SHALL read `identity` and the four policy enums first, then deserialize exactly one payload object according to `kind`: `scalar` for `Counter`/`Gauge`, `statistics` for `DescriptiveStatistics`, `state` for `State`, and `histogram` for all histogram kinds. Only the active union member SHALL be touched.

#### Scenario: Counter record ignores non-scalar payload fields

- **WHEN** a `Counter` record JSON also contains a `histogram` object
- **THEN** only `scalar` is parsed and `histogram` is ignored

#### Scenario: Unknown kind leaves payload untouched

- **WHEN** the JSON `kind` string is not a recognized `MetricKind`
- **THEN** no payload field is parsed and the destination keeps its previous payload

### Requirement: MetricBatchSnapshot deserialization is array-length safe

`MetricBatchSnapshot::from_json` SHALL set `stamp_ns`, `utc_ns`, and `record_count` only from valid numbers. The `records` array SHALL be walked only when `out.records` is non-null, and SHALL stop at `record_capacity`. If fewer records were parsed than `record_count` claimed, the actual parsed count SHALL be stored.

#### Scenario: Records array shorter than claimed count

- **WHEN** `record_count` is 5 but the JSON array contains 3 records
- **THEN** 3 records are written and `out.record_count` becomes 3

#### Scenario: Null records pointer skips array parsing

- **WHEN** `out.records` is null
- **THEN** the `records` JSON array is ignored and no write occurs

### Requirement: All deserialization is exception-free under `JSON_NOEXCEPTION=1`

Every `from_json` overload in this unit SHALL use `is_*` guards and pointer accessors rather than exceptions. A wrong shape SHALL be a silent no-op for the affected fields.

#### Scenario: Parsing runs under `-fno-exceptions`

- **WHEN** the unit is compiled with `JSON_NOEXCEPTION=1`
- **THEN** malformed JSON inputs do not throw and the binary links successfully

### Requirement: Serialization helpers do not change hot-path contracts

No function added or modified by this refactor SHALL be placed in a hot header or called from a recording/harvesting path. The hot headers (`metric_snapshot.hpp`, `metric_provider.hpp`) SHALL keep their current inline, allocation-free contracts.

#### Scenario: Metric recording and harvest hot paths remain unchanged

- **WHEN** `record()`, `read()`, and provider harvest run in the existing benchmarks
- **THEN** they do not include `snapshot_format.cpp` machinery and their gate times are unchanged

### Requirement: Complexity of decomposed functions stays within the project target

Every function introduced or modified by this refactor SHALL have cyclomatic complexity ≤ 15 as measured by lizard. The overall average complexity for `src/metrics/snapshot_format.cpp` SHALL not increase.

#### Scenario: Post-refactor lizard report

- **WHEN** lizard is run over `src/metrics/snapshot_format.cpp`
- **THEN** no function in the file exceeds complexity 15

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

### Requirement: Validated metric provider config reads the background pool safely

`ValidatedMetricProviderConfig::from_json` SHALL read numeric fields with type checks, read optional `background_cpus`, ignore legacy `worker_thread`/`core_mask`, clamp `collect_interval_ns` to `std::chrono::nanoseconds`, and leave unspecified capacities unchanged. Flat keys SHALL map to `MetricCapacityConfig capacity`, consuming the generated `metric-provider-config` partial validator before projection.

#### Scenario: Background CPU array sets the pool

- **WHEN** `background_cpus` is present as a valid CPU array
- **THEN** the parsed provider config carries that set and other fields keep their current values

#### Scenario: Legacy core_mask is ignored

- **WHEN** only `core_mask` is present as an unsigned number
- **THEN** the background pool stays unchanged instead of deriving CPUs from the mask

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
