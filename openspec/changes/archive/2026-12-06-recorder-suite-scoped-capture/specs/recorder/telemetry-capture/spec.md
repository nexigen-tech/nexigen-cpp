# Spec Delta

## ADDED Requirements

### Requirement: Suite-scoped capture

The collector SHALL accept an optional `run_id`. When `run_id` is set, the collector SHALL derive the log, metric, trace, and event service names from it under the `Nexigen/<run_id>/<stream>` convention and subscribe only to those services; when it is empty, the collector SHALL fall back to the configured default service names. A record SHALL be accepted only from a subscribed service, so one session holds exactly one run's timeline.

#### Scenario: run_id selects the run's services

- **WHEN** the collector is configured with `run_id` `run-42` and log capture enabled
- **THEN** it subscribes to `Nexigen/run-42/Log` and records log frames from it, not from the default `Nexigen/Log/nexigen`

#### Scenario: empty run_id keeps the defaults

- **WHEN** the collector is configured without a `run_id`
- **THEN** it subscribes to the configured default service names as before

#### Scenario: records come only from subscribed services

- **WHEN** two suites publish on `Nexigen/run-42/Log` and `Nexigen/run-7/Log`
- **THEN** the collector for `run-42` records only the `run-42` frames

### Requirement: Schema-carrying event capture

Every event payload type SHALL carry its schema: the producer SHALL announce the type's schema descriptor on a companion schema channel, and the collector SHALL embed it as a `SchemaDeclare` and declare a channel referencing that schema before the first record of the type. Every dataset SHALL therefore be schema-decodable, and the collector SHALL NOT record an opaque dataset for a type whose schema it has embedded. The collector needs no compile-time knowledge of the payload types.

#### Scenario: schema arrives before the first record

- **WHEN** an application publishes a `CanFrame` event and announces its schema
- **THEN** the session embeds the `CanFrame` schema and declares a channel referencing it before any `CanFrame` record

#### Scenario: every dataset is schema-decodable

- **WHEN** a session captures events of several announced types (`CameraFrame`, `CanFrame`, `Diagnostics`)
- **THEN** each type's dataset references an embedded schema and no dataset is opaque

#### Scenario: payloads decode into fields

- **WHEN** `nexigen-export` extracts a `CanFrame` dataset whose schema is embedded
- **THEN** the records decode into the schema's fields without the producer SDK
