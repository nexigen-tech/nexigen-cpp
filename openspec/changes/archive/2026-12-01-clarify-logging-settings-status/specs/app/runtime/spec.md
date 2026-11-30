# Spec Delta

## MODIFIED Requirements

### Requirement: App bootstrap loads files or uses defaults

`App::create` SHALL load the four settings files when a settings directory is supplied, and SHALL
build default settings when neither `--global-settings` nor `--local-settings` is present. When
loading returns a failure, `App::create` SHALL print every recorded subsystem diagnostic to
standard error before returning that failure; it SHALL NOT initialize with the failed settings.
`--help` SHALL print usage and return success with a null `App` pointer, which the caller turns
into exit code 0.

#### Scenario: Create without a settings directory

- **WHEN** `App::create` receives only `--app-id` and no settings directory
- **THEN** it builds default settings, applies the CLI identity and log level, and initializes successfully

#### Scenario: Create with a settings directory

- **WHEN** `App::create` receives a valid settings directory
- **THEN** it loads the four subsystem files through the standard settings loader before initialization

#### Scenario: Settings failure prints diagnostics

- **WHEN** `App::create` loads a logging file with an invalid field
- **THEN** it prints the recorded logging diagnostic to standard error and returns the loader failure without initializing

#### Scenario: Help is not an error

- **WHEN** `--help` is supplied
- **THEN** `create` prints the usage text, returns success, and yields a null `App` pointer
