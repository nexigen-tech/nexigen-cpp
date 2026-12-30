# metrics/metrics-settings Specification

## Purpose

Loads an explicitly supplied JSON settings file for the metrics provider, merges it with environment overrides using documented precedence, and produces best-effort `metrics::Settings` options plus sink configurations (and the validated `ValidatedMetricProviderConfig` via `make_validated_metric_provider_config`), without touching any hot path.

These metrics loaders remain best-effort with documented diagnostics and partial values; the additive `load_validated_app_settings` boundary rejects any non-empty subsystem diagnostics before startup constructs policies or supervision without changing the loader contract (ADR 0119).

## Requirements

### Requirement: Metrics settings map every provider field

`metrics::Settings::Options` SHALL carry the provider fields (`collect_interval`,
`capacity`, `publish_unchanged`) and read these JSON keys: `collect_interval_ns`,
`max_meters`, `max_counters`, `max_gauges`, `max_statistics`,
`max_explicit_histograms`, `max_exponential_histograms`. Defaults SHALL equal the
validated provider configuration defaults.

#### Scenario: Metrics fields load from the local file

- **WHEN** the metrics settings file sets a collection interval and every
  capacity
- **THEN** the merged `metrics::Settings::options` carries those values and
  `loaded` is true

#### Scenario: Defaults survive an absent file

- **WHEN** no metrics file sets a field
- **THEN** the corresponding provider option default is preserved

### Requirement: Environment overrides are documented and typed

The system SHALL support the `NEXIGEN_METRICS_COLLECT_INTERVAL_NS` override with
strict parsing. Unset or empty variables SHALL leave the lower-priority value
untouched; other fields are file-only.

#### Scenario: Interval override parses nanoseconds

- **WHEN** `NEXIGEN_METRICS_COLLECT_INTERVAL_NS=50000000`
- **THEN** the merged metrics interval is 50 ms and `0` remains the documented
  "harvester disabled" value

#### Scenario: Invalid override is a diagnostic

- **WHEN** `NEXIGEN_METRICS_CORE_MASK` is set in the environment
- **THEN** the value is ignored and no worker affinity is applied from it

### Requirement: Invalid input degrades to best effort

The loader SHALL treat malformed JSON, wrong types, invalid ranges, and unparsable values as diagnostics while keeping the last valid or default value. A missing file is not a diagnostic. The loader MUST populate its output and MUST NOT abort, throw, or require the caller to stop provider initialization.

#### Scenario: Malformed metrics JSON keeps defaults

- **WHEN** the local metrics file contains invalid JSON
- **THEN** the loader returns a failure `Status`, records a local-source parse diagnostic, and the metrics options remain usable defaults

#### Scenario: Out-of-range value is rejected

- **WHEN** a metrics file sets a capacity above the provider's documented limit
- **THEN** a diagnostic is recorded and the previous/default value is kept

### Requirement: Metrics settings carry a sink member

`metrics::Settings` SHALL contain typed sink configuration for COM and the
optional file sink. The COM configuration SHALL carry `service_name` and
`subscriber_max_buffer_size`; the file configuration SHALL carry `path` and
`append`. A default-constructed sink SHALL have an empty file `path`; an empty
file `path` SHALL mean "no explicit file sink configured" and SHALL NOT be a
diagnostic.

#### Scenario: Absent sink block leaves an unconfigured sink

- **WHEN** neither metrics source contains a `sinks` object
- **THEN** both sink configurations keep their defaults and the file sink has an empty `path`

#### Scenario: Empty path is accepted as unconfigured

- **WHEN** a metrics file sets `sinks.file.path` to an empty string
- **THEN** the loader records no diagnostic and the file sink remains unconfigured

### Requirement: Sink object reads the file-sink keys

The metrics `sinks.file` object SHALL read `path` and `append`; the
`sinks.com` object SHALL read `service_name` and
`subscriber_max_buffer_size`. Keys absent from a sink object SHALL inherit the
current value, and unknown keys SHALL be ignored.

#### Scenario: Metrics sink loads from the local file

- **WHEN** the local metrics file sets `sinks.file.path` to `metrics.jsonl` and `sinks.file.append` to `false`
- **THEN** the merged file-sink configuration carries that path and `append == false`

### Requirement: Invalid sink configuration degrades to best effort

A `sinks` value that is not an object, an unknown sink kind value that is not
an object, a non-string `path`/`service_name`, a non-boolean `append`, or a
non-integer `subscriber_max_buffer_size` SHALL be recorded as a settings
diagnostic naming the source and field. The loader SHALL keep the last valid or
default sink value, SHALL continue loading remaining fields, SHALL NOT open,
create, or validate the sink path, and SHALL NOT abort or throw.

#### Scenario: Non-object sink keeps the previous sink

- **WHEN** a metrics file sets `sinks.file` to a string or array
- **THEN** a diagnostic names `sinks.file`, the entire previous file-sink configuration is kept, and the loader returns a failure `Status` while still populating provider fields

#### Scenario: Invalid COM sink keeps siblings

- **WHEN** `sinks.com` sets a valid `service_name` and a non-integer `subscriber_max_buffer_size`
- **THEN** the service name is merged, the buffer size keeps its previous value, and one diagnostic names the invalid field

#### Scenario: Sink path is not touched during load

- **WHEN** a metrics file names a sink path whose directory does not exist
- **THEN** loading succeeds without creating the file and the path is carried verbatim for later resolution

### Requirement: Metrics settings are serializable

`metrics::Settings` SHALL provide member and free `to_string()`, a `std::formatter` specialization, and `to_json`, but SHALL NOT provide `from_json` because it is reconstructed by the loader. `to_string()` and `to_json` output SHALL include the full nested sink configurations in addition to provider fields, loaded flags, and diagnostics, and the `std::formatter` rendering SHALL equal `to_string()`.

#### Scenario: Metrics sink renders and serializes

- **WHEN** `to_string()`, `std::format("{}", settings)`, and `to_json` are evaluated on a `metrics::Settings` with configured COM and file sinks
- **THEN** the text names both sinks and their fields, the formatted text equals `to_string()`, and the JSON contains the same nested sink fields

#### Scenario: Loader output has no from_json

- **WHEN** the test translation unit checks for `from_json` on `metrics::Settings`
- **THEN** the overload is absent and a compile-time assertion pins that contract

### Requirement: Settings loading is cold path only

Loading, validation, diagnostics, and serialization SHALL execute before provider initialization and SHALL NOT be called from a collection, snapshot, or sink hot path. The loader may allocate (`std::string`, `nlohmann::json`, diagnostic storage); steady-state collection SHALL retain its zero-allocation guarantee.

#### Scenario: Collection path is untouched

- **WHEN** a provider is initialized from loaded settings and collections then run in a measured window
- **THEN** no settings parsing, JSON access, or allocation occurs in the collection loop

### Requirement: Settings source is explicit

The system SHALL read metrics settings only from a source path supplied by the
caller: an optional local JSON file. It MUST NOT consult implicit paths,
environment-dependent directories, or files discovered by scanning the filesystem.
Environment overrides remain a separate, documented layer.

#### Scenario: Caller supplies the path

- **WHEN** `load_metrics_settings` is called with an existing settings file
- **THEN** the file is parsed and the result reports `loaded` as true

#### Scenario: Missing source is not a failure

- **WHEN** the supplied path does not exist or an empty path is supplied
- **THEN** the load completes with `loaded` false, no diagnostic for the missing
  file, and defaults or environment overrides still apply

#### Scenario: Empty path yields defaults

- **WHEN** the supplied path is empty and no environment override is set
- **THEN** the result carries default provider option values and reports
  `loaded` as false

### Requirement: Merge precedence is file then environment

Merged metrics settings SHALL follow the precedence built-in defaults, then the
settings file, then environment overrides, field by field: a field absent from a
higher-priority source SHALL inherit the lower-priority value.

#### Scenario: Environment overrides the file

- **WHEN** a metrics file sets `core_mask` to 1 and `NEXIGEN_METRICS_CORE_MASK` sets
  it to 4
- **THEN** the merged `core_mask` is 4

#### Scenario: Absent environment keeps the file value

- **WHEN** the file sets `max_counters` and no environment override applies
- **THEN** the merged value equals the file value

### Requirement: Sink fields follow file precedence

The `sinks` block SHALL merge field by field through defaults → file, exactly like
provider fields. The documented environment overrides SHALL NOT modify `sinks`; sink
configuration SHALL be file-only.

#### Scenario: File sets the sink path

- **WHEN** the metrics settings file sets `sinks.file.path` to `b.jsonl`
- **THEN** the merged file-sink path is `b.jsonl`

#### Scenario: Environment provider overrides do not touch the sink

- **WHEN** a metrics file sets `sinks.file.path` and `sinks.com.service_name` and
  `NEXIGEN_METRICS_COLLECT_INTERVAL_NS` is also set
- **THEN** the interval override applies to `options` and both sink configurations are unchanged

### Requirement: Nested typed sink sections are the canonical metrics schema

`metrics.json` SHALL keep provider options at the top level (mapping into the
provided `MetricCapacityConfig capacity` policy unchanged) and carry
`sinks.com` (`service_name`, `subscriber_max_buffer_size`) and optional
`sinks.file` (`path`, `append`) under `sinks`. An absent `sinks` object SHALL
be valid; serialization SHALL use the nested shape. The `metrics-config` schema
version 2 SHALL describe `sinks.com`; the loader SHALL reject retired
`sinks.iceoryx2`.

#### Scenario: COM-only metrics profile loads

- **WHEN** a metrics file sets `sinks.com.service_name` and omits `sinks.file`
- **THEN** loading succeeds with the COM sink configured and the file sink unconfigured

#### Scenario: File sink settings are nested

- **WHEN** a metrics file sets `sinks.file.path` to `metrics.jsonl` and `sinks.file.append` to `false`
- **THEN** the file-sink configuration carries that path and `append == false`

#### Scenario: Missing sink section is valid

- **WHEN** a metrics file contains only provider fields and no `sinks` object
- **THEN** loading succeeds with no diagnostic and every sink remains unconfigured

#### Scenario: Nested sink sections render and serialize

- **WHEN** `to_string()`, `std::format("{}", settings)`, and `to_json` are evaluated on merged metrics settings with configured sinks
- **THEN** the text names each configured sink and its fields, the formatter output equals `to_string()`, and the JSON uses the nested `sinks` shape

### Requirement: Retired legacy sink object is rejected

A metrics settings file SHALL treat the top-level `sink` object as retired:
values under it SHALL NOT be applied, each known field SHALL produce a
diagnostic naming the matching `sinks.file.*` key, and loading SHALL return
failure while applying remaining valid fields. `sinks.file` SHALL win when both
are present.

#### Scenario: Retired sink object is rejected

- **WHEN** a metrics file sets top-level `sink.path` and `sink.append` and no `sinks.file`
- **THEN** loading returns failure, diagnostics name `sinks.file.path` and `sinks.file.append`, and the file sink stays unconfigured

#### Scenario: Nested file sink wins while retired sink is rejected

- **WHEN** a metrics file sets both `sink.path` and `sinks.file.path`
- **THEN** the nested path is applied and one diagnostic names the retired `sink.path` field

### Requirement: Retired iceoryx2 sink key is rejected

The metrics loader SHALL treat `sinks.iceoryx2` as retired: it SHALL NOT apply its values, SHALL record a diagnostic naming the retired key and its `sinks.com` replacement, and SHALL return failure while applying remaining valid fields. When both `sinks.com` and `sinks.iceoryx2` are present, `sinks.com` SHALL apply and the retired key SHALL still produce a diagnostic.

#### Scenario: Retired iceoryx2 sink key is rejected

- **WHEN** a metrics file sets `sinks.iceoryx2.service_name` and no `sinks.com`
- **THEN** loading returns failure with a diagnostic naming `sinks.com`, and the COM sink keeps its defaults

#### Scenario: Canonical COM sink wins while retired key is rejected

- **WHEN** a metrics file contains both `sinks.com.service_name` and `sinks.iceoryx2.service_name`
- **THEN** the `sinks.com` value is applied and one diagnostic names the retired `sinks.iceoryx2` key

#### Scenario: Retired nested key is rejected

- **WHEN** a metrics file sets `sinks.iceoryx2.subscriber_max_buffer_size`
- **THEN** loading returns failure with a diagnostic naming `sinks.com` and the retired value is not applied
