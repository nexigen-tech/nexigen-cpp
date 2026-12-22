# Spec Delta

## MODIFIED Requirements

### Requirement: Daemon readiness is reported

Reporting SHALL be declared independently of `daemon`/`oneshot` termination behavior. A
reporting process SHALL report readiness (`Run`) to the Execution Manager once
initialized and SHALL stay in `Starting` until then; a non-reporting process SHALL enter
`Running` implicitly after creation. A report from a non-reporting process SHALL be
rejected as a violation. `nexigen-em`/`StateClient` enforces this; suite-supervisor
readiness is follow-up `unify-exec-suite-control-path`.

#### Scenario: Daemon reports readiness before serving

- **WHEN** a reporting `daemon` finishes its initialization and reports `Run`
- **THEN** the manager moves it from `Starting` to `Running` and considers it available for the phase

#### Scenario: Non-reporting daemon starts running

- **WHEN** a non-reporting `daemon` is created successfully
- **THEN** the manager moves it to `Running` without waiting for a report

#### Scenario: Non-reporting process report is rejected

- **WHEN** a non-reporting process calls the readiness report API
- **THEN** the manager rejects the report, logs the violation, and does not change its state

#### Scenario: Daemon terminating before readiness is a failure

- **WHEN** a reporting `daemon` terminates while still in `Starting`
- **THEN** the manager records an unexpected self-termination and runs the failure path
