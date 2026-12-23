# Spec Delta

## ADDED Requirements

### Requirement: Recorder status channels have no global fallback

In suite mode `nexigen-recd` SHALL publish `RecorderStatus` and `RecorderStatusEvent` only on `Nexigen/<run_id>/RecorderStatus` and `Nexigen/<run_id>/RecorderStatusEvent`; it SHALL NOT open, probe, or fall back to `Nexigen/RecorderStatus` or `Nexigen/RecorderStatusEvent`. Suite consumers SHALL subscribe only to the run-scoped pair. Standalone operation without a suite run id may use explicitly configured status service names.

#### Scenario: Suite recorder status is published only under the run prefix

- **WHEN** `nexigen-recd` runs in a `run-42` suite and publishes its heartbeat
- **THEN** status samples appear on `Nexigen/run-42/RecorderStatus` and wakes on `Nexigen/run-42/RecorderStatusEvent`

#### Scenario: Legacy recorder status services are never created

- **WHEN** `nexigen-recd` runs in a `run-42` suite
- **THEN** it creates and publishes on no `Nexigen/RecorderStatus` or `Nexigen/RecorderStatusEvent` service

#### Scenario: Suite consumers ignore legacy status

- **WHEN** only `Nexigen/RecorderStatus` carries a heartbeat while a suite runs with `run_id` `run-42`
- **THEN** suite consumers do not treat the recorder as ready and keep their spool/replay behavior until the scoped heartbeat appears

## MODIFIED Requirements

### Requirement: Collector configuration serialization

The collector's configuration type SHALL provide a cold-path `to_string()`, a `std::formatter` specialization, and non-throwing ADL `to_json`/`from_json` under `JSON_NOEXCEPTION=1`, including its run scope and service names. Hostile or absent JSON fields SHALL leave the destination unchanged.

#### Scenario: Configuration round-trips

- **WHEN** a configuration is rendered to JSON and parsed back
- **THEN** every consumed field, including `run_id` and service names, holds its original value

#### Scenario: Hostile JSON is non-throwing

- **WHEN** a field has the wrong type or a stream flag is not a boolean
- **THEN** parsing leaves that field unchanged and does not throw

### Requirement: Suite-scoped capture

In suite mode the collector SHALL require a non-empty valid `run_id`. With a run id it SHALL derive log, metric, trace, event, schema, and video services under `Nexigen/<run_id>/...` (including companion `...Event` services) and subscribe only to them, with no fallback on empty or invalid run id. Without a suite run id, a standalone collector MAY use explicit unscoped services. Records SHALL be accepted only from subscribed services, so one session holds one run's timeline.

#### Scenario: run_id selects the run's services

- **WHEN** the collector is configured with `run_id` `run-42` and log capture enabled
- **THEN** it subscribes to `Nexigen/run-42/Log` and records log frames from it, not from the default `Nexigen/Log/nexigen`

#### Scenario: empty run_id in suite mode is rejected

- **WHEN** a suite-launched recorder has an empty or unsafe `run_id`
- **THEN** startup fails without creating a session and without falling back to configured unscoped service names

#### Scenario: empty run_id keeps the defaults

- **WHEN** a standalone collector without a suite run id is configured with default service names
- **THEN** it subscribes to those configured default names as before

#### Scenario: Standalone explicit service names are accepted

- **WHEN** a standalone collector without a suite run id or `NEXIGEN_RUN_ID` configures explicit service names
- **THEN** startup accepts those names unchanged

#### Scenario: records come only from subscribed services

- **WHEN** two suites publish on `Nexigen/run-42/Log` and `Nexigen/run-7/Log`
- **THEN** the collector for `run-42` records only the `run-42` frames

#### Scenario: schema and companion event services are run-scoped

- **WHEN** event capture and video discovery are enabled for `run-42`
- **THEN** the recorder uses `Nexigen/run-42/Events`, `Nexigen/run-42/Schema`, and `Nexigen/run-42/LogEvent`, `Nexigen/run-42/MetricsEvent`, `Nexigen/run-42/TracingEvent` wake services
