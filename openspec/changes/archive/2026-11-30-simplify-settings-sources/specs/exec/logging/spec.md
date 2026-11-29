# Spec Delta

## ADDED Requirements

### Requirement: ExecutionManager level follows the manifest, then the settings directory

The execution_manager SHALL select its level in this order: suite-level
`log_level`; otherwise `initial_log_level` from `<settings_path>/logging.json`;
otherwise `info`. With `--suite-dir`, the settings path SHALL come from
`suite.json`. An absent or invalid manifest, absent level, or unreadable settings
file SHALL fall through to `info`. Per-application `log_level` values SHALL NOT
change execution_manager logging.

#### Scenario: Explicit suite level wins

- **WHEN** the manifest sets `log_level` to `debug` and the settings file sets
  `info`
- **THEN** execution_manager records at debug and above are written

#### Scenario: Settings level applies when the manifest omits it

- **WHEN** a valid manifest omits `log_level` and its logging settings file sets
  `warning`
- **THEN** execution_manager logging uses `warning`

#### Scenario: Missing settings fall through to info

- **WHEN** the manifest omits `log_level` and no readable logging settings exist
- **THEN** execution_manager logging uses `info`

#### Scenario: Suite directory uses recorded settings

- **WHEN** `--suite-dir` points at a suite whose `suite.json` records a settings
  path with `initial_log_level` `error`
- **THEN** execution_manager logging uses `error`

#### Scenario: Application level does not affect the execution_manager

- **WHEN** an application entry sets `log_level` to `verbose` while the suite level
  and logging settings omit a level
- **THEN** execution_manager logging remains at `info`

### Requirement: Suite logging settings supply operational fields

When `<settings_path>/logging.json` is readable, the execution_manager SHALL use
its `initial_log_level` as the level fallback, its canonical `worker_thread` or
legacy `flush_cpu_affinity` as the logger-worker fallback, its
`max_file_size_bytes` for size segmentation, and its throttle settings. Path, file
name, and scheduled rotation SHALL remain execution_manager-specific. An invalid
or unreadable file SHALL produce a warning and SHALL NOT fail the command.

#### Scenario: Operational fields are applied

- **WHEN** the settings file sets a debug level, a logger worker thread spec, a
  maximum size, and a throttle
- **THEN** execution_manager logging uses those values while still writing
  `execution_manager.jsonl` under the execution_manager path

#### Scenario: Legacy affinity remains readable

- **WHEN** the settings file supplies only `flush_cpu_affinity`
- **THEN** the execution_manager normalizes it into the logger worker CPU set with
  best-effort application

#### Scenario: Missing settings file keeps execution_manager defaults

- **WHEN** no logging settings file exists
- **THEN** execution_manager logging uses the manifest level or `info`, no logger
  pinning or scheduler request, no size limit, and no throttle

#### Scenario: Invalid settings file is non-fatal

- **WHEN** the settings file contains invalid values
- **THEN** a warning is recorded, valid defaults are used, and the command and
  suite continue

#### Scenario: ExecutionManager identity is not overridden by the file

- **WHEN** the manifest sets `execution_manager_name` and the settings file is
  read
- **THEN** `execution_manager.jsonl` carries the `execution_manager_name` value as
  its app field, unaffected by any logging setting

## MODIFIED Requirements

### Requirement: Manifest configures execution_manager thread affinity

The manifest MAY carry canonical `execution_manager_control_thread` and
`execution_manager_logger_thread` specs and legacy
`execution_manager_control_cpus`/`execution_manager_logger_cpus` lists. The
execution_manager SHALL apply the control spec on its CLI/suite-supervisor calling
thread before the control loop and the logger spec through the normal logger
worker startup. Canonical specs SHALL take precedence over legacy
execution_manager lists; logger affinity falls back to the suite logging worker
settings when neither is supplied. Empty CPU sets mean no affinity request.
Application processes and per-instance supervisors MUST NOT inherit a
execution_manager control pin, and a child without explicit `cpus` SHALL retain
the existing full-online-CPU reset behavior. ExecutionManager SHALL only apply
supplied values, never calculate an RT schedule.

#### Scenario: Control thread is pinned

- **WHEN** `execution_manager_control_thread` supplies a name, CPUs, and scheduler
  attributes
- **THEN** the CLI or suite-supervisor control thread applies them before its
  control loop

#### Scenario: Logger worker is pinned

- **WHEN** `execution_manager_logger_thread` supplies a name, CPUs above 63, and
  scheduler attributes
- **THEN** the FileLogger worker applies the complete spec before writing

#### Scenario: Logger falls back to global affinity

- **WHEN** no canonical or legacy execution_manager logger placement is supplied
  and the suite logging settings file supplies worker affinity
- **THEN** the logger worker uses that setting's CPU set

#### Scenario: Applications keep their own affinity

- **WHEN** a supervised application has no explicit `cpus` and the
  execution_manager control thread is pinned
- **THEN** the application receives the normal full online-CPU reset rather than
  the execution_manager's pin

#### Scenario: Empty lists mean no pinning

- **WHEN** both execution_manager thread specs have empty CPU sets and the logging
  settings file has no affinity
- **THEN** the control thread and logger worker retain inherited placement

## REMOVED Requirements

### Requirement: ExecutionManager level follows manifest, then global settings

**Reason**: Superseded by "ExecutionManager level follows the manifest, then the
settings directory" with single-file wording.

**Migration**: None; the precedence is manifest level, then the settings file,
then `info`.

### Requirement: Global logging settings supply operational fields

**Reason**: Superseded by "Suite logging settings supply operational fields".

**Migration**: None; the operational fields and their fallbacks are unchanged.
