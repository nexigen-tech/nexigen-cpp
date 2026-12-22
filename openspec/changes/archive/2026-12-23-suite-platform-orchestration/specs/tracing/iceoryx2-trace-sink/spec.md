# Spec Delta

## ADDED Requirements

### Requirement: Default trace service name matches the recorder contract

A default-constructed `Iceoryx2TraceSinkConfig` SHALL derive its service name
from `NEXIGEN_RUN_ID`: `Nexigen/<run_id>/Tracing` when the variable is set and
non-empty, otherwise the unscoped recorder default `Nexigen/Tracing/nexigen`.
An explicit service name SHALL override the default without changing the
application identifier or subscriber buffer depth.

#### Scenario: Run-scoped default service name

- **WHEN** `NEXIGEN_RUN_ID=run-1` and an `Iceoryx2TraceSinkConfig` is default-constructed
- **THEN** its `service_name` is `Nexigen/run-1/Tracing`

#### Scenario: Unscoped default service name

- **WHEN** `NEXIGEN_RUN_ID` is unset and an `Iceoryx2TraceSinkConfig` is default-constructed
- **THEN** its `service_name` is `Nexigen/Tracing/nexigen`

#### Scenario: Explicit service name overrides the default

- **WHEN** a configured `Iceoryx2TraceSinkConfig` carries `service_name=Nexigen/custom/Tracing`
- **THEN** the configured value is preserved and the default derivation is not applied
