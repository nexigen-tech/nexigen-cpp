# Spec Delta

## ADDED Requirements

### Requirement: Collector reports readiness after session initialization

The collector SHALL accept an application name from `--app-name` or
`NEXIGEN_APP_NAME` and, when a name is supplied, report `Running` readiness to
the Execution Manager only after the recorder session is created, every enabled
stream subscription is open, and the wait set is ready. Before that report the
process SHALL remain in the starting state. A session, subscription, or wait-set
initialization failure SHALL exit non-zero without reporting readiness.

#### Scenario: Readiness follows complete initialization

- **WHEN** the collector starts with `--app-name recd` and initializes the session, enabled stream subscriptions, and wait set successfully
- **THEN** it reports `Running` for `recd` to the EM after initialization completes

#### Scenario: Readiness is not reported before streams are ready

- **WHEN** the collector is still creating the session or opening a configured stream
- **THEN** no readiness report is sent and the EM keeps the process in `Starting`

#### Scenario: Initialization failure does not report readiness

- **WHEN** the collector cannot create the session or open a required stream
- **THEN** it exits non-zero without sending a readiness report

#### Scenario: Missing application name disables reporting

- **WHEN** neither `--app-name` nor `NEXIGEN_APP_NAME` is supplied
- **THEN** the collector starts without sending a readiness report
