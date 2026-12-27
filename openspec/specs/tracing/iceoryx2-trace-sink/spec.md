# tracing/iceoryx2-trace-sink Specification

## Purpose

Defines the cross-process span transport: a fixed wire record that can safely cross shared memory plus a client sink that publishes spans from the tracing worker into an iceoryx2 service for a central trace daemon.


Validated construction configs and the registered standalone JSON dialects are specified by `tracing/config-api` (ADR 0116).

## Requirements


### Requirement: SpanFrame is a fixed pointer-free wire record

`nexigen::tracing::SpanFrame` SHALL be a 384-byte (`alignas(64)`, six cache lines)
trivially-copyable record with the documented span fields, inline 47-character name,
four attributes, 16-byte application code and `format_version` 2. It SHALL satisfy
`com::concepts::Message`, hold no pointers and pin layout at compile time. During
mapping its reserved tail SHALL zero. JSON parsing SHALL preserve declared
`attribute_count` when `attributes` is absent or not an array.

#### Scenario: Layout is pinned

- **WHEN** `SpanFrame` is instantiated
- **THEN** `sizeof(SpanFrame) == 384`, `alignof(SpanFrame) == 64`, and `std::is_trivially_copyable_v<SpanFrame>` holds

#### Scenario: Payload has no address-dependent fields

- **WHEN** a frame is inspected field by field
- **THEN** every source-location field holds a hash value, never a process address, and the span name is stored inline

#### Scenario: Reserved tail is cleared on mapping

- **WHEN** a sink publishes consecutive spans through one reusable frame scratch
- **THEN** the published frame's reserved bytes are all zero

#### Scenario: Missing attribute array preserves the declared count

- **WHEN** frame JSON declares `attribute_count` but omits `attributes` or supplies a non-array
- **THEN** the parsed frame keeps the declared count and clears stale attribute slots

#### Scenario: Publisher identity travels with the span

- **WHEN** a sink configured with application code `CN_LOOP_1` and process id 42 publishes a frame
- **THEN** the received frame carries `CN_LOOP_1`, 42, the next sequence value, and a non-zero publish timestamp

#### Scenario: Sixteen-byte identifier fits the reserved tail

- **WHEN** the application code uses all 16 permitted bytes
- **THEN** the frame stores all 16 bytes, its size stays 384, and the reserved tail shrinks accordingly

#### Scenario: Long span names are truncated, not overflowed

- **WHEN** a span is created with a name longer than 47 characters
- **THEN** the frame stores the first 47 characters and stays a valid NUL-terminated string

#### Scenario: Zero-copy string attributes are clipped on the wire

- **WHEN** an in-process attribute holds a string longer than the 23-byte inline bound
- **THEN** the published frame carries the first 23 bytes in the inline arm and no pointer

#### Scenario: Version two is required

- **WHEN** a consumer receives a frame whose `format_version` is not 2
- **THEN** it rejects the frame instead of interpreting its offsets

#### Scenario: Frame diagnostics render and serialize

- **WHEN** `to_string()`, `std::format("{}", frame)`, and the ADL JSON round-trip are evaluated
- **THEN** the text names the identifiers, span name, application code, and sequence, the formatter output equals the member output, and every JSON field round-trips

#### Scenario: Attribute array round-trips cleanly

- **WHEN** a frame holding attributes is parsed from JSON whose attribute array contains a malformed element
- **THEN** the malformed element is skipped, the valid attributes round-trip in order, and the frame's other fields are unchanged

### Requirement: Source locations cross processes as hashes

Source file and function references SHALL be carried as stable 64-bit FNV-1a hashes, because the in-process record points into program-static storage that is not valid in another process. The hash function and its seed SHALL be fixed so two independently built processes agree on the value for identical text.

#### Scenario: Independent producers agree on the hash

- **WHEN** two processes hash the same file path and function name with the pinned FNV-1a variant
- **THEN** both obtain the same 64-bit value, independent of build flags and process address space

#### Scenario: Different text produces different hashes

- **WHEN** a frame is produced for two different source functions
- **THEN** the function-hash fields differ and neither field equals the in-process pointer value

### Requirement: Source hashes are memoized on the worker

Repeated source locations SHALL reuse a previously computed hash instead of rehashing the text. The sink SHALL expose hash hit and miss counters in its diagnostics. The cache SHALL be confined to the provider's worker thread and SHALL NOT add cross-thread synchronization.

#### Scenario: Repeated locations are hashed once

- **WHEN** two spans from the same source location pass through the sink
- **THEN** the frame carries the same hash, the hit counter increases, and no second hash computation is needed

#### Scenario: Cache capacity does not affect correctness

- **WHEN** spans from more distinct locations than the cache holds are published in alternation
- **THEN** every frame still carries the correct hash for its own location and misses are counted

#### Scenario: Missing source location is well-defined

- **WHEN** a span record has a null file or function pointer
- **THEN** the corresponding hash field is zero and no cache entry is created

### Requirement: Sink publishes each span zero-copy from the worker

`Iceoryx2TraceSink` SHALL satisfy `concepts::TraceSink`. On every `on_span` it SHALL convert the record to a `SpanFrame`, fill the publisher identity and timestamps, loan a shared-memory slot, write the frame in place, and send — allocating nothing and touching no producer thread. `flush()` SHALL report success because a sent frame is already durable in shared memory.

#### Scenario: Span round-trips end to end

- **WHEN** a sink and a subscriber are connected to the same service and one span is delivered to `on_span`
- **THEN** the subscriber receives one frame with the same identifiers, timestamps, name, attributes, application code, and process id

#### Scenario: Publication is allocation-free after start

- **WHEN** an armed allocation counter observes the sink while spans are delivered after `start()`
- **THEN** zero heap allocations occur

#### Scenario: Flush does not discard accepted spans

- **WHEN** `flush()` is called after accepted spans were sent
- **THEN** it returns success and every sent frame is still receivable

### Requirement: Publication never blocks and drops are counted

When no shared-memory slot is available, the sink SHALL discard the frame, increment a
dropped-frame counter, and return a successful status so the tracing worker keeps
draining. Subscriber buffer depth SHALL be requested from configuration at service
creation. Diagnostics SHALL expose published and dropped totals. A frame SHALL count as
published only when `send_copy` succeeds and no receiver loses it; `published()` and
`dropped()` SHALL be disjoint and sum to the number of `on_event` attempts.

#### Scenario: Saturated transport drops without blocking

- **WHEN** the subscriber queue is full and the sink is asked to publish another span
- **THEN** the call returns success, the dropped counter increases, and the worker is not blocked

#### Scenario: Dropped frames are visible in diagnostics

- **WHEN** the sink diagnostic text is rendered
- **THEN** it names the service, the application code, the published total, and the dropped total

#### Scenario: Publish and drop counters are disjoint

- **WHEN** three spans are delivered and one is lost or rejected
- **THEN** `published() + dropped()` equals three and the lost span is counted only once

### Requirement: Sequence numbers make gaps observable

Each published frame SHALL carry the next value of a per-sink sequence counter starting at zero. The transport header attached to the sample SHALL carry the same sequence value. A consumer SHALL detect a missing frame from a non-consecutive sequence carrying the same application code and process id. The sink SHALL NOT require an event notification per span; consumers drain the queue on their own interval.

#### Scenario: Consecutive publications increment the sequence

- **WHEN** three frames are published successfully in a row
- **THEN** their sequences are `n`, `n+1`, and `n+2`

#### Scenario: Header and frame sequences agree

- **WHEN** a published sample is received
- **THEN** its transport header sequence equals its frame sequence

#### Scenario: A dropped frame leaves a gap

- **WHEN** one publication is dropped for lack of a slot and the next one succeeds
- **THEN** the received sequences skip the dropped value, so the consumer can count the loss

#### Scenario: Idle sink produces no notifications

- **WHEN** no spans are delivered to the sink
- **THEN** the sink emits no per-span event traffic and the consumer can rely on interval draining

### Requirement: Per-span formation stays within its budget

Forming and publishing one frame SHALL stay within a median of 400 nanoseconds per span in the strict Release x86-64 configuration, covering mapping, hashing (including cache misses), timestamping, and publication. The measurement SHALL report the median and tail percentiles; the gate SHALL be compiled out in Debug and sanitizer builds.

#### Scenario: Strict configuration enforces the gate

- **WHEN** a warm Release loop measures `on_span` end to end
- **THEN** the median is at most 400 nanoseconds and the tail percentiles are printed

#### Scenario: Non-strict configuration measures without failing

- **WHEN** the suite runs under Debug, ThreadSanitizer, or AddressSanitizer
- **THEN** the same measurement runs and prints its numbers without asserting the timing gate, while still asserting allocation freedom

### Requirement: Sink configuration and diagnostics

`ValidatedIceoryx2TraceSinkConfig` SHALL carry service name, non-empty application code at most 16 bytes, and subscriber depth. It SHALL reject empty service names, names over 250 bytes (so `<service>Event` fits 255), and empty, oversized or malformed application codes before creating ports. Config and sink SHALL provide cold-path `to_string`, `std::formatter` and non-throwing JSON; the sink serializes state only. Missing/wrongly typed fields keep prior values.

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

The core tracing library SHALL remain usable without iceoryx2. The sink and its wire type SHALL be available only in the communication-enabled build, and enabling them SHALL NOT change the recorded span layout or add work to span recording.

#### Scenario: Core-only build has no iceoryx2 dependency

- **WHEN** the project is configured with the communication module disabled
- **THEN** the tracing library and its in-process sinks build without iceoryx2 and without the transport headers

#### Scenario: Recording hot path is unchanged

- **WHEN** the sink is enabled and spans are recorded on producer threads
- **THEN** span recording performs no conversion, hashing, or transport work on those threads

### Requirement: Span publication wakes waiting collectors

`Iceoryx2TraceSink` SHALL create a companion `<service_name>Event` notifier in `start()` and emit a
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

A default-built `ValidatedIceoryx2TraceSinkConfig` SHALL derive its service name from `NEXIGEN_RUN_ID`: `Nexigen/<run_id>/Tracing` when set, otherwise the unscoped default `Nexigen/Tracing/nexigen`. An explicit service name SHALL override the default without changing the app id or subscriber buffer depth; in suite mode an explicit name outside `Nexigen/<run_id>/...` SHALL fail validation or initialization with `InvalidArgument`. Without a run id, explicit unscoped names remain allowed.

#### Scenario: Run-scoped default service name

- **WHEN** `NEXIGEN_RUN_ID=run-1` and a `ValidatedIceoryx2TraceSinkConfig` is default-built
- **THEN** its `service_name` is `Nexigen/run-1/Tracing`

#### Scenario: Unscoped default service name

- **WHEN** `NEXIGEN_RUN_ID` is unset and a `ValidatedIceoryx2TraceSinkConfig` is default-built
- **THEN** its `service_name` is `Nexigen/Tracing/nexigen`

#### Scenario: Explicit service name overrides the default

- **WHEN** no suite run id is active and a configured `ValidatedIceoryx2TraceSinkConfig` carries `service_name=Nexigen/custom/Tracing`
- **THEN** the configured value is preserved and the default derivation is not applied

#### Scenario: Scoped explicit trace service name is accepted

- **WHEN** `NEXIGEN_RUN_ID=run-42` and a configured `ValidatedIceoryx2TraceSinkConfig` carries `service_name=Nexigen/run-42/Tracing`
- **THEN** the configured value is preserved and initialization succeeds

#### Scenario: Out-of-scope trace service name is rejected

- **WHEN** `NEXIGEN_RUN_ID=run-42` and a configured `ValidatedIceoryx2TraceSinkConfig` carries `service_name=Nexigen/custom/Tracing` or `Nexigen/run-7/Tracing`
- **THEN** validation or initialization fails with `InvalidArgument` and no trace transport is opened
