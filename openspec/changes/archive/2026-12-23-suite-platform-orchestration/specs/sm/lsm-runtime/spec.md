# Spec Delta

## ADDED Requirements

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
