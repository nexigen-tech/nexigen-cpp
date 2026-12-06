# Spec Delta

## MODIFIED Requirements

### Requirement: Metrics settings map every provider field

`metrics::Settings` SHALL wrap `metrics::MetricProviderConfig` and read these JSON
keys: `collect_interval_ns`, `max_meters`, `max_counters`, `max_gauges`,
`max_statistics`, `max_explicit_histograms`, `max_exponential_histograms`.
Defaults SHALL equal the default-constructed `MetricProviderConfig`.

#### Scenario: Metrics fields load from the local file

- **WHEN** the metrics settings file sets a collection interval and every
  capacity
- **THEN** the merged `metrics::Settings::options` carries those values and
  `loaded` is true

#### Scenario: Defaults survive an absent file

- **WHEN** no metrics file sets a field
- **THEN** the corresponding `MetricProviderConfig` default is preserved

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

## REMOVED Requirements

### Requirement: Worker thread settings normalize legacy affinity

**Reason**: Background thread placement now comes from the application-level
`background_cpus` pool rather than a per-subsystem `worker_thread` setting, so
there is no metrics worker thread spec left to normalize.

**Migration**: Remove `worker_thread` (and the legacy `core_mask` /
`NEXIGEN_METRICS_CORE_MASK` inputs) from `metrics.json`; declare background cores
in the suite manifest `background_cpu_affinity` (or the application's
`application.json` `background_cpus`).
