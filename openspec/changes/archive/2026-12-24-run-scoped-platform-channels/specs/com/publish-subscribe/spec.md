# Spec Delta

## MODIFIED Requirements

### Requirement: Per-suite service naming

Suite producers and daemons SHALL derive telemetry services through `com::RunScope`: with a suite run id, log, metric, trace, event, schema, recorder status, and companion event services SHALL be named `Nexigen/<run_id>/...` with no default fallback. A suite-managed process with missing or invalid scope SHALL fail before opening services. Standalone processes without a suite run id MAY use explicit or default unscoped names. The recorder's run-scoped subscription observes only its suite's data.

#### Scenario: a run-scoped producer publishes on its run's service

- **WHEN** an application of `run-42` publishes a log frame with `NEXIGEN_RUN_ID=run-42`
- **THEN** the frame is published on `Nexigen/run-42/Log`, not on `Nexigen/Log/nexigen`

#### Scenario: an unscoped producer keeps the default name

- **WHEN** a standalone producer publishes without a `NEXIGEN_RUN_ID`
- **THEN** it publishes on the configured default service name as before

#### Scenario: a suite producer without a valid scope fails

- **WHEN** a suite-managed producer starts with an empty or malformed `NEXIGEN_RUN_ID`
- **THEN** initialization fails before any transport service is opened and no default unscoped service is used

#### Scenario: a suite producer rejects an out-of-scope override

- **WHEN** a producer in `run-42` is configured with an explicit service name `Nexigen/custom/Metrics` or `Nexigen/run-7/Metrics`
- **THEN** initialization fails with `InvalidArgument` instead of publishing outside the suite scope
