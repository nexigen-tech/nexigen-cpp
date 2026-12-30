# Spec Delta

## MODIFIED Requirements

### Requirement: Tracing settings carry a sink member

`tracing::Settings` SHALL contain typed sink configuration for COM and the
optional file sink. The COM configuration SHALL carry `service_name` and
`subscriber_max_buffer_depth`; the file configuration SHALL carry `path`,
`rotation`, `max_spans_per_window`, and `window_ns`. A default-constructed sink
SHALL have an empty file `path`; an empty file `path` SHALL mean "no explicit
file sink configured" and SHALL NOT be a diagnostic.

#### Scenario: Absent sink block leaves an unconfigured sink

- **WHEN** neither tracing source contains a `sinks` object
- **THEN** both sink configurations keep their defaults and the file sink has an empty `path`

#### Scenario: Empty path is accepted as unconfigured

- **WHEN** a tracing file sets `sinks.file.path` to an empty string
- **THEN** the loader records no diagnostic and the file sink remains unconfigured

### Requirement: Invalid sink configuration degrades to best effort

A `sinks` value that is not an object, an unknown sink kind value that is not
an object, a non-string `path`/`service_name`, a non-integer rate limit or
buffer depth, or an unknown `rotation` name SHALL be recorded as a settings
diagnostic naming the source and field. The loader SHALL keep the last valid or
default sink value, SHALL continue loading remaining fields, SHALL NOT open,
create, or validate the sink path, and SHALL NOT abort or throw.

#### Scenario: Unknown rotation name keeps the previous policy

- **WHEN** a local tracing file sets `sinks.file.rotation` to `Sometimes`
- **THEN** a local-source diagnostic names `sinks.file.rotation`, the merged rotation keeps its previous value, and loading continues

#### Scenario: Invalid iceoryx2 sink keeps siblings

- **WHEN** `sinks.com` sets a valid `service_name` and a non-integer `subscriber_max_buffer_depth`
- **THEN** the service name is merged, the buffer depth keeps its previous value, and one diagnostic names the invalid field

#### Scenario: Sink path is not touched during load

- **WHEN** a tracing file names a sink path whose directory does not exist
- **THEN** loading succeeds without creating the file and the path is carried verbatim for later resolution

### Requirement: Tracing settings are serializable

`tracing::Settings` SHALL provide member and free `to_string()`, a `std::formatter` specialization, and `to_json`, but SHALL NOT provide `from_json` because it is reconstructed by the loader. `to_string()` and `to_json` output SHALL include the full nested sink configurations in addition to provider fields, loaded flags, and diagnostics, and the `std::formatter` rendering SHALL equal `to_string()`.

#### Scenario: Tracing sink renders and serializes

- **WHEN** `to_string()`, `std::format("{}", settings)`, and `to_json` are evaluated on a `tracing::Settings` with configured COM and file sinks
- **THEN** the text names both sinks and their fields, the formatted text equals `to_string()`, and the JSON contains the same nested sink fields

#### Scenario: Loader output has no from_json

- **WHEN** the test translation unit checks for `from_json` on `tracing::Settings`
- **THEN** the overload is absent and a compile-time assertion pins that contract

### Requirement: Tracing sink reads the file-sink keys

The tracing `sinks.file` object SHALL read `path`, `rotation`,
`max_spans_per_window`, and `window_ns`; the `sinks.com` object SHALL read
`service_name` and `subscriber_max_buffer_depth`. Keys absent from a sink object
SHALL inherit the current value, and unknown keys SHALL be ignored.

#### Scenario: Tracing sink loads from the settings file

- **WHEN** the tracing settings file sets `sinks.file.path`, `sinks.file.rotation` to `Hourly`,
  and both file rate limits
- **THEN** the merged file-sink configuration carries the path,
  `RotationPolicy::Hourly`, and both limits

### Requirement: Nested typed sink sections are the canonical tracing schema

`tracing.json` SHALL keep provider options at the top level and carry
`sinks.com` (`service_name`, `subscriber_max_buffer_depth`) and optional
`sinks.file` (`path`, `rotation`, rate limits) under `sinks`. An absent `sinks`
object SHALL be valid, serialization SHALL use the nested `sinks.com` shape, and the `tracing-config` schema version 2 and generated partial validator SHALL describe `sinks.com`.

#### Scenario: Iceoryx2-only tracing profile loads

- **WHEN** a tracing file sets `sinks.com.service_name` and omits `sinks.file`
- **THEN** loading succeeds with the COM sink configured and the file sink unconfigured

#### Scenario: File sink settings are nested

- **WHEN** a tracing file sets `sinks.file.path`, `sinks.file.rotation` to `Hourly`, and both file rate limits
- **THEN** the file-sink configuration carries the path, `RotationPolicy::Hourly`, and both limits

#### Scenario: Missing sink section is valid

- **WHEN** a tracing file contains only provider fields and no `sinks` object
- **THEN** loading succeeds with no diagnostic and every sink remains unconfigured

#### Scenario: Nested sink sections render and serialize

- **WHEN** `to_string()`, `std::format("{}", settings)`, and `to_json` are evaluated on merged tracing settings with configured sinks
- **THEN** the text names each configured sink and its fields, the formatter output equals `to_string()`, and the JSON uses the nested `sinks` shape

### Requirement: Provider and file-sink rate limits remain distinct

The top-level `max_spans_per_window` and `window_ns` SHALL configure the
provider-wide span budget, while `sinks.file.max_spans_per_window` and
`sinks.file.window_ns` SHALL configure the file sink's write budget. The two
pairs SHALL be independent and SHALL NOT alias each other; the COM sink
SHALL use the provider-wide budget only.

#### Scenario: Provider and file budgets are independent

- **WHEN** a tracing file sets top-level `max_spans_per_window` to 100 and `sinks.file.max_spans_per_window` to 10
- **THEN** the merged provider budget is 100 and the merged file-sink budget is 10

#### Scenario: Iceoryx2 sink has no separate rate-limit fields

- **WHEN** a tracing file configures `sinks.com` with a service name and buffer depth
- **THEN** the merged COM sink configuration contains no rate-limit fields and the provider budget remains authoritative
## ADDED Requirements

### Requirement: Retired iceoryx2 sink key is rejected

The tracing loader SHALL treat `sinks.iceoryx2` as retired: it SHALL NOT apply its values, SHALL record a diagnostic naming the retired key and its `sinks.com` replacement, and SHALL return failure while applying remaining valid fields. When both `sinks.com` and `sinks.iceoryx2` are present, `sinks.com` SHALL apply and the retired key SHALL still produce a diagnostic.

#### Scenario: Retired iceoryx2 sink key is rejected

- **WHEN** a tracing file sets `sinks.iceoryx2.service_name` and no `sinks.com`
- **THEN** loading returns failure with a diagnostic naming `sinks.com`, and the COM sink keeps its defaults

#### Scenario: Canonical COM sink wins while retired key is rejected

- **WHEN** a tracing file contains both `sinks.com.service_name` and `sinks.iceoryx2.service_name`
- **THEN** the `sinks.com` value is applied and one diagnostic names the retired `sinks.iceoryx2` key

#### Scenario: Retired nested key is rejected

- **WHEN** a tracing file sets `sinks.iceoryx2.subscriber_max_buffer_depth`
- **THEN** loading returns failure with a diagnostic naming `sinks.com` and the retired value is not applied
