# Spec Delta

## ADDED Requirements

### Requirement: Runtime settings resolution order is fixed

The application SHALL resolve settings in the order `defaults -> snapshot files
selected by --settings -> documented narrow environment overrides -> CLI
overrides`. Without `--settings`, subsystem loaders SHALL still apply built-in
defaults and the narrow environment overrides instead of skipping them. Only
documented per-subsystem environment variables SHALL override loaded values;
other environment names SHALL have no effect.

#### Scenario: Snapshot files form the base layer

- **WHEN** `--settings` points at a valid snapshot directory and no environment or CLI override is supplied
- **THEN** merged settings equal the snapshot file values merged over built-in defaults

#### Scenario: Narrow environment overrides the snapshot

- **WHEN** the snapshot sets a logging or metrics field and the child environment supplies the documented override variable for that field
- **THEN** the merged setting takes the environment value

#### Scenario: CLI log level overrides the environment

- **WHEN** the snapshot and `NEXIGEN_LOG_LEVEL` select `debug` and `--log-level warning` is supplied
- **THEN** the merged logging level is `warning`

#### Scenario: No settings directory applies defaults and environment

- **WHEN** no `--settings` directory is supplied and a documented environment override is present
- **THEN** the application starts from built-in defaults with that override applied, and the standalone default metrics interval remains one second

#### Scenario: Unrelated environment names are ignored

- **WHEN** the environment contains a variable that is not a documented settings override or reserved runtime identity variable
- **THEN** merged application settings are unchanged
