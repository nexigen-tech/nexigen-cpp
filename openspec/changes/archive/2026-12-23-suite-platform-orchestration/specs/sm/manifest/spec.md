# Spec Delta

## ADDED Requirements

### Requirement: Function Group start guards are declarative

`SmManifest::FunctionGroup` SHALL carry optional `start_requires` entries
`{group, state}`; `RootFG` SHALL be a reserved reference. The field SHALL
round-trip through `to_string()`, `std::formatter`, and non-throwing
`to_json`/`from_json`.

#### Scenario: Guarded group declares a RootFG requirement

- **WHEN** `rt-simulation` declares `start_requires: [{ "group": "RootFG", "state": "Run" }]`
- **THEN** the manifest round-trips the guard and `to_string()`/`std::format` name it

#### Scenario: Guarded group declares another group's state

- **WHEN** `verify-rt-simulation-result` declares `start_requires: [{ "group": "rt-simulation", "state": "Shutdown" }]`
- **THEN** the manifest round-trips the guard unchanged

#### Scenario: Malformed guard JSON leaves the group unchanged

- **WHEN** `from_json` receives a non-array `start_requires`, a non-object entry, or a non-string group/state
- **THEN** the destination group keeps its previous guard list without throwing

#### Scenario: Guard fields render and serialize

- **WHEN** `to_json` is evaluated on a `FunctionGroup` with guards
- **THEN** the JSON contains the `start_requires` array with `group` and `state` fields

### Requirement: Start guards are validated

`SmManifest::validate` SHALL reject a guard whose `group` is unknown (other than
reserved `RootFG`), whose `state` is not declared by that group, or whose guard
graph contains a cycle between Function Groups. Manifests without
`start_requires` SHALL remain valid.

#### Scenario: Unknown guard group is rejected

- **WHEN** a guard references a group absent from `function_groups` and not named `RootFG`
- **THEN** manifest validation fails with `InvalidArgument`

#### Scenario: Unknown guard state is rejected

- **WHEN** a guard references a state not declared by the referenced group
- **THEN** manifest validation fails with `InvalidArgument`

#### Scenario: Guard cycle is rejected

- **WHEN** group A requires B and group B requires A
- **THEN** manifest validation fails with `InvalidArgument`

#### Scenario: Manifest without guards remains valid

- **WHEN** a manifest omits `start_requires` on every group
- **THEN** validation succeeds and no guard restriction is applied
