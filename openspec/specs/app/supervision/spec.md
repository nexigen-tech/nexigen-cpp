# app/supervision Specification

## Purpose

Defines optional application-side supervision for `Application`: how the PHM checkpoint and health channels, the Execution Manager readiness channel, and the State Manager group-state reader plus trigger client are named (by convention from application identity) and constructed, and the enablement gate that keeps an unsupervised application unchanged. The additively layered `ValidatedSupervisionSettings` overload of `resolve_supervision_channels` preserves raw semantics, and `Application`/`ApplicationSupervision` consume validated supervision settings at startup (ADR 0119).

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

With a suite run id, supervision SHALL derive names through `com::RunScope`, `Nexigen/<run_id>/PHM/<app_id>` checkpoint, `Nexigen/<run_id>/PHM/<app_id>/health` health, `Nexigen/<run_id>/EM/State/<app_name>` readiness, `Nexigen/<run_id>/SM/Status` group state, and `Nexigen/<run_id>/SM/TriggerIn` trigger. Standalone supervision without a run id keeps explicit or unscoped names only for standalone mode.

#### Scenario: Convention names are derived

- **WHEN** supervision is enabled with `run_id` `run-42`, `app_id` `SIM_RECV`, application name `sim_receiver`, and function group `Simulation`
- **THEN** the resolved channel names are `Nexigen/run-42/PHM/SIM_RECV`, `Nexigen/run-42/PHM/SIM_RECV/health`, `Nexigen/run-42/EM/State/sim_receiver`, `Nexigen/run-42/SM/Status`, and `Nexigen/run-42/SM/TriggerIn`

#### Scenario: Group state uses the run-scoped status channel

- **WHEN** supervision resolves the group-state channel for `run-42`
- **THEN** it targets `Nexigen/run-42/SM/Status` and not `Nexigen/SM/State/Simulation`

#### Scenario: Standalone supervision without run id keeps explicit names

- **WHEN** supervision is enabled without a suite run id and configured with explicit unscoped names
- **THEN** those explicit names are preserved for standalone mode

### Requirement: Explicit settings override the convention

A non-empty `supervision` field (including claim channel and wake event) SHALL replace the derived name only inside the active run scope (`Nexigen/<run_id>/...`); an out-of-scope override in suite mode SHALL fail resolution with `InvalidArgument`. Empty fields SHALL use the convention, and a channel neither derived nor overridden SHALL stay disabled. Without a run id, explicit unscoped overrides remain allowed for standalone mode.

#### Scenario: Override wins over the convention

- **WHEN** `supervision.checkpoint_service` is set to `Nexigen/run-42/PHM/Simulation/vector_receiver` while `run_id` is `run-42` and `app_id` is `SIM_RECV`
- **THEN** the checkpoint channel is opened on `Nexigen/run-42/PHM/Simulation/vector_receiver`, not `Nexigen/run-42/PHM/SIM_RECV`

#### Scenario: Out-of-scope override is rejected in suite mode

- **WHEN** `supervision.checkpoint_service` or a claim override is set to `Nexigen/PHM/SIM_RECV` or `Nexigen/run-7/PHM/SIM_RECV` while `run_id` is `run-42`
- **THEN** resolution fails with `InvalidArgument` and no supervision channel is opened

#### Scenario: Empty field uses the convention

- **WHEN** every `supervision` override field is empty
- **THEN** every channel resolves to its derived run-scoped name

#### Scenario: Standalone explicit override remains accepted

- **WHEN** no suite run id is active and `supervision.trigger_service` is `Nexigen/SM/TriggerIn`
- **THEN** the explicit standalone name is accepted unchanged

### Requirement: Supervision handles are constructed once and fail-fast

When supervision is enabled, `Application::create` SHALL open the checkpoint and health channels, the readiness reporter, and the group-state reader plus trigger client on the application node exactly once; a failure to open any required channel SHALL fail `create` with an `ApplicationCreateError` carrying the original `com::Error` and roll back the components created so far.

#### Scenario: All handles open on success

- **WHEN** supervision is enabled and every channel opens
- **THEN** `create` succeeds and the reporting methods operate on the opened handles

#### Scenario: A channel failure fails create

- **WHEN** the checkpoint channel cannot be opened
- **THEN** `create` returns an `ApplicationCreateError` carrying the transport error and rolls back the node and telemetry components

### Requirement: Application exposes supervision reporting

`Application` SHALL expose `report_checkpoint(id)`, `report_health(state)`, `report_ready()`, `group_state()`, and `trigger(target, requester)` when supervision is enabled; each SHALL forward to the underlying PHM/SM/EM handle and report its transport status. In suite mode readiness uses `Nexigen/<run_id>/EM/State/<app_name>`, group state reads `Nexigen/<run_id>/SM/Status`, and triggers use `Nexigen/<run_id>/SM/TriggerIn`.

#### Scenario: Checkpoint and health are reported

- **WHEN** the application calls `report_checkpoint(2)` and `report_health(HealthState::Warning)` from its tick
- **THEN** the checkpoint and health notifications are delivered on `Nexigen/<run_id>/PHM/<app_id>` and `Nexigen/<run_id>/PHM/<app_id>/health`

#### Scenario: Readiness is reported once

- **WHEN** the application calls `report_ready()` after its own initialization and pinning
- **THEN** the readiness notification is delivered on `Nexigen/<run_id>/EM/State/<app_name>`

#### Scenario: Group state is read without blocking

- **WHEN** the application calls `group_state()` and the State Manager has published the group
- **THEN** the current group state is returned from `Nexigen/<run_id>/SM/Status` without polling or blocking

#### Scenario: Trigger requests a state change

- **WHEN** the application calls `trigger("Running", requester)`
- **THEN** a trigger request is sent on `Nexigen/<run_id>/SM/TriggerIn` and the response is returned

### Requirement: Supervision construction is cold path only

Channel-name derivation, override resolution, and handle construction SHALL execute inside `Application::create` before the run loop starts, and SHALL NOT run on the tick or subscription path. The reporting methods SHALL perform no allocation on the hot path.

#### Scenario: Tick path stays allocation-free

- **WHEN** an application reports checkpoints and reads group state from its tick
- **THEN** no name derivation, string building, or allocation occurs on the tick path

### Requirement: SupervisionChannels exposes run-scoped conversion set

`app::SupervisionChannels` SHALL provide a cold-path member and free `to_string()`, a `std::formatter<SupervisionChannels>` specialization, and non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`. The JSON document SHALL preserve the run scope and every resolved service name; hostile or wrong-typed JSON SHALL leave the destination unchanged.

#### Scenario: Diagnostics and formatter agree

- **WHEN** `to_string()`, the free `to_string`, and `std::format("{}", channels)` are applied to a populated `SupervisionChannels`
- **THEN** the text names the run scope and resolved services and the formatter output equals the member output

#### Scenario: Supervision channels round-trip through JSON

- **WHEN** a populated `SupervisionChannels` with a run scope passes through `to_json` then `from_json`
- **THEN** every enabled flag, run scope, interval, and service name equals the original

#### Scenario: Hostile supervision JSON is ignored

- **WHEN** `from_json` receives an array or wrong-typed fields without exceptions
- **THEN** the destination keeps its previous values and no exception escapes
