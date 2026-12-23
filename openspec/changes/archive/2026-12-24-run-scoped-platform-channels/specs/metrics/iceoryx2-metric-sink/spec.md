# Spec Delta

## MODIFIED Requirements

### Requirement: Default metric service name matches the recorder contract

A default-constructed `Iceoryx2MetricSinkConfig` SHALL derive its service name from `NEXIGEN_RUN_ID`: `Nexigen/<run_id>/Metrics` when set, otherwise the unscoped default `Nexigen/Metrics/nexigen`. An explicit service name SHALL override the default without changing the app id or subscriber buffer depth; in suite mode an explicit name outside `Nexigen/<run_id>/...` SHALL fail validation or initialization with `InvalidArgument`. Without a run id, explicit unscoped names remain allowed.

#### Scenario: Run-scoped default service name

- **WHEN** `NEXIGEN_RUN_ID=run-1` and an `Iceoryx2MetricSinkConfig` is default-constructed
- **THEN** its `service_name` is `Nexigen/run-1/Metrics`

#### Scenario: Unscoped default service name

- **WHEN** `NEXIGEN_RUN_ID` is unset and an `Iceoryx2MetricSinkConfig` is default-constructed
- **THEN** its `service_name` is `Nexigen/Metrics/nexigen`

#### Scenario: Explicit service name overrides the default

- **WHEN** no suite run id is active and a configured `Iceoryx2MetricSinkConfig` carries `service_name=Nexigen/custom/Metrics`
- **THEN** the configured value is preserved and the default derivation is not applied

#### Scenario: Scoped explicit metric service name is accepted

- **WHEN** `NEXIGEN_RUN_ID=run-42` and a configured `Iceoryx2MetricSinkConfig` carries `service_name=Nexigen/run-42/Metrics`
- **THEN** the configured value is preserved and initialization succeeds

#### Scenario: Out-of-scope metric service name is rejected

- **WHEN** `NEXIGEN_RUN_ID=run-42` and a configured `Iceoryx2MetricSinkConfig` carries `service_name=Nexigen/custom/Metrics` or `Nexigen/run-7/Metrics`
- **THEN** validation or initialization fails with `InvalidArgument` and no metric transport is opened
