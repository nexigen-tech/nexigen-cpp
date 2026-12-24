# Spec Delta

## MODIFIED Requirements

### Requirement: Report application state

`nexigen::sm::ApplicationStateReporter` (`<nexigen/sm/application_state_reporter.hpp>`)
SHALL let applications report readiness after initialization and pinning on
run-scoped `Nexigen/<run_id>/EM/State/<app_name>` (standalone mode without a
run scope keeps `Nexigen/EM/State/<app_name>`) by publishing a typed
`com::Publisher<nexigen::contracts::ApplicationLifecycleEvent>` sample through
pub/sub. A `contracts::AppState::Running` report SHALL publish phase `Running`;
any other reported state SHALL publish phase `Failed` with the bounded detail
`ready`. Each publication SHALL advance a monotonic sequence and stamp
`CLOCK_MONOTONIC_RAW`. The EM's readiness consumers SHALL drain typed
`com::Subscriber<nexigen::contracts::ApplicationLifecycleEvent>` samples from
that service and treat a `Running` sample as readiness; until it arrives the EM
treats the application as starting. There is no separate numeric event-notifier
readiness path. Pure helper `nexigen::contracts::application_state_service(run_id,
app_name)` SHALL live in `<nexigen/contracts/app_state.hpp>`.

#### Scenario: Application reports running

- **WHEN** an application finishes initialization and reports `Running` for `run-42`
- **THEN** the EM drains a typed `ApplicationLifecycleEvent` with phase `Running` from its subscriber on `Nexigen/run-42/EM/State/<app_name>` on its next readiness poll and releases dependency gating

#### Scenario: Unreported application stays starting

- **WHEN** an application has not reported any state
- **THEN** the EM keeps it in the starting state and dependency gating does not release its dependents

#### Scenario: Reporter is reachable from COM-gated consumers

- **WHEN** `app`, `sm`, the `exec` state client, CAN/PHM/tracing tools or COM-gated tests include `<nexigen/sm/application_state_reporter.hpp>` and use `nexigen::sm::ApplicationStateReporter`
- **THEN** they compile and link through the COM-gated `nexigen_sm` target, while `nexigen_contracts` remains independent of `com`

#### Scenario: Legacy readiness channel is not opened in suite mode

- **WHEN** an application launched by a `run-42` suite reports readiness
- **THEN** only `Nexigen/run-42/EM/State/<app_name>` is used, not `Nexigen/EM/State/<app_name>`
