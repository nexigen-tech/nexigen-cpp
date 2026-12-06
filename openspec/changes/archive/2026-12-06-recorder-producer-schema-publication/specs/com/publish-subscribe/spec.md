# Spec Delta

## ADDED Requirements

### Requirement: Per-suite service naming

Producers and daemons SHALL derive their telemetry service names from the run identity: when `NEXIGEN_RUN_ID` is set, the log, metric, trace, event, and schema services SHALL be named `Nexigen/<run_id>/<stream>`; when it is unset, the current default names SHALL apply. The recorder's run-scoped subscription therefore observes the suite's data.

#### Scenario: a run-scoped producer publishes on its run's service

- **WHEN** an application of `run-42` publishes a log frame with `NEXIGEN_RUN_ID=run-42`
- **THEN** the frame is published on `Nexigen/run-42/Log`, not on `Nexigen/Log/nexigen`

#### Scenario: an unscoped producer keeps the default name

- **WHEN** an application publishes without a `NEXIGEN_RUN_ID`
- **THEN** it publishes on the configured default service name as before

### Requirement: Producers publish their payload schema

An event producer SHALL publish its payload type's schema through `com::SchemaPublisher` on the companion schema channel, re-announcing on an interval, so the recorder embeds the schema and the dataset is schema-decodable.

#### Scenario: a producer announces its schema

- **WHEN** a `CanMessageBatch` producer starts
- **THEN** it publishes the `CanMessageBatch` schema on `Nexigen/<run_id>/Schema` and re-announces it on an interval

#### Scenario: the recorder captures the announced schema

- **WHEN** the run's recorder is running and the producer announces its schema
- **THEN** the session embeds the schema and the producer's events decode into fields
