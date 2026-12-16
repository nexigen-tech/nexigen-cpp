# exec/application-state Specification

## Purpose

Defines the client API applications use to report their readiness to the Execution Manager over the iceoryx2 event pattern, so dependency-ordered startup can gate on the `Running` state instead of file polling.

## Requirements

### Requirement: Report application state

`nexigen::sm::ApplicationStateReporter` (header
`<nexigen/sm/application_state_reporter.hpp>`) SHALL provide the client API applications
call after internal initialization and thread pinning to report
`ReportApplicationState(ApplicationState::Running)`; the notification SHALL reach the EM
through the iceoryx2 event pattern, and until it arrives the EM SHALL treat the application
as still starting. The pure service-name helper
`nexigen::contracts::application_state_service(std::string_view)` SHALL live in
`<nexigen/contracts/app_state.hpp>`.

#### Scenario: Application reports running

- **WHEN** an application finishes initialization and reports `Running`
- **THEN** the EM's listener receives the notification promptly without polling

#### Scenario: Unreported application stays starting

- **WHEN** an application has not reported any state
- **THEN** the EM keeps it in the starting state and dependency gating does not release its dependents

#### Scenario: Reporter is reachable from COM-gated consumers

- **WHEN** `app`, `sm`, the `exec` state client, CAN/PHM/tracing tools or COM-gated tests include `<nexigen/sm/application_state_reporter.hpp>` and use `nexigen::sm::ApplicationStateReporter`
- **THEN** they compile and link through the COM-gated `nexigen_sm` target, while `nexigen_contracts` remains independent of `com`

### Requirement: Application state diagnostics

The reporting client SHALL provide a cold-path `to_string()` member plus free helper and a `std::formatter` specialization naming the application and its last reported state.

#### Scenario: Reporter renders its state

- **WHEN** `to_string()` and `std::format("{}", reporter)` are evaluated
- **THEN** the text names the application and the state, and the formatter output equals the member output
