# exec/state-client Specification

## Purpose

Defines the EM-side receiver of state commands: the `nexigen::exec::StateClient` request-response server that accepts `SetState(FunctionGroup, TargetState)` from the State Manager, maps Function Groups onto the EM's managed processes, executes start/stop, and acknowledges transition completion.

## Requirements

### Requirement: StateClient command reception

The EM SHALL expose `StateClient` as a request-response service for typed
`SetState(FunctionGroup, TargetState)` commands. Every command SHALL be acknowledged
with an acceptance flag and Success, InProgress, OperationFailed, OperationCanceled,
UnexpectedTermination, InvalidTransition, InvalidArgument or AccessDenied,
round-tripping through text/JSON. `OperationCanceled` is emitted when a newer request-id
supersedes an older. Commands carry a 64-bit `request_id`; `0` keeps legacy behavior.

#### Scenario: EM receives a SetState command

- **WHEN** the SM sends `SetState(FunctionGroup, TargetState)` over the request-response channel
- **THEN** the EM receives the typed command and acknowledges it with an acceptance flag and result

#### Scenario: Result vocabulary round-trips

- **WHEN** each state-result value passes through `to_string`, `from_string`, `to_json`, `from_json`, and `std::format`
- **THEN** every canonical name round-trips and the formatter renders the name

#### Scenario: Superseded request is canceled

- **WHEN** a newer request id replaces an in-flight transition and the older request is retried
- **THEN** the acknowledgement reports `OperationCanceled`

### Requirement: Function Group execution

On `SetState`, the EM SHALL validate group and target state, drive the transition, and
report `InProgress` while switching and `Success` when the target state becomes current.
An unmanaged group, unknown state, or invalid transition SHALL be rejected with the
matching result; acknowledgement SHALL never report success before the target is
reached. `RootFG:Off` SHALL be rejected with `InvalidTransition`: `Off` is reachable
only through the EM shutdown path.

#### Scenario: Group processes are switched

- **WHEN** the EM executes `SetState` for a managed group and the transition completes
- **THEN** the target state becomes current and the acknowledgement reports `Success`

#### Scenario: Running transition reports InProgress

- **WHEN** the transition is still starting or stopping processes
- **THEN** the acknowledgement reports `InProgress` and the SM may retry

#### Scenario: Unknown group is rejected

- **WHEN** `SetState` names a group the EM does not manage
- **THEN** the acknowledgement reports `InvalidArgument` or `InvalidTransition`

#### Scenario: RootFG Off is rejected

- **WHEN** `SetState` requests `RootFG:Off`
- **THEN** the acknowledgement reports `InvalidTransition` and the group stays in its current state

### Requirement: StateClient diagnostics

The `StateClient` SHALL provide a cold-path `to_string()` member plus free helper and a `std::formatter` specialization naming the service and the last command processed.

#### Scenario: StateClient renders its last command

- **WHEN** `to_string()` and `std::format("{}", state_client)` are evaluated after a command
- **THEN** the text names the service and the last command, and the formatter output equals the member output

### Requirement: SafeState priority

When the `StateClient` receives a `SafeState` command from the PHM daemon, the EM SHALL process it with the highest priority: any ordinary queued transition SHALL wait, and the SafeState switch SHALL be executed and acknowledged first.

#### Scenario: SafeState overtakes queued transitions

- **WHEN** ordinary transitions are queued and a SafeState command arrives
- **THEN** the EM executes and acknowledges the SafeState switch before the queued ordinary transitions

#### Scenario: Ordinary transitions proceed afterwards

- **WHEN** the SafeState switch has completed
- **THEN** the queued ordinary transitions resume processing in their original order

### Requirement: In-flight transition cancellation

A Function Group SHALL have at most one transition in flight. A new validated request for a different state SHALL cancel the in-flight transition and start the new transition; the old request’s `InProgress` is superseded, so the new acknowledgement is the observable result. A request for the state already current or already requested SHALL be ignored and reported as `Success`.

#### Scenario: New request replaces the in-flight transition

- **WHEN** a transition is in progress and a validated request for a different state arrives
- **THEN** the old transition is cancelled and the new transition starts

#### Scenario: Same-state request succeeds

- **WHEN** the group is already in the requested state
- **THEN** no transition starts and the acknowledgement reports `Success`

### Requirement: Transition failure result

When a transition stops because the requested state cannot be reached, the EM SHALL set the group to `Undefined` and return `OperationFailed` or `UnexpectedTermination` as appropriate. A termination timeout that still reaches the requested state SHALL return `Success`.

#### Scenario: Startup exhaustion reports failure

- **WHEN** a requested-state process exhausts its startup attempts
- **THEN** the acknowledgement reports `OperationFailed` and the group state is `Undefined`

#### Scenario: Unexpected termination reports failure

- **WHEN** a requested-state process terminates unexpectedly during the transition
- **THEN** the acknowledgement reports `UnexpectedTermination` and the group state is `Undefined`

### Requirement: Suite supervisor hosts the StateClient control path

When `NEXIGEN_ENABLE_COM` is enabled, the suite supervisor SHALL host the `StateClient` receiver on `Nexigen/<run_id>/EM/StateCommand`, its emergency companion `Nexigen/<run_id>/EM/StateCommandEmergency`, and the `Nexigen/<run_id>/EM/State/<app>` readiness inbox. A suite-path `SetState` SHALL drive the same `FunctionGroupRegistry`, process table, and transition engine as `nexigen-em`; with the gate disabled the documented non-reporting fallback exposes no `StateClient`.

#### Scenario: Suite supervisor receives SetState

- **WHEN** the SM sends `SetState` on `Nexigen/run-42/EM/StateCommand` while a suite supervisor for `run-42` is running with COM enabled
- **THEN** the supervisor's `StateClient` validates the command and drives the suite's Function Group transition

#### Scenario: Suite readiness gates confirmation

- **WHEN** a requested suite state includes a reporting daemon that has not reported `Running` on `Nexigen/run-42/EM/State/<app>`
- **THEN** the transition reports `InProgress` and does not set the target state current

#### Scenario: Gate-off suite exposes no StateClient

- **WHEN** the build has `NEXIGEN_ENABLE_COM=OFF`
- **THEN** the suite supervisor uses the documented file-based/non-reporting fallback and does not create a `StateClient`

#### Scenario: Legacy control names are not opened

- **WHEN** the suite supervisor starts for `run-42`
- **THEN** it opens no `Nexigen/EM/StateCommand`, `Nexigen/EM/StateCommandEmergency`, or `Nexigen/EM/State/<app>` service

### Requirement: Process start and stop are delegated to the suite host

`StateClient` SHALL accept optional process start and stop handlers. When handlers are installed, `start_app` and `stop_app` SHALL call them instead of contacting `ExecutionManager` directly, so the suite supervisor keeps ownership of `ChildProcess`, attempt artifacts, and restart policy. Without handlers, the existing direct `ExecutionManager` path SHALL remain.

#### Scenario: Start handler launches the supervised process

- **WHEN** a transition starts an application through the suite control host
- **THEN** the handler launches the application with the suite attempt/artifact layout and `StateClient` waits for its readiness

#### Scenario: Stop handler uses the suite stop path

- **WHEN** a transition stops an application through the suite control host
- **THEN** the handler stops the supervised process and the tracker records `Terminating` then `Terminated`

#### Scenario: Direct path remains for nexigen-em

- **WHEN** no handlers are installed
- **THEN** `StateClient` continues to start and stop applications through `ExecutionManager`

### Requirement: AccessDenied transition result

`exec::StateResult` SHALL gain the value `AccessDenied` with the full project
conversion set (`to_string`/`from_string`, ADL `to_json`/`from_json` under
`JSON_NOEXCEPTION=1`, and `std::formatter`). The value SHALL be append-only so
existing results keep their numeric values.

#### Scenario: AccessDenied round-trips

- **WHEN** `AccessDenied` passes through `to_string`, `from_string`, `to_json`, and `from_json`
- **THEN** the canonical name round-trips and the formatter renders it

#### Scenario: Existing results keep their values

- **WHEN** the enum table is inspected after the addition
- **THEN** every pre-existing result retains its original numeric value and spelling

### Requirement: Control-host dependencies honour the time-base gate

When `StateClient` launches applications for a Function Group state through the
suite control host, it SHALL treat a dependency on the manifest
`time_base.process` as satisfied only when the target process is in the
required process state and the configured time-base segment reports ready. A
process whose startup configuration has dependencies SHALL remain pending until
every dependency is satisfied.

#### Scenario: Dependent waits for published time base

- **WHEN** `recd` depends on `chronod:running`, `chronod` is `time_base.process`, and the time-base segment is not yet ready
- **THEN** `StateClient` keeps `recd` pending even though the `chronod` process has entered `Running`

#### Scenario: Dependent launches after time base is ready

- **WHEN** the time-base segment reports ready while `chronod` remains `Running`
- **THEN** `StateClient` launches `recd` in the requested RootFG state

#### Scenario: Non-time-base dependency is unchanged

- **WHEN** an application depends on another process that is not `time_base.process`
- **THEN** the dependency is satisfied by the tracked process state alone

### Requirement: StateClient enforces the RootFG Run gate

For a non-RootFG Function Group, `StateClient` SHALL reject a transition from
an off-like state to a non-off-like state while `RootFG` is not in `Run`. The
rejection SHALL leave the group and its processes unchanged and SHALL return
`InvalidTransition` or `InvalidArgument`; `RootFG:Off` remains EM-owned.

#### Scenario: Application group transition before RootFG Run is rejected

- **WHEN** a `SetState` command targets a non-off-like state of an application group while RootFG is in `Startup`
- **THEN** `StateClient` rejects the command and the application group stays in its off-like state

#### Scenario: Application group transition after RootFG Run is accepted

- **WHEN** RootFG is in `Run` and a valid `SetState` command targets a non-off-like state of an application group
- **THEN** `StateClient` starts the transition normally

#### Scenario: RootFG Off remains rejected externally

- **WHEN** a command targets `RootFG:Off`
- **THEN** `StateClient` returns `InvalidTransition` and does not stop the suite through the external command path

### Requirement: Recorder process is started best-effort and is non-gating

On a `RootFG` transition, the suite control host SHALL attempt to start the configured `recorder.process` first, then start the remaining RootFG applications independently. A recorder launch failure, crash, or missing readiness SHALL NOT mark the transition failed or move the group to `Undefined`; it SHALL remain visible as degraded telemetry and may be retried by its restart policy.

#### Scenario: Recorder launch failure does not fail RootFG Startup

- **WHEN** the recorder process fails to launch during `RootFG:Startup`
- **THEN** the supervisor still starts and confirms the mandatory RootFG processes and reports the recorder failure separately

#### Scenario: Recorder starts first when launch succeeds

- **WHEN** `RootFG:Startup` begins and every mandatory process is pending
- **THEN** the control host attempts the recorder launch before the mandatory RootFG launches

#### Scenario: Recorder retry stays in the background

- **WHEN** the recorder exits abnormally and has restart budget remaining
- **THEN** its configured retry policy schedules another launch without requiring another `RootFG` transition

### Requirement: Optional recorder process is excluded from readiness gating

`ExecutionStateTracker` SHALL mark the configured `recorder.process` as optional/non-gating: `run_confirmed` and `transition_failed` SHALL evaluate mandatory processes only, while the recorder's state remains tracked and reported for operators and telemetry.

#### Scenario: Missing recorder readiness does not block confirmation

- **WHEN** every mandatory RootFG process reported `Running` and the recorder is still `Starting` or `Failed`
- **THEN** `run_confirmed` reports success for the transition

#### Scenario: Mandatory readiness still gates confirmation

- **WHEN** one mandatory RootFG process has not reported `Running`
- **THEN** `run_confirmed` remains false even if the recorder is ready

#### Scenario: Recorder is stopped on RootFG Off or suite stop

- **WHEN** `RootFG` enters `Off` or the suite is stopped
- **THEN** the optional recorder process is stopped or terminated like any foundation process despite being non-gating
