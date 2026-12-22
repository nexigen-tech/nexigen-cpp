# Spec Delta

## MODIFIED Requirements

### Requirement: Manifest configures execution_manager thread affinity

Manifest MAY carry canonical `execution_manager_control_thread` and legacy
`execution_manager_control_cpus`. ExecutionManager SHALL apply the control spec before
the loop. Its logger worker SHALL use `background_cpu_affinity`, not
`execution_manager_logger_thread`. Canonical specs beat legacy lists; empty sets mean no
affinity. Children/supervisors MUST NOT inherit a control pin; a child without `cpus`
resets to all CPUs. ExecutionManager applies values only, never calculating scheduling
policy.

#### Scenario: Control thread is pinned

- **WHEN** `execution_manager_control_thread` supplies a name, CPUs, and scheduler
  attributes
- **THEN** the CLI or suite-supervisor control thread applies them before its
  control loop

#### Scenario: Logger worker is pinned

- **WHEN** the manifest supplies a suite `background_cpu_affinity`
- **THEN** the execution_manager FileLogger worker applies that CPU set before
  writing and requests no scheduler policy or priority

#### Scenario: Logger falls back to global affinity

- **WHEN** no suite background pool and no execution_manager logger placement is
  supplied
- **THEN** the logger worker keeps inherited placement and logging settings do
  not pin it

#### Scenario: Applications keep their own affinity

- **WHEN** a supervised application has no explicit `cpus` and the
  execution_manager control thread is pinned
- **THEN** the application receives the normal full online-CPU reset rather than
  the execution_manager's pin

#### Scenario: Empty lists mean no pinning

- **WHEN** the control spec has an empty CPU set and the suite background pool is
  empty
- **THEN** the control thread and logger worker retain inherited placement

### Requirement: Suite metadata preserves execution_manager affinity

`suite.json` SHALL record canonical execution_manager control and logger thread specs
and the suite `background_cpu_affinity` pool so `--suite-dir` applies the same
configuration without the manifest. The logger spec SHALL stay a compatibility record;
`--suite-dir` SHALL use the recorded background pool for the logger worker and keep
reading legacy recorded CPU lists. The specs SHALL follow `to_string`, formatter and
non-throwing JSON round-trip mandates through their containing metadata.

#### Scenario: Suite directory reproduces affinity

- **WHEN** `--suite-dir` reads a `suite.json` with a named execution_manager
  control spec on CPUs above 63 and a background pool
- **THEN** the CLI applies the recorded control spec and the logger uses the
  recorded background pool

#### Scenario: Legacy suite metadata remains readable

- **WHEN** an older `suite.json` contains only `execution_manager_control_cpus`
  and `execution_manager_logger_cpus`
- **THEN** those lists are normalized into best-effort thread specs and the
  logger worker keeps inherited placement

#### Scenario: Missing execution_manager lists mean no pinning

- **WHEN** recorded suite metadata has no execution_manager thread configuration
  and no background pool
- **THEN** `--suite-dir` leaves both threads with inherited attributes

### Requirement: Affinity failures are non-fatal warnings

Under default `BestEffort`, an out-of-range CPU, duplicate entry, scheduler or kernel
affinity rejection for the control thread or legacy helpers SHALL warn and SHALL NOT
stop supervision or change application affinity. Warnings SHALL report each
`ThreadApplyReport` attribute (requested, applied, failed, first error) and SHALL NOT
claim "unpinned" or "invalid cpus" when another attribute failed or some applied.
Explicit `Required` failure SHALL abort initialization before launch.

#### Scenario: Invalid control CPU is ignored

- **WHEN** best-effort control placement contains an index outside the online set
- **THEN** a warning is recorded, the control thread is not pinned, and the command proceeds

#### Scenario: Invalid logger CPU is ignored

- **WHEN** a best-effort suite background pool contains an index the logger cannot use
- **THEN** a warning is recorded and the logger runs without pinning

#### Scenario: Kernel rejection is ignored

- **WHEN** the kernel rejects requested best-effort affinity or scheduling
- **THEN** a warning/startup report identifies the failed attribute and the process continues with any applied attributes

#### Scenario: Scheduler rejection is reported by attribute

- **WHEN** a best-effort scheduler request is rejected while the CPU set and name are valid
- **THEN** the warning names the scheduler attribute (not "cpus") and the process continues

#### Scenario: Partial application is reported accurately

- **WHEN** name and affinity apply but the scheduler is rejected under `BestEffort`
- **THEN** the warning reports the applied name and affinity and the failed scheduler separately rather than stating the thread is unpinned

#### Scenario: Required control or logger failure aborts initialization

- **WHEN** a required execution_manager control attribute or legacy helper cannot be applied during suite start
- **THEN** initialization returns `SystemError` before applications launch and no non-RT fallback is presented as success

#### Scenario: Applications are not affected by a failed pin

- **WHEN** execution_manager pinning fails
- **THEN** applications still receive their configured or full CPU set

### Requirement: ExecutionManager level follows the manifest, then the settings directory

ExecutionManager SHALL select its level: suite `log_level`; else `initial_log_level`
merged from `<settings_path>/logging.json` and environment; else `info`. With
`--suite-dir`, the settings path comes from `suite.json`. `loaded` SHALL NOT gate the
level: environment-only `NEXIGEN_LOG_LEVEL` applies without a file. Absent/invalid
manifest, no merged level, or unreadable file without environment level falls through to
`info`. Per-application `log_level` SHALL NOT change execution_manager logging.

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

Merged settings SHALL map via `apply_to` for `initial_log_level`,
`worker_poll_interval_us`, `spam_protection`. ExecutionManager SHALL override name, base
dir, file, scheduled rotation and level, applying `max_file_size_bytes` only when
`max_file_size_set` is true. Logger placement uses the suite background pool;
`FileLoggerConfig::throttle` SHALL NOT derive from `spam_protection`. `loaded` SHALL NOT
gate fields; invalid fields keep defaults, valid fields apply, diagnostics warn without
failing.

#### Scenario: Operational fields are applied

- **WHEN** the settings file sets a debug level, a poll interval, a maximum size,
  and an anti-spam quota
- **THEN** execution_manager logging uses those values while still writing
  `execution_manager.jsonl` under the execution_manager path

#### Scenario: Legacy affinity remains readable

- **WHEN** the settings file supplies only `flush_cpu_affinity`
- **THEN** the document is read without failing and the value applies no logger
  placement; the suite background pool remains the only source

#### Scenario: Environment-only operational fields apply

- **WHEN** no settings file exists and `NEXIGEN_LOG_LEVEL` and
  `NEXIGEN_LOG_MAX_FILE_SIZE_BYTES` are set
- **THEN** the execution_manager applies the environment level and size while
  keeping its own path, file name, rotation and background pool

#### Scenario: Missing settings file keeps execution_manager defaults

- **WHEN** no logging settings file exists and no logging environment override is
  set
- **THEN** execution_manager logging uses the manifest level or `info`, the suite
  background pool for placement, no size limit, no synthesized throttle, and the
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
