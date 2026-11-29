# Spec Delta

## MODIFIED Requirements

### Requirement: Slot exhaustion drops instead of blocking

When `MaxThreads` producer threads occupy every slot and additional threads log,
calls SHALL be dropped and counted as `slot_exhausted`, never routed into another
thread's shard, never blocking, allocating, or aborting. A slot claim SHALL be a
bounded compare-exchange on the slot's lifecycle cell, never a per-record shared
atomic; a thread that already owns a slot keeps the thread-local steady path.
Slots released by exited producers SHALL be claimable again once drained.

#### Scenario: Thread beyond capacity loses records safely

- **WHEN** `MaxThreads + 1` distinct threads each log once to the same logger
  without any of them exiting
- **THEN** all registrations up to `MaxThreads` proceed normally, the final
  thread's call returns immediately having enqueued nothing, and its record is
  reflected in the slot-exhausted count

#### Scenario: Pool exhaustion counts drops instead of aborting

- **WHEN** `max_producer_threads + 1` distinct threads each log once
- **THEN** the first `max_producer_threads` threads register normally, the final
  thread's call returns immediately having enqueued nothing, the slot-exhausted
  counter is incremented, and no `std::abort` occurs

#### Scenario: Freed shard is reusable

- **WHEN** a producer thread exits after logging, and a new thread subsequently
  logs
- **THEN** the new thread may be assigned the exited thread's former shard slot,
  and no record is lost or duplicated

## ADDED Requirements

### Requirement: Shard reuse preserves every record

A producer thread's `thread_local` registration destructor SHALL mark its shard
`Draining`; the consumer SHALL return it to `Free` only after observing the ring
empty, and only then may a new producer claim it. Reuse SHALL NOT lose, duplicate,
or misroute a record: the previous owner's ring is drained before the slot
becomes claimable.

#### Scenario: No record crosses a slot reuse

- **WHEN** a thread logs a known number of records, exits, and another thread
  reuses the slot and logs a known number of records before a flush
- **THEN** the sink observes every record exactly once, in per-slot FIFO order,
  with no duplication or loss

#### Scenario: Draining shard is not claimable before it is drained

- **WHEN** a producer thread exits while its shard still holds records and a new
  thread logs before the consumer observed the ring empty
- **THEN** the new thread does not receive that slot; it takes another free slot
  or is counted as `slot_exhausted`

#### Scenario: Sequential thread churn beyond the slot count keeps logging

- **WHEN** more than `MaxThreads` distinct threads log sequentially, each joining
  before the next starts, and the consumer drains between exits
- **THEN** every thread's records are accepted, and only a genuinely unbounded
  in-flight population is ever counted as `slot_exhausted`

### Requirement: Adopted slots start from clean producer state

On adoption the shard's throttle window, anti-spam token window and
repeat-suppression tracking SHALL start empty, so a new thread never inherits the
previous owner's suppression state. The thread-local cache SHALL be bound to the
pool instance identity, so an entry left by a destroyed pool SHALL never resolve
to a slot of a different pool created at the same address; a destructor whose
pool is already gone SHALL do nothing.

#### Scenario: New owner is not suppressed by the previous owner's repeats

- **WHEN** a thread with repeat suppression enabled logs the same message many
  times, exits, and a new thread with the same message adopts the slot
- **THEN** the new thread's first record is accepted and no suppression count
  from the previous owner leaks into its window

#### Scenario: Stale cache entry never adopts another pool's slot

- **WHEN** a pool is destroyed and a new pool is constructed at the same address,
  and the old thread-local entry is consulted
- **THEN** the stale entry is discarded and the new pool hands out its own slot,
  with no record routed into the destroyed pool's shard

#### Scenario: Destructor after pool destruction is a no-op

- **WHEN** a producer thread exits after its logger has been destroyed
- **THEN** the registration destructor performs no memory access through the
  destroyed pool and the process does not crash
