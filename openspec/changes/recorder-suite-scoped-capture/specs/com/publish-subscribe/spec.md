# Spec Delta

## ADDED Requirements

### Requirement: Producer-announced payload schema

An event producer SHALL be able to announce the schema of its payload type: a schema descriptor (name, encoding, and descriptor bytes) published on a companion schema channel, identified by the payload type name the transport already carries. The announcement SHALL be idempotent and repeatable so a late-starting consumer learns the schema without a handshake.

#### Scenario: a producer publishes its schema

- **WHEN** a producer of `nexigen.hw.can.CanMessageBatch` starts
- **THEN** it publishes a schema descriptor naming `nexigen.hw.can.CanMessageBatch` with its encoding and descriptor bytes on the companion schema channel

#### Scenario: a late consumer learns the schema

- **WHEN** a recorder subscribes after the schema was already announced
- **THEN** it still receives the schema (the producer re-announces it on an interval)

#### Scenario: the schema names the type

- **WHEN** a consumer reads the schema announcement
- **THEN** it can associate the descriptor with the payload type name carried by the data service
