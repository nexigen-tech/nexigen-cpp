# Spec Delta

## ADDED Requirements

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

## REMOVED Requirements

### Requirement: Settings sources are explicit

**Reason**: There is one optional settings file instead of a global/local pair.

**Migration**: Pass a single `core::SettingsPath`; a missing file keeps the old
"missing source is not a failure" behavior.

### Requirement: Tracing settings map every provider field

**Reason**: Superseded by "Tracing provider fields map to the settings file"; the old
scenario named the removed global file.

**Migration**: None; the JSON keys and defaults are unchanged.

### Requirement: Merge precedence matches the other subsystems

**Reason**: The precedence chain lost the global and local layers.

**Migration**: Use defaults, then the settings file, then environment overrides.

### Requirement: Sink object reads the file-sink keys

**Reason**: Superseded by "Tracing sink reads the file-sink keys".

**Migration**: None; the `sink` keys are unchanged.

### Requirement: Sink fields merge with documented precedence

**Reason**: There is one file, so the global/local merge wording no longer applies.

**Migration**: Use "Sink fields follow file precedence".

### Requirement: Worker thread settings preserve legacy affinity compatibility

**Reason**: Superseded by "Worker thread settings normalize legacy affinity" with
single-file wording.

**Migration**: None; legacy affinity and canonical precedence are unchanged.
