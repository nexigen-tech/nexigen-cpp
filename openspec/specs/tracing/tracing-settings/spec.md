# tracing/tracing-settings Specification

## Purpose

Loads an explicitly supplied JSON settings file for the tracing provider, merges it with environment overrides using documented precedence, and turns the merged result into a `TracerProviderConfig` plus a file-sink configuration, without touching any hot path.

## Requirements

### Requirement: Environment overrides are documented and typed

The system SHALL support these overrides with strict parsing: `NEXIGEN_TRACING_CORE_MASK`, `NEXIGEN_TRACING_MAX_TRACERS`, `NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW`, and `NEXIGEN_TRACING_WINDOW_NS`. Unset or empty variables SHALL leave the lower-priority value untouched; other fields are file-only.

#### Scenario: Invalid override is a diagnostic

- **WHEN** `NEXIGEN_TRACING_MAX_TRACERS=many`
- **THEN** the loader records an environment diagnostic, keeps the previous value, and returns `InvalidArgument`

### Requirement: Invalid input degrades to best effort

The loader SHALL treat malformed JSON, wrong types, invalid ranges, and unparsable values as diagnostics while keeping the last valid or default value. A missing file is not a diagnostic. The loader MUST populate its output and MUST NOT abort, throw, or require the caller to stop provider initialization. The `max_tracers` field SHALL be validated against a single named bound (`max_tracers_limit`, the provider's tracer-pool capacity): a value outside `[1, max_tracers_limit]` SHALL be rejected with one diagnostic naming the range.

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

`tracing::Settings` SHALL contain a `sink` member of type `tracing::JsonFileTraceSinkConfig`. A default-constructed `sink` SHALL have an empty `path`; an empty `path` SHALL mean "no explicit sink configured" and SHALL NOT be a diagnostic.

#### Scenario: Absent sink block leaves an unconfigured sink

- **WHEN** neither tracing source contains a `sink` object
- **THEN** the merged sink keeps an empty `path` and all other sink fields keep their defaults

#### Scenario: Empty path is accepted as unconfigured

- **WHEN** a tracing file sets `sink.path` to an empty string
- **THEN** the loader records no diagnostic and the merged sink remains unconfigured

### Requirement: Invalid sink configuration degrades to best effort

A `sink` value that is not an object, a non-string `path`, a non-integer rate limit, or an unknown `rotation` name SHALL be recorded as a settings diagnostic naming the source and field. The loader SHALL keep the last valid or default sink value, SHALL continue loading remaining fields, SHALL NOT open, create, or validate the sink path, and SHALL NOT abort or throw.

#### Scenario: Unknown rotation name keeps the previous policy

- **WHEN** a local tracing file sets `sink.rotation` to `Sometimes`
- **THEN** a local-source diagnostic names `sink.rotation`, the merged rotation keeps its previous value, and loading continues

#### Scenario: Sink path is not touched during load

- **WHEN** a tracing file names a sink path whose directory does not exist
- **THEN** loading succeeds without creating the file and the path is carried verbatim for later resolution

### Requirement: Tracing settings are serializable

`tracing::Settings` SHALL provide member and free `to_string()`, a `std::formatter` specialization, and `to_json`, but SHALL NOT provide `from_json` because it is reconstructed by the loader. `to_string()` and `to_json` output SHALL include the full `sink` configuration in addition to provider fields, loaded flags, and diagnostics, and the `std::formatter` rendering SHALL equal `to_string()`.

#### Scenario: Tracing sink renders and serializes

- **WHEN** `to_string()`, `std::format("{}", settings)`, and `to_json` are evaluated on a `tracing::Settings` with a configured sink
- **THEN** the text names the sink path and rotation, the formatted text equals `to_string()`, and the JSON contains the same sink fields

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
- **THEN** the result carries default `TracerProviderConfig` values and reports
  `loaded` as false

### Requirement: Tracing provider fields map to the settings file

`tracing::Settings` SHALL wrap `tracing::TracerProviderConfig` and read these JSON
keys: `worker_thread`, `max_tracers`, `max_spans_per_window`, `window_ns`,
`worker_poll_interval_us`, plus legacy `core_mask` as a compatibility input.
Defaults SHALL equal the default-constructed `TracerProviderConfig`.

#### Scenario: Tracing fields load from the settings file

- **WHEN** the tracing settings file sets a complete worker thread spec, tracer
  limit, and span budget
- **THEN** the merged `tracing::Settings::options` carries those values and `loaded`
  is true

#### Scenario: Rate budget defaults to unlimited

- **WHEN** neither file nor environment sets the span budget or window
- **THEN** both remain zero, which the provider interprets as no rate limiting

### Requirement: Merge precedence is file then environment

Merged tracing settings SHALL follow the precedence built-in defaults, then the
settings file, then environment overrides, field by field: a field absent from a
higher-priority source SHALL inherit the lower-priority value.

#### Scenario: Environment overrides the file

- **WHEN** a tracing file sets `core_mask` to 1 and `NEXIGEN_TRACING_CORE_MASK` sets
  it to 4
- **THEN** the merged `core_mask` is 4

#### Scenario: Absent environment keeps the file value

- **WHEN** the file sets `max_tracers` and no environment override applies
- **THEN** the merged value equals the file value

### Requirement: Tracing sink reads the file-sink keys

The tracing `sink` object SHALL read `path`, `rotation`, `max_spans_per_window`, and
`window_ns`. Keys absent from the `sink` object SHALL inherit the current value, and
unknown keys SHALL be ignored.

#### Scenario: Tracing sink loads from the settings file

- **WHEN** the tracing settings file sets `sink.path`, `sink.rotation` to `Hourly`,
  and both rate limits
- **THEN** the merged `tracing::Settings::sink` carries the path,
  `RotationPolicy::Hourly`, and both limits

### Requirement: Sink fields follow file precedence

The `sink` block SHALL merge field by field through defaults → file, exactly like
provider fields. The documented environment overrides SHALL NOT modify `sink`; sink
configuration SHALL be file-only.

#### Scenario: File sets the sink path

- **WHEN** the tracing settings file sets `sink.path` to `b.jsonl`
- **THEN** the merged tracing sink path is `b.jsonl`

#### Scenario: Absent sink field keeps the default

- **WHEN** the settings file sets only `sink.path`
- **THEN** the merged span budget keeps its default and the path takes the file
  value

### Requirement: Worker thread settings normalize legacy affinity

The tracing loader SHALL read canonical `worker_thread` fields and normalize legacy
`core_mask` and `NEXIGEN_TRACING_CORE_MASK` into worker CPUs. Canonical fields SHALL
win within the settings file, defaults → file → environment precedence SHALL
remain, and the canonical thread object SHALL be file-only. Explicitly empty
canonical CPUs SHALL clear a file-provided pin.

#### Scenario: Canonical worker fields win in one file

- **WHEN** the settings file provides legacy affinity and a named RR worker on
  CPU 65
- **THEN** the merged options contain the name/policy/priority and CPU 65

#### Scenario: Legacy environment override remains effective

- **WHEN** no canonical file setting exists and `NEXIGEN_TRACING_CORE_MASK=5`
- **THEN** the merged worker CPU set equals the CPUs represented by mask 5 and the
  apply mode remains best effort
