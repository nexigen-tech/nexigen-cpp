# Spec Delta

## MODIFIED Requirements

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

### Requirement: Iceoryx2 logger configuration

`Iceoryx2LoggerConfig` SHALL carry the transport and worker parameters: iceoryx2 service
name, maximum subscriber count and history depth, worker thread attributes (core
affinity), worker idle-poll ceiling, initial log level, and throttle policy.
`max_subscribers` and `history_size` SHALL equal the shared log-service constants so an
application cannot require a shape that a running daemon created with different values.
Invalid values SHALL be rejected before the worker starts.

#### Scenario: Config round-trips and renders

- **WHEN** a populated `Iceoryx2LoggerConfig` passes through `to_json` then `from_json`
- **THEN** every field is recovered, `to_string()` and `std::format("{}", cfg)` name the service and the worker settings, and the formatter output equals the member output

#### Scenario: Invalid config is rejected

- **WHEN** the service name is empty or oversized, or the worker thread spec is invalid
- **THEN** initialization fails with `InvalidArgument` and no worker thread is started

#### Scenario: Default capacity matches the shared shape

- **WHEN** a default `Iceoryx2LoggerConfig` is validated
- **THEN** `max_subscribers` is 4 and `history_size` is 4

#### Scenario: Diverging capacity is rejected

- **WHEN** `max_subscribers` is set to a value other than 4, or `history_size` to a value other than 4
- **THEN** initialization returns `InvalidArgument` and no worker thread starts
