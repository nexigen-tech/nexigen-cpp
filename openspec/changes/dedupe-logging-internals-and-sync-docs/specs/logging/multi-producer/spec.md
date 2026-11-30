# Spec Delta

## MODIFIED Requirements

### Requirement: Pre-allocated per-thread shard array

Each asynchronous logger SHALL own a pre-allocated array of `SpscShardRing`
shards whose count and per-shard capacity are compile-time template parameters.
`LoggerOptions::max_producer_threads` (default 32) and
`spsc_ring_buffer_capacity` (default 128) are validated requests only, not
runtime sizing; an explicitly requested value above the instantiation SHALL be
rejected rather than resize the array. Each shard carries `LogRecord`s with its
own power-of-two `ShardCapacity`. All shard storage SHALL exist before the first
log call on any thread; steady-state operation SHALL allocate nothing.

#### Scenario: Shards are static storage

- **WHEN** a logger is constructed and initialized
- **THEN** all `MaxThreads` ring arrays are resident (verified by a steady-state allocation counter showing zero growth across multi-thread logging)

#### Scenario: Each shard keeps SPSC wait-free layout

- **WHEN** shard internals are inspected in static assertions
- **THEN** every shard is a distinct cache-line-aligned SPSC ring with its own producer and consumer index cells (no shared write index across shards)
