# Spec Delta

## MODIFIED Requirements

### Requirement: Manifest launch settings reach each child

Each application SHALL launch with its `args`, `env` additions,
`idle_timeout_s`, and CPU affinity restricted to a non-empty `CpuSet`. The
execution_manager SHALL append `--settings <instance_dir>/settings` after
manifest arguments and `--app-id <id>` beside `--app-name <app>`. Reserved
identity variables SHALL take precedence over manifest `env`. A kernel-rejected
affinity request SHALL fail that application's launch. The execution_manager
SHALL apply the supplied set without choosing scheduling policy or priority.

#### Scenario: Arguments are passed exactly

- **WHEN** an entry supplies arguments containing spaces, quotes, and option-like text
- **THEN** the child receives those arguments in the same order, before the reserved `--settings`, `--app-name`, and `--app-id` flags

#### Scenario: Environment additions are visible to the child

- **WHEN** an entry supplies `env` entries
- **THEN** the child observes them in its environment

#### Scenario: Resolved identifier is passed via argv

- **WHEN** an entry resolves to identifier `CN_LOOP_1`
- **THEN** the child's argv contains `--app-id CN_LOOP_1` and `--app-name <app>`

#### Scenario: Generated settings directory is always passed

- **WHEN** any suite application is launched
- **THEN** its argv contains `--settings <instance_dir>/settings` after the manifest arguments

#### Scenario: Identity variables take precedence

- **WHEN** `env` also sets a `NEXIGEN_*` identity variable
- **THEN** the child observes the execution_manager-assigned identity value

#### Scenario: CPU affinity is restricted

- **WHEN** an entry supplies a non-empty CPU set
- **THEN** the child's allowed CPU set equals that set

#### Scenario: Rejected affinity is a launch failure

- **WHEN** the kernel rejects the requested affinity at launch
- **THEN** that application is reported as failed to launch and its impact policy applies

#### Scenario: Idle timeout terminates the application

- **WHEN** an entry sets a non-zero `idle_timeout_s` and the application outlives it
- **THEN** the application is terminated through the normal stop sequence and its impact policy applies

### Requirement: Effective log level applies to each application

When the suite or an application names `log_level`, the effective value SHALL be
the application value, otherwise the suite value. The execution_manager SHALL
write it into snapshot `logging.json` as `initial_log_level` and SHALL NOT export
`NEXIGEN_LOG_LEVEL`. When neither names a level, the merged settings value SHALL
remain. A narrow environment override supplied to the child SHALL override the
snapshot file value.

#### Scenario: Suite level applies by default

- **WHEN** an application omits `log_level` and the suite sets `log_level` to `debug`
- **THEN** that application's snapshot `logging.json` sets `initial_log_level` to `debug`

#### Scenario: Application level overrides the suite

- **WHEN** the suite sets `log_level` to `info` and the application sets `log_level` to `warning`
- **THEN** that application's snapshot `logging.json` sets `initial_log_level` to `warning`

#### Scenario: Effective level beats settings and environment

- **WHEN** a settings file selects another level, the manifest names `log_level` `debug`, and the execution-manager process environment carries a settings variable
- **THEN** the snapshot `logging.json` records `debug` and the EM environment does not change it

#### Scenario: Explicit child environment override wins over snapshot

- **WHEN** the snapshot sets `initial_log_level` to `debug` and the child environment supplies `NEXIGEN_LOG_LEVEL=warning`
- **THEN** the child application observes `warning`

#### Scenario: Generated logging settings carry the level

- **WHEN** the execution_manager writes `logging.json` for an attempt
- **THEN** `initial_log_level` equals the effective level

#### Scenario: Absent level preserves settings

- **WHEN** neither the suite nor the application names `log_level`
- **THEN** the merged settings level is kept and no `NEXIGEN_LOG_LEVEL` is exported by the execution_manager

### Requirement: Application settings directory merges over the suite directory

Each application SHALL resolve settings from defaults and either the suite
`settings_path` or its own `settings_path`, which replaces the suite value and
resolves relative to the manifest directory. The execution_manager SHALL build
the snapshot without applying environment variables from its own process.
Absent source files SHALL keep defaults; an unreadable supplied file SHALL fail
the launch with `SystemError`, and invalid values with `InvalidArgument`.

#### Scenario: Suite settings apply by default

- **WHEN** an application has no settings override and the suite names a `settings_path`
- **THEN** its snapshot carries the values from that directory's settings files

#### Scenario: Application directory replaces the suite directory

- **WHEN** an application sets its own `settings_path`
- **THEN** its snapshot loads from that directory instead of the suite directory

#### Scenario: Application path is resolved from the manifest directory

- **WHEN** an application `settings_path` is `config/plant` and the manifest lives in `/etc/nexigen`
- **THEN** the builder reads settings from `/etc/nexigen/config/plant/`

#### Scenario: Missing settings files keep defaults

- **WHEN** a supplied settings directory does not contain one of the settings files
- **THEN** that subsystem keeps its built-in defaults and the launch continues

#### Scenario: Execution-manager environment does not leak

- **WHEN** the execution-manager process carries a `NEXIGEN_LOG_LEVEL` or other settings override variable and the manifest does not set it
- **THEN** the snapshot value is unchanged by that variable

#### Scenario: Unreadable settings file fails the launch

- **WHEN** a supplied settings file exists but cannot be read
- **THEN** that application's launch fails with `SystemError` and its impact policy applies

#### Scenario: Invalid settings values fail the launch

- **WHEN** a supplied settings file contains a wrong-typed or out-of-range value
- **THEN** that application's launch fails with `InvalidArgument` and its impact policy applies

## REMOVED Requirements

### Requirement: Generated settings point at the attempt artifacts

**Reason**: The snapshot is now complete with six files, including `chrono.json`
and `supervision.json`, instead of the previous four-file subset.
**Migration**: Consume the new snapshot requirement below; existing consumers of
`logging.json`, `metrics.json`, `tracing.json`, and `application.json` remain
compatible, and `chrono.json`/`supervision.json` are added alongside them.

## ADDED Requirements

### Requirement: Generated settings snapshot points at the attempt artifacts

The execution_manager SHALL write a complete settings snapshot into
`<instance_dir>/settings/` containing `logging.json`, `metrics.json`,
`tracing.json`, `chrono.json`, `supervision.json`, and `application.json`. Every
`sink.path` SHALL be absolute and point inside the current attempt artifact
directory; `log_root_directory` SHALL equal that directory. A settings source's
sink path SHALL NOT redirect an artifact outside the attempt directory.

#### Scenario: Six settings files are written

- **WHEN** an application is launched
- **THEN** the instance `settings/` directory contains all six valid JSON files

#### Scenario: Sink paths point into the attempt directory

- **WHEN** the execution_manager generates the snapshot for attempt `0002`
- **THEN** each `sink.path` starts with that attempt's artifact directory and ends with the corresponding stream name

#### Scenario: External sink paths are overridden

- **WHEN** a global or local settings file names a sink outside the attempt directory
- **THEN** the generated file uses the attempt artifact path instead

#### Scenario: Chrono attachment settings are preserved

- **WHEN** the selected settings source supplies chrono time-base attachment settings and the suite binds no `time_base`
- **THEN** the snapshot `chrono.json` carries those resolved settings, including source `segment_name` and per-application domains/timeouts

#### Scenario: Suite time-base segment is applied

- **WHEN** the suite manifest binds `time_base.process` and resolves `time_base.segment`
- **THEN** the snapshot `chrono.json` uses that segment as `segment_name` while keeping the application's `required_domains`, `stale_after_ns`, and `holdover_ns`

#### Scenario: Supervision function group is written

- **WHEN** an application belongs to a Function Group
- **THEN** the snapshot `supervision.json` carries that group as `function_group` plus any source channel overrides
