# Spec Delta

## ADDED Requirements

### Requirement: On-state actions run after the state is confirmed

`LightweightStateMachineConfig` SHALL accept an optional `on_state` array of
entries `{state, actions}`. Each entry SHALL reference a declared state and a
list of valid action indices. The interpreter/runtime SHALL execute the entry's
actions in order only after the target state has been adopted and, when an EM
action sink is bound, only after the EM confirms the state transition with
`Success`. A failed transition SHALL NOT execute the `on_state` actions.

#### Scenario: On-state action runs after confirmed entry

- **WHEN** `rt-simulation` has an `on_state` entry for `Shutdown` requesting `verify-rt-simulation-result:Running` and the EM confirms `rt-simulation:Shutdown`
- **THEN** the verification-group request is sent after the confirmation succeeds

#### Scenario: Failed transition skips on-state actions

- **WHEN** the transition into `Shutdown` fails or is rejected by the EM
- **THEN** the `on_state` action list for `Shutdown` is not executed

#### Scenario: On-state actions are ordered

- **WHEN** an `on_state` entry lists two action indices
- **THEN** both actions execute in the listed order after confirmation

#### Scenario: Invalid on-state entry is rejected

- **WHEN** an `on_state` entry names an undeclared state or an out-of-range action index
- **THEN** configuration validation returns `InvalidArgument`

#### Scenario: On-state configuration round-trips and renders

- **WHEN** a `LightweightStateMachineConfig` with `on_state` entries passes through `to_string()`, `std::format`, `to_json`, and `from_json` under `JSON_NOEXCEPTION=1`
- **THEN** the entries, states, and action indices round-trip unchanged and the formatter matches `to_string()`

### Requirement: Start guards apply to LSM-bound groups

The LSM runtime SHALL evaluate the Function Group's `start_requires` guards
before executing a transition from an off-like state to a non-off-like state,
using the same current-state view as `StateManager`. A guard failure SHALL
return `InvalidGraph` without running transition or on-state actions.

#### Scenario: LSM group cannot bypass guard

- **WHEN** an LSM-bound group has an unmet `start_requires` guard and a transition to a non-off-like state is requested
- **THEN** the LSM runtime rejects it with `InvalidGraph` and leaves the group state unchanged

#### Scenario: Guard passes and LSM runs normally

- **WHEN** all start guards for an LSM-bound group are satisfied
- **THEN** the LSM validates its transition table and runs the transition as before
