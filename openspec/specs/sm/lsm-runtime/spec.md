# sm/lsm-runtime Specification

## Purpose

Defines LSM runtime integration: Function Group binding, the EM action sink, TriggerIn routing, and the application-group gate.

## Requirements

### Requirement: LSM Function Group binding

`LightweightStateMachineConfig` SHALL carry a non-empty `function_group` naming
the Function Group it controls. A manifest SHALL bind at most one state machine
per group, the group SHALL be declared, and every state referenced by the LSM
SHALL be declared by that group.

#### Scenario: Valid binding is accepted

- **WHEN** a state machine names a declared Function Group and only uses that group's states
- **THEN** manifest validation accepts the binding

#### Scenario: Duplicate binding is rejected

- **WHEN** two state machines name the same Function Group
- **THEN** manifest validation rejects the suite

#### Scenario: Unknown state is rejected

- **WHEN** a state machine uses a state the group does not declare
- **THEN** manifest validation rejects the suite

### Requirement: EM action sink

`LsmRuntime` SHALL execute `RequestFunctionGroupState` by sending a
`StateCommand` to the EM with the originating requester id and a monotonically
increasing request id, retrying `InProgress` up to the group's transition
timeout. `PublishState` SHALL update the group's entry in the single run-scoped
`SmStatusSnapshot` Field on `Nexigen/<run_id>/SM/Status`, including its change
timestamp. A com failure SHALL fail the action.

#### Scenario: Request action reaches the EM

- **WHEN** an LSM transition contains `RequestFunctionGroupState`
- **THEN** the EM receives the command with the group, target, and requester

#### Scenario: Publish action updates the field

- **WHEN** an LSM transition contains `PublishState`
- **THEN** readers of `Nexigen/<run_id>/SM/Status` observe the group's new state in the snapshot

### Requirement: TriggerIn routing through LSM

For a group bound to an LSM, TriggerIn SHALL call the machine's transition table
instead of `StateManager::request_transition`. Unbound groups SHALL keep the
existing arbitration. A UCM lock SHALL still reject the request before the LSM
runs. After an LSM attempt, the `StateManager` state SHALL match the machine's
current state, including a recovery fallback.

#### Scenario: Bound group uses the table

- **WHEN** TriggerIn requests a transition for an LSM-bound group
- **THEN** the LSM validates the table and executes its action list

#### Scenario: Unbound group keeps the old path

- **WHEN** a group has no LSM binding
- **THEN** the existing StateManager graph and priority arbitration run

#### Scenario: Recovery fallback is visible

- **WHEN** an LSM action fails and recovery moves the machine to `Fallback`
- **THEN** the StateManager reflects `Fallback` and the caller receives `ActionFailed`

### Requirement: LSM application-group gate

Before an LSM runs for an application group, the SM SHALL reject a non-off-like
target while `RootFG` is not `Run`, matching the generic graph gate.

#### Scenario: Platform not ready

- **WHEN** RootFG is not Run and an LSM-bound application group requests Active
- **THEN** the SM rejects the request with `InvalidGraph`

### Requirement: LSM runtime runs on-state triggers after EM confirmation

When a TriggerIn transition of an LSM-bound group reaches the target state, the
runtime SHALL send the EM `StateCommand`, wait for `Success`, and only then run
the `on_state` action list for that state. While the transition is `InProgress`
the runtime SHALL keep retrying within the group's transition budget; a
terminal failure or timeout SHALL skip the on-state actions and report the
failure.

#### Scenario: Trigger waits for EM then starts verification group

- **WHEN** `rt-simulation` transitions from `Running` to `Shutdown` and the EM acknowledges `Success`
- **THEN** the LSM runtime executes the `Shutdown` on-state action requesting `verify-rt-simulation-result:Running`

#### Scenario: InProgress delays on-state action

- **WHEN** the EM returns `InProgress` for the `Shutdown` transition
- **THEN** the runtime retries the command and does not execute the on-state action until `Success`

#### Scenario: Failure suppresses on-state action

- **WHEN** the EM returns a terminal failure or the transition budget expires
- **THEN** the runtime reports `ActionFailed` and does not execute the `Shutdown` on-state action

### Requirement: LSM runtime enforces start guards before actions

Before running an LSM transition out of an off-like state, the runtime SHALL
check the owning group's `start_requires` guards against the current group
states. An unmet guard SHALL return `InvalidGraph` without calling the action
sink.

#### Scenario: Guard failure does not reach EM

- **WHEN** an LSM-bound application group requests a non-off-like state while its guard is unmet
- **THEN** the runtime returns `InvalidGraph` and sends no EM `StateCommand`

#### Scenario: Satisfied guard allows transition and actions

- **WHEN** all guards are satisfied and the LSM transition is valid
- **THEN** the runtime executes the transition actions through the EM action sink and updates the group state
