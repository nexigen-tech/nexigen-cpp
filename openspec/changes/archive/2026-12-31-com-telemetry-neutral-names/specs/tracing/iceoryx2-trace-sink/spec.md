# Spec Delta

## MODIFIED Requirements

### Requirement: Sink publishes each span zero-copy from the worker

`ComTraceSink` SHALL satisfy `concepts::TraceSink`. On every `on_span` it SHALL convert the record to a `SpanFrame`, fill the publisher identity and timestamps, loan a shared-memory slot, write the frame in place, and send — allocating nothing and touching no producer thread. `flush()` SHALL report success because a sent frame is already durable in shared memory.

#### Scenario: Span round-trips end to end

- **WHEN** a sink and a subscriber are connected to the same service and one span is delivered to `on_span`
- **THEN** the subscriber receives one frame with the same identifiers, timestamps, name, attributes, application code, and process id

#### Scenario: Publication is allocation-free after start

- **WHEN** an armed allocation counter observes the sink while spans are delivered after `start()`
- **THEN** zero heap allocations occur

#### Scenario: Flush does not discard accepted spans

- **WHEN** `flush()` is called after accepted spans were sent
- **THEN** it returns success and every sent frame is still receivable

### Requirement: Sink configuration and diagnostics

`ValidatedComTraceSinkConfig` SHALL carry service name, non-empty application code at most 16 bytes, and subscriber depth. It SHALL reject empty service names, names over 250 bytes (so `<service>Event` fits 255), and empty, oversized or malformed application codes before creating ports. Config and sink SHALL provide cold-path `to_string`, `std::formatter` and non-throwing JSON; the sink serializes state only. Missing/wrongly typed fields keep prior values.

#### Scenario: Invalid configuration is rejected

- **WHEN** the service name is empty or longer than 250 bytes, or the application code is empty, malformed, or longer than 16 bytes
- **THEN** validation fails before any publisher or subscriber port is created

#### Scenario: Companion event name fits the transport

- **WHEN** the service name is 250 bytes
- **THEN** the combined `<service>Event` name fits the transport limit; a 251-byte service name is rejected before startup

#### Scenario: Configuration round-trips through JSON

- **WHEN** a valid configuration is serialized and parsed back
- **THEN** every field equals the original value

#### Scenario: Missing fields keep their prior value

- **WHEN** a configuration holding non-default values is parsed from a valid JSON object that omits some fields
- **THEN** the omitted fields keep their prior values and the present fields are updated

#### Scenario: Sink diagnostics round-trip and format

- **WHEN** the sink's `to_string`, `to_json`, and `std::format("{}", sink)` are evaluated
- **THEN** the text and JSON name the service, application code, published, dropped, and hash-cache counters, the formatter matches `to_string`, and no `from_json` exists for the live sink

### Requirement: Trace transport is optional

The core tracing library SHALL remain usable without COM. The sink and its wire type SHALL be available only in the communication-enabled build, and enabling them SHALL NOT change the recorded span layout or add work to span recording.

#### Scenario: Core-only build has no iceoryx2 dependency

- **WHEN** the project is configured with the communication module disabled
- **THEN** the tracing library and its in-process sinks build without COM and without the transport headers

#### Scenario: Recording hot path is unchanged

- **WHEN** the sink is enabled and spans are recorded on producer threads
- **THEN** span recording performs no conversion, hashing, or transport work on those threads

### Requirement: Span publication wakes waiting collectors

`ComTraceSink` SHALL create a companion `<service_name>Event` notifier in `start()` and emit a
best-effort notification after each successfully published frame. A notification failure SHALL NOT
fail `on_event` or change its drop accounting. `stop()` SHALL release the notifier with the
publisher.

#### Scenario: Collector wakes on a span

- **WHEN** a sink publishes a span and a collector listens on `<service_name>Event`
- **THEN** the collector is notified after the frame is sent

#### Scenario: Notification failure is non-fatal

- **WHEN** the notifier reports an error
- **THEN** `on_event` still returns success and the publication counters are unchanged

#### Scenario: Stop releases the companion service

- **WHEN** `stop()` runs
- **THEN** the notifier and publisher are released and `on_event` returns `NotInitialized`

### Requirement: Default trace service name matches the recorder contract

A default-built `ValidatedComTraceSinkConfig` SHALL derive its service name from `NEXIGEN_RUN_ID`: `Nexigen/<run_id>/Tracing` when set, otherwise the unscoped default `Nexigen/Tracing/nexigen`. An explicit service name SHALL override the default without changing the app id or subscriber buffer depth; in suite mode an explicit name outside `Nexigen/<run_id>/...` SHALL fail validation or initialization with `InvalidArgument`. Without a run id, explicit unscoped names remain allowed.

#### Scenario: Run-scoped default service name

- **WHEN** `NEXIGEN_RUN_ID=run-1` and a `ValidatedComTraceSinkConfig` is default-built
- **THEN** its `service_name` is `Nexigen/run-1/Tracing`

#### Scenario: Unscoped default service name

- **WHEN** `NEXIGEN_RUN_ID` is unset and a `ValidatedComTraceSinkConfig` is default-built
- **THEN** its `service_name` is `Nexigen/Tracing/nexigen`

#### Scenario: Explicit service name overrides the default

- **WHEN** no suite run id is active and a configured `ValidatedComTraceSinkConfig` carries `service_name=Nexigen/custom/Tracing`
- **THEN** the configured value is preserved and the default derivation is not applied

#### Scenario: Scoped explicit trace service name is accepted

- **WHEN** `NEXIGEN_RUN_ID=run-42` and a configured `ValidatedComTraceSinkConfig` carries `service_name=Nexigen/run-42/Tracing`
- **THEN** the configured value is preserved and initialization succeeds

#### Scenario: Out-of-scope trace service name is rejected

- **WHEN** `NEXIGEN_RUN_ID=run-42` and a configured `ValidatedComTraceSinkConfig` carries `service_name=Nexigen/custom/Tracing` or `Nexigen/run-7/Tracing`
- **THEN** validation or initialization fails with `InvalidArgument` and no trace transport is opened
