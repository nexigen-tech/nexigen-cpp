# Spec Delta

## MODIFIED Requirements

### Requirement: RootFG foundation processes use explicit startup arguments

Applications whose `function_group` is `RootFG` SHALL be launched with the
manifest `startup_configs[].args` and `env`, the reserved `NEXIGEN_*`
environment identity variables, and `--app-id <resolved app_id>`. Non-recorder
RootFG daemons SHALL also receive `--telemetry-settings <artifacts_path>/<suite_id>/telemetry`.
They SHALL NOT receive the automatic application
`--settings <instance_dir>/settings` or `--app-name` arguments, and the
application settings snapshot SHALL NOT be required or generated for them.

#### Scenario: RootFG daemon receives only its manifest arguments

- **WHEN** a RootFG application is launched with `args` naming its own config file
- **THEN** its argv contains those arguments plus `--app-id` (and `--telemetry-settings` for a non-recorder daemon), without automatic `--settings` or `--app-name`

#### Scenario: Regular application still receives the snapshot path

- **WHEN** a non-RootFG application is launched
- **THEN** the EM appends `--settings <instance_dir>/settings`, `--app-id`, and `--app-name` as before

#### Scenario: RootFG daemon rejects nothing due to EM flags

- **WHEN** `nexigen-recd`, `nexigen-chronod`, `nexigen-sm`, or `nexigen-phmd` is declared as a RootFG application
- **THEN** its strict CLI parser accepts the `--app-id` (and, for non-recorder daemons, `--telemetry-settings`) argument appended by the EM and starts successfully

## ADDED Requirements

### Requirement: Execution manager identifier in the suite manifest

`SuiteManifest` SHALL accept an optional `exec_manager` field defaulting to `exec_manager`. The value SHALL obey the same identifier rules as `app_id` and SHALL participate in suite identifier uniqueness together with every application `app_id`, rejecting a collision with `InvalidArgument`.

#### Scenario: Default execution manager identifier is used

- **WHEN** a manifest omits `exec_manager`
- **THEN** the resolved identifier is `exec_manager` and is used for the execution manager's own telemetry

#### Scenario: Collision with an application identifier is rejected

- **WHEN** an application declares `app_id: exec_manager` while `exec_manager` resolves to `exec_manager`
- **THEN** suite validation fails with `InvalidArgument` and no process starts

#### Scenario: Custom execution manager identifier round-trips

- **WHEN** a manifest sets `exec_manager: EM_SUITE_A`
- **THEN** serialization, parsing, and diagnostics preserve `EM_SUITE_A`

### Requirement: Suite telemetry profile directory

The execution manager SHALL generate one suite-level telemetry profile at
`<artifacts_path>/<suite_id>/telemetry/` containing `logging.json`,
`metrics.json`, and `tracing.json`, built from `settings_path` without inheriting
the execution manager's process environment and after `settings_digests`
verification, before starting the detached supervisor. No per-application
settings snapshot SHALL be generated for RootFG applications.

#### Scenario: Profile directory is generated before the supervisor

- **WHEN** a valid suite starts with a `settings_path`
- **THEN** `<artifacts_path>/<suite_id>/telemetry/` contains all three JSON files before the detached supervisor starts and each preserves configured iceoryx2 sinks

#### Scenario: Environment does not leak into the profile

- **WHEN** the execution manager environment sets a telemetry override variable
- **THEN** the generated suite profile is unaffected by that variable

#### Scenario: RootFG receives no app snapshot

- **WHEN** RootFG daemons are launched
- **THEN** no `logging.json`, `metrics.json`, `tracing.json`, `chrono.json`, `supervision.json`, or `application.json` snapshot is generated under their instance `settings/` directory

#### Scenario: RootFG daemons accept identity and profile flags

- **WHEN** `chronod`, `sm`, or `phmd` is launched as a RootFG application
- **THEN** its strict CLI parser accepts the appended `--app-id` and `--telemetry-settings` arguments and starts successfully

### Requirement: Recorder section drives the generated recd.json

`SuiteManifest` SHALL require a non-empty safe `run_id` and a `recorder` section
whose `process` names a RootFG application; validation SHALL reject an
empty/invalid `run_id` before any start. The section SHALL accept `session_root`
(default `<artifacts_path>/<suite_id>/sessions`), `max_segment_bytes` (1 GiB),
`retention_bytes` (0), `logs`/`metrics`/`traces`/`events` (`true`), `video`
(`false`), `video_services`, `video_raw_services`, `video_frame_buffer_bytes`
(4 MiB), and `time_base_segment`.

#### Scenario: Recorder section defaults and validation

- **WHEN** a manifest declares only `recorder.process` naming a RootFG application
- **THEN** validation succeeds and the generated configuration carries the documented defaults with `events` enabled

#### Scenario: Missing recorder section or non-RootFG process is rejected

- **WHEN** the `recorder` section is absent, `process` is empty, or `process` names a non-RootFG application
- **THEN** suite validation fails with `InvalidArgument` and no process starts

#### Scenario: Recorder configuration round-trips and renders

- **WHEN** a `RecorderConfig` with non-default fields passes through JSON, `to_string()`, and `std::format`
- **THEN** every field is recovered and the diagnostic text names the section and its values

#### Scenario: Generated recd.json is passed via --config

- **WHEN** the suite supervisor launches the recorder process
- **THEN** `<instance_dir>/settings/recd.json` exists with run-scoped service names derived from `run_id`, `app_name` from the application entry, resolved `time_base_segment`, and the recorder is started with `--config <that path>`

#### Scenario: Recorder receives identity but not the telemetry profile flag

- **WHEN** the application named by `recorder.process` is launched
- **THEN** its argv contains `--app-id <id>` and `--config <instance_dir>/settings/recd.json`, and does not contain `--telemetry-settings`

#### Scenario: Empty run_id is rejected

- **WHEN** the suite manifest has an empty or invalid `run_id`
- **THEN** suite validation fails with `InvalidArgument`, no process starts, and no unscoped service names are generated

### Requirement: Recorder process dependencies and ordering are constrained

Suite validation SHALL reject any dependency edge from another application to
the configured `recorder.process` and any dependency edge from `recorder.process`
to another application. During `RootFG:Startup` the supervisor SHALL launch the
recorder process first as a best-effort ordering attempt, without making it a
prerequisite for any other RootFG process.

#### Scenario: Dependency on recorder process is rejected

- **WHEN** `chronod` declares a dependency on the `recorder.process` application
- **THEN** suite validation fails with `InvalidArgument`

#### Scenario: Recorder process dependency on another app is rejected

- **WHEN** the `recorder.process` application declares a dependency on `chronod`
- **THEN** suite validation fails with `InvalidArgument`

#### Scenario: Recorder is launched first without gating others

- **WHEN** `RootFG:Startup` begins with a valid recorder section
- **THEN** the supervisor attempts to launch the recorder first and launches the remaining RootFG processes without waiting for recorder readiness

### Requirement: Time-base process receives its segment automatically

When the suite manifest binds `time_base.process` and resolves a
`time_base.segment`, the execution manager SHALL append `--segment <segment>` to
the startup arguments of that application. Operators SHALL NOT need to duplicate
the segment in `startup_configs[].args`.

#### Scenario: Chronod receives the resolved segment

- **WHEN** a manifest binds `time_base.process` to `chronod` and resolves segment `/nexigen-timebase-suite`
- **THEN** the launched `chronod` argv contains `--segment /nexigen-timebase-suite`

#### Scenario: Other applications receive no segment flag

- **WHEN** an application is not the manifest `time_base.process`
- **THEN** the execution manager does not append `--segment` to its arguments

#### Scenario: Generated recd.json carries the time-base segment

- **WHEN** the manifest binds `time_base.process` and `recorder.time_base_segment` is empty
- **THEN** the generated `recd.json` carries the resolved `time_base.segment` for late attach
