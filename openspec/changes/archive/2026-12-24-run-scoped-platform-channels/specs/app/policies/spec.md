# Spec Delta

## MODIFIED Requirements

### Requirement: Iceoryx2 policy uses recorder-compatible service names

When `sinks.iceoryx2.service_name` is absent, `Iceoryx2Policy` SHALL derive `Nexigen/<run_id>/{Log,Metrics,Tracing}` from `NEXIGEN_RUN_ID`; without a run id it SHALL use unscoped defaults `Nexigen/Log/nexigen`, `Nexigen/Metrics/nexigen`, and `Nexigen/Tracing/nexigen`. In suite mode sink names outside `Nexigen/<run_id>/...` SHALL fail initialization with `InvalidArgument`; standalone explicit names remain allowed. Legacy `nexigen/metrics/stream` and `nexigen/trace/stream` SHALL NOT be hardcoded.

#### Scenario: Run-scoped policy names match the recorder

- **WHEN** `NEXIGEN_RUN_ID=run-1` and no service name is configured in the sink sections
- **THEN** the logger, metric sink, and trace sink publish on `Nexigen/run-1/Log`, `Nexigen/run-1/Metrics`, and `Nexigen/run-1/Tracing`

#### Scenario: Unscoped policy names match the recorder defaults

- **WHEN** `NEXIGEN_RUN_ID` is unset and no service name is configured in the sink sections
- **THEN** the logger, metric sink, and trace sink publish on `Nexigen/Log/nexigen`, `Nexigen/Metrics/nexigen`, and `Nexigen/Tracing/nexigen`

#### Scenario: Explicit sink service name overrides the default

- **WHEN** no suite run id is active and a subsystem settings file sets `sinks.iceoryx2.service_name` to `Nexigen/custom/Metrics`
- **THEN** that subsystem publishes on the configured standalone service name

#### Scenario: Scoped explicit sink service name is accepted

- **WHEN** `NEXIGEN_RUN_ID=run-42` and a settings file sets `sinks.iceoryx2.service_name` to `Nexigen/run-42/Metrics`
- **THEN** the sink publishes on that run-scoped name

#### Scenario: Out-of-scope sink service name is rejected in suite mode

- **WHEN** `NEXIGEN_RUN_ID=run-42` and a settings file sets `sinks.iceoryx2.service_name` to `Nexigen/custom/Metrics` or `Nexigen/run-7/Metrics`
- **THEN** initialization fails with `InvalidArgument` and no sink transport is opened
