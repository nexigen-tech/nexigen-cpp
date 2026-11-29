# Spec Delta

## MODIFIED Requirements

### Requirement: Metrics settings map every provider field

`metrics::Settings` SHALL wrap `metrics::MetricProviderConfig` and read these JSON
keys: `collect_interval_ns`, `worker_thread`, `max_meters`, `max_counters`,
`max_gauges`, `max_statistics`, `max_explicit_histograms`,
`max_exponential_histograms`, plus legacy `core_mask` as a compatibility input.
Defaults SHALL equal the default-constructed `MetricProviderConfig`.

#### Scenario: Metrics fields load from the local file

- **WHEN** the metrics settings file sets a collection interval, every capacity,
  and a complete worker thread spec
- **THEN** the merged `metrics::Settings::options` carries those values and
  `loaded` is true

#### Scenario: Defaults survive an absent file

- **WHEN** no metrics file sets a field
- **THEN** the corresponding `MetricProviderConfig` default is preserved, including
  inherited best-effort worker attributes

## ADDED Requirements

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
- **THEN** the result carries default `MetricProviderConfig` values and reports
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

The `sink` block SHALL merge field by field through defaults → file, exactly like
provider fields. The documented environment overrides SHALL NOT modify `sink`; sink
configuration SHALL be file-only.

#### Scenario: File sets the sink path

- **WHEN** the metrics settings file sets `sink.path` to `b.jsonl`
- **THEN** the merged metrics sink path is `b.jsonl`

#### Scenario: Environment provider overrides do not touch the sink

- **WHEN** a metrics file sets `sink.path` and
  `NEXIGEN_METRICS_COLLECT_INTERVAL_NS` is also set
- **THEN** the interval override applies to `options` and the sink path is unchanged

### Requirement: Worker thread settings normalize legacy affinity

The metrics loader SHALL read canonical `worker_thread` fields and normalize legacy
`core_mask` and `NEXIGEN_METRICS_CORE_MASK` into worker CPUs. Canonical fields SHALL
win within the settings file, defaults → file → environment precedence SHALL
remain. The canonical thread object SHALL be file-only, and an explicitly empty
canonical CPU array SHALL clear a file-provided pin.

#### Scenario: Canonical worker fields win in one file

- **WHEN** the settings file provides legacy affinity and a named FIFO worker on
  CPU 70
- **THEN** the merged options contain the name/policy/priority and CPU 70

#### Scenario: Legacy environment override remains effective

- **WHEN** no canonical file setting exists and `NEXIGEN_METRICS_CORE_MASK=5`
- **THEN** the merged worker CPU set equals the CPUs represented by mask 5 and the
  apply mode remains best effort

#### Scenario: Empty canonical CPUs clear inherited affinity

- **WHEN** the settings file explicitly sets `worker_thread.cpus` to `[]`
- **THEN** the merged worker has no affinity request

## REMOVED Requirements

### Requirement: Settings sources are explicit

**Reason**: There is one optional settings file instead of a global/local pair.

**Migration**: Pass a single `core::SettingsPath`; a missing file keeps the old
"missing source is not a failure" behavior.

### Requirement: Merge precedence matches the other subsystems

**Reason**: The precedence chain lost the global and local layers.

**Migration**: Use defaults, then the settings file, then environment overrides.

### Requirement: Sink fields merge with documented precedence

**Reason**: There is one file, so the global/local merge wording no longer applies.

**Migration**: Use "Sink fields follow file precedence".

### Requirement: Worker thread settings preserve legacy affinity compatibility

**Reason**: Superseded by "Worker thread settings normalize legacy affinity" with
single-file wording.

**Migration**: None; legacy affinity and canonical precedence are unchanged.
