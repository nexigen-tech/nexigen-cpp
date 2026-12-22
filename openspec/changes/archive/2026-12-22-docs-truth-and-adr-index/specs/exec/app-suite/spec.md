# Spec Delta

## MODIFIED Requirements

### Requirement: Suite manifest has a fixed schema

The manifest SHALL be JSON with `version: 1`, `suite_id`, `run_id`, absolute
`run_dir`/`artifacts_path`, optional absolute `settings_path`, optional
`execution_manager_name`, `log_level`, `suite_restart_attempts`,
`suite_restart_delay_s`, and non-empty `apps`. Each entry SHALL define identity,
command/arguments, impact/restart policy, timeouts, optional `app_id`, and optional
environment, affinity, `settings_path`, log level. Omitted `app_id` SHALL default to the
application name.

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

### Requirement: Suite manifest is validated before launch

Validation finishes before launch. Malformed JSON, wrong `version`, missing fields,
empty `apps`, duplicate `(app, instance)`/`app_id`, unsafe `suite_id`/`app`/`instance`,
relative `run_dir`/`artifacts_path`, relative suite `settings_path`, app `settings_path`
with `..`, unknown impact/level, negative count/delay, invalid `app_id`/CPU set MUST
return `InvalidArgument` and start nothing. `cpus` SHALL parse into `CpuSet`; duplicate,
offline, negative/unrepresentable IDs rejected before launch.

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

### Requirement: Manifest launch settings reach each child

Each application SHALL launch with exactly its `args`, `env` additions,
`idle_timeout_s`, and CPU affinity restricted to a non-empty `CpuSet`. The resolved
identifier SHALL be delivered as `--app-id <id>` in argv beside `--app-name <app>`.
Identity variables `NEXIGEN_*` SHALL take precedence over manifest `env`. A
kernel-rejected affinity request SHALL be that application's launch failure.
ExecutionManager SHALL apply the supplied set without calculating scheduling policy or
priority.

#### Scenario: Arguments are passed exactly

- **WHEN** an entry supplies arguments containing spaces, quotes, and option-like text
- **THEN** the child receives the same argument vector without shell interpretation

#### Scenario: Environment additions are visible to the child

- **WHEN** an entry supplies `env` entries
- **THEN** the child observes them in its environment

#### Scenario: Resolved identifier is passed via argv

- **WHEN** an entry resolves to identifier `CN_LOOP_1`
- **THEN** the child's argv contains `--app-id CN_LOOP_1` and `--app-name <app>`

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
