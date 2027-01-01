# tracing/tracing-settings Specification

## Purpose

Loads an explicitly supplied JSON settings file for the tracing provider, merges it with environment overrides using documented precedence, and produces best-effort `tracing::Settings` provider options plus a sink configuration (with `make_validated_tracer_provider_config` producing the validated `ValidatedTracerProviderConfig`), without touching any hot path.


Validated construction configs and the registered standalone JSON dialects are specified by `tracing/config-api` (ADR 0116).

These tracing loaders remain best-effort with documented diagnostics and partial values; the additive `load_validated_app_settings` boundary rejects any non-empty subsystem diagnostics before startup constructs policies or supervision without changing the loader contract (ADR 0119).

## Requirements

### Requirement: Environment overrides are documented and typed

The system SHALL support these overrides with strict parsing:
`NEXIGEN_TRACING_MAX_TRACERS`, `NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW`, and
`NEXIGEN_TRACING_WINDOW_NS`. Unset or empty variables SHALL leave the
lower-priority value untouched; other fields are file-only.

#### Scenario: Invalid override is a diagnostic

- **WHEN** `NEXIGEN_TRACING_MAX_TRACERS=many`
- **THEN** the loader records an environment diagnostic, keeps the previous
  value, and returns `InvalidArgument`

### Requirement: Invalid input degrades to best effort

The loader SHALL treat malformed JSON, wrong types, invalid ranges and unparsable values
as diagnostics while keeping the last valid or default value. A missing file is not a
diagnostic. It MUST populate output and MUST NOT abort, throw, or require stopping
provider initialization. `max_tracers` SHALL validate against one named bound
(`max_tracers_limit`, provider tracer-pool capacity): a value outside `[1,
max_tracers_limit]` SHALL be rejected with one diagnostic naming the range.

#### Scenario: Malformed tracing JSON keeps defaults

- **WHEN** the local tracing file contains invalid JSON
- **THEN** the loader returns a failure `Status`, records a local-source parse diagnostic, and the tracing options remain usable defaults

#### Scenario: Out-of-range value is rejected

- **WHEN** a tracing file sets `max_tracers` above the provider's documented limit
- **THEN** a diagnostic naming the `1..max_tracers_limit` range is recorded and the previous/default value is kept

#### Scenario: Zero max_tracers is rejected

- **WHEN** a tracing file sets `max_tracers` to 0
- **THEN** a diagnostic naming the `1..max_tracers_limit` range is recorded and the previous/default value is kept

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

#### Scenario: Invalid COM sink keeps siblings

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

### Requirement: Settings loading is cold path only

Loading, validation, diagnostics, and serialization SHALL execute before provider initialization and SHALL NOT be called from a span, snapshot, or sink hot path. The loader may allocate (`std::string`, `nlohmann::json`, diagnostic storage); steady-state tracing SHALL retain its zero-allocation guarantee.

#### Scenario: Span path is untouched

- **WHEN** a provider is initialized from loaded settings and spans then run in a measured window
- **THEN** no settings parsing, JSON access, or allocation occurs in the span path

### Requirement: Settings source is explicit

The system SHALL read tracing settings only from a source path supplied by the
caller: an optional local JSON file. It MUST NOT consult implicit paths,
environment-dependent directories, or files discovered by scanning the filesystem.
Environment overrides remain a separate, documented layer.

#### Scenario: Caller supplies the path

- **WHEN** `load_tracing_settings` is called with an existing settings file
- **THEN** the file is parsed and the result reports `loaded` as true

#### Scenario: Missing source is not a failure

- **WHEN** the supplied path does not exist or an empty path is supplied
- **THEN** the load completes with `loaded` false, no diagnostic for the missing
  file, and defaults or environment overrides still apply

#### Scenario: Empty path yields defaults

- **WHEN** the supplied path is empty and no environment override is set
- **THEN** the result carries default `ValidatedTracerProviderConfig` values and reports
  `loaded` as false

### Requirement: Tracing provider fields map to the settings file

`tracing::Settings::Options` SHALL carry the provider fields and read these JSON
keys: `max_tracers`, `max_spans_per_window`, `window_ns`,
`worker_poll_interval_us`. Defaults SHALL equal the validated provider
configuration defaults produced by `ValidatedTracerProviderConfig`.

#### Scenario: Tracing fields load from the settings file

- **WHEN** the tracing settings file sets a tracer limit and span budget
- **THEN** the merged `tracing::Settings::options` carries those values and
  `loaded` is true

#### Scenario: Rate budget defaults to unlimited

- **WHEN** neither file nor environment sets the span budget or window
- **THEN** both remain zero, which the provider interprets as no rate limiting

### Requirement: Merge precedence is file then environment

Merged tracing settings SHALL follow the precedence built-in defaults, then the
settings file, then environment overrides, field by field: a field absent from a
higher-priority source SHALL inherit the lower-priority value. Legacy
`core_mask` and its environment variable are not tracing settings fields and
SHALL remain ignored.

#### Scenario: Environment overrides the file

- **WHEN** a tracing file sets `max_tracers` to 1 and
  `NEXIGEN_TRACING_MAX_TRACERS` sets it to 4
- **THEN** the merged `max_tracers` is 4

#### Scenario: Absent environment keeps the file value

- **WHEN** the file sets `max_tracers` to 7 and no environment override applies
- **THEN** the merged value equals the file value (7)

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

### Requirement: Sink fields follow file precedence

The `sinks` block SHALL merge field by field through defaults → file, exactly like
provider fields. The documented environment overrides SHALL NOT modify `sinks`; sink
configuration SHALL be file-only.

#### Scenario: File sets the sink path

- **WHEN** the tracing settings file sets `sinks.file.path` to `b.jsonl`
- **THEN** the merged tracing file-sink path is `b.jsonl`

#### Scenario: Absent sink field keeps the default

- **WHEN** the settings file sets only `sinks.file.path`
- **THEN** the merged file-sink span budget keeps its default and the path takes the file
  value

### Requirement: Nested typed sink sections are the canonical tracing schema

`tracing.json` SHALL keep provider options at the top level and carry
`sinks.com` (`service_name`, `subscriber_max_buffer_depth`) and optional
`sinks.file` (`path`, `rotation`, rate limits) under `sinks`. An absent `sinks`
object SHALL be valid, serialization SHALL use the nested `sinks.com` shape, and the `tracing-config` schema version 2 and generated partial validator SHALL describe `sinks.com`.

#### Scenario: COM-only tracing profile loads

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

#### Scenario: COM sink has no separate rate-limit fields

- **WHEN** a tracing file configures `sinks.com` with a service name and buffer depth
- **THEN** the merged COM sink configuration contains no rate-limit fields and the provider budget remains authoritative

### Requirement: Retired legacy sink object is rejected

A tracing settings file SHALL treat the top-level `sink` object as retired:
values under it SHALL NOT be applied, each known field SHALL produce a
diagnostic naming the matching `sinks.file.*` key, and loading SHALL return
failure while applying remaining valid fields. `sinks.file` SHALL win when both
are present.

#### Scenario: Retired sink object is rejected

- **WHEN** a tracing file sets top-level `sink.path` and `sink.rotation` and no `sinks.file`
- **THEN** loading returns failure, diagnostics name `sinks.file.path` and `sinks.file.rotation`, and the file sink stays unconfigured

#### Scenario: Nested file sink wins while retired sink is rejected

- **WHEN** a tracing file sets both `sink.path` and `sinks.file.path`
- **THEN** the nested path is applied and one diagnostic names the retired `sink.path` field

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
