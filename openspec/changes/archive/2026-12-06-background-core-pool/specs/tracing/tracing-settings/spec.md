# Spec Delta

## MODIFIED Requirements

### Requirement: Tracing provider fields map to the settings file

`tracing::Settings` SHALL wrap `tracing::TracerProviderConfig` and read these JSON
keys: `max_tracers`, `max_spans_per_window`, `window_ns`,
`worker_poll_interval_us`. Defaults SHALL equal the default-constructed
`TracerProviderConfig`.

#### Scenario: Tracing fields load from the settings file

- **WHEN** the tracing settings file sets a tracer limit and span budget
- **THEN** the merged `tracing::Settings::options` carries those values and
  `loaded` is true

#### Scenario: Rate budget defaults to unlimited

- **WHEN** neither file nor environment sets the span budget or window
- **THEN** both remain zero, which the provider interprets as no rate limiting

### Requirement: Environment overrides are documented and typed

The system SHALL support these overrides with strict parsing:
`NEXIGEN_TRACING_MAX_TRACERS`, `NEXIGEN_TRACING_MAX_SPANS_PER_WINDOW`, and
`NEXIGEN_TRACING_WINDOW_NS`. Unset or empty variables SHALL leave the
lower-priority value untouched; other fields are file-only.

#### Scenario: Invalid override is a diagnostic

- **WHEN** `NEXIGEN_TRACING_MAX_TRACERS=many`
- **THEN** the loader records an environment diagnostic, keeps the previous
  value, and returns `InvalidArgument`

## REMOVED Requirements

### Requirement: Worker thread settings normalize legacy affinity

**Reason**: Background thread placement now comes from the application-level
`background_cpus` pool rather than a per-subsystem `worker_thread` setting, so
there is no tracing worker thread spec left to normalize.

**Migration**: Remove `worker_thread` (and the legacy `core_mask` /
`NEXIGEN_TRACING_CORE_MASK` inputs) from `tracing.json`; declare background cores
in the suite manifest `background_cpu_affinity` (or the application's
`application.json` `background_cpus`).
