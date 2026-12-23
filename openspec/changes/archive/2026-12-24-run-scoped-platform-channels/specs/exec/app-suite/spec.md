# Spec Delta

## ADDED Requirements

### Requirement: Suite components derive channels from the manifest run id

When a suite manifest supplies `run_id`, the execution manager SHALL create one `com::RunScope` from it and derive the suite telemetry profile, generated `recd.json`, supervision snapshots, and all RootFG and application channel names from that scope. Generated `recd.json`, suite telemetry profile service names, and configured supervision overrides SHALL be run-scoped; an override outside `Nexigen/<run_id>/...` SHALL fail validation with `InvalidArgument` and start nothing.

#### Scenario: Telemetry profile and recd.json are run-scoped

- **WHEN** a valid suite manifest with `run_id` `run-42` starts
- **THEN** the generated suite telemetry profile and `recd.json` name only `Nexigen/run-42/Log`, `Nexigen/run-42/Metrics`, `Nexigen/run-42/Tracing`, and `Nexigen/run-42/Events` services

#### Scenario: RootFG children receive the run scope

- **WHEN** the EM launches RootFG daemons for `run-42`
- **THEN** each child inherits `NEXIGEN_RUN_ID=run-42` and opens only `Nexigen/run-42/...` channels

#### Scenario: Out-of-scope configuration is rejected

- **WHEN** suite telemetry settings, a supervision snapshot, or generated recorder configuration names `Nexigen/SM/TriggerIn`, `Nexigen/RecorderStatus`, or `Nexigen/run-7/Events` for `run-42`
- **THEN** validation fails with `InvalidArgument` and no process or supervisor starts

#### Scenario: Standalone single-instance command keeps explicit names

- **WHEN** a single-instance `nexigen-exec` command runs without a suite manifest
- **THEN** it does not require a run scope and honours its explicit or default unscoped service configuration

## MODIFIED Requirements

### Requirement: Suite manifest has a fixed schema

The manifest SHALL be JSON with `version: 1`, `suite_id`, mandatory non-empty safe `run_id`, absolute `run_dir`/`artifacts_path`, optional absolute `settings_path`, optional `execution_manager_name`, `log_level`, `suite_restart_attempts`, `suite_restart_delay_s`, and non-empty `apps`. Each entry SHALL define identity, command/args, impact/restart policy, timeouts, optional `app_id`, and optional env, affinity, `settings_path`, log level. Omitted `app_id` SHALL default to the application name.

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

#### Scenario: Run id is mandatory in the schema

- **WHEN** the manifest omits `run_id` or supplies an empty value
- **THEN** the schema contract is not satisfied and the suite is rejected

#### Scenario: Manifest run id participates in conversion

- **WHEN** a manifest with `run_id` `run-42` passes through `to_json`, `from_json`, `to_string()`, and `std::format`
- **THEN** the run id round-trips and appears in the diagnostic text and formatter output

### Requirement: Suite manifest is validated before launch

Validation finishes before launch. Malformed JSON, wrong `version`, missing fields, empty/unsafe `run_id`, empty `apps`, duplicate `(app, instance)`/`app_id`, unsafe `suite_id`/`app`/`instance`, relative `run_dir`/`artifacts_path`, relative suite `settings_path`, app `settings_path` with `..`, unknown impact/level, negative count/delay, invalid `app_id`/CPU set MUST return `InvalidArgument`, starting nothing. `cpus` SHALL parse into `CpuSet`; duplicate, offline, invalid IDs rejected pre-launch.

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

#### Scenario: Missing or unsafe run id is rejected

- **WHEN** the manifest omits `run_id`, leaves it empty, contains a path separator or `..`, or otherwise violates the safe identifier grammar
- **THEN** validation fails with `InvalidArgument` and no manager, supervisor, or child starts

### Requirement: PHM recovery requests are served

The suite supervisor SHALL serve `RecoveryRequest`/`RecoveryResponse` on the run-scoped `Nexigen/<run_id>/PHM/Recovery` service. `RestartProcess` SHALL force-stop and relaunch the named application in a new attempt and answer accepted. An unknown name, an application outside the suite, or any other action SHALL be answered rejected and SHALL change no process.

#### Scenario: Restart request relaunches the application

- **WHEN** the supervisor receives `RestartProcess` for a supervised application
- **THEN** it stops that application if running, relaunches it in a new attempt, and answers accepted

#### Scenario: Unknown application is rejected

- **WHEN** the request names an application the suite does not own
- **THEN** the supervisor answers rejected and no process changes state

#### Scenario: Watchdog action is rejected by the EM

- **WHEN** the request carries `TriggerWatchdogReset`
- **THEN** the supervisor answers rejected because the watchdog is owned by PHM

#### Scenario: Recovery service is run-scoped

- **WHEN** two suites with different run ids serve PHM recovery requests
- **THEN** each suite listens on `Nexigen/<run_id>/PHM/Recovery` and neither opens `Nexigen/PHM/Recovery`

### Requirement: Execution Manager health heartbeat

The suite control host SHALL emit a heartbeat checkpoint with event id `1` on
`Nexigen/<run_id>/EM/Health` once per control poll, so a PHM manifest can supervise the
Execution Manager exactly like any other process.

#### Scenario: The EM heartbeat reaches PHM

- **WHEN** the suite supervisor runs its control poll
- **THEN** an event with id `1` is published on `Nexigen/<run_id>/EM/Health`

#### Scenario: A missing heartbeat expires the EM

- **WHEN** a PHM manifest supervises `Nexigen/<run_id>/EM/Health` and the suite stops
  polling
- **THEN** the EM entry becomes `Expired` after the configured tolerance, and
  the watchdog feed gate stops feeding

#### Scenario: A deployment without the channel is unaffected

- **WHEN** the PHM manifest does not list `Nexigen/<run_id>/EM/Health`
- **THEN** the suite supervisor behaves exactly as before

#### Scenario: No unscoped EM health fallback exists

- **WHEN** the suite control host emits its heartbeat for `run-42`
- **THEN** it opens only `Nexigen/run-42/EM/Health` and never creates `Nexigen/EM/Health`

### Requirement: Identifier uniqueness is scoped to the suite

Identifier uniqueness SHALL be enforced only inside one suite. Suite admission SHALL NOT consult
other suites, SHALL NOT reserve identifiers globally, and SHALL NOT fail because another running
suite uses the same identifier. Two suites MAY reuse an identifier; because channels are run-scoped
to `Nexigen/<run_id>/...`, their streams remain distinct per run.

#### Scenario: Duplicate identifiers fail suite validation

- **WHEN** two application entries of the same manifest resolve to `CN_LOOP_1`
- **THEN** validation fails with `InvalidArgument` and no supervisor or child is started

#### Scenario: Another suite may reuse the identifier

- **WHEN** suite A is running with `CN_LOOP_1` and suite B is admitted with its own `CN_LOOP_1`
- **THEN** suite B starts normally and no `Conflict` is reported

#### Scenario: Reused identifiers keep distinct streams

- **WHEN** suite A runs with `run_id` `run-a` and suite B with `run-b` using the same application identifier
- **THEN** suite A uses `Nexigen/run-a/...` channels and suite B uses `Nexigen/run-b/...` channels with no shared service
