# Spec Delta

## MODIFIED Requirements

### Requirement: ExecutionManager level follows the manifest, then the settings directory

ExecutionManager SHALL select its level: suite `log_level`; else
`initial_log_level` from the suite telemetry profile
`<artifacts_path>/<suite_id>/telemetry/logging.json` (or the existing
`<settings_path>/logging.json` source when no profile exists), merged with
environment overrides; else `info`. With `--suite-dir`, the profile/settings path
comes from `suite.json` or the recorded artifacts path. `loaded` SHALL NOT gate the
level: environment-only `NEXIGEN_LOG_LEVEL` applies without a file.
Absent/invalid manifest, no merged level, or unreadable file without environment
level falls through to `info`. Per-application `log_level` SHALL NOT change
execution_manager logging.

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

## ADDED Requirements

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
