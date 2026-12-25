# execution_manager/app-suite Specification

## Purpose

Defines a declarative JSON manifest and a detached suite supervisor that launch, monitor, restart, stop, and report a coordinated set of nexigen applications as one operable suite, including settings resolution, per-attempt artifact directories, per-application impact, and restart policy.

## Requirements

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

### Requirement: Suite metadata lives in a deterministic suite directory

Metadata SHALL live in `<run_dir>/.suite/<suite_id>/`, separate from control files under `<run_dir>/<app>/<instance>/` and artifacts under `artifacts_path`. `suite.json` SHALL record suite identity, settings and artifact paths, supervisor pid, start time, manifest path, and instance dirs. `suite-state.json` SHALL record aggregate state, restart usage, and per-app state, attempt, and artifact directory. `suite-exit.json` SHALL record the final outcome. All three SHALL be written atomically.

#### Scenario: Suite directory is created on start

- **WHEN** a valid manifest is started
- **THEN** `<run_dir>/.suite/<suite_id>/suite.json` exists and names every application's instance directory and the artifact root, while `suite-state.json` names each current attempt directory

#### Scenario: Another process can operate from the suite directory

- **WHEN** `status` or `stop` runs in a different process with only the suite directory
- **THEN** it reports or stops the same suite without in-memory state from the starting process

#### Scenario: Metadata writes are atomic

- **WHEN** a metadata file is rewritten while another process reads it
- **THEN** the reader sees either the previous complete document or the new complete document, never partial JSON

### Requirement: Suite launch is detached

`start --config` SHALL fork a detached suite supervisor and return success once that supervisor owns the suite and `suite.json` exists. The supervisor SHALL survive caller exit and SHALL launch one per-instance supervisor per application through the existing single-instance contract. Per-application launch failures SHALL be reflected in suite state, not in the `start` exit status; only manifest or supervisor-start failures SHALL make `start` fail.

#### Scenario: Start returns while applications keep running

- **WHEN** `start --config` returns successfully
- **THEN** the caller may exit and every launched application keeps running under the suite supervisor

#### Scenario: A per-application launch failure does not fail start

- **WHEN** one application cannot be launched but the suite supervisor starts
- **THEN** `start` succeeds and `status` reports that application as failed or restarting according to its impact level

#### Scenario: Manifest or supervisor failure fails start

- **WHEN** the manifest is invalid or the suite supervisor cannot be created
- **THEN** `start` returns a non-zero status and no suite is recorded

### Requirement: Restarts follow abnormal termination only

Application restarts SHALL be triggered only by abnormal termination — a non-zero exit code, death by signal, or an accepted PHM recovery request. Exit code 0 and an operator-issued `stop` SHALL never restart. For `degrade` and `not_impact` applications the supervisor SHALL retry up to `restart_attempts` times, waiting `restart_delay_s`, reusing the control instance directory with a new attempt artifact directory; a PHM recovery restart SHALL NOT consume that budget.

#### Scenario: Abnormal exit triggers a delayed retry

- **WHEN** a `degrade` or `not_impact` application exits with a non-zero code or a signal and retries remain
- **THEN** the supervisor waits `restart_delay_s` and launches the application again in the same control instance directory with a new attempt artifact directory

#### Scenario: Exhausted per-application retries mark the application failed

- **WHEN** the application has consumed all `restart_attempts`
- **THEN** it is reported `failed` and is not launched again until the suite is restarted

#### Scenario: Normal exit does not restart

- **WHEN** an application exits with code 0 on its own
- **THEN** it is reported `exited` and is not restarted

#### Scenario: Operator stop does not restart

- **WHEN** an operator stops an application or the whole suite
- **THEN** no restart occurs for any stopped application

#### Scenario: Retries create new artifact files

- **WHEN** an application is restarted after a failure
- **THEN** the new attempt writes a new `stdout.log`, `stderr.log`, `app.jsonl`, `metrics.jsonl`, `traces.jsonl`, and `chrono.jsonl` in a new attempt directory, rewrites `resource.json`, and leaves the previous attempt's files unchanged

#### Scenario: PHM restart bypasses the normal-exit rule

- **WHEN** the supervisor accepts a PHM restart request for an application that exited with code 0
- **THEN** it relaunches that application in a new attempt and does not consume `restart_attempts`

### Requirement: Failure impact restarts the whole suite

An abnormal termination or launch failure of a `failure` application SHALL stop every running application, wait `suite_restart_delay_s`, and relaunch the whole suite with a new attempt directory for every application. Each relaunch SHALL consume one shared `suite_restart_attempts`; the failed application's own restart fields SHALL be ignored. When the budget is exhausted the supervisor SHALL stop the suite and record `failed`.

#### Scenario: Failure application crash restarts every application

- **WHEN** a `failure` application terminates abnormally
- **THEN** all other applications are stopped and every application is launched again after `suite_restart_delay_s`

#### Scenario: Suite restart creates new attempt files for every application

- **WHEN** the whole suite is relaunched after a `failure` crash
- **THEN** every application writes its logs and JSONL streams into a new attempt directory and earlier attempts remain intact

#### Scenario: Suite restart budget is shared

- **WHEN** several `failure` applications fail across the suite lifetime
- **THEN** every whole-suite relaunch consumes the same `suite_restart_attempts` budget

#### Scenario: Exhausted suite budget fails the suite

- **WHEN** the last `suite_restart_attempts` value has been consumed and a `failure` application fails again
- **THEN** every application is stopped, the aggregate state is `failed`, and `suite-exit.json` records the failure

#### Scenario: Failure application ignores its own retry budget

- **WHEN** a `failure` application has `restart_attempts` greater than zero
- **THEN** that value does not cause per-application retries; the suite-wide restart path is used instead

### Requirement: Degrade and not-impact levels bound the damage

When a `degrade` application exhausts its own restart attempts it SHALL be reported `failed` while the rest of the suite keeps running, and the aggregate state SHALL become `degraded`. When a `not_impact` application is restarted or exhausts its own attempts it SHALL be reported `restarting` or `failed`, and the aggregate state SHALL not change because of that application. Neither level SHALL trigger a whole-suite restart.

#### Scenario: Degrade exhaustion degrades the suite

- **WHEN** a `degrade` application fails permanently
- **THEN** the other applications keep running and the aggregate state is `degraded`

#### Scenario: Not-impact exhaustion leaves the suite running

- **WHEN** a `not_impact` application fails permanently and no other application has degraded the suite
- **THEN** the other applications keep running and the aggregate state is `running`

#### Scenario: Not-impact retries never change suite state

- **WHEN** a `not_impact` application fails, is retried `restart_attempts` times, and finally stays down
- **THEN** the aggregate state is the same before and after that sequence

#### Scenario: Neither level restarts the suite

- **WHEN** a `degrade` or `not_impact` application fails
- **THEN** no whole-suite restart is triggered

### Requirement: Suite status reports aggregate and application state

Suite `status` SHALL report aggregate `running`, `degraded`, `failed`, `stopped`, or `unknown`, plus per application its state, attempt number, and artifact directory. Per-app state SHALL be `running`, `restarting`, `exited`, `stopped`, `failed`, or `unknown`. State SHALL derive from suite metadata, instance files, and process liveness, and SHALL be identical whether queried through `--config` or the suite directory. `--json` SHALL emit the same values as text.

#### Scenario: Running suite reports every application

- **WHEN** `status` is queried after a successful start
- **THEN** the aggregate state is `running` and every application is reported with its own state, attempt number, and artifact directory

#### Scenario: Degraded and failed suites are distinguishable

- **WHEN** a degrade-level application is permanently failed or the suite restart budget is exhausted
- **THEN** `status` reports `degraded` or `failed` respectively

#### Scenario: Stopped suite reports stopped

- **WHEN** `status` is queried after a successful suite stop
- **THEN** the aggregate state is `stopped`

#### Scenario: Unknown suite has no record

- **WHEN** the suite directory contains no readable `suite.json`
- **THEN** the aggregate state is `unknown`

#### Scenario: JSON output matches text output

- **WHEN** `status --json` is requested
- **THEN** it reports the same aggregate state and the same per-application state, attempt, and artifact directory as the text form

#### Scenario: Status is independent of the query route

- **WHEN** the same suite is queried through the manifest or through its suite directory
- **THEN** both queries report the same states

### Requirement: Suite stop is final and idempotent

Suite `stop` SHALL request a final stop, send SIGTERM to every application group, wait its `stop_grace_s`, send SIGKILL when needed, suppress all restarts, and record aggregate `stopped` plus `suite-exit.json`. It SHALL be idempotent and SHALL finish even when the suite supervisor is unresponsive.

#### Scenario: Stop terminates every application

- **WHEN** `stop` is issued for a running suite
- **THEN** every application group is terminated, no restart occurs, and the aggregate state becomes `stopped`

#### Scenario: Stop is idempotent

- **WHEN** `stop` is issued for a suite that already recorded `stopped`
- **THEN** it returns success without signaling live processes and without changing the recorded outcome

#### Scenario: Stop succeeds when the suite supervisor is gone

- **WHEN** the suite supervisor process no longer exists but applications are still running
- **THEN** `stop` terminates each application from its recorded instance directory and records the final state

### Requirement: Manifest launch settings reach each child

Each application SHALL launch with its `args`, `env`, `idle_timeout_s`, and restricted CPU affinity; the execution_manager SHALL append `--settings <instance_dir>/settings` after manifest arguments and `--app-id` beside `--app-name`. Reserved identity variables SHALL take precedence over manifest `env`. A rejected affinity request SHALL fail launch, and the execution_manager SHALL apply the supplied CPU set without choosing scheduling policy.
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

### Requirement: Each attempt writes to a new artifact directory

Every launch attempt SHALL write runtime artifacts to `<artifacts_path>/<suite_id>/<app>/<instance>/attempt-<NNNN>/`, numbered from `0001`. That directory SHALL contain `stdout.log` and `stderr.log`, plus `app.jsonl`, `metrics.jsonl`, and `traces.jsonl` when file sinks are configured; `chrono.jsonl` only when suite time-base history exists. A restart SHALL increment the attempt number in a new directory without overwriting earlier attempts.
#### Scenario: First attempt uses attempt-0001

- **WHEN** an application starts for the first time
- **THEN** its runtime artifacts are written under the `attempt-0001` directory

#### Scenario: Iceoryx2-only attempt creates only process streams

- **WHEN** an iceoryx2-only application starts
- **THEN** the attempt directory contains `stdout.log` and `stderr.log` and no per-application JSONL telemetry streams

#### Scenario: Restart creates the next attempt directory

- **WHEN** an application is restarted
- **THEN** the new process writes to `attempt-0002` with fresh files and the previous files remain unchanged

#### Scenario: Control files stay in the instance directory

- **WHEN** artifacts are written under `artifacts_path`
- **THEN** `resource.json`, `exit.json`, and `settings/` remain in `<run_dir>/<app>/<instance>/`

### Requirement: Suite supervision is cold path only

Suite supervision SHALL run in a separate process and SHALL use only control-path I/O: process creation, polling, signals, and JSON files. It SHALL NOT be called from an application tick, producer, snapshot, or sink callback, and SHALL NOT add work to any real-time hot path.

#### Scenario: Suite supervisor is a separate process

- **WHEN** a suite is running
- **THEN** the suite supervisor pid differs from every application pid and from the starting caller

#### Scenario: No supervision work on application hot paths

- **WHEN** a supervised application runs its tick loop
- **THEN** no suite polling, file I/O, fork, exec, or kill attributable to the suite occurs in that loop

### Requirement: Suite types follow the serialization contract

New suite enums and structures SHALL follow the project serialization contract: `to_string` member and free function, `std::formatter`, and non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`. Hostile or partial JSON SHALL leave targets unchanged; a valid document SHALL round-trip every field.

#### Scenario: Impact and state enums round-trip through text and JSON

- **WHEN** `Impact_on_app_suite_operability`, `Suite_state`, and `App_state` values pass through `to_string`, `std::formatter`, `to_json`, and `from_json`
- **THEN** the original values are recovered and the text names match the manifest spellings

#### Scenario: Manifest and status structures round-trip

- **WHEN** populated `App_spec`, `Suite_manifest`, `Suite_metadata`, `Suite_app_status`, and `Suite_status` values pass through `to_json` then `from_json`
- **THEN** every field, including settings paths, log level, attempt number, and artifact directory, equals its original value

#### Scenario: Hostile suite JSON is ignored

- **WHEN** `from_json` receives an array, wrong field types, or extra fields
- **THEN** the target keeps its previous values and no exception escapes

### Requirement: Suite supervisor loop uses an explicit application state machine

The per-application lifecycle logic currently embedded in `advance_app` and `run_suite_supervisor` SHALL be expressed through a small `AppStateMachine` helper that knows how to transition a `RuntimeApp` between `Running`, `Restarting`, `Exited`, `Failed`, and `Stopped` states. State transitions SHALL be explicit functions (`on_exit_consumed`, `on_restart_timer`, `on_launch_failed`) rather than inline nested branches.

#### Scenario: Normal app exit transitions to Exited

- **WHEN** a running app's `exit.json` shows exit code 0
- **THEN** `on_exit_consumed` transitions the app to `AppState::Exited` and marks the suite dirty

#### Scenario: Abnormal Failure-impact app triggers suite restart

- **WHEN** a running app with `impact == Failure` exits abnormally
- **THEN** `on_exit_consumed` routes to the suite-wide restart path and stops scanning the current tick

#### Scenario: App restart timer expires

- **WHEN** a `Restarting` app's `next_restart_ns` is reached
- **THEN** `on_restart_timer` attempts launch and transitions to `Running` or `Failed` via `schedule_retry_or_fail`

### Requirement: `start_suite` is split into validation, conflict check, and supervisor launch

`start_suite` SHALL decompose into: manifest validation, thread-spec preflight, suite directory conflict check, creation of the suite directory, fork of the detached supervisor, and reading of the `StartReport`. The supervisor process image setup (setsid, redirect to null) SHALL remain in the child path.

#### Scenario: Invalid manifest returns before any fork

- **WHEN** `validate_suite_manifest` fails
- **THEN** `start_suite` returns the validation error before creating directories or forking

#### Scenario: Already-running suite is detected

- **WHEN** `suite.json` exists and the recorded PID is alive
- **THEN** the conflict check returns `Conflict` without forking

### Requirement: `stop_suite` is split into request, wait, and finalize phases

`stop_suite` SHALL decompose into: writing the stop request file, computing the effective grace period, waiting for `suite-exit.json` to appear, and a fallback finalize path that signals the supervisor and individual instances only if the exit file does not appear. The identity gate SHALL remain before any fallback signal.

#### Scenario: Graceful stop succeeds quickly

- **WHEN** the supervisor observes the stop request and writes `suite-exit.json`
- **THEN** `stop_suite` returns success without entering the fallback finalize path

#### Scenario: Forced stop writes terminal files

- **WHEN** the supervisor does not write `suite-exit.json` within the deadline
- **THEN** the finalize path writes a terminal `suite-state.json` and `suite-exit.json` with state `Stopped`

### Requirement: `suite_status` is split into metadata/state loading and per-app merging

`suite_status` SHALL use helpers to load suite metadata, load the recorded state (if present), derive the suite-level state from `suite-exit.json`, and merge per-application statuses from metadata with live `ExecutionManager::status` results.

#### Scenario: Sticky Failed/Restarting states are preserved

- **WHEN** a recorded app state is `Failed` or `Restarting`
- **THEN** the per-app merge helper keeps that state regardless of the live instance status

#### Scenario: Live running instance overrides unknown recorded state

- **WHEN** no recorded state exists and `ExecutionManager::status` reports `running`
- **THEN** the per-app merge helper sets the app state to `Running`

### Requirement: Refactored internals preserve all observable behavior

After decomposition, suite start, stop, status, restart, and impact policy SHALL produce identical files, logs, and return codes. No public header SHALL gain or lose a symbol.

#### Scenario: Existing app-suite tests pass unchanged

- **WHEN** the existing tests for suite start, stop, status, restart exhaustion, and impact policy run
- **THEN** they pass without modification

### Requirement: Complexity of decomposed functions stays within the project target

Every function introduced or modified by this refactor SHALL have cyclomatic complexity ≤ 15 as measured by lizard. The overall average complexity for `src/exec/app_suite.cpp` SHALL not increase.

#### Scenario: Post-refactor lizard report

- **WHEN** lizard is run over `src/exec/app_suite.cpp`
- **THEN** no function in the file exceeds complexity 15

### Requirement: Function Group configuration

The EM SHALL support Function Groups declared in its configuration, each with its own set of states. Every application SHALL reference exactly one Function Group and SHALL declare one or more state-dependent startup configurations for states of that group; a group state switch SHALL start or stop exactly the processes whose configuration selects the requested state. `Off` SHALL map no processes, and a configuration that references `Off` or a state of another Function Group SHALL be rejected.

#### Scenario: Group switch stops its processes

- **WHEN** the group `ADAS` transitions to `Off`
- **THEN** every process whose configuration selects the previous `ADAS` state is stopped, and processes of other groups keep running

#### Scenario: Group switch starts its processes

- **WHEN** the group `ADAS` transitions from `Off` to `Running`
- **THEN** exactly the processes configured for `ADAS:Running` are started

#### Scenario: Process unchanged between states keeps running

- **WHEN** a process is configured for both `ADAS:Running` and `ADAS:Fallback` with an identical startup configuration
- **THEN** the transition does not stop or restart it

#### Scenario: Cross-group state is rejected

- **WHEN** a process of group `ADAS` declares a startup configuration for `Vehicle:Driving`
- **THEN** manifest validation rejects the configuration

### Requirement: Function Group diagnostics

The EM's group registry SHALL provide a cold-path `to_string()` member plus free helper and a `std::formatter` specialization listing the groups and their current states.

#### Scenario: Groups render their states

- **WHEN** `to_string()` and `std::format("{}", groups)` are evaluated
- **THEN** the text names each group and its state, and the formatter output equals the member output

### Requirement: State-dependent startup configuration

Each application SHALL carry a non-empty set of startup configurations, each naming a state of its Function Group and providing arguments, environment variables, a startup timeout, a termination timeout, a restart attempt count, and a restart delay. The same state SHALL NOT appear twice for one application, and every configuration SHALL round-trip through the manifest JSON and the diagnostic text/formatting conversion set.

#### Scenario: Startup configuration round-trips

- **WHEN** an application's startup configurations pass through `to_json`, `from_json`, `to_string`, and `std::format`
- **THEN** every state, argument, environment entry, timeout, and restart budget is preserved

#### Scenario: Duplicate state is rejected

- **WHEN** one application declares two startup configurations for `ADAS:Running`
- **THEN** manifest validation rejects the application

#### Scenario: Off startup configuration is rejected

- **WHEN** an application declares a startup configuration for `ADAS:Off`
- **THEN** manifest validation rejects the application

### Requirement: Function Group initial state

Each Function Group SHALL declare an optional `initial_state` naming a declared state.
It still starts in `Off`; at suite start the supervisor SHALL request `initial_state`
through the control host and shared transition engine. Omitted `initial_state` SHALL
default to the first non-`Off` state; an `Off`-only group stays idle. For reserved
`RootFG`, suite start SHALL be `Startup` even when omitted, and only `Off`/`Startup`
SHALL be accepted explicitly. Unknown states SHALL be rejected.

#### Scenario: Suite start enters the configured state

- **WHEN** the suite starts and `ADAS` declares `initial_state: "Running"`
- **THEN** the supervisor requests `ADAS:Running` through the transition engine, which starts the configured processes and confirms readiness

#### Scenario: Initial-state transition failure is visible

- **WHEN** the initial-state transition exhausts a startup budget
- **THEN** the group becomes `Undefined` and the suite reports the failed transition

#### Scenario: Default initial state is the first non-Off state

- **WHEN** a Function Group declares `Off`, `Starting`, and `Running` and omits `initial_state`
- **THEN** the supervisor uses `Starting` as the suite initial state

#### Scenario: RootFG starts in Startup

- **WHEN** `RootFG` omits `initial_state` or declares `Startup`
- **THEN** the supervisor requests `RootFG:Startup` through the transition engine

#### Scenario: Unknown initial state is rejected

- **WHEN** a Function Group declares `initial_state` outside its declared states
- **THEN** manifest validation rejects the group

### Requirement: Platform-control manifest fields

The suite manifest SHALL accept optional `resource_groups`,
`trusted_platform`, and `function_group_port_mapping` sections, and each
application SHALL accept optional `resource_group` and `executable_digest`
fields. All new fields SHALL round-trip through `to_json`/`from_json`, default
to "disabled/empty" when absent, and leave every existing manifest valid.

#### Scenario: New fields round-trip

- **WHEN** a manifest with a resource group, trusted policy, port mapping, and per-app fields is serialized and parsed back
- **THEN** every new value is preserved

#### Scenario: Existing manifest stays valid

- **WHEN** a manifest omits every new field
- **THEN** validation accepts it and the EM keeps the previous launch behavior

### Requirement: Resource group validation

Validation SHALL reject duplicate resource-group names, unsafe names, a
non-positive memory limit when declared, a working folder that is not absolute
or under the run root, and an application reference to an undeclared group.

#### Scenario: Duplicate resource group is rejected

- **WHEN** two resource groups share a name
- **THEN** manifest validation rejects the suite

#### Scenario: Undeclared group reference is rejected

- **WHEN** an application names a resource group that is not declared
- **THEN** manifest validation rejects the suite

### Requirement: Trusted and mapping validation

When the trusted policy is enabled, validation SHALL require an absolute command
and a valid SHA-256 digest for every application. Port-mapping entries SHALL
name a declared Function Group and non-empty safe requester ids.

#### Scenario: Trusted policy rejects a relative command

- **WHEN** the trusted policy is enabled and an application uses a relative command
- **THEN** manifest validation rejects the suite

#### Scenario: Port mapping to an unknown group is rejected

- **WHEN** a port mapping names a Function Group the manifest does not declare
- **THEN** manifest validation rejects the suite

### Requirement: Suite manifest source format

The suite manifest SHALL be loadable from the existing JSON schema or from the
documented ARXML execution-manifest profile. Both sources SHALL produce the
same `SuiteManifest` value and SHALL be validated by the same rules before any
process starts.

#### Scenario: JSON source is unchanged

- **WHEN** a suite loads from JSON
- **THEN** every existing field and validation rule behaves as before

#### Scenario: ARXML source is normalized

- **WHEN** a suite loads from the ARXML profile
- **THEN** the in-memory manifest, artifacts, and launch behavior match the equivalent JSON manifest

### Requirement: Optional machine cross-check before launch

When a Machine Manifest is supplied, `nexigen-exec start` and `nexigen-em`
SHALL load it and cross-check the Execution Manifest before creating the suite
supervisor. A failed machine load or cross-check SHALL fail visibly and SHALL
fork no process. Omitting the machine manifest SHALL preserve the previous
behavior.

#### Scenario: Matching machine starts

- **WHEN** both manifests agree on every application's process, command, and Function Group
- **THEN** the suite starts normally

#### Scenario: Mismatch refuses startup

- **WHEN** the machine cross-check fails
- **THEN** the CLI reports a failure and no suite supervisor is created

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

### Requirement: Settings files are digest-verified before launch

The suite manifest SHALL accept an optional `settings_digests` array of
`{path, sha256}` entries. Every path SHALL be absolute and every digest SHALL be
64 hexadecimal characters. The suite supervisor SHALL verify each listed file
with a single-read SHA-256 check before launching any application; a mismatch
SHALL report `SecurityError` and start no process.

#### Scenario: Matching settings start the suite

- **WHEN** the manifest lists a settings file with its correct digest
- **THEN** the supervisor verifies it and the applications start as before

#### Scenario: A changed settings file starts nothing

- **WHEN** a listed settings file no longer matches its digest
- **THEN** the start fails with `SecurityError` and no application is launched

#### Scenario: An absent section keeps plain behavior

- **WHEN** the manifest omits `settings_digests`
- **THEN** the suite starts without reading any settings file for verification

#### Scenario: Malformed entries are rejected

- **WHEN** an entry has a relative path or a digest that is not 64 hex characters
- **THEN** manifest validation fails with `InvalidArgument`

### Requirement: Time-base manifest binding

The suite manifest SHALL accept an optional `time_base` object with `process` and `segment`. `process` SHALL name an application declared in the same manifest; an absent `process` SHALL disable the time-base gate. A `process` without `segment` SHALL default the segment to `/nexigen-timebase-<suite_id>`; `segment` without `process`, or a segment that is not a single-slash POSIX shared-memory name, SHALL be rejected.

#### Scenario: Binding names the daemon and the segment

- **WHEN** a manifest declares `time_base.process` naming one of its applications and a valid `segment`
- **THEN** validation accepts the suite and both values survive serialization unchanged

#### Scenario: Absent binding disables the gate

- **WHEN** the manifest omits `time_base`
- **THEN** validation accepts the suite and no time-base readiness check applies

#### Scenario: Segment defaults from the suite id

- **WHEN** `time_base.process` is present and `time_base.segment` is omitted
- **THEN** the effective segment is `/nexigen-timebase-<suite_id>`

#### Scenario: Unknown daemon process is rejected

- **WHEN** `time_base.process` names no application in the manifest
- **THEN** validation fails with `InvalidArgument` and no process starts

#### Scenario: Segment without a process is rejected

- **WHEN** the manifest supplies `time_base.segment` but no `time_base.process`
- **THEN** validation fails with `InvalidArgument`

#### Scenario: Malformed segment is rejected

- **WHEN** `time_base.segment` is empty, lacks the leading slash, contains another slash, or exceeds the POSIX name limit
- **THEN** validation fails with `InvalidArgument`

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

### Requirement: Background core pool is declared per suite and per application

The suite manifest SHALL accept an optional `background_cpu_affinity` (`nexigen::runtime::CpuSet`) naming the suite-wide background core pool, and each application SHALL accept an optional per-application override of the same type. An absent application value SHALL inherit the suite value; an absent or empty suite value SHALL mean no background pinning is requested.

#### Scenario: Suite pool is inherited by every application

- **WHEN** the manifest declares a non-empty suite `background_cpu_affinity` and an application omits its own
- **THEN** the resolved background pool for that application equals the suite pool

#### Scenario: Per-application override wins

- **WHEN** an application declares its own non-empty `background_cpu_affinity`
- **THEN** the resolved background pool for that application equals the application value rather than the suite value

#### Scenario: Background pool round-trips through the manifest

- **WHEN** a manifest with a suite `background_cpu_affinity` and a per-app override is serialized and parsed back
- **THEN** both CPU sets are preserved and `to_string()` names them

#### Scenario: Absent field means no background pinning

- **WHEN** neither the suite nor any application declares `background_cpu_affinity`
- **THEN** the manifest stays valid and no background pool is imposed

### Requirement: Background core pool is validated against the application CPUs

The execution manager SHALL resolve the background core pool for each application and SHALL reject the manifest with `InvalidArgument` when a background CPU is not a member of that application's allowed CPU set (`cpus`, or the `resource_group` CPUs when the application joins one). Validation SHALL complete before any process starts.

#### Scenario: Background pool outside the application CPUs is rejected

- **WHEN** an application's resolved background pool names a CPU outside its `cpus`
- **THEN** manifest validation returns `InvalidArgument` and starts nothing

#### Scenario: Background pool within the application CPUs is accepted

- **WHEN** every CPU of the resolved background pool is a member of the application's `cpus`
- **THEN** manifest validation accepts the suite

#### Scenario: Background pool is a subset of a resource-group CPU set

- **WHEN** an application joins a resource group and its resolved background pool is within that group's `cpus`
- **THEN** manifest validation accepts the suite and the pool is applied within the group

### Requirement: Typical iceoryx2 suite profile omits file sinks

In the typical suite profile, application telemetry settings SHALL configure
`sinks.iceoryx2` and SHALL omit `sinks.file`. The execution manager SHALL
preserve configured iceoryx2 sink settings in the generated per-attempt
snapshot, SHALL NOT generate file-sink fields or `app.jsonl`/`metrics.jsonl`/
`traces.jsonl` sinks, and SHALL NOT pre-create those telemetry stream files for
the attempt. File sinks SHALL be generated only when explicitly configured in
the selected settings source.

#### Scenario: Iceoryx2-only snapshot is generated

- **WHEN** a suite application uses the typical iceoryx2 profile and no `sinks.file` is configured
- **THEN** the generated `logging.json`, `metrics.json`, and `tracing.json` carry the preserved `sinks.iceoryx2` settings and no file-sink fields

#### Scenario: File telemetry streams are not pre-created

- **WHEN** an iceoryx2-only application is launched
- **THEN** its attempt directory contains `stdout.log` and `stderr.log` but no empty `app.jsonl`, `metrics.jsonl`, or `traces.jsonl` file is created by the EM

#### Scenario: Explicit file sink remains possible

- **WHEN** a settings source explicitly configures `sinks.file`
- **THEN** the generated snapshot contains the file-sink section with paths resolved inside the attempt directory

### Requirement: Suite start requests only RootFG Startup

When a suite declares `RootFG`, the suite supervisor SHALL request only
`RootFG:Startup` during initial startup. It SHALL NOT enqueue or request
non-RootFG Function Group initial states until `RootFG` has reached `Run` and
the State Manager requests those transitions. Without `RootFG`, the existing
initial-state behavior SHALL remain.

#### Scenario: Application groups stay Off during RootFG Startup

- **WHEN** a suite with `RootFG` and an application group starts
- **THEN** the supervisor requests `RootFG:Startup` and leaves the application group in its declared off-like initial state

#### Scenario: Application group starts after RootFG Run

- **WHEN** RootFG reaches `Run` and the State Manager requests an application group state
- **THEN** the supervisor executes that transition normally

### Requirement: RootFG foundation processes use explicit startup arguments

RootFG applications SHALL be launched with manifest `startup_configs[].args` and
`env`, reserved `NEXIGEN_*` identity variables, and `--app-id <resolved app_id>`;
non-recorder RootFG daemons SHALL also receive `--telemetry-settings
<artifacts_path>/<suite_id>/telemetry`. They SHALL NOT receive automatic
`--settings <instance_dir>/settings` or `--app-name` arguments, and no
application settings snapshot SHALL be required or generated for them.

#### Scenario: RootFG daemon receives only its manifest arguments

- **WHEN** a RootFG application is launched with `args` naming its own config file
- **THEN** its argv contains those arguments plus `--app-id` (and `--telemetry-settings` for a non-recorder daemon), without automatic `--settings` or `--app-name`

#### Scenario: Regular application still receives the snapshot path

- **WHEN** a non-RootFG application is launched
- **THEN** the EM appends `--settings <instance_dir>/settings`, `--app-id`, and `--app-name` as before

#### Scenario: RootFG daemon rejects nothing due to EM flags

- **WHEN** `nexigen-recd`, `nexigen-chronod`, `nexigen-sm`, or `nexigen-phmd` is declared as a RootFG application
- **THEN** its strict CLI parser accepts the `--app-id` (and, for non-recorder daemons, `--telemetry-settings`) argument appended by the EM and starts successfully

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

### Requirement: Execution manager exports background CPUs to RootFG

For every RootFG application, the execution manager SHALL resolve the background CPU pool from `AppSpec.background_cpu_affinity`, falling back to `SuiteManifest.background_cpu_affinity`, and export it as `NEXIGEN_BACKGROUND_CPUS` using the canonical `CpuSet` JSON array encoding. A non-empty pool SHALL override inherited or manifest environment entries; an empty pool SHALL leave the variable absent. Existing CPU-subset validation and `allow_rt_priority` semantics SHALL remain unchanged.

#### Scenario: Per-application background override wins

- **WHEN** a RootFG application declares `background_cpu_affinity: [0,2]` while the suite declares `[1]`
- **THEN** the child environment contains `NEXIGEN_BACKGROUND_CPUS=[0,2]` canonicalized as a sorted CPU-id JSON array

#### Scenario: Suite background pool is inherited

- **WHEN** a RootFG application omits `background_cpu_affinity` and the suite declares `background_cpu_affinity: [2,3]`
- **THEN** the child environment contains `NEXIGEN_BACKGROUND_CPUS=[2,3]`

#### Scenario: Empty background pool leaves the variable absent

- **WHEN** neither the application nor the suite declares a background CPU pool, or the inherited environment sets `NEXIGEN_BACKGROUND_CPUS`
- **THEN** the RootFG child environment has no `NEXIGEN_BACKGROUND_CPUS` entry

#### Scenario: RootFG environment value overrides manifest env

- **WHEN** a RootFG application's `startup_configs[].env` also declares `NEXIGEN_BACKGROUND_CPUS` while the resolved pool is non-empty
- **THEN** the execution-manager-generated pool value wins in the child

#### Scenario: Background pool outside application CPUs is rejected

- **WHEN** a RootFG application's resolved background pool contains a CPU outside its effective `cpus` or `resource_group.cpus`
- **THEN** suite validation fails with `InvalidArgument` before any process starts

#### Scenario: Non-RootFG and RT-priority behavior is unchanged

- **WHEN** a non-RootFG application launches, or a RootFG application sets `allow_rt_priority: true` with a non-root `uid`
- **THEN** the existing `application.json` background snapshot path and the existing `allow_rt_priority`/`uid` validation behavior remain unchanged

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

### Requirement: Metrics bridge manifest section and generated config

`SuiteManifest` SHALL accept optional `metrics_bridge` with `process`, `probe_socket`, `probe_token_file`, `max_series` (128, 1–1024), `sample_interval_ms` (1000, 100–2000), `publish_interval_ms` (5000, 1000–60000), `detail`, `lifetime_stats`, and `threads` (`main`/`collector`/`logger`/`spool` `runtime::ThreadSpec`). When present `process` SHALL name a RootFG app; invalid bounds/dependencies reject. EM SHALL generate `metrics_bridge.json` with resolved placement/threads/limits and launch flags.

#### Scenario: Absent section leaves suite unchanged

- **WHEN** a valid manifest omits `metrics_bridge`
- **THEN** validation succeeds, no bridge config is generated, and no bridge process is launched

#### Scenario: Valid section generates config and launch args

- **WHEN** a manifest declares `metrics_bridge.process` naming a RootFG app with valid bounds and `threads`
- **THEN** `metrics_bridge.json` carries run-scoped service names, app_id, probe endpoint/token-file reference, intervals, max_series, profile flags, spool settings, resolved thread specifications, background pool, and resource limits, and the bridge launch command carries `--app-id`, `--telemetry-settings`, and `--config`

#### Scenario: Invalid section is rejected before launch

- **WHEN** `process` is missing/non-RootFG, `max_series`/intervals are out of range, a `threads` spec is invalid/non-subset, `FIFO`/`RR` lacks `allow_rt_priority` or has non-zero `cpu_quota_us`, or the bridge has dependency edges
- **THEN** validation fails with `InvalidArgument` and no process or supervisor starts

### Requirement: Metrics bridge lifecycle and PHM channels are generated

EM SHALL include validated `run_id`, `app_name`, `em_state_service` (`Nexigen/<run_id>/EM/State/<app_name>`), `phm_checkpoint_service` (`Nexigen/<run_id>/PHM/<app_id>`), and `phm_health_service` (`<phm_checkpoint_service>/health`) in generated `metrics_bridge.json`. Names SHALL match the RootFG bridge app identity and stay within the active run scope; invalid, mismatched, or out-of-scope values SHALL reject with `InvalidArgument` before launch.

#### Scenario: Generated EM and PHM channels are run-scoped

- **WHEN** a valid manifest configures the bridge RootFG app with a run id, app name, and app id
- **THEN** generated `metrics_bridge.json` carries `em_state_service`, `phm_checkpoint_service`, and `phm_health_service` derived from that identity inside `Nexigen/<run_id>/...`, and bridge launch args remain accepted

#### Scenario: Inconsistent bridge lifecycle channels reject before launch

- **WHEN** generated or supplied bridge config names a mismatched run id, app name, app id, or a service outside the run scope
- **THEN** validation fails with `InvalidArgument` before any process or supervisor starts

### Requirement: Metrics bridge EM lifecycle and PHM health reporting

EM SHALL drain bridge `ApplicationLifecycleEvent` phases from its run-scoped `EM/State/<app>` subscriber and update `SuiteStatusSnapshot.phase`/`phase_reported` plus `app_phase` logs without changing bridge non-gating launch, `ProcessLifecycleState`, exit classification, or restart policy. PHM health/checkpoint reports SHALL use the generated run-scoped services and never gate RootFG or fail the suite when absent.

#### Scenario: Bridge phase reports update EM snapshot and log

- **WHEN** the bridge publishes `Created`/`Initializing`/`Initialized`/`Running` phases on its generated service
- **THEN** EM records the accepted phase and sequence in its status snapshot and `app_phase` log while keeping the bridge optional and non-gating

#### Scenario: Missing phase or health reports do not alter EM lifecycle

- **WHEN** the bridge never reports phases or its PHM health/checkpoint reports are absent or failing
- **THEN** EM keeps supervisor-derived lifecycle/restart tracking and RootFG behavior unchanged, and no service outside `Nexigen/<run_id>/...` is opened or inferred

### Requirement: Metrics bridge placement and resource inheritance

`metrics_bridge.process` SHALL inherit existing `AppSpec`/`SuiteManifest` placement and limits: `cpus`/`resource_group.cpus`, `background_cpu_affinity`, and `resource_groups` (`cpu_quota_us`/`cpu_period_us`, `memory_limit_mb`, `memory_max_mb`, `working_dir`). EM SHALL reject non-subset bridge thread/background CPU sets, FIFO/RR roles without `allow_rt_priority` or with non-zero `cpu_quota_us`, and invalid `ThreadSpec` values before launch; generated config SHALL mirror resolved values.

#### Scenario: Bridge process inherits affinity and resource group

- **WHEN** the bridge app declares `cpus` or joins a resource group with CPU/memory budgets
- **THEN** launch applies child affinity, cgroup `cpu.max`/`memory.max`, `RLIMIT_AS`, and `working_dir`, and `metrics_bridge.json` mirrors those effective values read-only

#### Scenario: Bridge background pool and per-role CPU subsets are validated

- **WHEN** suite/app `background_cpu_affinity` or a `threads` role CPU set is declared
- **THEN** the resolved background pool and per-role CPU sets are subsets of the bridge app's allowed CPUs, exported as `NEXIGEN_BACKGROUND_CPUS` when applicable, and non-subsets reject with `InvalidArgument` before launch

#### Scenario: Per-role thread specs round-trip and reject invalid values

- **WHEN** a manifest declares valid `metrics_bridge.threads` specs and is serialized/parsed back, or declares an invalid name/CPU/policy/priority/mode
- **THEN** valid specs recover every field and invalid `ThreadSpec` values reject with `InvalidArgument` before launch

### Requirement: Metrics bridge infrastructure config

EM SHALL include resolved `time_base_segment` from `SuiteManifest.time_base_segment` and the generated suite telemetry profile path (`--telemetry-settings` directory containing `logging.json`/`metrics.json`) in `metrics_bridge.json`; absent time-base process/segment writes an empty segment treated as unattached. Generated config SHALL also carry resolved log/metrics service names and bridge profile flags; validation rejects inconsistent time-base binding per existing `SuiteManifest` rules.

#### Scenario: Time-base segment and telemetry profile are generated

- **WHEN** the suite binds `time_base.process` and a valid time-base segment
- **THEN** `metrics_bridge.json` contains the resolved `time_base_segment` and telemetry profile path, the profile directory contains `logging.json`/`metrics.json`, and bridge argv receives `--telemetry-settings`

#### Scenario: Absent time base produces empty segment

- **WHEN** the suite declares no `time_base.process`
- **THEN** `metrics_bridge.json` carries an empty `time_base_segment` and the bridge starts unattached to any time base without fabricating UTC

#### Scenario: Inconsistent time-base binding rejects before launch

- **WHEN** the manifest declares a segment without a named time-base process or names an unknown process
- **THEN** existing `SuiteManifest` validation fails with `InvalidArgument` before any bridge process starts
