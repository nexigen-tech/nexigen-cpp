# Spec Delta

## MODIFIED Requirements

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

### Requirement: Settings diagnostics are serializable

`chrono::Settings` SHALL provide member and free `to_string`, a `std::formatter`
specialization, and `to_json`, but no `from_json`, because it is reconstructed by
the loader. The shared `SettingsPath` and `SettingsDiagnostic` serialization
contract SHALL be provided by `core/settings-vocabulary`.

#### Scenario: Settings format through std::format

- **WHEN** `std::format("{}", settings)` is evaluated for a loaded
  `chrono::Settings`
- **THEN** the result equals `settings.to_string()`

## ADDED Requirements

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

## REMOVED Requirements

### Requirement: Settings sources are explicit

**Reason**: There is one optional settings file instead of a global/local pair.

**Migration**: Pass a single `core::SettingsPath`; a missing file keeps the old
"missing source is not a failure" behavior.

### Requirement: Merge precedence is deterministic

**Reason**: The precedence chain lost the global and local layers.

**Migration**: Use defaults, then the settings file, then environment overrides.

### Requirement: Provider kind setting

**Reason**: Superseded by "Provider kind is file-only", which keeps the enum and
drops the removed layering from the text.

**Migration**: None beyond the replacement; the `kind` field and its values are
unchanged.

### Requirement: Chrono settings carry a sink configuration

**Reason**: Superseded by "Chrono settings carry the file sink configuration"; the
old scenario named the removed global file.

**Migration**: None; the `sink` fields keep their semantics.

### Requirement: Sink fields merge with documented precedence

**Reason**: There is one file, so the global/local merge wording no longer applies.

**Migration**: Use "Sink fields follow file precedence".

### Requirement: Worker thread settings preserve legacy affinity compatibility

**Reason**: Superseded by "Worker thread settings normalize legacy affinity" with
single-file wording.

**Migration**: None; legacy affinity and canonical precedence are unchanged.
