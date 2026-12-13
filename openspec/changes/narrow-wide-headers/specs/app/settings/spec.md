# Spec Delta

## Purpose

Defines the application-level settings pipeline: the aggregate `Settings` value and the
`AppSettingsPaths` locations consumed by `Infrastructure::initialize`, assembled by delegating to
the four subsystem settings loaders (logging, metrics, tracing, and chrono).

## MODIFIED Requirements

### Requirement: App settings aggregate every subsystem

The system SHALL provide `Settings` with `logging`, `metrics`, `chrono`, `supervision`, and
`background_cpus` members (of type `logging::Settings`, `metrics::Settings`, `chrono::Settings`,
`app::SupervisionSettings` and `nexigen::runtime::CpuSet` respectively) and the tracing settings
through a `const tracing::Settings& tracing() const` accessor backed by storage whose complete
type the header does not require. It SHALL provide `AppSettingsPaths` carrying the six single
settings locations (one `core::SettingsPath` per subsystem plus the application location), and
`load_app_settings(paths, out)` that loads all six by delegating to the five subsystem loaders
plus the application loader. The aggregate status SHALL be `SystemError` if any supplied file
could not be read, otherwise `InvalidArgument` if any diagnostic was recorded, otherwise OK.

#### Scenario: One call loads all three subsystems

- **WHEN** `load_app_settings` receives six valid settings locations
- **THEN** the output contains merged options for all six and the status is OK

#### Scenario: Worst status is reported

- **WHEN** logging loads cleanly but the metrics file cannot be read
- **THEN** `load_app_settings` returns `SystemError` while still populating every
  subsystem it could read

#### Scenario: Tracing settings are reached through the accessor

- **WHEN** a caller reads the aggregate's tracing settings
- **THEN** it calls `tracing()` and receives the same merged values the member held before, and the aggregate header does not include the tracing settings tree
