# execution_manager/logging Specification

## Purpose

Defines how `nexigen-exec` records its own CLI and suite-supervisor diagnostics in a durable JSONL log, including level and path selection, fallback behavior, event coverage, and a fork-safe logger lifecycle.

## Requirements

### Requirement: ExecutionManager diagnostics use the project file logger

`nexigen-exec` SHALL write its own diagnostics through `nexigen::logging::FileLogger` with the application name taken from the manifest `execution_manager_name` (default `nexigen-exec` when absent), file name `execution_manager.jsonl`, and scheduled rotation disabled. The output SHALL be append-only JSON lines, and it SHALL NOT contain application log records. Size-based segmentation MAY occur only when global logging settings supply a non-zero maximum file size.

#### Scenario: Suite run writes execution_manager.jsonl

- **WHEN** a valid suite is started
- **THEN** `<artifacts_path>/<suite_id>/execution_manager.jsonl` exists and contains one JSON object per execution_manager event

#### Scenario: Records are append-only

- **WHEN** the same suite is started or operated again
- **THEN** new records are appended and earlier records remain unchanged

#### Scenario: Application logs stay separate

- **WHEN** an application writes its own `app.jsonl`
- **THEN** execution_manager events are not written into that file and application records are not written into `execution_manager.jsonl`

### Requirement: Log location follows the manifest and suite metadata

The execution_manager SHALL write `execution_manager.jsonl` under `<artifacts_path>/<suite_id>/` when a valid suite manifest or a readable `suite.json` supplies both values. With `--suite-dir`, those values SHALL come from `suite.json`. When the manifest is absent or invalid, or `suite.json` is unreadable, the execution_manager SHALL use `<cwd>/.nexigen-exec/execution_manager.jsonl`.

#### Scenario: Valid manifest selects the suite artifact directory

- **WHEN** `start` or `stop` receives a valid manifest
- **THEN** the execution_manager log path is `<artifacts_path>/<suite_id>/execution_manager.jsonl`

#### Scenario: Suite directory selects the recorded artifact path

- **WHEN** `status` or `stop` receives `--suite-dir` with readable `suite.json`
- **THEN** the execution_manager log path is derived from that document's `artifacts_path` and `suite_id`

#### Scenario: Missing manifest uses the working-directory fallback

- **WHEN** a single-instance command is used, or the manifest is absent or invalid
- **THEN** the execution_manager log path is `<cwd>/.nexigen-exec/execution_manager.jsonl`

#### Scenario: Unreadable suite metadata uses the fallback

- **WHEN** `--suite-dir` points at a directory without readable `suite.json`
- **THEN** the execution_manager log path is the working-directory fallback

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

### Requirement: CLI commands record their outcome

`start`, `stop`, and `status` SHALL emit at least one record naming the command, its mode or target, and its result. Failures SHALL be recorded at warning or error level. Option-parsing failures that occur before a log location is resolved MAY remain stderr-only.

#### Scenario: Successful suite start is recorded

- **WHEN** `start --config` succeeds
- **THEN** `execution_manager.jsonl` contains a start record naming the suite and target directory

#### Scenario: Successful single-instance start is recorded

- **WHEN** single-instance `start` succeeds
- **THEN** the fallback execution_manager log contains a start record naming the instance directory

#### Scenario: Stop and status are recorded

- **WHEN** `stop` or `status` completes
- **THEN** a record names the command, target, and resulting state or stop outcome

#### Scenario: Command failure is recorded

- **WHEN** `start`, `stop`, or `status` fails
- **THEN** a warning or error record names the command and the failure reason

### Requirement: Suite supervisor records lifecycle and policy events

The detached suite supervisor SHALL record suite start, application launch and exit, retry scheduling, whole-suite restart, final stop or failure, and forced stop. Records SHALL name the application and instance when applicable and include the attempt or resulting state when known.

#### Scenario: Application exit is recorded

- **WHEN** a supervised application exits
- **THEN** a record names the application, instance, attempt, and exit code or signal

#### Scenario: Retry and failure decisions are recorded

- **WHEN** a retry is scheduled or an application is marked failed
- **THEN** a record names the application, attempt, impact level, and resulting state

#### Scenario: Whole-suite restart is recorded

- **WHEN** a `failure` application triggers a whole-suite restart
- **THEN** records show the triggering application, the consumed suite attempt, and the relaunch

#### Scenario: Stop and forced stop are recorded

- **WHEN** a suite is stopped normally or through the forced path
- **THEN** a record names the final state and the stop reason

### Requirement: Logger lifecycle is fork-safe

After logging is initialized, the execution_manager SHALL flush and join the logger worker before every `fork`, then reinitialize logging in the parent. Before `_exit` it SHALL flush accepted records. A logger worker thread MUST NOT be inherited across `fork`.

#### Scenario: Restart does not inherit a logger thread

- **WHEN** the suite supervisor restarts an application or the whole suite while logging is active
- **THEN** the logger worker is stopped before the fork and a new logger is initialized afterwards

#### Scenario: Pre-restart records are durable

- **WHEN** a restart is triggered after execution_manager records were accepted
- **THEN** those records are present in `execution_manager.jsonl` and restart records follow them

#### Scenario: Final records survive process exit

- **WHEN** the supervisor exits through `_exit`
- **THEN** records accepted before that exit are present in `execution_manager.jsonl`

### Requirement: Logging is best-effort

Logging failures MUST NOT change command exit codes, suite policy, application processes, or supervision results. If the primary location cannot be used, the execution_manager SHALL try `<cwd>/.nexigen-exec/execution_manager.jsonl`; if that also fails, it SHALL continue with stderr diagnostics and no file.

#### Scenario: Unwritable primary path falls back

- **WHEN** the suite artifact directory cannot be written
- **THEN** the command and suite behavior are unchanged and the fallback log is attempted

#### Scenario: Both locations fail without changing outcome

- **WHEN** neither the primary nor fallback path can be written
- **THEN** the command still returns its normal result and supervision continues

#### Scenario: Runtime write failure does not stop supervision

- **WHEN** the logger reports a write or flush failure while the suite runs
- **THEN** applications and restart policy continue normally

### Requirement: ExecutionManager logging is cold path only

ExecutionManager logging SHALL execute only on CLI control paths and in the detached suite supervisor. It MUST NOT be called from an application tick, producer, snapshot, or sink callback and MUST NOT add work to application hot paths.

#### Scenario: Application hot paths are untouched

- **WHEN** a supervised application runs its tick loop
- **THEN** no execution_manager log formatting, enqueue, flush, or file I/O occurs in that loop

#### Scenario: Only execution_manager processes write the execution_manager log

- **WHEN** a suite is running
- **THEN** `execution_manager.jsonl` is written only by `nexigen-exec` CLI and supervisor processes

### Requirement: State write failures are reported

Every execution_manager JSON state write SHALL report a failure through the execution_manager warning
channel before returning the error. When execution_manager logging is active the warning
SHALL be a warning-level record in `execution_manager.jsonl`; otherwise it SHALL be one
`nexigen-exec:` line on standard error.

#### Scenario: Failed suite state write is recorded

- **WHEN** the suite supervisor cannot write `suite-state.json`
- **THEN** `execution_manager.jsonl` contains a warning that names the failed write

#### Scenario: Failed suite exit write is recorded

- **WHEN** the suite supervisor cannot write `suite-exit.json`
- **THEN** `execution_manager.jsonl` contains a warning that names the failed write

#### Scenario: Failed instance exit write is recorded

- **WHEN** a supervisor cannot write `exit.json`
- **THEN** the failure is reported through the execution_manager warning channel

#### Scenario: Successful writes stay quiet

- **WHEN** a state write succeeds
- **THEN** no warning is emitted for that write

### Requirement: ExecutionManager level follows the manifest, then the settings directory

ExecutionManager SHALL select its level from suite `log_level`, else
`initial_log_level` in the suite telemetry profile or
`<settings_path>/logging.json`, merged with environment overrides, else `info`.
With `--suite-dir`, the path comes from `suite.json` or recorded artifacts.
Environment-only `NEXIGEN_LOG_LEVEL` SHALL apply without a file and `loaded`
SHALL NOT gate the level; missing/invalid settings fall through to `info`.
Per-application `log_level` SHALL NOT affect logging.

#### Scenario: Explicit suite level wins

- **WHEN** the manifest sets `log_level` to `debug` and the suite telemetry profile sets `info`
- **THEN** execution_manager records at debug and above are written

#### Scenario: Settings level applies when the manifest omits it

- **WHEN** a valid manifest omits `log_level` and its suite telemetry profile or logging settings file sets `warning`
- **THEN** execution_manager logging uses `warning`

#### Scenario: Environment level applies without a settings file

- **WHEN** the manifest omits `log_level`, no profile or settings file exists, and `NEXIGEN_LOG_LEVEL=debug` is set
- **THEN** execution_manager logging uses `debug`

#### Scenario: Missing settings fall through to info

- **WHEN** the manifest omits `log_level` and no profile, file, or environment supplies a logging level
- **THEN** execution_manager logging uses `info`

#### Scenario: Suite directory uses recorded settings

- **WHEN** `--suite-dir` points at a suite whose suite telemetry profile or settings file has `initial_log_level` `error`
- **THEN** execution_manager logging uses `error`

#### Scenario: Application level does not affect the execution_manager

- **WHEN** an application entry sets `log_level` to `verbose` while the suite level and profile omit a level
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

### Requirement: Suite telemetry profile is the execution manager logging source

The execution manager SHALL read logging settings from the suite telemetry profile `<artifacts_path>/<suite_id>/telemetry/logging.json` in suite mode, applying operational field mapping, manifest `log_level`/identity overrides, `execution_manager.jsonl` path, and suite background pool placement. `stop`/`status` SHALL reuse the existing profile or fallback; single-instance commands SHALL use `<cwd>/.nexigen-exec/`.

#### Scenario: Suite supervisor uses the generated profile

- **WHEN** `start --config` runs with a valid suite telemetry profile
- **THEN** the detached supervisor applies the profile's operational logging fields while continuing to write `execution_manager.jsonl` under the suite artifact directory

#### Scenario: Stop and status reuse the existing profile

- **WHEN** `stop` or `status` runs with `--suite-dir`
- **THEN** it resolves and uses the existing suite telemetry profile or falls back to `<cwd>/.nexigen-exec/` when absent

#### Scenario: Profile does not carry a different identity

- **WHEN** the manifest sets `execution_manager_name` to `EM_SUITE_A`
- **THEN** execution_manager log records carry `EM_SUITE_A` regardless of profile contents

### Requirement: Execution manager log replay and live mirror

After a fresh `Recording` heartbeat, the suite supervisor SHALL flush `execution_manager.jsonl`, cut at a whole-line boundary, replay `[0, cut)` as `LogFrame`s with `app_id` equal to the resolved `exec_manager`, then enable a live mirror on the run-scoped log service. Replay SHALL run in bounded supervisor-tick chunks and live records SHALL wait until drain.

#### Scenario: Early log lines replay before live mirror

- **WHEN** `execution_manager.jsonl` has lines before the recorder heartbeat appears
- **THEN** the supervisor flushes the file, fixes the cut at whole lines, replays `[0, cut)` as `LogFrame`s, and only after draining starts live mirroring

#### Scenario: Replay and live records do not duplicate across the cut

- **WHEN** live logging starts after replay completes
- **THEN** backlog lines are not written again by the live mirror and new records appear as live `LogFrame`s

#### Scenario: CLI records after the cut stay durable-only

- **WHEN** a CLI command appends a record after the replay cut was computed
- **THEN** that record is present in `execution_manager.jsonl` but is not replayed by the supervisor

#### Scenario: Degradation and completion are logged

- **WHEN** mirroring fails or replay finishes
- **THEN** `execution_manager.jsonl` records `event=telemetry_mirror_degraded` or `event=telemetry_replay_completed`

#### Scenario: Durable file remains primary

- **WHEN** the recorder is absent or its transport is unavailable
- **THEN** `execution_manager.jsonl` continues to receive every execution manager record and supervision is unchanged

### Requirement: Composite log mirror is suspended across fork

Before every `fork`, the suite supervisor SHALL suspend both the durable `FileLogger` and the live `Iceoryx2Logger` mirror, stopping and joining their workers and releasing transport handles without losing accepted records. In the parent it SHALL recreate/resume both workers with the original configuration; no logger worker thread SHALL be inherited by a child.

#### Scenario: Restart suspends both mirror workers

- **WHEN** the supervisor restarts an application or the whole suite while the mirror is active
- **THEN** both logger workers are stopped and joined and the transport handles are released before `fork`, and both workers are active again in the parent afterwards

#### Scenario: Accepted records survive suspension

- **WHEN** records are accepted before suspension and then the supervisor forks
- **THEN** those records are durable in `execution_manager.jsonl` and, when replay/live is active, handled without loss by the mirror lifecycle

#### Scenario: Child inherits no logger thread

- **WHEN** a restarted child process starts
- **THEN** it has no inherited logger worker or transport handle from the parent
