# exec/root-function-group Specification

## Purpose

Defines the reserved RootFG Function Group and the EM-owned initial machine transition, including RootFG shutdown and transition-result queries.

## Requirements

### Requirement: RootFG is a reserved EM Function Group

The EM SHALL reserve the Function Group name `RootFG` and the fixed state
vocabulary `Off`, `Startup`, `Verify`, `Run`, `Shutdown`, and `Restart`. A suite
manifest MAY declare the group; when declared, all six states SHALL be present,
applications MAY bind to it like any other Function Group, and the suite initial
state SHALL be `Startup` (an explicit `initial_state` of `Off` or `Startup` is
accepted; any other value is rejected). A manifest without `RootFG` SHALL
remain valid.

#### Scenario: RootFG declares the mandatory vocabulary

- **WHEN** a suite manifest declares `RootFG` with `Off`, `Startup`, `Verify`, `Run`, `Shutdown`, and `Restart`
- **THEN** manifest validation accepts the group and applications can bind to those states

#### Scenario: Missing RootFG state is rejected

- **WHEN** a declared `RootFG` omits `Verify`
- **THEN** manifest validation rejects the suite

#### Scenario: Invalid RootFG initial state is rejected

- **WHEN** `RootFG` declares `initial_state: "Run"`
- **THEN** manifest validation rejects the suite

#### Scenario: Suite without RootFG remains valid

- **WHEN** a manifest declares only application Function Groups
- **THEN** validation succeeds and the EM exposes no RootFG

### Requirement: The EM owns the initial RootFG transition

At suite start the EM SHALL request `RootFG:Startup` through the shared
transition engine, independently of any State Manager request, and SHALL record
the first terminal result of that initial transition. `InProgress` keeps the
result unsettled; a later `Verify` or `Run` transition SHALL NOT overwrite it.

#### Scenario: Startup is entered by the EM

- **WHEN** a suite declares `RootFG` and starts
- **THEN** the supervisor requests `RootFG:Startup` before any State Manager command and starts the configured foundation processes

#### Scenario: Initial result is recorded

- **WHEN** the initial `RootFG:Startup` transition confirms or fails
- **THEN** the EM records that terminal state result for the query service

### Requirement: RootFG Off is EM-owned

An external `SetState(RootFG, Off)` SHALL be rejected with
`InvalidTransition`. The EM SHALL reach `Off` only through its own shutdown path,
which sets the group state after stopping the suite; the State Manager SHALL
request `Shutdown`, never `Off`.

#### Scenario: External Off is rejected

- **WHEN** a State Manager sends `SetState(RootFG, Off)`
- **THEN** the EM acknowledges `InvalidTransition` and the group state does not change

#### Scenario: Operator stop reaches Off internally

- **WHEN** the suite is stopped by the operator and declares `RootFG`
- **THEN** the supervisor stops the suite and records `RootFG` as `Off` without a `SetState` command

### Requirement: Initial machine transition result query

The EM SHALL serve a request-response query on
`Nexigen/<run_id>/EM/InitialRootStateTransitionResult`. The response SHALL carry the
recorded initial transition result, or `InvalidArgument` when the manifest
declares no `RootFG`. The request SHALL be an empty POD and the response a
trivially copyable POD, so neither allocates or serializes on the transport.

#### Scenario: State Manager reads a successful startup

- **WHEN** the State Manager queries `Nexigen/run-42/EM/InitialRootStateTransitionResult` after the initial `RootFG:Startup` confirmed
- **THEN** the response reports `Success`

#### Scenario: State Manager reads a failed startup

- **WHEN** the initial `RootFG:Startup` transition exhausted its startup budget
- **THEN** the response reports the terminal failure (`OperationFailed` or `UnexpectedTermination`)

#### Scenario: No RootFG is declared

- **WHEN** the State Manager queries the service and the suite declares no `RootFG`
- **THEN** the response reports `InvalidArgument`

#### Scenario: Legacy query service is not opened

- **WHEN** the suite EM starts for `run-42`
- **THEN** it serves only `Nexigen/run-42/EM/InitialRootStateTransitionResult` and opens no `Nexigen/EM/InitialRootStateTransitionResult`

### Requirement: Initial machine result conversion set

`InitialRootStateTransitionResultResponse` SHALL provide a cold-path
`to_string()` member plus free helper, ADL `to_json`/`from_json` under
`JSON_NOEXCEPTION=1`, and a `std::formatter` specialization.

#### Scenario: Result response round-trips

- **WHEN** every `StateResult` value is placed in the response and passed through `to_string`, `std::format`, `to_json`, and `from_json`
- **THEN** the text and JSON name the same result and parsing restores it

#### Scenario: Hostile JSON leaves the response unchanged

- **WHEN** `from_json` receives an unknown result name or a non-object value
- **THEN** the destination response keeps its previous value

### Requirement: RootFG foundation processes are ordinary manifest applications

`chronod`, `recd`, `sm`, `phmd`, and optional telemetry daemons SHALL be
ordinary `apps[]` entries with `function_group: "RootFG"`. Mandatory foundation
processes SHALL be ordered by same-group `startup_configs[].dependencies` and
kept alive across states with identical startup configs. The configured
`recorder.process` SHALL be launched first best-effort and SHALL have no
dependency edges to or from other applications.

#### Scenario: Foundation processes are RootFG applications

- **WHEN** a manifest declares `chronod`, `recd`, `sm`, and `phmd` in `apps[]` with `function_group: "RootFG"`
- **THEN** validation accepts the manifest and the EM launches them during `RootFG:Startup`

#### Scenario: Dependencies order the foundation

- **WHEN** `sm` and `phmd` declare a dependency on `chronod:running`, all for the same RootFG state
- **THEN** `chronod` starts first and `sm`/`phmd` start only after `chronod` is ready; the recorder has no dependency edges

#### Scenario: Foundation survives consecutive RootFG states

- **WHEN** a foundation process has identical startup configurations for `Startup`, `Verify`, `Run`, and `Shutdown`
- **THEN** it stays running through those transitions and is stopped only when RootFG enters a state where it has no configuration or reaches `Off`

### Requirement: RootFG startup confirms only after the foundation is ready

The EM SHALL confirm `RootFG:Startup` when every mandatory RootFG process bound to that state is ready or completed successfully according to its process type and every dependency is satisfied. `recorder.process` SHALL NOT gate the transition; its absence, failure, or unreadiness SHALL NOT fail startup or block application groups. The time-base gate SHALL apply to dependencies on `time_base.process`.

#### Scenario: All foundation processes ready confirms Startup

- **WHEN** `chronod`, `sm`, and `phmd` are ready during `RootFG:Startup`, with or without `recd`
- **THEN** the EM confirms `RootFG:Startup` and records `Success` as the initial RootFG result

#### Scenario: Unready foundation blocks Startup

- **WHEN** `sm` or `phmd` does not become ready within its startup timeout
- **THEN** `RootFG:Startup` fails, the initial result is a failure, and no application Function Group is started

#### Scenario: Time-base readiness gates dependents

- **WHEN** `sm` depends on `chronod:running` and `chronod` is the manifest `time_base.process`
- **THEN** `sm` does not start until `chronod` is running and the configured time-base segment reports ready

### Requirement: Application Function Groups do not start before RootFG Run

The EM SHALL reject or defer any transition of a non-RootFG application
Function Group to a non-off-like state while `RootFG` is not in `Run`. This
gate SHALL apply both to State Manager commands and to the suite supervisor's
initial-state handling; the supervisor SHALL NOT pre-start application groups
alongside `RootFG:Startup`.

#### Scenario: Application group waits for RootFG Run

- **WHEN** `RootFG` is in `Startup`, `Verify`, or `Shutdown` and a request moves an application group from `Off` to `Running`
- **THEN** the transition is rejected and the application group stays `Off`

#### Scenario: Suite start does not auto-start application groups

- **WHEN** a suite starts with `RootFG` and an application group whose `initial_state` is `Off`
- **THEN** only `RootFG:Startup` is requested initially; the application group starts only after the State Manager moves it once `RootFG` is `Run`

#### Scenario: RootFG Run permits application start

- **WHEN** `RootFG` has reached `Run` and the State Manager requests an application group's non-off-like state
- **THEN** the EM executes the transition normally

### Requirement: Recorder process does not gate RootFG readiness

The configured `recorder.process` SHALL be tracked as an optional, non-gating RootFG process. Its absence, failure, or stale readiness SHALL leave `RootFG:Startup` successful and visible as degraded telemetry, while mandatory RootFG processes continue to gate the transition.

#### Scenario: Unready recorder does not block Startup

- **WHEN** `recd` stays `Starting`, crashes, or never becomes ready while mandatory RootFG processes are ready
- **THEN** `RootFG:Startup` still confirms and records `Success`, while the recorder degradation is visible in suite state/logging

#### Scenario: Recorder failure does not move RootFG to Undefined

- **WHEN** the recorder process fails during `RootFG:Startup`
- **THEN** the group state remains governed by mandatory processes and does not become `Undefined` solely because of the recorder

### Requirement: Metrics bridge is recorder-gated and non-gating

When `metrics_bridge.process` is configured, the EM SHALL track it as an optional non-gating RootFG process and launch it only after a fresh `RecorderStatus::Recording` heartbeat. Its launch receives resolved `cpus`, `NEXIGEN_BACKGROUND_CPUS`, resource limits, and `metrics_bridge.json`; absence, failure, restart, phase reports, or PHM reports SHALL NOT gate or fail `RootFG:Startup`, while recorder loss uses shared spool/replay and mandatory processes continue.

#### Scenario: Bridge does not gate RootFG readiness

- **WHEN** mandatory RootFG processes are ready but the recorder is not Recording and the bridge is configured
- **THEN** `RootFG:Startup` still confirms successfully, the bridge remains unstarted with a visible awaiting state, and no mandatory process is blocked

#### Scenario: Recorder readiness starts the optional bridge

- **WHEN** the recorder reports fresh Recording and the bridge process is configured
- **THEN** the EM launches the bridge as non-gating with inherited placement, background pool, resource limits, and config, records its status separately, and stops it with the suite while bridge failure remains degraded telemetry only

#### Scenario: RootFG bridge receives background pool and limits

- **WHEN** the bridge app declares `background_cpu_affinity` and joins a resource group
- **THEN** the EM exports the resolved pool as `NEXIGEN_BACKGROUND_CPUS`, applies CPU/memory limits and affinity at launch, and keeps bridge non-gating

#### Scenario: Bridge phase and PHM health reports do not gate RootFG

- **WHEN** the bridge reports lifecycle phases or health/checkpoint changes, or those reports are missing or fail
- **THEN** RootFG startup/readiness/shutdown remains governed by mandatory processes and the bridge stays optional and non-gating
