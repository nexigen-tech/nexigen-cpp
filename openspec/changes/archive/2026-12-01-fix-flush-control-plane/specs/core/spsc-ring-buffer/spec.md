# Spec Delta

## ADDED Requirements

### Requirement: Position snapshots for barrier targeting

`SpscRingBuffer` SHALL provide `producer_position()` and `consumer_position()`
returning relaxed, monotonic index snapshots readable from any thread. They SHALL
NOT allocate, block, or act as a synchronization primitive; callers SHALL treat
them as non-linearizable observations for diagnostics and flush targeting.

#### Scenario: Producer position advances on push

- **WHEN** the producer pushes one element and reads `producer_position()`
- **THEN** the returned index is one greater than before the push

#### Scenario: Consumer position advances on pop

- **WHEN** the consumer pops one element and reads `consumer_position()`
- **THEN** the returned index is one greater than before the pop

#### Scenario: Third thread observes a snapshot

- **WHEN** a thread other than the producer or consumer reads both positions while
  both endpoints are active
- **THEN** the call completes without blocking or synchronization and reports one
  instant of the relaxed counters
