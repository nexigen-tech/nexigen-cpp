# Spec Delta

## ADDED Requirements

### Requirement: Payload type name identity

An event payload type SHALL carry a stable, human-readable type name equal to the name in its announced schema descriptor, so the recorder associates each event with its schema by that name.

#### Scenario: the transport and descriptor agree on the name

- **WHEN** a producer announces a `CanMessageBatch` descriptor naming `nexigen.hw.can.CanMessageBatch`
- **THEN** the transport reports the same `nexigen.hw.can.CanMessageBatch` as the payload type name

#### Scenario: an event associates with its announced schema

- **WHEN** a recorder embeds a `CanMessageBatch` schema and then receives a `CanMessageBatch` event
- **THEN** the event records into the `CanMessageBatch` channel and decodes into the schema's fields, not the generic envelope
