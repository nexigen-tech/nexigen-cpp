# Spec Delta

## ADDED Requirements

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
