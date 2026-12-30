# Spec Delta

## RENAMED Requirements

- FROM: `### Requirement: Typical iceoryx2 suite profile omits file sinks`
- TO: `### Requirement: Typical COM suite profile omits file sinks`

## MODIFIED Requirements

### Requirement: Each attempt writes to a new artifact directory

Every launch attempt SHALL write runtime artifacts to `<artifacts_path>/<suite_id>/<app>/<instance>/attempt-<NNNN>/`, numbered from `0001`. That directory SHALL contain `stdout.log` and `stderr.log`, plus `app.jsonl`, `metrics.jsonl`, and `traces.jsonl` when file sinks are configured; `chrono.jsonl` only when suite time-base history exists. A restart SHALL increment the attempt number in a new directory without overwriting earlier attempts.

#### Scenario: First attempt uses attempt-0001

- **WHEN** an application starts for the first time
- **THEN** its runtime artifacts are written under the `attempt-0001` directory

#### Scenario: Iceoryx2-only attempt creates only process streams

- **WHEN** a COM-only application starts
- **THEN** the attempt directory contains `stdout.log` and `stderr.log` and no per-application JSONL telemetry streams

#### Scenario: Restart creates the next attempt directory

- **WHEN** an application is restarted
- **THEN** the new process writes to `attempt-0002` with fresh files and the previous files remain unchanged

#### Scenario: Control files stay in the instance directory

- **WHEN** artifacts are written under `artifacts_path`
- **THEN** `resource.json`, `exit.json`, and `settings/` remain in `<run_dir>/<app>/<instance>/`

### Requirement: Typical COM suite profile omits file sinks

In the typical suite profile, application telemetry settings SHALL configure
`sinks.com` and SHALL omit `sinks.file`. The execution manager SHALL
preserve configured COM sink settings in the generated per-attempt
snapshot, SHALL NOT generate file-sink fields or `app.jsonl`/`metrics.jsonl`/
`traces.jsonl` sinks, and SHALL NOT pre-create those telemetry stream files for
the attempt. File sinks SHALL be generated only when explicitly configured in
the selected settings source.

#### Scenario: Iceoryx2-only snapshot is generated

- **WHEN** a suite application uses the typical COM profile and no `sinks.file` is configured
- **THEN** the generated `logging.json`, `metrics.json`, and `tracing.json` carry the preserved `sinks.com` settings and no file-sink fields

#### Scenario: File telemetry streams are not pre-created

- **WHEN** a COM-only application is launched
- **THEN** its attempt directory contains `stdout.log` and `stderr.log` but no empty `app.jsonl`, `metrics.jsonl`, or `traces.jsonl` file is created by the EM

#### Scenario: Explicit file sink remains possible

- **WHEN** a settings source explicitly configures `sinks.file`
- **THEN** the generated snapshot contains the file-sink section with paths resolved inside the attempt directory

### Requirement: Suite telemetry profile directory

The execution manager SHALL generate one suite-level telemetry profile at
`<artifacts_path>/<suite_id>/telemetry/` containing `logging.json`,
`metrics.json`, and `tracing.json`, built from `settings_path` without inheriting
the execution manager's process environment and after `settings_digests`
verification, before starting the detached supervisor. No per-application
settings snapshot SHALL be generated for RootFG applications.

#### Scenario: Profile directory is generated before the supervisor

- **WHEN** a valid suite starts with a `settings_path`
- **THEN** `<artifacts_path>/<suite_id>/telemetry/` contains all three JSON files before the detached supervisor starts and each preserves configured COM sinks

#### Scenario: Environment does not leak into the profile

- **WHEN** the execution manager environment sets a telemetry override variable
- **THEN** the generated suite profile is unaffected by that variable

#### Scenario: RootFG receives no app snapshot

- **WHEN** RootFG daemons are launched
- **THEN** no `logging.json`, `metrics.json`, `tracing.json`, `chrono.json`, `supervision.json`, or `application.json` snapshot is generated under their instance `settings/` directory

#### Scenario: RootFG daemons accept identity and profile flags

- **WHEN** `chronod`, `sm`, or `phmd` is launched as a RootFG application
- **THEN** its strict CLI parser accepts the appended `--app-id` and `--telemetry-settings` arguments and starts successfully
