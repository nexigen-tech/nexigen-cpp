# app/command-line Specification

## Purpose

Defines the cold-path command-line contract that maps an operator-supplied settings directory
and a log level into the application's existing settings pipeline.

## Requirements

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

### Requirement: App name option

The system SHALL accept `-an`/`--app-name` to name the application for telemetry. When supplied, the value SHALL populate `CommandLineOptions::app_name` and be applied to `Settings::app_name`. When omitted, no app name SHALL be recorded and the application keeps its own default or empty identity.

#### Scenario: App name is parsed

- **WHEN** `--app-name sim-controller` is supplied
- **THEN** the parsed options carry `app_name == "sim-controller"`

#### Scenario: App name accepts all value forms

- **WHEN** `-an sim-controller`, `-ansim-controller`, or `--app-name=sim-controller` is supplied
- **THEN** the parsed `app_name` equals `"sim-controller"` in each form

#### Scenario: Omitted app name records nothing

- **WHEN** no `--app-name` option is present
- **THEN** the parsed `app_name` is empty and no identity is imposed

### Requirement: App name round-trips through serialization

`CommandLineOptions` SHALL serialize `app_name` through `to_json`/`from_json`, include it in `to_string()`, and format it through `std::formatter`.

#### Scenario: App name survives a JSON round-trip

- **WHEN** parsed options with a non-empty `app_name` pass through `to_json` then `from_json`
- **THEN** the recovered `app_name` equals the original value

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

### Requirement: Log level accepts canonical enumerator names

`--log-level` MUST accept exactly the lowercase `nexigen::core::LogLevel` spellings:
`verbose`, `debug`, `info`, `warning`, `error`, `fatal`, and `off`. An unknown or differently
cased value MUST yield `InvalidArgument` with a diagnostic listing the accepted spellings. When
the option is omitted, no override SHALL be recorded.

#### Scenario: Every canonical level is accepted

- **WHEN** each of the seven canonical spellings is supplied to `--log-level`
- **THEN** parsing succeeds and records the matching `nexigen::core::LogLevel` value

#### Scenario: Unknown level is rejected

- **WHEN** `--log-level chatty` or `--log-level INFO` is supplied
- **THEN** parsing returns `InvalidArgument` and the diagnostic lists the accepted lowercase names

#### Scenario: Omitted level records no override

- **WHEN** no `--log-level` option is present
- **THEN** the parsed options report no log-level override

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

### Requirement: Command-line types are serializable

`Command_line_options`, `Command_line_diagnostic`, and `Command_line_error` SHALL provide member
and free `to_string()` and a `std::formatter` specialization. All three SHALL provide
non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`. Non-object JSON and mistyped
fields SHALL leave the target unchanged.

#### Scenario: Every type renders through to_string and formatter

- **WHEN** `to_string()` and `std::format("{}", value)` are called on options, a diagnostic, and
  an error
- **THEN** each produces the documented cold-path representation

#### Scenario: Diagnostics and errors round-trip through JSON

- **WHEN** a diagnostic or error is written with `to_json` and read back with `from_json`
- **THEN** the recovered fields equal the originals

#### Scenario: Options round-trip through JSON

- **WHEN** parsed options are written with `to_json` and read back with `from_json`
- **THEN** the recovered directories, log level, and help flag equal the originals

#### Scenario: Non-object JSON is ignored

- **WHEN** `from_json` receives an array or a scalar for any command-line type
- **THEN** the target remains unchanged

### Requirement: Missing JSON fields use defaults

`from_json` SHALL start from defaults for an object document: empty directory strings,
`LogLevel::Info` for an absent log level, `false` for an absent help flag, empty diagnostic
strings, and `ErrorCode::InvalidArgument` with no diagnostics for an error. A present `null`
log level SHALL mean no CLI override.

#### Scenario: Missing fields use defaults

- **WHEN** `from_json` receives an object that omits fields
- **THEN** directory paths are empty, the log level is `Info`, help is `false`, diagnostic
  strings are empty, and an error defaults to `InvalidArgument` with no diagnostics

### Requirement: Parsing is cold path only

Parsing, validation, path mapping, and serialization SHALL execute before infrastructure
initialization and MUST NOT be called from a tick, producer, worker, or signal path. They may
allocate `std::string` and `std::vector`; steady-state execution SHALL retain zero allocation and
no locking.

#### Scenario: Tick path is unaffected

- **WHEN** an application parses its command line once, loads settings, then runs ticks
- **THEN** the tick loop performs no parsing, no path mapping, and no allocation

### Requirement: Command-line contract is documented

`README.md` SHALL document the four options, the fixed file names, the absolute/relative path
rules, the CLI log-level precedence, and a minimal parse → map → load → apply example.

#### Scenario: README shows the complete flow

- **WHEN** a reader opens the `nexigen::app` section
- **THEN** it shows how to parse arguments, build `AppSettingsPaths`, load `Settings`, and
  apply the CLI log level

### Requirement: App identifier option

The system SHALL accept `-ai`/`--app-id` to set the application's canonical telemetry identifier.
When supplied, the value SHALL populate `CommandLineOptions::app_id` and be applied to
`Settings::app_id`. A value that is empty, longer than 16 bytes, or contains a byte outside
`A-Z`, `a-z`, `0-9`, `_`, and `-` SHALL fail parsing with `InvalidArgument` and a diagnostic naming
the offending value. When omitted, no identifier SHALL be recorded and the policy keeps its
fallback identity.

#### Scenario: Identifier is parsed

- **WHEN** `--app-id CN_LOOP_1` is supplied
- **THEN** the parsed options carry the identifier `CN_LOOP_1`

#### Scenario: Identifier is applied to settings

- **WHEN** parsed options carrying `--app-id CN_LOOP_1` are applied to `Settings`
- **THEN** `Settings::app_id` renders as `CN_LOOP_1`

#### Scenario: Oversized identifier is rejected

- **WHEN** `--app-id ABCDEFGHIJKLMNOPQ` is supplied
- **THEN** parsing fails with `InvalidArgument` and no truncated identifier is recorded

#### Scenario: Invalid characters are rejected

- **WHEN** the supplied identifier contains a space, quote, backslash, slash, dot, or non-ASCII
  byte
- **THEN** parsing fails with `InvalidArgument` and the offending value is named

#### Scenario: Omitted identifier records nothing

- **WHEN** no `--app-id` option is present
- **THEN** `CommandLineOptions::app_id` is unset and no identity is imposed

### Requirement: App identifier round-trips through serialization

`CommandLineOptions` SHALL serialize `app_id` through `to_json`/`from_json`, include it in
`to_string()`, and format it through `std::formatter`. Invalid JSON SHALL leave the destination
unchanged.

#### Scenario: Identifier survives a JSON round-trip

- **WHEN** parsed options with `app_id` `CN_LOOP_1` pass through `to_json` then `from_json`
- **THEN** the recovered identifier equals the original value

#### Scenario: Invalid identifier JSON is ignored

- **WHEN** `from_json` receives `app_id` as a number, an oversized string, or an invalid string
- **THEN** the destination keeps its previous value and no exception escapes

#### Scenario: Formatter matches the diagnostic text

- **WHEN** `std::format("{}", options)` is evaluated for options with a set identifier
- **THEN** the output equals `options.to_string()` and contains the identifier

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
