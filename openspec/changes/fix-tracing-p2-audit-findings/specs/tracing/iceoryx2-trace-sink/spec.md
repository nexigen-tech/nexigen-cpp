# Spec Delta

## MODIFIED Requirements

### Requirement: SpanFrame is a fixed pointer-free wire record

`nexigen::tracing::SpanFrame` SHALL be a 384-byte (`alignas(64)`, six cache lines)
trivially-copyable record carrying span identity, kind, status, flags, attribute count, thread id,
start and end timestamps, source-location hashes, line and column, an inline 47-character name, up
to four attributes, a 16-byte application code, process id, sequence, publish timestamp, and
`format_version` 2. It SHALL satisfy `com::concepts::Message`, contain no pointers, and pin its
layout at compile time. During mapping, its reserved tail SHALL be zeroed rather than carrying bytes
from a previous span. JSON parsing SHALL preserve a declared `attribute_count` when the `attributes`
array is absent or not an array.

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
- **THEN** the parsed frame keeps the declared count and leaves the attribute slots untouched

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

### Requirement: Publication never blocks and drops are counted

When no shared-memory slot is available, the sink SHALL discard the frame, increment a dropped-frame counter, and return a successful status so the tracing worker keeps draining. The subscriber buffer depth SHALL be requested from configuration at service creation. Diagnostics SHALL expose the published and dropped totals. A frame SHALL count as published only when `send_copy` succeeds and no receiver loses it; `published()` and `dropped()` SHALL be disjoint, and their sum SHALL equal the number of `on_event` attempts.

#### Scenario: Saturated transport drops without blocking

- **WHEN** the subscriber queue is full and the sink is asked to publish another span
- **THEN** the call returns success, the dropped counter increases, and the worker is not blocked

#### Scenario: Dropped frames are visible in diagnostics

- **WHEN** the sink diagnostic text is rendered
- **THEN** it names the service, the application code, the published total, and the dropped total

#### Scenario: Publish and drop counters are disjoint

- **WHEN** three spans are delivered and one is lost or rejected
- **THEN** `published() + dropped()` equals three and the lost span is counted only once

### Requirement: Sink configuration and diagnostics

`Iceoryx2TraceSinkConfig` SHALL carry the service name, a non-empty application code of at most 16
bytes, and the subscriber buffer depth. It SHALL reject an empty service name, a service name longer
than 250 bytes (so the companion `<service>Event` fits the transport's 255-byte limit), and an
empty, oversized, or malformed application code before creating any port. The configuration and the
sink SHALL provide cold-path `to_string`, `std::formatter`, and non-throwing JSON; the sink SHALL
serialize its state and deliberately omit deserialization. Missing or wrongly typed fields SHALL keep
their prior value.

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
