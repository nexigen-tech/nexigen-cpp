# Spec Delta

## MODIFIED Requirements

### Requirement: Worker publishes frames off the hot path

The logger SHALL render and publish frames exclusively on its background worker thread: the producer hot path SHALL only pack arguments and enqueue to the local shard ring, never formatting, never touching the transport, and never allocating. Each rendered record SHALL be published over iceoryx2 publish-subscribe and followed by an event notification so a subscriber wakes without polling.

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
