# Spec Delta

## MODIFIED Requirements

### Requirement: Settings directory is optional

`--settings` SHALL be optional: without it, every file source stays disabled and
the run uses built-in defaults plus the documented narrow environment overrides.
With it, the file source of all six subsystems is enabled. `-h`/`--help` SHALL
still short-circuit.

#### Scenario: No settings directory runs on defaults and environment

- **WHEN** parsing receives neither `--settings` nor any environment override
- **THEN** parsing succeeds, every file source is disabled, and the application proceeds with defaults and narrow environment overrides

#### Scenario: Directory enables the file source

- **WHEN** `--settings ./config` is supplied
- **THEN** parsing succeeds and all six subsystem locations point into that directory

#### Scenario: Documented flow runs without a directory

- **WHEN** the documented application entry point receives no settings directory
- **THEN** it proceeds with defaults and environment overrides instead of failing

## REMOVED Requirements

### Requirement: Fixed file names produce the four settings locations

**Reason**: The application settings contract has six fixed files, including
`supervision.json` and `application.json`, not four.
**Migration**: Use the new six-file requirement below; existing directories with
only `logging.json`/`metrics.json`/`tracing.json`/`chrono.json` remain valid
because absent files keep defaults.

## ADDED Requirements

### Requirement: Fixed file names produce the six settings locations

When a directory is supplied, the system SHALL join it with the fixed names
`logging.json`, `metrics.json`, `tracing.json`, `chrono.json`,
`supervision.json`, and `application.json` and populate the corresponding
`AppSettingsPaths` locations. A trailing slash in a directory MUST NOT produce a
double slash. An absent directory SHALL leave every location empty.

#### Scenario: One directory produces six paths

- **WHEN** the settings directory is `/etc/nexigen`
- **THEN** the logging, metrics, tracing, chrono, supervision, and application locations point at the six fixed file names under that directory

#### Scenario: Trailing slash is normalized

- **WHEN** the settings directory is `/etc/nexigen/`
- **THEN** the resulting paths contain `/etc/nexigen/logging.json` and no `//`

#### Scenario: Absent directory disables the file source

- **WHEN** no settings directory is supplied
- **THEN** every subsystem location is empty
