# Spec Delta

## ADDED Requirements

### Requirement: Default metric service name matches the recorder contract

A default-constructed `Iceoryx2MetricSinkConfig` SHALL derive its service name
from `NEXIGEN_RUN_ID`: `Nexigen/<run_id>/Metrics` when the variable is set and
non-empty, otherwise the unscoped recorder default `Nexigen/Metrics/nexigen`.
An explicit service name SHALL override the default without changing the
application identifier or subscriber buffer depth.

#### Scenario: Run-scoped default service name

- **WHEN** `NEXIGEN_RUN_ID=run-1` and an `Iceoryx2MetricSinkConfig` is default-constructed
- **THEN** its `service_name` is `Nexigen/run-1/Metrics`

#### Scenario: Unscoped default service name

- **WHEN** `NEXIGEN_RUN_ID` is unset and an `Iceoryx2MetricSinkConfig` is default-constructed
- **THEN** its `service_name` is `Nexigen/Metrics/nexigen`

#### Scenario: Explicit service name overrides the default

- **WHEN** a configured `Iceoryx2MetricSinkConfig` carries `service_name=Nexigen/custom/Metrics`
- **THEN** the configured value is preserved and the default derivation is not applied
