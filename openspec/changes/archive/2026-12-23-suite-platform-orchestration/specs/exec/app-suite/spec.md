# Spec Delta

## ADDED Requirements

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

Applications whose `function_group` is `RootFG` SHALL be launched with the
manifest `startup_configs[].args` and `env` and the reserved `NEXIGEN_*`
environment identity variables, but SHALL NOT receive the automatic
application `--settings <instance_dir>/settings`, `--app-id`, or `--app-name`
arguments. The application settings snapshot SHALL NOT be required or generated
for them.

#### Scenario: RootFG daemon receives only its manifest arguments

- **WHEN** a RootFG application is launched with `args` naming its own config file
- **THEN** its argv contains those arguments plus the reserved environment identity variables, without automatic `--settings`, `--app-id`, or `--app-name`

#### Scenario: Regular application still receives the snapshot path

- **WHEN** a non-RootFG application is launched
- **THEN** the EM appends `--settings <instance_dir>/settings`, `--app-id`, and `--app-name` as before

#### Scenario: RootFG daemon rejects nothing due to EM flags

- **WHEN** `nexigen-recd` or `nexigen-chronod` is declared as a RootFG application
- **THEN** its strict CLI parser receives only its manifest arguments and starts successfully

## MODIFIED Requirements

### Requirement: Manifest launch settings reach each child

Each non-RootFG application SHALL launch with its `args`, `env` additions,
`idle_timeout_s`, and CPU affinity restricted to a non-empty `CpuSet`, and the
EM SHALL append `--settings <instance_dir>/settings`, `--app-id <id>`, and
`--app-name <app>` as defined by the suite snapshot contract. RootFG platform
processes SHALL receive their manifest `args`/`env` and reserved `NEXIGEN_*`
identity variables without those automatic application flags. Identity
variables `NEXIGEN_*` SHALL take precedence over manifest `env`. A
kernel-rejected affinity request SHALL be that application's launch failure.
ExecutionManager SHALL apply the supplied set without calculating scheduling
policy or priority.

#### Scenario: Arguments are passed exactly

- **WHEN** an entry supplies arguments containing spaces, quotes, and option-like text
- **THEN** the child receives the same argument vector without shell interpretation

#### Scenario: Environment additions are visible to the child

- **WHEN** an entry supplies `env` entries
- **THEN** the child observes them in its environment

#### Scenario: Resolved identifier is passed via argv

- **WHEN** a non-RootFG entry resolves to identifier `CN_LOOP_1`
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

### Requirement: Generated settings point at the attempt artifacts

For a non-RootFG application the execution_manager SHALL write the six-file
settings snapshot into `<instance_dir>/settings/` (`logging.json`,
`metrics.json`, `tracing.json`, `chrono.json`, `supervision.json`,
`application.json`). Provider and nested sink sections SHALL be preserved from
the selected settings source. When `sinks.file` is configured, every file-sink
path SHALL be absolute and point inside the current attempt artifact directory
and `log_root_directory` SHALL equal that directory; a settings source's sink
path SHALL NOT redirect an artifact outside the attempt directory. The typical
iceoryx2 profile SHALL omit `sinks.file`.

#### Scenario: Four settings files are written

- **WHEN** a non-RootFG application is launched
- **THEN** the instance `settings/` directory contains all six valid JSON snapshot files

#### Scenario: Sink paths point into the attempt directory

- **WHEN** the execution_manager generates the snapshot for attempt `0002` and `sinks.file` is configured
- **THEN** each configured file sink path starts with that attempt's artifact directory and ends with the corresponding stream name

#### Scenario: External sink paths are overridden

- **WHEN** a global or local settings file names a file sink outside the attempt directory
- **THEN** the generated file-sink path uses the attempt artifact path instead

### Requirement: Each attempt writes to a new artifact directory

Every launch attempt SHALL write its runtime artifacts to `<artifacts_path>/<suite_id>/<app>/<instance>/attempt-<NNNN>/`, numbered from `0001`. That directory SHALL contain `stdout.log` and `stderr.log`, plus `app.jsonl`, `metrics.jsonl`, and `traces.jsonl` when the corresponding file sinks are configured; `chrono.jsonl` SHALL be present only when a suite-level time-base history produces it. A restart SHALL increment the attempt number and create a new directory; it MUST NOT truncate or overwrite earlier attempts.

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
