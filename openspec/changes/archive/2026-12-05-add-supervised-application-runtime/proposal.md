# Proposal

## Why

A nexigen application that participates in platform supervision (PHM checkpoints/health, State Management group state, Execution Management readiness) today hand-wires `com::Node`, `phm::SupervisedEntity`, `exec::ApplicationStateReporter`, and every service name in each `main` (see `examples/app/ex_app_phm_heartbeat.cpp` and `examples/integration/simulation_suite/sim_common.hpp`), while telemetry + time are already unified in `Infrastructure`. Application startup is spread across three layers with duplicated boilerplate. We unify it into a single `Application` runtime with an optional supervision block, keeping the telemetry + time kernel as a reusable `TelemetryCore`.

## What Changes

- Rename `nexigen::app::Infrastructure` → `nexigen::app::TelemetryCore` (the telemetry + time + signal kernel; the policy contract and factory rename alongside it, `InfrastructurePolicy` → `TelemetryCorePolicy`, `make_infrastructure` → `make_telemetry_core`). **BREAKING** for direct users.
- Rename `nexigen::app::App` → `nexigen::app::Application`; `Application` absorbs the `App` facade and adds optional supervision. **BREAKING**.
- Add a cyclic entry `Application::run(tick)` next to the existing subscription-driven `run()`.
- Add `app::SupervisionSettings` and a `supervision` member on `app::Settings`; add `supervision.json` (the fifth fixed settings file) to `AppSettingsPaths` and the loader.
- When supervision is enabled, `Application::create` opens the PHM, SM, and EM client handles on the already-created `com::Node` and exposes `report_checkpoint`, `report_health`, `report_ready`, `group_state`, and `trigger`.
- Derive supervision channel names by convention from `app_id` / `function_group` / `app_name` (`Nexigen/PHM/<app_id>`, `Nexigen/PHM/<app_id>/health`, `Nexigen/SM/State/<group>`, `Nexigen/EM/State/<app_name>`); non-empty `supervision` settings fields override the convention.
- Supervision enablement gate: presence of `NEXIGEN_FUNCTION_GROUP` in the environment (set by the Execution Manager from the suite manifest).
- Unify the tracer-capacity defaults: `TelemetryCore` uses one `TracerCapacity`/`TracerThreads` default (`256`/`8`, the value already exercised by `App` and the examples), and `Application` no longer hard-codes `<256, 8>`.

## Capabilities

### New Capabilities

- `app/supervision`: optional application-side supervision for `Application` — convention-derived channel names with explicit override, PHM/SM/EM handle construction, and the supervision enablement gate.

### Modified Capabilities

- `app/runtime`: `App<Policy>` becomes `Application<Policy>` (absorbs the facade, gains optional supervision and the cyclic `run(tick)`).
- `app/application`: `Infrastructure` → `TelemetryCore` rename (requirement text re-references the type and the `TelemetryCorePolicy` contract).
- `app/settings`: `Settings` gains the `supervision` member; `AppSettingsPaths` and the loader gain `supervision.json`.

## Impact

- **Code**: `include/nexigen/app/{infrastructure,app}.hpp` (rename + extend), new `include/nexigen/app/supervision_settings.hpp`, `src/app/` (settings loader), `app_settings*`, `command_line` (fifth path), plus the CAN tools (`tools/nexigen-can*`), `include/nexigen/hw/can/com/can_client.hpp`, tests, and examples that reference `App` / `Infrastructure`.
- **API**: **BREAKING** type renames `Infrastructure`→`TelemetryCore`, `App`→`Application`; additive supervision surface on `Application`.
- **Dependencies**: `Application` gains `nexigen::phm` (`SupervisedEntity`), `nexigen::sm` (`TriggerRequest`/`TriggerResponse`), and `nexigen::exec` (`ApplicationStateReporter`) dependencies, all already COM-gated.
- **Systems**: the suite pipeline emits `supervision.json` only for non-convention overrides; the convention requires the PHM manifest `service_name` to follow `Nexigen/PHM/<app_id>` (daemon-side derivation is deferred — see future work in `design.md`).
- **Performance / latency / memory**: cold-path only. No steady-state hot-path change — the tick and subscription loops are untouched, and the supervision methods (`report_checkpoint`, `report_health`, `group_state`) reuse the existing non-blocking transport writes/reads. Channel-name derivation and supervision handle construction happen once inside `create()`; steady state retains the existing zero-allocation and lock-free guarantees.
