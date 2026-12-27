# metrics/iceoryx2-metric-sink Specification

## Purpose

Defines the client-side sink that publishes harvested metric batches to iceoryx2 as fixed frames, so a central daemon can collect and export them across processes.

## Requirements

### Requirement: MetricFrame wire type

`MetricFrame` SHALL be a fixed-size, trivially-copyable breaking wire type carrying the 16-byte application identifier, publisher PID, window timestamp, and exactly one `MetricRecord` with bounded labels and gap/validity metadata. Its pinned new layout SHALL be the sole cross-process metric frame contract; old frame layouts SHALL NOT be decoded.

#### Scenario: Frame is a fixed-size POD

- **WHEN** `sizeof(MetricFrame)`, `alignof(MetricFrame)`, and `std::is_trivially_copyable_v<MetricFrame>` are evaluated
- **THEN** the type is trivially copyable, its size and field offsets are pinned to the labels/gap layout by compile-time checks, and its alignment does not exceed the cache-line alignment of its members

#### Scenario: Frame serialization round-trip

- **WHEN** a `MetricFrame` carrying app_id, pid, timestamp, labels, validity/gap fields, and a `MetricRecord` is serialized with `to_json` and parsed back with `from_json` under `JSON_NOEXCEPTION=1`
- **THEN** all fields and the embedded record survive the round-trip unchanged

#### Scenario: Sixteen-byte identifier travels whole

- **WHEN** the publisher uses the identifier `CN_LOOP_1`
- **THEN** the frame carries all nine bytes and the daemon renders `CN_LOOP_1`

#### Scenario: Frame diagnostics contract

- **WHEN** `to_string()`, the free `to_string`, and `std::format` are applied to a `MetricFrame`
- **THEN** the member and free results are equal non-empty strings, and the formatter renders the same text

#### Scenario: Old layout is not accepted

- **WHEN** a raw payload of the previous 4488-byte `MetricFrame` layout is presented to the new decoder or sink replay
- **THEN** decoding/replay rejects it rather than reinterpreting bytes as the labels/gap layout

### Requirement: Iceoryx2 metric sink satisfies the sink concept

`Iceoryx2MetricSink` SHALL satisfy `concepts::MetricSink` by offering `on_batch(const MetricBatchSnapshot&) noexcept -> core::Status` and `flush() noexcept -> core::Status` with no virtual dispatch.

#### Scenario: Sink satisfies the concept

- **WHEN** `concepts::MetricSink<Iceoryx2MetricSink>` is evaluated
- **THEN** it is `true` in a constant expression

#### Scenario: Sink callbacks are allocation-free

- **WHEN** `on_batch` runs under an armed allocation arena
- **THEN** no `operator new`, `delete`, `malloc`, `free`, or dynamic container growth occurs

### Requirement: Batches are published as frames

On `on_batch`, `Iceoryx2MetricSink` SHALL wrap every record in the delivered batch in a `MetricFrame`, publish each frame over its iceoryx2 pub-sub service, and notify listeners at most once per delivered batch. A transport that is out of samples SHALL drop frames without blocking the harvester.

#### Scenario: Every record becomes a frame

- **WHEN** a batch of N records is delivered to the sink
- **THEN** N frames are published, each carrying the window timestamp and one record, and the app identifier and PID are stamped identically on every frame

#### Scenario: Listeners are notified once per batch

- **WHEN** a non-empty batch is delivered to the sink
- **THEN** the event notifier fires once for that batch, and a subsequent drained subscriber observes all N frames

#### Scenario: Out-of-samples does not block

- **WHEN** the pub-sub service has no free sample and `on_batch` is invoked
- **THEN** the call returns without blocking the harvester thread and without allocating

### Requirement: Sink flush is a no-op

`Iceoryx2MetricSink::flush()` SHALL return a successful `core::Status` because every published frame is already durable in shared memory at publish time.

#### Scenario: Flush succeeds

- **WHEN** `flush()` is called on the sink
- **THEN** it returns a successful `core::Status` without performing I/O

### Requirement: Iceoryx2 metric sink configuration

`ValidatedIceoryx2MetricSinkConfig` SHALL carry the 16-byte app id, service name and subscriber buffer depth, reject empty/oversized/malformed identifiers before port creation via the shared invariant unit, be constructed through its nested `Builder` or validated `from_json`, and be the only config accepted by `Iceoryx2MetricSink`; raw construction is removed (ADR 0120). Values SHALL round-trip via validated `to_json`/`from_json` with generated `iceoryx2-metric-sink-config` validation.

#### Scenario: Config serialization round-trip

- **WHEN** a `ValidatedIceoryx2MetricSinkConfig` carrying an app identifier, service name, and subscriber buffer depth is serialized and parsed back
- **THEN** all fields survive the round-trip under `JSON_NOEXCEPTION=1`

#### Scenario: Invalid identifier is rejected

- **WHEN** the configured identifier is empty, longer than 16 bytes, or contains a forbidden
  character
- **THEN** validation fails before any publisher port is created

#### Scenario: Config diagnostics contract

- **WHEN** `to_string()`, the free `to_string`, and `std::format` are applied to a `ValidatedIceoryx2MetricSinkConfig`
- **THEN** the member and free results are equal non-empty strings, and the formatter renders the same text

### Requirement: Sink diagnostics

`Iceoryx2MetricSink` SHALL render its subscription service and application identifier through `to_string` and `std::formatter`, and SHALL NOT be deserializable, because rebinding a sink performs I/O at construction.

#### Scenario: Sink renders its state

- **WHEN** `to_string()`, the free `to_string`, and `std::format` are applied to a configured `Iceoryx2MetricSink`
- **THEN** the output names the service and the application identifier, and the formatter output equals the member output

#### Scenario: Rebinding is construction, not deserialization

- **WHEN** a translation unit attempts `from_json` into an `Iceoryx2MetricSink`
- **THEN** compilation fails because no overload exists

### Requirement: Default metric service name matches the recorder contract

A default-built `ValidatedIceoryx2MetricSinkConfig` SHALL derive its service name from `NEXIGEN_RUN_ID`: `Nexigen/<run_id>/Metrics` when set, otherwise the unscoped default `Nexigen/Metrics/nexigen`. An explicit service name SHALL override the default without changing the app id or subscriber buffer depth; in suite mode an explicit name outside `Nexigen/<run_id>/...` SHALL fail validation or initialization with `InvalidArgument`. Without a run id, explicit unscoped names remain allowed.

#### Scenario: Run-scoped default service name

- **WHEN** `NEXIGEN_RUN_ID=run-1` and a `ValidatedIceoryx2MetricSinkConfig` is default-built
- **THEN** its `service_name` is `Nexigen/run-1/Metrics`

#### Scenario: Unscoped default service name

- **WHEN** `NEXIGEN_RUN_ID` is unset and a `ValidatedIceoryx2MetricSinkConfig` is default-built
- **THEN** its `service_name` is `Nexigen/Metrics/nexigen`

#### Scenario: Explicit service name overrides the default

- **WHEN** no suite run id is active and a configured `ValidatedIceoryx2MetricSinkConfig` carries `service_name=Nexigen/custom/Metrics`
- **THEN** the configured value is preserved and the default derivation is not applied

#### Scenario: Scoped explicit metric service name is accepted

- **WHEN** `NEXIGEN_RUN_ID=run-42` and a configured `ValidatedIceoryx2MetricSinkConfig` carries `service_name=Nexigen/run-42/Metrics`
- **THEN** the configured value is preserved and initialization succeeds

#### Scenario: Out-of-scope metric service name is rejected

- **WHEN** `NEXIGEN_RUN_ID=run-42` and a configured `ValidatedIceoryx2MetricSinkConfig` carries `service_name=Nexigen/custom/Metrics` or `Nexigen/run-7/Metrics`
- **THEN** validation or initialization fails with `InvalidArgument` and no metric transport is opened

### Requirement: Iceoryx2 metric sink supports an optional telemetry spool tap

`Iceoryx2MetricSink` SHALL accept an optional borrowed `com::TelemetrySpool` tap on the cold path. For each produced `MetricFrame`, the sink SHALL offer the frame and stamped `TransportHeader` to the tap alongside live publication without allocating, locking, formatting, or virtual dispatch; a null tap preserves behavior. Spools SHALL open from validated `ValidatedTelemetrySpoolConfig`. The sink SHALL publish a stored raw frame with its stored header for replay, notifying at most once per chunk.

#### Scenario: Metric frame is offered to the tap

- **WHEN** a metric sink with a tap publishes a record while the spool is buffering
- **THEN** the tap receives the exact `MetricFrame` bytes and the `TransportHeader` carrying the frame's `publisher_id` and `sequence`

#### Scenario: Replay republishes the stored metric frame

- **WHEN** the spool asks the metric sink to replay a stored metric record
- **THEN** the sink publishes the raw frame on its configured metric service with the stored `TransportHeader` unchanged and notifies subscribers at most once per chunk

#### Scenario: Null tap preserves live behavior

- **WHEN** `Iceoryx2MetricSink` is created without a tap
- **THEN** frame packing, batch publication, out-of-samples drops, and diagnostics are unchanged

#### Scenario: Tap path is allocation-free and non-blocking

- **WHEN** `on_batch` runs with a full or unavailable spool under an armed allocation trap
- **THEN** no allocation, lock, or blocking I/O occurs and the batch publication/return status remains non-blocking

#### Scenario: Sink diagnostics remain unchanged

- **WHEN** `to_string()` and `std::format("{}", sink)` are evaluated with or without a tap
- **THEN** they render the same service, app identifier, PID, and started state as before

### Requirement: Explicit gap and reset frame publication

`Iceoryx2MetricSink` SHALL expose explicit cold-path `publish_frame` and/or `publish_batch` methods for bridge-generated `MetricFrame` records carrying gap/unavailable validity, using the same publisher, spool tap, notifier, and stamped header state as `on_event`; valid instrument values SHALL continue through `on_event` without allocation or blocking.

#### Scenario: Explicit gap frame reaches subscribers and spool

- **WHEN** a bridge publishes a gap `MetricFrame` through the explicit API while subscribers are attached and the spool is buffering
- **THEN** the frame is published or spooled with its labels/validity/reason/bounds intact and one notification is emitted per non-empty publication

#### Scenario: Explicit API rejects unstarted sink

- **WHEN** `publish_frame` is called before `start()`
- **THEN** it returns `NotInitialized` without touching transport or spool state
