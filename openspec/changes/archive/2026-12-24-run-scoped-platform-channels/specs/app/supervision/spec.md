# Spec Delta

## ADDED Requirements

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

## MODIFIED Requirements

### Requirement: Supervision channel names are derived by convention

With a suite run id, supervision SHALL derive names through `com::RunScope`: `Nexigen/<run_id>/PHM/<app_id>` checkpoint, `Nexigen/<run_id>/PHM/<app_id>/health` health, `Nexigen/<run_id>/EM/State/<app_name>` readiness, `Nexigen/<run_id>/SM/Status` group state, and `Nexigen/<run_id>/SM/TriggerIn` trigger. Standalone supervision without a run id keeps explicit or unscoped names only for standalone mode.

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
