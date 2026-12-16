# Spec Delta

## MODIFIED Requirements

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
