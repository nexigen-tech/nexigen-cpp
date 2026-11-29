# Spec Delta

## MODIFIED Requirements

### Requirement: Suite manifest has a fixed schema

The manifest SHALL be a JSON object with `version: 1`, `suite_id`, `run_id`,
absolute `run_dir` and `artifacts_path`, optional absolute `settings_path`,
optional `execution_manager_name`, `log_level`, `suite_restart_attempts`,
`suite_restart_delay_s`, and a non-empty `apps` array. Each entry SHALL define its
identity, command and arguments, impact and restart policy, timeouts, an optional
`app_id`, and optional environment, affinity, a `settings_path`, and log level.
When `app_id` is omitted the application name SHALL be used as the identifier.

#### Scenario: Complete manifest is accepted

- **WHEN** every required suite and application field is supplied with a valid
  value
- **THEN** the manifest is accepted and each application carries exactly the
  supplied command, arguments, environment, CPU list, timeouts, restart counts,
  settings path, log level, impact level, and identifier

#### Scenario: Optional fields default deterministically

- **WHEN** an application omits `env`, `cpus`, `settings_path`, `log_level`, and
  `app_id`
- **THEN** it launches with no additional environment entries, no CPU
  restriction, the suite settings directory, the suite log level, and its
  application name as identifier

#### Scenario: Explicit identifier overrides the application name

- **WHEN** an entry sets `app: control_loop` and `app_id: CN_LOOP_1`
- **THEN** the resolved application identifier is `CN_LOOP_1`, not `control_loop`

#### Scenario: ExecutionManager name is optional

- **WHEN** the manifest omits `execution_manager_name`
- **THEN** the execution_manager uses its default execution_manager name for its own
  telemetry

#### Scenario: Unknown fields are ignored

- **WHEN** the manifest contains fields the execution_manager does not recognize
- **THEN** parsing succeeds and known fields keep their supplied values

### Requirement: Suite manifest is validated before launch

Manifest validation SHALL complete before any process starts. A malformed
document, wrong `version`, missing required field, empty `apps`, duplicate
`(app, instance)`, duplicate `app_id`, unsafe `suite_id`/`app`/`instance`,
relative `run_dir` or `artifacts_path`, non-absolute suite `settings_path`, an
application `settings_path` containing a `..` segment, unknown impact value,
unknown log level, negative count or delay, invalid `app_id`, or invalid
application CPU set MUST return `InvalidArgument` and start nothing. Application
`cpus` SHALL parse into the shared `CpuSet` representation; duplicate, offline,
negative, and unrepresentable IDs SHALL be rejected before launch.

#### Scenario: Duplicate application identity is rejected

- **WHEN** two entries share the same `(app, instance)` pair
- **THEN** validation fails with `InvalidArgument`

#### Scenario: Duplicate identifier is rejected

- **WHEN** two applications resolve to the same `app_id`, explicitly or from the
  application name
- **THEN** validation fails with `InvalidArgument`

#### Scenario: Identifier longer than sixteen bytes is rejected

- **WHEN** an `app_id` or resolved application name exceeds sixteen bytes
- **THEN** validation fails with `InvalidArgument`

#### Scenario: Identifier with forbidden characters is rejected

- **WHEN** an `app_id` contains a character outside `A-Z`, `a-z`, `0-9`, `_`, `-`
- **THEN** validation fails with `InvalidArgument`

#### Scenario: Unknown impact value is rejected

- **WHEN** an application sets an impact outside the canonical enumerators
- **THEN** validation fails with `InvalidArgument`

#### Scenario: Unsafe identity or relative run directory is rejected

- **WHEN** `suite_id`, `app`, or `instance` contains path-unsafe characters, or
  `run_dir` or `artifacts_path` is not absolute
- **THEN** validation fails with `InvalidArgument`

#### Scenario: Invalid settings paths are rejected

- **WHEN** the suite `settings_path` is not absolute, or an application
  `settings_path` contains a `..` segment
- **THEN** validation fails with `InvalidArgument`

#### Scenario: Unknown log level is rejected

- **WHEN** the suite or an application sets `log_level` to a value other than the
  canonical lowercase logging levels
- **THEN** validation fails with `InvalidArgument`

#### Scenario: CPU index outside the online set is rejected

- **WHEN** `cpus` contains a negative index, a duplicate, or an index greater than
  or equal to the online CPU count
- **THEN** validation fails with `InvalidArgument`

#### Scenario: CPU above 63 is not rejected merely for its width

- **WHEN** `cpus` contains an online, permitted CPU above 63
- **THEN** validation accepts it and preserves it in the application's `CpuSet`

#### Scenario: Validation failure starts nothing

- **WHEN** any validation rule fails
- **THEN** no instance directory, artifact directory, supervisor, or child process
  is created

## ADDED Requirements

### Requirement: Application settings directory merges over the suite directory

Each application SHALL load settings from defaults, then the suite
`settings_path`, then its own `settings_path`, which replaces the suite value. An
application `settings_path` SHALL be absolute or resolved relative to the manifest
directory. The four fixed files are `logging.json`, `metrics.json`,
`tracing.json`, and `chrono.json`. Absent files SHALL keep defaults; an unreadable
supplied file SHALL fail the launch with `SystemError`, and invalid values SHALL
fail it with `InvalidArgument`.

#### Scenario: Suite settings apply by default

- **WHEN** an application has no settings override and the suite names a
  `settings_path`
- **THEN** its merged settings carry the values from that directory's four files

#### Scenario: Application directory replaces the suite directory

- **WHEN** an application sets its own `settings_path`
- **THEN** its settings load from that directory instead of the suite directory

#### Scenario: Application path is resolved from the manifest directory

- **WHEN** an application `settings_path` is `config/plant` and the manifest lives
  in `/etc/nexigen`
- **THEN** the loader reads the four files from `/etc/nexigen/config/plant/`

#### Scenario: Missing settings files keep defaults

- **WHEN** a supplied settings directory does not contain one of the four files
- **THEN** that subsystem keeps its built-in defaults and the launch continues

#### Scenario: Unreadable settings file fails the launch

- **WHEN** a supplied settings file exists but cannot be read
- **THEN** that application's launch fails with `SystemError` and its impact policy
  applies

#### Scenario: Invalid settings values fail the launch

- **WHEN** a supplied settings file contains a wrong-typed or out-of-range value
- **THEN** that application's launch fails with `InvalidArgument` and its impact
  policy applies

## REMOVED Requirements

### Requirement: Settings sources merge per application

**Reason**: There is one settings directory per source; the global/local pair no
longer exists.

**Migration**: Use `settings_path` on the suite and optionally on each application;
the application value replaces the suite value instead of layering over it.
