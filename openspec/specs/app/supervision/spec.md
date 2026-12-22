# app/supervision Specification

## Purpose

Defines optional application-side supervision for `Application`: how the PHM checkpoint and health channels, the Execution Manager readiness channel, and the State Manager group-state reader plus trigger client are named (by convention from application identity) and constructed, and the enablement gate that keeps an unsupervised application unchanged.

## Requirements

### Requirement: Supervision is enabled by snapshot function group or environment

`Application` SHALL enable supervision when the loaded settings carry a
non-empty `supervision.function_group` or when `NEXIGEN_FUNCTION_GROUP` is
non-empty. The snapshot `function_group` SHALL take precedence over the
environment value. When both are empty, `Application` SHALL construct no
supervision handles and SHALL behave as an unsupervised runtime.

#### Scenario: Unsupervised application builds no handles

- **WHEN** `Application::create` runs with no snapshot `function_group` and no `NEXIGEN_FUNCTION_GROUP` value
- **THEN** no PHM, SM, or EM client handle is created and the application behaves exactly like an unsupervised runtime

#### Scenario: Suite-launched application enables supervision

- **WHEN** `Application::create` runs with a snapshot whose `supervision.json` carries a non-empty `function_group`, or with a non-empty `NEXIGEN_FUNCTION_GROUP`
- **THEN** supervision is enabled and the PHM, SM, and EM handles are constructed

#### Scenario: Snapshot function group wins over the environment

- **WHEN** the snapshot names Function Group `Vehicle` and `NEXIGEN_FUNCTION_GROUP` names `Diagnostics`
- **THEN** the supervision channels derive from `Vehicle`

### Requirement: Supervision channel names are derived by convention

When supervision is enabled, the checkpoint, health, readiness, group-state, and trigger service names SHALL be derived from application identity: `Nexigen/PHM/<app_id>` for checkpoint, `Nexigen/PHM/<app_id>/health` for health, `Nexigen/EM/State/<app_name>` for readiness, `Nexigen/SM/State/<function_group>` for group state, and `Nexigen/SM/TriggerIn` for trigger.

#### Scenario: Convention names are derived

- **WHEN** supervision is enabled with `app_id` `SIM_RECV`, application name `sim_receiver`, and function group `Simulation`
- **THEN** the resolved channel names are `Nexigen/PHM/SIM_RECV`, `Nexigen/PHM/SIM_RECV/health`, `Nexigen/EM/State/sim_receiver`, `Nexigen/SM/State/Simulation`, and `Nexigen/SM/TriggerIn`

### Requirement: Explicit settings override the convention

A non-empty `supervision` settings field SHALL replace the corresponding derived channel name; an empty field SHALL fall back to the convention, and a channel whose name is neither derived nor overridden SHALL be left disabled.

#### Scenario: Override wins over the convention

- **WHEN** `supervision.checkpoint_service` is set to `Nexigen/PHM/Simulation/vector_receiver` while `app_id` is `SIM_RECV`
- **THEN** the checkpoint channel is opened on `Nexigen/PHM/Simulation/vector_receiver`, not `Nexigen/PHM/SIM_RECV`

#### Scenario: Empty field uses the convention

- **WHEN** every `supervision` override field is empty
- **THEN** every channel resolves to its derived name

### Requirement: Supervision handles are constructed once and fail-fast

When supervision is enabled, `Application::create` SHALL open the checkpoint and health channels, the readiness reporter, and the group-state reader plus trigger client on the application node exactly once; a failure to open any required channel SHALL fail `create` with an `ApplicationCreateError` carrying the original `com::Error` and roll back the components created so far.

#### Scenario: All handles open on success

- **WHEN** supervision is enabled and every channel opens
- **THEN** `create` succeeds and the reporting methods operate on the opened handles

#### Scenario: A channel failure fails create

- **WHEN** the checkpoint channel cannot be opened
- **THEN** `create` returns an `ApplicationCreateError` carrying the transport error and rolls back the node and telemetry components

### Requirement: Application exposes supervision reporting

`Application` SHALL expose `report_checkpoint(id)`, `report_health(state)`, `report_ready()`, `group_state()`, and `trigger(target, requester)` when supervision is enabled; each SHALL forward to the underlying PHM/SM/EM handle and report its transport status.

#### Scenario: Checkpoint and health are reported

- **WHEN** the application calls `report_checkpoint(2)` and `report_health(HealthState::Warning)` from its tick
- **THEN** the checkpoint and health notifications are delivered on the derived channels

#### Scenario: Readiness is reported once

- **WHEN** the application calls `report_ready()` after its own initialization and pinning
- **THEN** the readiness notification is delivered on `Nexigen/EM/State/<app_name>`

#### Scenario: Group state is read without blocking

- **WHEN** the application calls `group_state()` and the State Manager has published the group
- **THEN** the current group state is returned without polling or blocking

#### Scenario: Trigger requests a state change

- **WHEN** the application calls `trigger("Running", requester)`
- **THEN** a trigger request is sent on `Nexigen/SM/TriggerIn` and the response is returned

### Requirement: Supervision construction is cold path only

Channel-name derivation, override resolution, and handle construction SHALL execute inside `Application::create` before the run loop starts, and SHALL NOT run on the tick or subscription path. The reporting methods SHALL perform no allocation on the hot path.

#### Scenario: Tick path stays allocation-free

- **WHEN** an application reports checkpoints and reads group state from its tick
- **THEN** no name derivation, string building, or allocation occurs on the tick path
