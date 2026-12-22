# sm/state-machine Specification

## Purpose

Defines the SM's central arbitration engine: one RootFG machine plus independent FunctionGroup machines with strict transition graphs, requester-priority arbitration of conflicting requests, and multi-step startup/shutdown sequencing.

## Requirements

### Requirement: State machines execution

`nexigen::sm` SHALL run one main `RootFG` machine — the root-foundation Function Group — plus an arbitrary number of independent application Function Group machines. The `RootFG` machine SHALL use the state vocabulary `Off`, `Startup`, `Verify`, `Run`, `Shutdown`, and `Restart`, where `Off` is the initial state and `Run` is the target working state. Every group SHALL have a strict graph of allowed transitions, and a request for an invalid transition SHALL be rejected with `InvalidGraph`.

#### Scenario: Invalid transition is rejected

- **WHEN** a requester asks a Function Group to move from `Driving` directly to `Update` where the graph forbids it
- **THEN** the SM rejects the request with `InvalidGraph` and the group stays in `Driving`

#### Scenario: Valid transition is applied

- **WHEN** a requester asks for a transition the graph allows
- **THEN** the SM computes the target state and drives the group there

#### Scenario: RootFG has the mandatory state vocabulary

- **WHEN** the `RootFG` machine is configured
- **THEN** its states are exactly `Off`, `Startup`, `Verify`, `Run`, `Shutdown`, and `Restart`, with `Off` as the initial state

### Requirement: Request arbitration

When several requesters ask for conflicting states, the SM SHALL resolve the conflict by the configured requester priorities, with PHM fault events ranked above hardware power signals, diagnostics above user applications.

#### Scenario: Higher priority wins

- **WHEN** a user application requests `Active` while a diagnostics requester asks for `Parking`
- **THEN** the SM applies the diagnostics request because its priority is higher

### Requirement: Startup and shutdown sequencing

SM sequences `Off -> Startup -> Verify -> Run` and shutdown `Run -> Shutdown -> Off`
(groups `Off`, then `RootFG` `Shutdown`/`Off`). With EM control it SHALL report
readiness, query `GetInitialRootStateTransitionResult`, request `RootFG:Verify` then
`Run` via `StateClient` on `Success`; terminal failure aborts visibly. Without EM it
keeps the fallback. Shutdown SHALL request `RootFG:Shutdown`, never `Off`; `Restart`
returns to `Startup` without `Off`; groups SHALL NOT start before `RootFG:Run`.

#### Scenario: Startup advances through the states

- **WHEN** the SM takes control and an EM control path is reachable
- **THEN** it reports readiness, waits for the initial transition result, and advances `Verify -> Run` only after the EM confirms each state

#### Scenario: Startup failure aborts visibly

- **WHEN** the initial `RootFG:Startup` transition fails or `Verify`/`Run` exhausts its budget
- **THEN** the SM exits nonzero instead of advancing the platform state

#### Scenario: Standalone SM keeps the synchronous fallback

- **WHEN** the EM query and command channels are unavailable
- **THEN** the SM logs a warning and advances `Verify -> Run` synchronously as before

#### Scenario: Shutdown sequences the groups

- **WHEN** the shutdown signal arrives
- **THEN** the SM moves every application group to `Off`, requests `RootFG:Shutdown`, and exits while the EM performs the final `Off`

#### Scenario: Restart re-enters startup without power-off

- **WHEN** a restart is requested while in `Run`
- **THEN** the SM transitions `RootFG` to `Restart` and then back to `Startup`, without entering `Off`

#### Scenario: Application groups wait for RootFG Run

- **WHEN** `RootFG` has not yet reached `Run`
- **THEN** no application Function Group is started

### Requirement: Transition result vocabulary

`nexigen::sm` SHALL expose a `TransitionResult` scoped enum with the values `Success`, `RejectedByPriority`, `RejectedByUpdate`, `ActionFailed`, `InvalidGraph`, and `Timeout`, with the full project conversion set (`to_string`/`from_string`, ADL `to_json`/`from_json`, and `std::formatter`).

#### Scenario: TransitionResult round-trips

- **WHEN** each `TransitionResult` value passes through `to_string`, `from_string`, `to_json`, and `from_json`
- **THEN** every canonical name round-trips and the formatter renders the name

### Requirement: Pending transitions carry a request id

The SM SHALL allocate a monotonically increasing request id for each accepted
TriggerIn transition, store it in the pending transition, and reuse it for every
`InProgress` retry. On `OperationCanceled`, the SM SHALL drop the pending entry
without forcing a `SafeState` fallback, because the request was superseded
rather than failed. The SM RootFG lifecycle client SHALL maintain its own
request-id sequence.

#### Scenario: InProgress retries reuse the id

- **WHEN** the EM acknowledges `InProgress` for a pending transition
- **THEN** the next retry carries the same request id

#### Scenario: Cancellation drops the pending transition

- **WHEN** the EM acknowledges `OperationCanceled` for a pending transition
- **THEN** the SM removes it and does not force `SafeState`

#### Scenario: RootFG requests use their own ids

- **WHEN** the SM commands RootFG during startup
- **THEN** those commands carry ids from the lifecycle client's sequence

### Requirement: Start guards gate Function Group transitions

Before accepting a transition from an off-like state to a non-off-like state,
the State Manager SHALL evaluate the target group's `start_requires` guards
against the current state of every referenced group. If any guard is unmet, the
State Manager SHALL reject the request without changing the group state and
SHALL report `InvalidGraph`. The built-in `application_group` rule that no
application group starts before `RootFG:Run` SHALL remain in force in addition
to explicit guards.

#### Scenario: Guard blocks early start

- **WHEN** `rt-simulation` has `start_requires: [{ "group": "RootFG", "state": "Run" }]` and `RootFG` is in `Startup`
- **THEN** a request for `rt-simulation:Running` is rejected with `InvalidGraph` and the group stays `Off`

#### Scenario: Guard permits start after prerequisite state

- **WHEN** `RootFG` is in `Run` and the `rt-simulation` guard is otherwise satisfied
- **THEN** the request for `rt-simulation:Running` is accepted

#### Scenario: Guarded verification group waits for Shutdown

- **WHEN** `verify-rt-simulation-result` requires `rt-simulation:Shutdown` and `rt-simulation` is `Running`
- **THEN** a direct request to start the verification group is rejected and its group stays `Off`

#### Scenario: Guard does not block shutdown

- **WHEN** a guarded group is in a non-off-like state and a transition to `Off` is requested
- **THEN** start guards are not applied and the shutdown transition is allowed by the guard check
