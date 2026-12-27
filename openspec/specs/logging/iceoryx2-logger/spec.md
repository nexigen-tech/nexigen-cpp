# logging/iceoryx2-logger Specification

## Purpose

Defines the asynchronous logger that publishes fixed-size log frames to iceoryx2 instead of writing files: the producer hot path stays on the local wait-free ring, the background worker publishes each rendered frame over the publish-subscribe + event transport, so the platform can later aggregate logs in a central daemon. Validated logger configs and the registered `iceoryx2-logger-config` schema are covered by `logging/validated-config` and ADR 0113.

## Requirements

### Requirement: Log frame is a fixed zero-copy frame

`nexigen::logging` SHALL publish each log record as a fixed 256-byte, cache-line-aligned,
trivially-copyable `LogFrame` carrying a monotonic `timestamp_ns`, a 16-byte `app_id`, a
`context_id`, a `thread_id`, a `pid`, a `log_level`, a `payload_size`, a `dropped_counter`, a
wire `format_version`, and a fixed 211-byte `payload` buffer. The frame SHALL contain no pointers,
no owning members, and no heap allocation, so it survives a zero-copy shared-memory exchange
unchanged.

#### Scenario: Frame layout is fixed and pointer-free

- **WHEN** `LogFrame` is instantiated
- **THEN** `sizeof(LogFrame)` equals 256, `alignof(LogFrame)` is 64, and
  `std::is_trivially_copyable_v<LogFrame>` holds

#### Scenario: Frame carries the metadata fields

- **WHEN** a worker packs a rendered message into a frame
- **THEN** the frame's `timestamp_ns`, `app_id`, `thread_id`, `pid`, `log_level`, `payload_size`,
  `dropped_counter`, and `format_version` are set to the record's values, `pid` equals the client
  process's OS PID, and the `payload` holds the rendered message bytes

#### Scenario: Sixteen-byte identifier travels whole

- **WHEN** the producing application has the identifier `CN_LOOP_1`
- **THEN** the frame's `app_id` renders as `CN_LOOP_1` and no byte is truncated

#### Scenario: Payload capacity is bounded

- **WHEN** a rendered message exceeds 211 bytes
- **THEN** the payload is clipped to 211 bytes and `payload_size` reports the stored length

#### Scenario: Unknown wire version is rejected

- **WHEN** a consumer receives a frame whose `format_version` is not the supported value
- **THEN** it rejects the frame instead of interpreting its offsets

### Requirement: Worker publishes frames off the hot path

The logger SHALL render/publish frames only on its background worker: the producer hot
path SHALL only pack and enqueue to its shard ring, never formatting, touching transport
or allocating. Records SHALL publish over iceoryx2 pub-sub, coalescing notifications (at
most one per non-empty batch) so subscribers wake without polling or per-frame wake-ups.
A failed `send_copy()` SHALL count as a sink event failure; the next `flush()` SHALL
return and clear `ErrorCode::SystemError` while draining.

#### Scenario: Producer path stays allocation-free

- **WHEN** a producer thread emits a record in a measured loop
- **THEN** the producer path performs no heap allocation and its median latency remains within the module's ns-class gate

#### Scenario: A frame reaches a subscriber

- **WHEN** a subscriber is connected and a producer emits a record
- **THEN** the subscriber receives the frame with the rendered message and metadata

#### Scenario: Publication works with zero subscribers

- **WHEN** no subscriber is connected
- **THEN** `send()` and the event `notify()` complete without error and the publisher keeps operating

#### Scenario: Publish failure is reported by the next flush

- **WHEN** `send_copy()` rejects a rendered frame and a flush barrier follows
- **THEN** that flush returns `ErrorCode::SystemError`, a second flush without another failure
  returns OK, and the worker continues draining subsequent records

#### Scenario: Notifications coalesce per batch

- **WHEN** the worker publishes several frames in one bounded batch
- **THEN** the subscriber is notified at most once after the batch, not once per frame

### Requirement: Drop count crosses the process boundary

The logger SHALL carry its local drop accounting into the frames. The worker SHALL compute the dropped delta once per batch: the first successfully published frame in the batch carries the delta since the previous batch, and later frames in that batch carry zero, so a downstream daemon observes the loss without side-band communication and without an O(`MaxThreads`) scan per frame.

#### Scenario: Overflow is reported in the next frame

- **WHEN** a burst overflows the producer's shard ring and a subsequent batch publishes a frame
- **THEN** that batch's first published frame has a `dropped_counter` equal to the drops since the previous batch, and the remaining frames in the batch carry zero

#### Scenario: One drop scan per batch

- **WHEN** the worker publishes a batch of frames
- **THEN** `dropped()` is aggregated at most once for that batch, not once per frame

### Requirement: Iceoryx2 logger configuration

`ValidatedIceoryx2LoggerConfig` SHALL be declared in `iceoryx2_logger.hpp` with service name, app id, subscriber count, history depth, canonical `worker_thread`, nested `policy` (`LoggerPolicyConfig`) and `throttle`. `max_subscribers`/`history_size` SHALL equal shared log-service constants. With a suite run id, the default service name SHALL be `Nexigen/<run_id>/Log`; an explicit name outside `Nexigen/<run_id>/...` SHALL fail with `InvalidArgument` before the worker starts.

#### Scenario: Config round-trips and renders

- **WHEN** a populated `ValidatedIceoryx2LoggerConfig` passes through `to_json` then `from_json`
- **THEN** every field is recovered, `to_string()` and `std::format("{}", cfg)` name the service and the worker settings, and the formatter output equals the member output

#### Scenario: Invalid config is rejected

- **WHEN** the service name is empty or oversized, or the worker thread spec is invalid
- **THEN** initialization fails with `InvalidArgument` and no worker thread is started

#### Scenario: Default capacity matches the shared shape

- **WHEN** a default-built `ValidatedIceoryx2LoggerConfig` is validated
- **THEN** `max_subscribers` is 4 and `history_size` is 4

#### Scenario: Diverging capacity is rejected

- **WHEN** `max_subscribers` is set to a value other than 4, or `history_size` to a value other than 4
- **THEN** initialization returns `InvalidArgument` and no worker thread starts

#### Scenario: Suite-mode logger service name is derived

- **WHEN** `NEXIGEN_RUN_ID=run-42` and a default-built `ValidatedIceoryx2LoggerConfig` is used
- **THEN** its service name is `Nexigen/run-42/Log`

#### Scenario: Out-of-scope logger service name is rejected

- **WHEN** `NEXIGEN_RUN_ID=run-42` and the config sets `service_name` to `Nexigen/Log/nexigen` or `Nexigen/run-7/Log`
- **THEN** initialization fails with `InvalidArgument` and no worker thread starts

#### Scenario: Standalone explicit logger service name remains allowed

- **WHEN** no suite run id is active and the config sets `service_name` to `Nexigen/custom/Log`
- **THEN** initialization accepts the explicit standalone service name

### Requirement: Log service capacity is a shared contract

The logger SHALL create the log publish-subscribe service with the shared log-service options: at most 4 subscribers, 64 publishers, 64 nodes, a subscriber buffer depth of 16 384 samples, history depth 4, and safe overflow enabled. A publish SHALL NOT fail because a subscriber lags; the transport SHALL evict the oldest unread sample instead.

#### Scenario: Publisher installs the shared service shape

- **WHEN** an `Iceoryx2Logger` initializes on a service that does not exist yet
- **THEN** the created service reports 4 subscribers, 64 publishers, 64 nodes, a 16 384-sample subscriber depth, history 4, and safe overflow enabled

#### Scenario: A third logging application connects

- **WHEN** three applications publish log frames on the same service
- **THEN** every publisher is created successfully and all three streams reach the subscriber

#### Scenario: Slow subscriber does not fail the publisher

- **WHEN** a subscriber stops draining while the publisher sends more than 16 384 frames
- **THEN** every send completes without `ReceiveBufferFull`, the oldest unread frames are evicted, and the next received frame reports the gap through `lost_before`

#### Scenario: Existing incompatible service is rejected

- **WHEN** the logger starts while a live service was created with different capacity options
- **THEN** initialization fails with a diagnostic naming the required and the existing values

### Requirement: Iceoryx2 logger diagnostics

`Iceoryx2Logger` SHALL provide a cold-path `to_string()` member plus free helper and a `std::formatter` specialization reporting the service name, level threshold, pending count, drop counts, and worker state, mirroring the other async loggers.

#### Scenario: Logger renders its state

- **WHEN** `to_string()` and `std::format("{}", logger)` are evaluated after initialization
- **THEN** the text names the service and the worker state, and the formatter output equals the member output

### Requirement: Iceoryx2 configuration carries the anti-spam policy

`ValidatedIceoryx2LoggerConfig` SHALL expose `policy().spam_protection` (default
`SpamProtectionConfig`) alongside its transport, worker, level, and throttle
accessors/configuration. `Iceoryx2Logger::initialize` SHALL publish that policy to the
producer before the writer starts, so repeat suppression, the token bucket, and
the bypass level take effect before any frame is published. The field SHALL
participate in `to_string()`, `std::formatter`, and non-throwing
`nlohmann::json` serialization.

#### Scenario: Default Iceoryx2 config uses the default anti-spam policy

- **WHEN** a `ValidatedIceoryx2LoggerConfig` is default-built
- **THEN** `spam_protection` equals a default `SpamProtectionConfig`

#### Scenario: Iceoryx2 logger applies the configured policy

- **WHEN** an iceoryx2 logger is initialized with repeat suppression enabled and
  the same message is logged repeatedly
- **THEN** only the first frame is published and the suppressed total advances

#### Scenario: Iceoryx2 config diagnostics include anti-spam fields

- **WHEN** `to_string()` is called on a populated `ValidatedIceoryx2LoggerConfig`
- **THEN** the text names the anti-spam fields and `std::format("{}", cfg)`
  equals `to_string()`

#### Scenario: Iceoryx2 config JSON round-trips the policy

- **WHEN** a `ValidatedIceoryx2LoggerConfig` with a non-default anti-spam policy passes
  through `to_json` then `from_json` under `JSON_NOEXCEPTION=1`
- **THEN** every policy field is recovered without throwing

### Requirement: Iceoryx2 logger supports an optional telemetry spool tap

`Iceoryx2Logger` SHALL accept an optional borrowed `com::TelemetrySpool` tap on the cold path. For each rendered `LogFrame`, the worker SHALL offer the frame and stamped `TransportHeader` to the tap alongside live publication without allocating, locking, formatting, or virtual dispatch; a null tap preserves behavior. Spools SHALL open from validated `ValidatedTelemetrySpoolConfig`. The logger SHALL publish a stored raw frame with its stored header for replay, notifying at most once per chunk.

#### Scenario: Frame is offered to the tap

- **WHEN** a logger with a tap publishes a record while the spool is buffering
- **THEN** the tap receives the exact `LogFrame` bytes and the `TransportHeader` carrying the frame's `publisher_id` and `sequence`

#### Scenario: Replay republishes the stored frame and header

- **WHEN** the spool asks the logger to replay a stored log record
- **THEN** the logger publishes the raw frame on its configured log service with the stored `TransportHeader` unchanged and notifies subscribers at most once per chunk

#### Scenario: Null tap preserves live behavior

- **WHEN** `Iceoryx2Logger` is initialized without a tap
- **THEN** its frames, drop accounting, anti-spam behavior, and flush diagnostics are unchanged

#### Scenario: Tap path is allocation-free and non-blocking

- **WHEN** the worker offers a frame to a full or unavailable spool under an armed allocation trap
- **THEN** no allocation, lock, or blocking I/O occurs and live publication/loss accounting continues

#### Scenario: Logger diagnostics remain unchanged

- **WHEN** `to_string()` and `std::format("{}", logger)` are evaluated with or without a tap
- **THEN** they render the same logger state fields as before

### Requirement: Iceoryx2 logger worker thread spec

`ValidatedIceoryx2LoggerConfig` SHALL expose only `worker_thread()` (empty = inherited) and builder setter selecting name, CPU affinity, scheduling policy/priority and apply mode, with no `background_cpus` member. Invalid specs fail initialization before start; JSON, `to_string` and formatter include the canonical spec and accept legacy `background_cpus` without explicit CPUs; the worker applies it before its body, with `Required` aborting and `BestEffort` reporting failure.

#### Scenario: Worker spec applies to the logger worker

- **WHEN** `ValidatedIceoryx2LoggerConfig` carries a valid `worker_thread` with name, CPUs, policy/priority, and mode
- **THEN** initialization starts the worker with that spec applied before its publish loop and log frame layout/publication semantics remain unchanged

#### Scenario: Background pool fills missing worker CPUs

- **WHEN** legacy JSON supplies `background_cpus` while `worker_thread` requests scheduling/name/mode but omits CPUs
- **THEN** `from_json` maps the legacy pool into `worker_thread`; explicit `worker_thread` CPUs win and canonical `to_json` emits only `worker_thread`

#### Scenario: Invalid or failed worker spec is bounded

- **WHEN** `worker_thread` has invalid fields or `Required` application fails
- **THEN** initialization fails with `InvalidArgument`/error and starts no worker; `BestEffort` failure reports warning and keeps the worker operating

#### Scenario: Logger config serialization includes worker spec

- **WHEN** a `ValidatedIceoryx2LoggerConfig` with `worker_thread` round-trips through JSON and `to_string`/formatter
- **THEN** every worker field is recovered and formatter output equals `to_string()`
