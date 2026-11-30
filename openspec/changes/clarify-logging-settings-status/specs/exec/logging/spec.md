# Spec Delta

## MODIFIED Requirements

### Requirement: ExecutionManager level follows the manifest, then the settings directory

The execution_manager SHALL select its level in this order: suite-level
`log_level`; otherwise `initial_log_level` merged from
`<settings_path>/logging.json` and the environment; otherwise `info`. With
`--suite-dir`, the settings path SHALL come from `suite.json`. `loaded` SHALL NOT
gate the level: an environment-only `NEXIGEN_LOG_LEVEL` applies when no file
exists. An absent or invalid manifest, no merged level, or an unreadable settings
file with no environment level SHALL fall through to `info`. Per-application
`log_level` values SHALL NOT change execution_manager logging.

#### Scenario: Explicit suite level wins

- **WHEN** the manifest sets `log_level` to `debug` and the settings file sets
  `info`
- **THEN** execution_manager records at debug and above are written

#### Scenario: Settings level applies when the manifest omits it

- **WHEN** a valid manifest omits `log_level` and its logging settings file sets
  `warning`
- **THEN** execution_manager logging uses `warning`

#### Scenario: Environment level applies without a settings file

- **WHEN** the manifest omits `log_level`, no settings file exists, and
  `NEXIGEN_LOG_LEVEL=debug` is set
- **THEN** execution_manager logging uses `debug`

#### Scenario: Missing settings fall through to info

- **WHEN** the manifest omits `log_level` and no file or environment supplies a
  logging level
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

When merged logging settings are available from `<settings_path>/logging.json` or
the environment, the execution_manager SHALL map them through the shared
`apply_to` helper for `initial_log_level`, worker affinity (canonical
`worker_thread` or legacy `flush_cpu_affinity`), `worker_poll_interval_us` and
`spam_protection`. It SHALL then override the application name, base directory,
file name, scheduled rotation and effective level, and SHALL apply
`max_file_size_bytes` only when `max_file_size_set` is true; otherwise size
segmentation stays disabled. It SHALL NOT synthesize `FileLoggerConfig::throttle`
from `spam_protection`. `loaded` SHALL NOT gate any field. An invalid field SHALL
keep its default while valid fields still apply; each diagnostic and an
unreadable file SHALL produce a warning and SHALL NOT fail the command. Path, file
name and scheduled rotation SHALL remain execution_manager-specific.

#### Scenario: Operational fields are applied

- **WHEN** the settings file sets a debug level, a logger worker thread spec, a
  poll interval, a maximum size, and an anti-spam quota
- **THEN** execution_manager logging uses those values while still writing
  `execution_manager.jsonl` under the execution_manager path

#### Scenario: Legacy affinity remains readable

- **WHEN** the settings file supplies only `flush_cpu_affinity`
- **THEN** the execution_manager normalizes it into the logger worker CPU set with
  best-effort application

#### Scenario: Environment-only operational fields apply

- **WHEN** no settings file exists and `NEXIGEN_LOG_LEVEL`,
  `NEXIGEN_LOG_MAX_FILE_SIZE_BYTES` and `NEXIGEN_LOG_CPU_AFFINITY` are set
- **THEN** the execution_manager applies the environment level, size and affinity
  while keeping its own path, file name and rotation

#### Scenario: Missing settings file keeps execution_manager defaults

- **WHEN** no logging settings file exists and no logging environment override is
  set
- **THEN** execution_manager logging uses the manifest level or `info`, no logger
  pinning or scheduler request, no size limit, no synthesized throttle, and the
  default anti-spam policy

#### Scenario: Invalid settings file is non-fatal

- **WHEN** the settings file contains an invalid value next to valid ones
- **THEN** a warning is recorded, every valid field is used, the invalid field
  keeps its default, and the command and suite continue

#### Scenario: Anti-spam settings do not become a file throttle

- **WHEN** merged settings enable a `spam_protection` quota
- **THEN** the execution_manager logger carries that anti-spam policy and leaves
  `FileLoggerConfig::throttle` disabled

#### Scenario: ExecutionManager identity is not overridden by the file

- **WHEN** the manifest sets `execution_manager_name` and the settings file is
  read
- **THEN** `execution_manager.jsonl` carries the `execution_manager_name` value as
  its app field, unaffected by any logging setting
