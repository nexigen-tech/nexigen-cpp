# Spec Delta

## MODIFIED Requirements

### Requirement: Reusable schema announcer

An event producer SHALL announce its payload type's schema through a reusable announcer: a generic component that owns a schema-channel publisher and re-announces the type's descriptor on an interval, so any producer adopts announcement without re-implementing it. The announcer SHALL be payload-type-agnostic (it takes a descriptor) and SHALL perform no publication when `NEXIGEN_RUN_ID` is unset.

#### Scenario: a producer owns a reusable announcer

- **WHEN** an event producer is constructed with its payload type's schema descriptor
- **THEN** it owns one announcer that re-announces that descriptor on the run-scoped `Nexigen/<run_id>/Schema` channel

#### Scenario: the announcer is payload-type-agnostic

- **WHEN** producers of distinct payload types (`CanMessageBatch`, `CanChannelStatus`, `SyncPayload`) each own an announcer
- **THEN** each re-announces its own type's descriptor, identified by the payload type name, on the shared schema channel

#### Scenario: an unscoped producer does not announce

- **WHEN** an event producer is constructed without a `NEXIGEN_RUN_ID`
- **THEN** its announcer performs no schema publication, and the producer keeps its existing behavior

#### Scenario: a late consumer learns the schema from an announcer

- **WHEN** a recorder subscribes to the schema channel after the announcer has already published
- **THEN** it still receives the descriptor because the announcer re-announces it on an interval
