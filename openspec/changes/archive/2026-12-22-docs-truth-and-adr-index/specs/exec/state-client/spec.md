# Spec Delta

## MODIFIED Requirements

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
