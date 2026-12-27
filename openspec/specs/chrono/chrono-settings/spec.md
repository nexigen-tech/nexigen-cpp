# chrono/chrono-settings Specification

## Purpose

Loads an explicitly supplied JSON settings file for the chrono provider, merges it with environment overrides using documented precedence, and produces best-effort `chrono::Settings` (with `make_validated_provider_config` mapping provider options into `ValidatedProviderConfig`), without touching any hot path.

These chrono loaders remain best-effort with documented diagnostics and partial values; the additive `load_validated_app_settings` boundary rejects any non-empty subsystem diagnostics before startup constructs policies or supervision without changing the loader contract (ADR 0119).

## Requirements

### Requirement: Environment overrides are documented and typed

The system SHALL apply these environment overrides, each parsed with the same validation as the JSON field it replaces: `NEXIGEN_CHRONO_COLLECT_INTERVAL_NS` (a non-negative nanosecond interval) and `NEXIGEN_CHRONO_CORE_MASK` (a non-negative 64-bit core mask). Unset variables SHALL leave the lower-priority value untouched.

#### Scenario: Interval override parses nanoseconds

- **WHEN** `NEXIGEN_CHRONO_COLLECT_INTERVAL_NS=1000000000` and no higher-priority source applies
- **THEN** the merged `collect_interval` is one second

#### Scenario: Core mask override parses an integer

- **WHEN** `NEXIGEN_CHRONO_CORE_MASK=5` and no higher-priority source applies
- **THEN** the merged `core_mask` equals `5`

#### Scenario: Unset variables do not erase file values

- **WHEN** a file sets `core_mask` and `NEXIGEN_CHRONO_CORE_MASK` is unset
- **THEN** the merged `core_mask` equals the file value

### Requirement: Invalid input degrades to best effort

The loader SHALL be best effort: a missing file, malformed JSON, a field of the
wrong type, or an unparsable value SHALL be recorded as a diagnostic and SHALL
leave the last valid or default value for that field. The loader MUST still
populate merged settings and MUST NOT abort, throw, or require the caller to stop
provider initialization.

#### Scenario: Malformed JSON is reported but does not stop the load

- **WHEN** the settings file contains invalid JSON
- **THEN** the call returns a failure `Status`, the diagnostics name the local
  source and parse problem, and the merged settings keep the default values

#### Scenario: Invalid value keeps the previous value

- **WHEN** a file sets `collect_interval` to a negative or unparsable value after a
  valid source set it
- **THEN** a diagnostic is recorded and `collect_interval` remains the previous
  valid value

#### Scenario: Missing files produce no diagnostics

- **WHEN** the supplied path is absent
- **THEN** the returned `Status` is OK and the diagnostic list is empty

### Requirement: Settings diagnostics are serializable

`chrono::Settings` SHALL provide member and free `to_string`, a `std::formatter`
specialization, and `to_json`, but no `from_json`, because it is reconstructed by
the loader. The shared `SettingsPath` and `SettingsDiagnostic` serialization
contract SHALL be provided by `core/settings-vocabulary`.

#### Scenario: Settings format through std::format

- **WHEN** `std::format("{}", settings)` is evaluated for a loaded
  `chrono::Settings`
- **THEN** the result equals `settings.to_string()`

### Requirement: Merged settings apply to provider configuration

The system SHALL provide `make_validated_provider_config(const Settings&, std::string_view*)` that produces a `ValidatedProviderConfig` from merged settings, transferring the collection interval, the complete worker thread spec, and the provider kind while validating through the single invariant unit.

#### Scenario: Provider config receives every mapped field

- **WHEN** merged settings set an interval of one second and a named RR worker on CPUs `{2, 64}` with priority 40
- **THEN** the validated `ValidatedProviderConfig` carries the interval and every worker attribute

#### Scenario: Legacy affinity maps to the worker CPU set

- **WHEN** merged settings contain only a legacy core mask of `0x3`
- **THEN** the applied worker CPU set contains CPUs 0 and 1 and the apply mode remains best effort

#### Scenario: Kind is transferred into the provider config

- **WHEN** merged settings carry kind `manual`
- **THEN** the validated `ValidatedProviderConfig` carries kind `manual` and re-serialization round-trips both the kind and the worker fields

### Requirement: Manual kind records ignored worker fields

When the merged kind is `manual` while worker attributes are configured, the loader SHALL record a diagnostic naming the provider fields it ignores, and merged worker values SHALL still be stored for diagnostics.

#### Scenario: Manual kind records ignored worker fields

- **WHEN** the merged kind is `manual` and worker attributes (CPU set, scheduling, or name) are configured
- **THEN** a diagnostic names the provider fields as ignored and the merged settings still carry those values

### Requirement: ProviderKind serializes through the standard conversion set

`ProviderKind` SHALL provide the project conversion set: constexpr `to_string`/`from_string` over canonical names, non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, and a `std::formatter` specialization. `chrono::Settings` `to_string()` and `to_json` output SHALL include the merged kind, and its `std::formatter` rendering SHALL equal `to_string()`.

#### Scenario: ProviderKind serializes through the standard conversion set

- **WHEN** each `ProviderKind` value passes through `to_string`/`from_string`, `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, and `std::format`
- **THEN** both canonical names round-trip, a garbage-cast value renders `Unknown` and is rejected by `from_string`, a JSON non-string value or unknown name leaves the target unchanged, and the formatter renders the canonical name

#### Scenario: Kind is part of chrono settings serialization

- **WHEN** `to_string()`, `std::format("{}", settings)`, and `to_json` are evaluated on loaded chrono settings
- **THEN** the output names the merged kind and the formatted text equals `to_string()`

### Requirement: Settings loading is cold path only

Loading, validation, diagnostics, and config application SHALL execute before provider initialization and SHALL NOT be invoked from a snapshot or producer path. The loader may allocate (`std::string`, `nlohmann::json`, diagnostic storage); steady-state snapshotting SHALL retain its zero-allocation guarantee.

#### Scenario: Snapshot path is untouched

- **WHEN** a provider is initialized from loaded settings and snapshots then run in a measured window
- **THEN** the steady-state zero-allocation guarantee still holds with no allocations attributed to settings

### Requirement: Invalid sink configuration degrades to best effort

A `sink` value that is not an object, a non-string `path`, or a non-boolean
`append` SHALL be recorded as a `core::SettingsDiagnostic` naming the source and
field. The loader SHALL keep the last valid or default sink value, SHALL continue
loading remaining fields, SHALL NOT open, create, or validate the sink path, and
SHALL NOT abort or throw.

#### Scenario: Non-object sink keeps the previous sink

- **WHEN** the settings file sets `sink` to a number or array
- **THEN** a diagnostic names `sink`, the default sink configuration is kept, and
  the loader still populates merged provider fields

#### Scenario: Wrong path type keeps the previous path

- **WHEN** the settings file sets `sink.path` to a number
- **THEN** a local-source diagnostic names `sink.path` and the merged path keeps
  its default empty value

#### Scenario: Sink path is not touched during load

- **WHEN** a settings file names a sink path whose directory does not exist
- **THEN** loading succeeds without creating the file and the path is carried
  verbatim for later resolution

### Requirement: Sink configuration is part of chrono settings serialization

`chrono::Settings` `to_string()` and `to_json` output SHALL include the full `sink` configuration in addition to provider fields, loaded flags, and diagnostics, and its `std::formatter` rendering SHALL equal `to_string()`. `chrono::Settings` SHALL continue to provide `to_json` only and SHALL NOT provide `from_json`; `make_validated_provider_config` SHALL leave the sink configuration out of `ValidatedProviderConfig` because sink construction is a separate policy concern.

#### Scenario: Chrono sink renders and serializes

- **WHEN** `to_string()`, `std::format("{}", settings)`, and `to_json` are evaluated on a `chrono::Settings` with a configured sink
- **THEN** the text names the sink path and append flag, the formatted text equals `to_string()`, and the JSON contains the same sink fields

#### Scenario: Applying settings ignores the sink

- **WHEN** `make_validated_provider_config` maps settings with a configured sink into a `ValidatedProviderConfig`
- **THEN** the provider config receives only the provider fields and no sink data

#### Scenario: Loader output still has no from_json

- **WHEN** the test translation unit checks for `from_json` on `chrono::Settings`
- **THEN** the overload remains absent and a compile-time assertion pins that contract

### Requirement: Settings source is explicit

The system SHALL read chrono settings only from a source path supplied by the
caller: an optional local JSON file. It MUST NOT consult implicit paths,
environment-dependent directories, or files discovered by scanning the filesystem.
Environment overrides remain a separate, documented layer.

#### Scenario: Caller supplies the path

- **WHEN** `load_chrono_settings` is called with an existing settings file
- **THEN** the file is parsed and the result reports `loaded` as true

#### Scenario: Missing source is not a failure

- **WHEN** the supplied path does not exist or an empty path is supplied
- **THEN** the load completes with `loaded` false, no diagnostic for the missing
  file, and defaults or environment overrides still apply

#### Scenario: Empty path yields defaults

- **WHEN** the supplied path is empty and no environment override is set
- **THEN** the result carries default values and reports `loaded` as false

### Requirement: Merge precedence is file then environment

Merged settings SHALL follow the precedence built-in defaults, then the settings
file, then environment overrides. A field absent from a higher-priority source
SHALL inherit the value from the lower-priority source, and a field absent from
every source SHALL keep the default value.

#### Scenario: Environment overrides the file

- **WHEN** the file sets `core_mask` and the corresponding environment override
  sets another value
- **THEN** the merged `core_mask` equals the environment value

#### Scenario: Absent environment keeps the file value

- **WHEN** the file sets `collect_interval` and no environment override applies
- **THEN** the merged `collect_interval` equals the file value

#### Scenario: Absent everywhere keeps default

- **WHEN** neither the file nor any environment override sets a field
- **THEN** the merged value equals the default

### Requirement: Provider kind is file-only

`chrono::Settings` and the provider configuration SHALL carry a `kind` field of the
public enum `chrono::ProviderKind` with enumerators `daemon` and `manual`
(uint8_t, strict order). The kind SHALL merge file-only through defaults → file
precedence, and no documented `NEXIGEN_CHRONO_*` environment override SHALL target
it. An unparsable kind value SHALL be recorded as a diagnostic and keep the
previous merged value.

#### Scenario: Default kind is daemon

- **WHEN** the settings file does not set a kind
- **THEN** the merged kind is `daemon` and no diagnostic is recorded

#### Scenario: File sets the kind

- **WHEN** the settings file sets `kind` to `manual`
- **THEN** the merged kind is `manual`

#### Scenario: Invalid kind keeps the previous value

- **WHEN** the file sets `kind` to an unparsable value
- **THEN** a diagnostic names the source and field and the merged kind stays
  `daemon`

#### Scenario: Environment overrides do not touch the kind

- **WHEN** the file sets `kind` and any documented `NEXIGEN_CHRONO_*` environment
  variable is set
- **THEN** the merged kind equals the file value and no kind diagnostic is recorded

### Requirement: Chrono settings carry the file sink configuration

`chrono::Settings` SHALL contain a `sink` member of type
`chrono::JsonFileSinkConfig`. A default-constructed `sink` SHALL have an empty
`path` and `append == true`; an empty `path` SHALL mean "no explicit sink
configured" and SHALL NOT be a diagnostic. The chrono `sink` object SHALL read
`path` and `append`; keys absent from the object SHALL inherit the current value
and unknown keys SHALL be ignored.

#### Scenario: Sink loads from the settings file

- **WHEN** the chrono settings file sets `sink.path` to `chrono.jsonl` and
  `sink.append` to `false`
- **THEN** the merged `chrono::Settings::sink` carries that path and
  `append == false`

#### Scenario: Absent sink block leaves an unconfigured sink

- **WHEN** the settings file contains no `sink` object
- **THEN** the merged sink keeps an empty path and default append behavior

#### Scenario: Empty path is accepted as unconfigured

- **WHEN** the settings file sets `sink.path` to an empty string
- **THEN** the loader records no diagnostic and the sink remains unconfigured

### Requirement: Sink fields follow file precedence

The `sink` block SHALL merge field by field through defaults → file, exactly like
provider fields. The documented `NEXIGEN_CHRONO_*` environment overrides SHALL NOT
modify `sink`; sink configuration SHALL be file-only, and instance-directory
fallback for sink paths SHALL be handled by `app/telemetry-layout`, not by chrono
settings.

#### Scenario: File sets the sink path

- **WHEN** the chrono settings file sets `sink.path` to `b.jsonl`
- **THEN** the merged chrono sink path is `b.jsonl`

#### Scenario: Absent sink field keeps the default

- **WHEN** the settings file sets only `sink.path`
- **THEN** the merged append flag keeps its default and the path takes the file
  value

#### Scenario: Environment overrides do not touch the sink

- **WHEN** a file sets `sink.path` and `NEXIGEN_CHRONO_COLLECT_INTERVAL_NS` is also
  set
- **THEN** the interval override applies to `options` and the sink path is unchanged

### Requirement: Worker thread settings normalize legacy affinity

The chrono loader SHALL read canonical `worker_thread` fields and normalize legacy
`core_mask` and `NEXIGEN_CHRONO_CORE_MASK` into worker CPUs. Canonical fields SHALL
win within the settings file, defaults → file → environment precedence SHALL
remain, and the canonical thread object SHALL be file-only. Explicitly empty
canonical CPUs SHALL clear a file-provided pin.

#### Scenario: Canonical worker fields win in one file

- **WHEN** the settings file provides legacy affinity and a named FIFO worker on
  CPU 64
- **THEN** the merged options contain the name/policy/priority and CPU 64

#### Scenario: Legacy environment override remains effective

- **WHEN** no canonical file setting exists and `NEXIGEN_CHRONO_CORE_MASK=5`
- **THEN** the merged worker CPU set equals the CPUs represented by mask 5 and the
  apply mode remains best effort
