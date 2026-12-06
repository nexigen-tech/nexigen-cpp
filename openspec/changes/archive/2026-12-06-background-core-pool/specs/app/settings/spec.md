# Spec Delta

## MODIFIED Requirements

### Requirement: App settings aggregate every subsystem

The system SHALL provide `Settings` with `logging`, `metrics`, `tracing`,
`chrono`, `supervision`, and `background_cpus` members (the first five of type
`logging::Settings`, `metrics::Settings`, `tracing::Settings`, `chrono::Settings`,
and `app::SupervisionSettings` respectively, and `background_cpus` of type
`core::CpuSet`), `AppSettingsPaths` carrying the six single settings locations
(one `core::SettingsPath` per subsystem plus the application location), and
`load_app_settings(paths, out)` that loads all six by delegating to the five
subsystem loaders plus the application loader. The aggregate status SHALL be
`SystemError` if any supplied file could not be read, otherwise
`InvalidArgument` if any diagnostic was recorded, otherwise OK.

#### Scenario: One call loads all three subsystems

- **WHEN** `load_app_settings` receives six valid settings locations
- **THEN** the output contains merged options for all six and the status is OK

#### Scenario: Worst status is reported

- **WHEN** logging loads cleanly but the metrics file cannot be read
- **THEN** `load_app_settings` returns `SystemError` while still populating every
  subsystem it could read

## REMOVED Requirements

### Requirement: Application settings carry the signal-watcher thread spec

**Reason**: The signal watcher's per-thread `ThreadSpec` is replaced by the
application-wide `background_cpus` pool that also covers the logger, metrics, and
tracing background threads.

**Migration**: Remove `signal_thread`; declare background cores via
`background_cpus` (`core::CpuSet`).

## ADDED Requirements

### Requirement: Application settings carry the background core pool

`app::Settings` SHALL carry a `background_cpus` field of type `core::CpuSet`
naming the CPUs shared by the application's background threads. `TelemetryCore`
SHALL apply this set to the signal watcher, and to the logger, metrics, and
tracing background threads, before any of them starts. An empty set SHALL
preserve inherited attributes. The field SHALL participate in the settings
diagnostic and JSON serialization.

#### Scenario: Empty pool preserves inheritance

- **WHEN** `background_cpus` is left at its default
- **THEN** the signal watcher applies no affinity and keeps the process's
  inherited placement

#### Scenario: Explicit pool is applied to the watcher

- **WHEN** `background_cpus` names one or more CPUs
- **THEN** the signal watcher thread runs with that affinity while the caller's
  thread is unchanged

#### Scenario: The pool round-trips through settings JSON

- **WHEN** `Settings` with a non-empty `background_cpus` is serialized
- **THEN** the JSON contains the CPU set and parsing it back preserves the set
