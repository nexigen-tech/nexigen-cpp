# Spec Delta

## ADDED Requirements

### Requirement: Flush barrier targets the accepted sequence

`flush()` SHALL serialize callers and have the worker capture per-shard producer
positions when it accepts the barrier. Every record accepted before that snapshot
SHALL reach the sink before the barrier publishes; records accepted after the
snapshot SHALL NOT extend it, and a continuously producing shard SHALL NOT
starve the barrier.

#### Scenario: Sustained production does not starve the barrier

- **WHEN** a producer keeps enqueueing records while another thread calls
  `flush()`
- **THEN** the barrier publishes after the records accepted before its snapshot
  have reached the sink, without waiting for the ring to become empty

#### Scenario: Records after the barrier do not extend it

- **WHEN** a producer enqueues more records after the barrier snapshot is taken
- **THEN** the current barrier completes without waiting for them, and the next
  barrier drains them

#### Scenario: An empty barrier completes immediately

- **WHEN** `flush()` runs with no records accepted before its snapshot
- **THEN** the worker publishes the barrier without waiting for later records

### Requirement: Concurrent flush callers own their status

Concurrent `flush()` calls SHALL be serialized. Each caller SHALL receive the
status produced for its own barrier and SHALL NOT consume a failure latched for
another caller.

#### Scenario: One failure reaches one caller

- **WHEN** two callers flush concurrently and the sink fails for exactly one of
  the two barriers
- **THEN** exactly one caller receives the failure and the other receives OK

#### Scenario: A later clean barrier is OK

- **WHEN** a caller receives a barrier failure and the sink accepts the next
  barrier
- **THEN** the next `flush()` returns OK

### Requirement: Flush wakes an idle worker

A flush request SHALL wake a worker sleeping in idle backoff, so the barrier SHALL
NOT wait for the configured poll ceiling to expire. Stop SHALL also wake the
worker from that wait.

#### Scenario: Idle flush does not wait for the poll ceiling

- **WHEN** the worker is idle with a long poll ceiling and `flush()` is called
- **THEN** the worker observes the request and publishes the barrier before the
  ceiling expires

#### Scenario: Stop wakes an idle worker

- **WHEN** the worker is waiting in idle backoff and stop is requested
- **THEN** the wait ends and the shutdown drain begins without waiting for the
  full poll ceiling
