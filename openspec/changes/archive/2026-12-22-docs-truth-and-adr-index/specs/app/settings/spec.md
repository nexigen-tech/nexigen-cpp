# Spec Delta

## MODIFIED Requirements

### Requirement: App settings aggregate every subsystem

`Settings` SHALL carry `logging`, `metrics`, `chrono`, `supervision`, `background_cpus`,
plus `const tracing::Settings& tracing() const` over incomplete storage and
`set_tracing(tracing::Settings)` publishing a merged value shared by copies.
`AppSettingsPaths` SHALL carry the six single settings locations;
`load_app_settings(paths, out)` loads all via subsystem and application loaders. Status
SHALL be `SystemError` for an unreadable file, `InvalidArgument` if a diagnostic exists,
else OK.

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

#### Scenario: A merged tracing value is published before it is read

- **WHEN** the loader or a setup step publishes a merged tracing value with `set_tracing`
- **THEN** `tracing()` returns that value, and copies of the aggregate made after the call share it
