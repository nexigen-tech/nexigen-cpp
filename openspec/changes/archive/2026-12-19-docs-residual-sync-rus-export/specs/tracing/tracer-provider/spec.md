# Spec Delta

## MODIFIED Requirements

### Requirement: Pre-allocated provider memory

`TracerProvider` SHALL pre-allocate its entire memory footprint at construction as one aligned block — a pool of up to `MaxThreads` (32) per-thread `SpscRingBuffer` shards, each of `ShardCapacity` records, plus the per-shard accounting and tracer pool — so span recording, shard drain, and sink delivery never allocate.

#### Scenario: Recording runs allocation-free

- **WHEN** a provider is constructed and spans are started, updated, and ended across threads with the allocation counter armed
- **THEN** zero heap allocations occur after construction returns

### Requirement: Per-thread shard ownership

Each producer thread SHALL own exactly one exclusive shard acquired through `thread_local` slot registration with no lock and no CAS on the steady path; slots are never recycled, and threads beyond the `MaxThreads` pool are dropped and counted rather than blocked.

#### Scenario: Up to 32 producer threads get exclusive shards

- **WHEN** 32 distinct threads each start and end spans on one provider
- **THEN** every span drains exactly once, and no thread's shard interleaves with another's slot storage

#### Scenario: Threads beyond the pool drop visibly

- **WHEN** a 33rd distinct thread starts spans on a pool whose 32 slots are claimed
- **THEN** those spans drop without blocking, `slot_exhausted` counts them, and the first 32 threads are unaffected
