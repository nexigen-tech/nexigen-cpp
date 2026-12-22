# Spec Delta

## ADDED Requirements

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
