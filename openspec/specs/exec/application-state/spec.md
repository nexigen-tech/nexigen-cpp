# exec/application-state Specification

## Purpose

Defines the client API applications use to report their readiness to the Execution Manager over the iceoryx2 event pattern, so dependency-ordered startup can gate on the `Running` state instead of file polling.

## Requirements

### Requirement: Report application state

`ApplicationStateReporter` (`<nexigen/sm/application_state_reporter.hpp>`) SHALL publish typed `ApplicationLifecycleEvent`s on `Nexigen/<run_id>/EM/State/<app_name>` (standalone: `Nexigen/EM/State/<app_name>`): `Running` for `AppState::Running`, else `Failed` with `ready` detail, sequence, and `CLOCK_MONOTONIC_RAW` time. EM SHALL drain subscribers and treat `Running` as readiness; no event-notifier path exists. `application_state_service` SHALL live in `<nexigen/contracts/app_state.hpp>`.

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

### Requirement: Application state diagnostics

The reporting client SHALL provide a cold-path `to_string()` member plus free helper and a `std::formatter` specialization naming the application and its last reported state.

#### Scenario: Reporter renders its state

- **WHEN** `to_string()` and `std::format("{}", reporter)` are evaluated
- **THEN** the text names the application and the state, and the formatter output equals the member output

### Requirement: Application state reporter JSON contract

`ApplicationStateReporter` SHALL provide non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1` alongside its existing `to_string` and `std::formatter`. JSON SHALL round-trip the application name and last reported state; hostile or wrong-typed JSON SHALL leave the destination unchanged.

#### Scenario: Reporter round-trips through JSON

- **WHEN** an `ApplicationStateReporter` with a reported state passes through `to_json` then `from_json`
- **THEN** the application name and last reported state equal the original values

#### Scenario: Hostile reporter JSON is ignored

- **WHEN** `from_json` receives an array, missing fields, or an unknown state without exceptions
- **THEN** the destination keeps its previous values and no exception escapes
