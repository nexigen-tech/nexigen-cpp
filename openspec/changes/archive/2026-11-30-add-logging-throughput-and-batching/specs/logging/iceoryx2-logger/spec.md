# Spec Delta

## MODIFIED Requirements

### Requirement: Worker publishes frames off the hot path

The logger SHALL render and publish frames exclusively on its background worker thread: the producer hot path SHALL only pack arguments and enqueue to the local shard ring, never formatting, never touching the transport, and never allocating. Each rendered record SHALL be published over iceoryx2 publish-subscribe. Event notifications SHALL be coalesced per worker batch: the worker SHALL notify at most once after a non-empty batch, so a subscriber wakes without polling and without one wake-up per frame.

A failed `send_copy()` SHALL be recorded as a sink event failure; the next `flush()` SHALL return `ErrorCode::SystemError` and clear the report, while the worker continues draining later records. A failed event `notify()` remains best-effort and SHALL NOT turn the flush into a failure by itself.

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
