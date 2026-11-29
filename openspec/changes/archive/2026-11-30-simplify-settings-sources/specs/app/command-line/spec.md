# Spec Delta

## MODIFIED Requirements

### Requirement: Long and short option forms are supported

The system SHALL accept `-s/--settings`, `-lgl/--log-level`, `-an/--app-name`,
`-ai/--app-id`, and `-h/--help`. Long options SHALL accept `--name value` and
`--name=value`; short options SHALL accept `-o value`, `-ovalue`, and `-o=value`,
including multi-character short names. The program name in `argv[0]` SHALL be
skipped.

#### Scenario: Long options accept both value forms

- **WHEN** the arguments contain `--settings /etc/nexigen` or
  `--settings=/etc/nexigen`
- **THEN** both forms yield the same settings directory value

#### Scenario: Short options accept all value forms

- **WHEN** the arguments contain `-lgl info`, `-lglinfo`, or `-lgl=info`
- **THEN** all three forms yield the `info` log level

#### Scenario: Multi-character short names are recognized

- **WHEN** the arguments contain `-lgl warn` or `-an my-app`
- **THEN** the log level and application name are populated respectively

#### Scenario: App identifier accepts all value forms

- **WHEN** the arguments contain `-ai CN_LOOP_1`, `-aiCN_LOOP_1`, or
  `--app-id=CN_LOOP_1`
- **THEN** all three forms yield the identifier `CN_LOOP_1`

#### Scenario: Single-letter aliases are rejected

- **WHEN** `-g`, `-l`, `-L`, or `-a` is supplied without a recognized
  multi-character name
- **THEN** parsing returns `InvalidArgument` with a diagnostic naming the unknown
  option

#### Scenario: Program name is not parsed

- **WHEN** `argv` is `{"my-app", "--help"}`
- **THEN** parsing succeeds with the help flag set and no diagnostic about `my-app`

### Requirement: Option parsing honors the terminator

The system SHALL treat a standalone `--` argument as the end of option parsing.
Arguments after `--` SHALL be treated as positional arguments, and positional
arguments SHALL be rejected.

#### Scenario: Arguments after the terminator are positional

- **WHEN** the arguments are `--settings ./config -- extra`
- **THEN** parsing returns `InvalidArgument` with a diagnostic naming `extra`

#### Scenario: A bare terminator is accepted

- **WHEN** the arguments end with `--` and no positional argument follows
- **THEN** parsing succeeds

### Requirement: CLI log level overrides loaded settings

After settings are loaded, applying the parsed options to `Settings` SHALL set
`logging.options.initial_log_level` to the CLI value when present, overriding the
settings file and environment sources. When no CLI level is present, the loaded
value MUST remain unchanged.

#### Scenario: CLI level wins over files and environment

- **WHEN** a settings file or `NEXIGEN_LOG_LEVEL` selects `debug` and
  `--log-level warning` is supplied
- **THEN** the applied settings carry `warning`

#### Scenario: Absent CLI level preserves the loaded value

- **WHEN** no `--log-level` is supplied and the loader selected `error`
- **THEN** the applied settings keep `error`

### Requirement: Help short-circuits with success

When `-h` or `--help` is present, parsing SHALL succeed, set the help flag, and not
require any other option to be valid. The library SHALL provide usage text naming
every supported option and the fixed file names; the caller is responsible for
printing it.

#### Scenario: Help alone succeeds

- **WHEN** the only argument is `--help`
- **THEN** parsing succeeds with the help flag set and no diagnostics

#### Scenario: Help wins over invalid arguments

- **WHEN** `--help` is combined with an unknown option or an invalid directory
- **THEN** parsing still succeeds with the help flag set and no diagnostics

#### Scenario: Usage text lists the contract

- **WHEN** the caller requests the usage text
- **THEN** it names `-s/--settings`, `-lgl/--log-level`, `-h/--help`, and the four
  fixed JSON file names

### Requirement: Unknown, missing, repeated, and positional arguments are handled

Unknown options, options missing a required value, and positional arguments MUST
yield `ErrorCode::InvalidArgument`. A repeated option SHALL keep the last supplied
value. Every diagnostic SHALL identify the offending option or argument.

#### Scenario: Unknown option is rejected

- **WHEN** `--colour` is supplied
- **THEN** parsing returns `InvalidArgument` with a diagnostic naming `--colour`

#### Scenario: Missing value is rejected

- **WHEN** `--settings` is the last argument
- **THEN** parsing returns `InvalidArgument` with a diagnostic naming `--settings`

#### Scenario: Repeated option keeps the last value

- **WHEN** `--log-level debug --log-level error` is supplied
- **THEN** parsing succeeds and records `error`

#### Scenario: Positional argument is rejected

- **WHEN** a bare `config` argument is supplied without `--`
- **THEN** parsing returns `InvalidArgument` with a diagnostic naming `config`

## ADDED Requirements

### Requirement: Settings directory shape is validated

`--settings` MUST accept a non-empty directory path, either absolute or relative.
An empty value, or a missing value, MUST yield `ErrorCode::InvalidArgument` with a
diagnostic naming the option.

#### Scenario: Absolute directory is accepted

- **WHEN** `--settings /etc/nexigen` is supplied
- **THEN** parsing succeeds and records that directory unchanged

#### Scenario: Relative directory is accepted

- **WHEN** `--settings ./hil-config` is supplied
- **THEN** parsing succeeds and records that directory unchanged

#### Scenario: Empty directory value is rejected

- **WHEN** `--settings=` is supplied
- **THEN** parsing returns `InvalidArgument` with a diagnostic naming `--settings`

#### Scenario: Legacy pair flags are rejected

- **WHEN** `--global-settings /etc/nexigen` or `--local-settings ./config` is
  supplied
- **THEN** parsing returns `InvalidArgument` with a diagnostic naming the unknown
  option

### Requirement: Settings directory is optional

`--settings` SHALL be optional: without it, every file source stays disabled and
the run uses built-in defaults plus environment overrides. With it, the file
source of all four subsystems is enabled. `-h`/`--help` SHALL still short-circuit.

#### Scenario: No settings directory runs on defaults and environment

- **WHEN** parsing receives neither `--settings` nor any environment override
- **THEN** parsing succeeds and every file source is disabled

#### Scenario: Directory enables the file source

- **WHEN** `--settings ./config` is supplied
- **THEN** parsing succeeds and all four subsystem locations point into that
  directory

#### Scenario: Documented flow runs without a directory

- **WHEN** the documented application entry point receives no settings directory
- **THEN** it proceeds with defaults and environment overrides instead of failing

### Requirement: Fixed file names produce the four settings locations

When a directory is supplied, the system SHALL join it with the fixed names
`logging.json`, `metrics.json`, `tracing.json`, and `chrono.json` and populate the
corresponding `AppSettingsPaths` locations. A trailing slash in a directory MUST
NOT produce a double slash. An absent directory SHALL leave every location empty.

#### Scenario: One directory produces four paths

- **WHEN** the settings directory is `/etc/nexigen`
- **THEN** the logging, metrics, tracing, and chrono locations point at the four
  fixed file names under that directory

#### Scenario: Trailing slash is normalized

- **WHEN** the settings directory is `/etc/nexigen/`
- **THEN** the resulting paths contain `/etc/nexigen/logging.json` and no `//`

#### Scenario: Absent directory disables the file source

- **WHEN** no settings directory is supplied
- **THEN** every subsystem location is empty

## REMOVED Requirements

### Requirement: Global and local directory shapes are validated

**Reason**: There is one settings directory; the absolute-global/relative-local
rule no longer exists.

**Migration**: Use `--settings` with either an absolute or a relative directory;
the old flags are rejected as unknown options.

### Requirement: At least one settings directory is required

**Reason**: The file source is now optional; a run may use defaults plus
environment overrides.

**Migration**: Remove the requirement from callers that always passed a directory;
no flag is needed for environment-only runs.

### Requirement: Fixed file names produce the four settings pairs

**Reason**: The four locations are single files, not global/local pairs.

**Migration**: Replace the pair construction with `AppSettingsPaths` single
locations filled from `--settings`.
