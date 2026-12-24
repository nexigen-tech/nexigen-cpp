# sm/manifest Specification

## Purpose

Defines the declarative state-management manifest: the YAML/JSON configuration that lists the Function Groups, their states, allowed transitions, timeouts, requester priorities, and the metrics flush interval.

## Requirements

### Requirement: Declarative state-management manifest

The SM SHALL read its arbitration logic from a YAML/JSON manifest without recompilation: the `function_groups` with their `states` and `allowed_transitions` (`from -> to`), `transition_max_time_ms`, `preparation_timeout_ms`, `requester_priorities`, and `metrics_flush_interval_ms`.

#### Scenario: Manifest configures the arbitration

- **WHEN** a manifest lists a Function Group with its states, transitions, and timeouts
- **THEN** the SM arbitrates exactly according to those rules

### Requirement: Manifest serialization

The manifest SHALL be parseable from and serializable to JSON without throwing under `JSON_NOEXCEPTION=1`, and a hostile or malformed input SHALL leave the parsed configuration unchanged.

#### Scenario: Manifest round-trips

- **WHEN** a manifest with one Function Group and its rules is serialized and parsed back
- **THEN** the parsed manifest equals the original, and a malformed JSON input leaves the target unchanged

### Requirement: Manifest diagnostics

The manifest SHALL provide a cold-path `to_string()` member plus free helper and a `std::formatter` specialization listing the Function Groups.

#### Scenario: Manifest renders its groups

- **WHEN** `to_string()` and `std::format("{}", manifest)` are evaluated
- **THEN** the text names the Function Groups and the formatter output equals the member output

### Requirement: SM manifest carries background thread specs

`SmManifest` SHALL carry a `bg_thread` spec and an `audit_thread` spec as `nexigen::runtime::ThreadSpec` fields. The transition-audit worker SHALL apply `effective_thread_spec(audit_thread, bg_thread)` on its own thread. Empty specs SHALL preserve inherited attributes. Both fields SHALL participate in the manifest JSON round-trip and diagnostics.

#### Scenario: Empty specs preserve inherited attributes

- **WHEN** the manifest omits both fields
- **THEN** the audit thread applies no attributes and keeps its inherited placement

#### Scenario: Audit spec overrides the background fallback

- **WHEN** `audit_thread` names one CPU and `bg_thread` names another
- **THEN** the audit thread runs on the audit spec's CPU

#### Scenario: Empty audit spec inherits the background fallback

- **WHEN** `audit_thread` is empty and `bg_thread` names a CPU
- **THEN** the audit thread runs on the background CPU

#### Scenario: Thread specs round-trip through JSON

- **WHEN** a manifest with both specs is serialized and parsed back
- **THEN** every thread-spec field equals the original value

### Requirement: SM manifest carries lightweight state machines

`SmManifest` SHALL accept an optional `state_machines` array of
`LightweightStateMachineConfig` values. The field SHALL default to empty,
round-trip through `to_json`/`from_json`, and leave every manifest without it
valid and behaviorally unchanged.

#### Scenario: State machines round-trip

- **WHEN** a manifest with one state machine is serialized and parsed back
- **THEN** its states, actions, transitions, and recovery rules are preserved

#### Scenario: Existing manifest remains valid

- **WHEN** a manifest omits `state_machines`
- **THEN** validation succeeds and the SM keeps its existing behavior

### Requirement: LSM manifest validation

`SmManifest::validate` SHALL reject an LSM binding to an unknown Function Group,
a duplicate binding for one group, and an LSM state that the group does not
declare. Manifests without `state_machines` SHALL remain valid.

#### Scenario: Unknown group is rejected

- **WHEN** an LSM names a Function Group absent from `function_groups`
- **THEN** validation fails

#### Scenario: Manifest without state machines passes LSM validation

- **WHEN** a manifest omits `state_machines`
- **THEN** validation succeeds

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

### Requirement: SM manifest carries main-thread and memory-lock settings

`SmManifest` SHALL carry `main_thread` and `lock_memory` alongside existing `bg_thread` and `audit_thread`. `main_thread` SHALL default to `name=sm-arbitration`, `policy=fifo`, `priority=85`, `mode=best_effort`; `lock_memory` SHALL default to `true`. Both fields SHALL participate in JSON round-trip, `to_string()`, and `std::format`; invalid thread specs such as priority 200 SHALL fail validation, and hostile JSON SHALL leave existing values unchanged.

#### Scenario: Defaults apply when omitted

- **WHEN** an `SmManifest` omits `main_thread` and `lock_memory`
- **THEN** `main_thread` is named `sm-arbitration` with FIFO policy, priority 85, best-effort mode, and `lock_memory` is `true`

#### Scenario: Main-thread and lock fields round-trip and render

- **WHEN** a manifest sets `main_thread` to CPU set containing CPUs above 63, RR priority 40, required mode, and `lock_memory: false`
- **THEN** JSON parsing recovers every field, `to_string()` names `main_thread` and `lock_memory`, and `std::format("{}", manifest)` equals `to_string()`

#### Scenario: Invalid manifest thread spec is rejected

- **WHEN** a manifest declares `main_thread`, `bg_thread`, or `audit_thread` with priority 200 or an invalid policy/priority pair
- **THEN** manifest validation fails with `InvalidArgument` and daemon startup exits 1

#### Scenario: Hostile manifest JSON is ignored

- **WHEN** `from_json` receives a non-object or wrong-typed `main_thread`, `bg_thread`, `audit_thread`, or `lock_memory` under `JSON_NOEXCEPTION=1`
- **THEN** the destination keeps its previous values and no exception escapes

### Requirement: SM manifest carries telemetry spool settings

`SmManifest` SHALL carry `telemetry_spool_path` (empty string defaults to `<instance_dir>/telemetry-spool` at runtime) and `telemetry_spool_max_bytes` (default `16777216`, i.e. 16 MiB). Both fields SHALL participate in JSON round-trip and diagnostics; zero or negative budgets SHALL fail validation with `InvalidArgument`; hostile JSON SHALL leave existing values unchanged.

#### Scenario: Spool settings round-trip and render

- **WHEN** an `SmManifest` with a spool path and non-default budget passes through JSON, `to_string()`, and `std::format`
- **THEN** both values are preserved and the diagnostic text names the path and budget

#### Scenario: Telemetry spool defaults apply when omitted

- **WHEN** a manifest omits both spool fields
- **THEN** the parsed manifest has an empty path and a 16 MiB budget, and existing validation behavior is unchanged

#### Scenario: Invalid spool budget is rejected

- **WHEN** a manifest sets `telemetry_spool_max_bytes` to zero or a negative value
- **THEN** manifest validation fails with `InvalidArgument`

#### Scenario: Hostile spool JSON is ignored

- **WHEN** `from_json` receives wrong-typed spool fields or a non-object manifest
- **THEN** the destination keeps its previous values and no exception escapes
