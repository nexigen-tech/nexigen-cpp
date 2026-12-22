# sm/lightweight-state-machine Specification

## Purpose

Defines the lightweight state-machine vocabulary, transition and action tables, error recovery, and action-index validation used by platform coordination.

## Requirements

### Requirement: Lightweight state-machine vocabulary

`nexigen::sm` SHALL expose `LsmActionType` (`None`, `RequestFunctionGroupState`,
`PublishState`), `LsmAction`, `LsmTransition`, `LsmErrorRecovery`, and
`LightweightStateMachineConfig`. Every type SHALL provide the full conversion
set (`to_string`/`from_string` for enums, `to_string()` plus ADL JSON for
structs, and `std::formatter`).

#### Scenario: Action type round-trips

- **WHEN** each `LsmActionType` value passes through `to_string`, `from_string`, `to_json`, and `from_json`
- **THEN** every canonical name round-trips and the formatter renders it

#### Scenario: Configuration round-trips

- **WHEN** a configuration with states, actions, transitions, and recovery rules passes through `to_json` and `from_json`
- **THEN** every field is preserved

### Requirement: Transition tables and action lists

`LightweightStateMachine::request(target, requester)` SHALL reject an unknown
target or a missing transition with `InvalidGraph` and leave the state
unchanged. Otherwise it SHALL execute the transition's action list in order
through the `LsmActionSink` and set the target state only after every action
succeeds.

#### Scenario: Actions run in order

- **WHEN** a transition lists `PublishState` then `RequestFunctionGroupState`
- **THEN** the sink observes that exact order and the state becomes the target

#### Scenario: Missing transition is rejected

- **WHEN** the table has no edge from the current state to the requested target
- **THEN** the machine returns `InvalidGraph` and keeps its state

#### Scenario: Failing action stops the transition

- **WHEN** an action sink returns an error
- **THEN** the machine does not set the target state and applies error recovery

### Requirement: Error recovery table

On an action failure, the machine SHALL use the first error-recovery rule whose
`from` matches the failed target or the current state, execute its actions, and
move to its fallback state. No matching rule SHALL leave the state unchanged
and return the original action error.

#### Scenario: Recovery falls back

- **WHEN** an action for `Active` fails and a rule maps `Active` to `Fallback`
- **THEN** the machine executes the fallback actions and reports `Fallback` as current

#### Scenario: No recovery rule is visible

- **WHEN** an action fails and no recovery rule matches
- **THEN** the machine returns the action error without changing state

### Requirement: Action-index validation

Every action index in a transition or recovery rule SHALL be below the action
list size; an out-of-range index SHALL make the configuration invalid.

#### Scenario: Out-of-range action is rejected

- **WHEN** a transition references action index 5 and the action list has two entries
- **THEN** loading the configuration fails with `InvalidArgument`

### Requirement: LSM configuration names its Function Group

`LightweightStateMachineConfig` SHALL include a `function_group` string in its
JSON round-trip and diagnostics.

#### Scenario: Function Group round-trips

- **WHEN** a configuration with `function_group` is serialized and parsed back
- **THEN** the group name is preserved

#### Scenario: Missing group fails validation

- **WHEN** a state machine omits `function_group`
- **THEN** manifest validation rejects it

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
