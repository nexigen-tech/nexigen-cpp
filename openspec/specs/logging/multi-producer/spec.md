# logging/multi-producer Specification

## Purpose
Defines the wait-free multi-producer transport shared by all asynchronous nexigen loggers: a pre-allocated array of per-thread SPSC ring shards, `thread_local` slot registration, sharded drop accounting, and a background consumer that drains every active shard without ever blocking a producer.

## Requirements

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

### Requirement: Thread-local slot registration

On a thread's first log call against a logger instance, the logger SHALL assign
that thread an exclusive shard slot — one bounded atomic fetch-add on a
registration counter plus a `thread_local` write — and every later call on that
thread SHALL route from the thread-local slot index with no atomic touching any
shared index. The per-thread cache SHALL hold at least 8 distinct pools, and a
thread exceeding it SHALL NOT register per record (see scenario).

#### Scenario: Two threads get two distinct shards

- **WHEN** two producer threads log to the same logger instance
- **THEN** each thread's records land only in its own shard, and a third thread
  observing the shards sees no interleaved producer inside one shard

#### Scenario: Steady-state path never contends

- **WHEN** N producer threads log accepted records in a measured loop after
  registration
- **THEN** no call performs a CAS loop, atomic RMW on a shared write index,
  mutex, spin, yield, or sleep, and TSan reports no data races

#### Scenario: TLS cache exhaustion drops without burning registration slots

- **WHEN** a thread emits to more distinct pools than its cache holds (e.g. a
  ninth pool on a thread still using eight earlier pools)
- **THEN** those pool's edges take the counted `slot_exhausted` drop path, the
  global registration counter does NOT advance on every record, and previously
  cached pools on that thread keep their wait-free steady path

#### Scenario: Registration happens once per thread

- **WHEN** one thread issues a million log calls
- **THEN** exactly one slot registration occurs for that thread on that logger
  and the remaining calls read only thread-local state

### Requirement: Sharded drop accounting without contention

Ring-full drops, window-throttle drops and token-bucket throttled drops SHALL
be counted per shard by its own producer with relaxed atomic `fetch_add`
operations on that shard's own pending cell and cumulative total (no
cross-shard counter on the accepted path, no non-atomic read-modify-write).
Slot-exhaustion drops SHALL be counted in the pool's global pending and
cumulative exhaustion cells, because a thread that cannot claim a slot has no
owning shard. `dropped()` SHALL return the cumulative totals for
`rate_limited`, `buffer_full`, `slot_exhausted` and `throttled` aggregated over
all shards and the global exhaustion cell; the result is a monotonic snapshot,
not a linearized view.

#### Scenario: Full shard drops only that shard's producer

- **WHEN** one thread's shard is full while other threads' shards have room
- **THEN** only the full-shard producer's records are dropped and counted, and
  the other threads continue accepting

#### Scenario: Snapshot aggregates all shards

- **WHEN** `dropped()` is called from any thread after drops on several shards,
  including token-bucket throttled drops
- **THEN** the returned statistics are the sum over all shards for the
  per-shard causes plus the global slot-exhaustion total, and a later summary
  reset of pending cells does not make the cumulative totals decrease

#### Scenario: Consumer is the only resetter of reported cells

- **WHEN** an owner thread commits new drops with `fetch_add` while a snapshot
  or reset of the same pending cell happens on the consumer thread
- **THEN** each increment survives as an atomic update, TSan reports no race,
  and no reset can observe a torn or self-decremented value

#### Scenario: Throttled drops are a separate audited cause

- **WHEN** three token-bucket drops occur on one shard
- **THEN** `dropped().throttled` and the `suppressed_rate_total` meter each grow
  by three, independently of `rate_limited`

### Requirement: Flush barrier targets the accepted sequence

`flush()` SHALL serialize callers and have the worker capture per-shard producer positions when it accepts the barrier. Every record accepted before that snapshot SHALL reach the sink before the barrier publishes; records accepted after the snapshot SHALL NOT extend it, and a continuously producing shard SHALL NOT starve the barrier.

#### Scenario: Sustained production does not starve the barrier

- **WHEN** a producer keeps enqueueing records while another thread calls `flush()`
- **THEN** the barrier publishes after the records accepted before its snapshot have reached the sink, without waiting for the ring to become empty

#### Scenario: Records after the barrier do not extend it

- **WHEN** a producer enqueues more records after the barrier snapshot is taken
- **THEN** the current barrier completes without waiting for them, and the next barrier drains them

#### Scenario: An empty barrier completes immediately

- **WHEN** `flush()` runs with no records accepted before its snapshot
- **THEN** the worker publishes the barrier without waiting for later records

### Requirement: Concurrent flush callers own their status

Concurrent `flush()` calls SHALL be serialized. Each caller SHALL receive the status produced for its own barrier and SHALL NOT consume a failure latched for another caller.

#### Scenario: One failure reaches one caller

- **WHEN** two callers flush concurrently and the sink fails for exactly one of the two barriers
- **THEN** exactly one caller receives the failure and the other receives OK

#### Scenario: A later clean barrier is OK

- **WHEN** a caller receives a barrier failure and the sink accepts the next barrier
- **THEN** the next `flush()` returns OK

### Requirement: Flush wakes an idle worker

A flush request SHALL wake a worker sleeping in idle backoff, so the barrier SHALL NOT wait for the configured poll ceiling to expire. Stop SHALL also wake the worker from that wait.

#### Scenario: Idle flush does not wait for the poll ceiling

- **WHEN** the worker is idle with a long poll ceiling and `flush()` is called
- **THEN** the worker observes the request and publishes the barrier before the ceiling expires

#### Scenario: Stop wakes an idle worker

- **WHEN** the worker is waiting in idle backoff and stop is requested
- **THEN** the wait ends and the shutdown drain begins without waiting for the full poll ceiling

### Requirement: Drop summaries are synthesized by the worker

When an application thread completes the flush control barrier, the background
worker SHALL synthesize the drop summary for shards with pending drops - same
text contract, same one-summary-per-flush rule - and deliver it only to the
sink. The summary SHALL report the pending per-shard `rate_limited`,
`buffer_full` and `throttled` counts plus the pending global `slot_exhausted`
claim, and the `slot_exhausted` claim SHALL be taken atomically so exactly one
summary reports it. The flushing thread and every other non-owner thread SHALL
NOT push any record into a ring shard they do not own; a shard's ring SHALL be
`try_push`-ed only by its owner thread, every other ring access being the
consumer's `pop`.

#### Scenario: Foreign-thread flush never touches another shard's ring

- **WHEN** a producer thread has pending buffer-full drops and a different
  application thread (not the ring owner) completes the flush barrier under
  ThreadSanitizer while the owner keeps logging
- **THEN** no summary is pushed into the owner's ring by the flushing thread,
  TSan reports no data race on the shard ring's cells, and the summary appears
  exactly once in the sink stream after the barrier returns

#### Scenario: Flush-time summary content is unchanged

- **WHEN** records were dropped (rate-limited, buffer-full, throttled or
  slot-exhausted) before the flush and the flush barrier completes
- **THEN** the sink stream contains one warning line reporting the exact pending
  per-cause counts, followed by the sink synchronization

#### Scenario: No drops means no summary

- **WHEN** the flush barrier completes while all pending drop cells are zero
- **THEN** no summary record is added to the sink stream

### Requirement: Reported drop cells reset after synthesis

After a summary is synthesized it SHALL reset exactly the pending cells whose
values that summary carried: the reporting shard's `rate_limited`,
`buffer_full` and `throttled` cells, and the claimed `slot_exhausted` count.
Cumulative totals SHALL never be reset. Drop counters SHALL persist between
flush barriers, so drops accumulating after one summary are carried by the next
one, and a summary SHALL NOT repeat counts already carried by an earlier
summary when no new drops happened in between. An owner summary whose
`try_push` fails SHALL preserve its per-shard pending cells and restore the
`slot_exhausted` claim for the next attempt.

#### Scenario: Reported counters are not re-reported

- **WHEN** a flush barrier reports and resets a shard's pending cells and the
  owner logs no further drops before a second flush barrier
- **THEN** the second flush produces no duplicate summary for the same counts

#### Scenario: Slot exhaustion is reported once

- **WHEN** one slot-exhaustion drop occurs and two flush barriers complete with
  no new drops in between
- **THEN** exactly one summary carries `slot-exhausted: 1`, the second flush
  emits no summary, and `dropped().slot_exhausted` remains cumulative

#### Scenario: Drops accumulating after a summary reach the next summary

- **WHEN** the owner thread commits further drops after a flush summary was
  synthesized and then stops, and a second flush barrier completes
- **THEN** the second summary reports only the counts accumulated after the
  first summary

#### Scenario: Owner and worker summaries do not double-report

- **WHEN** an owner window summary and a worker flush summary claim the same
  pending per-shard cells concurrently
- **THEN** exactly one summary owns the counts, the other observes zero, and
  the sink stream carries each drop exactly once

#### Scenario: Failed owner push retries the same counts

- **WHEN** the owner's summary `try_push` fails because its ring is full
- **THEN** the per-shard pending cells and the slot-exhausted claim are
  preserved, and a later summary after the ring drains reports them once

### Requirement: Consumer drains every active shard

The background worker SHALL continuously round-robin all registered shards, popping bounded batches from each until every shard is momentarily empty, then applying its idle backoff; no shard may be starved indefinitely and producers are never aware of draining.

#### Scenario: All threads' records reach the sink

- **WHEN** 4–8 threads each log a known distinct record count and the logger is flushed
- **THEN** the sink observes every record exactly once, per-shard order FIFO, and the flush barrier completes

#### Scenario: One busy shard does not stall another

- **WHEN** one producer floods its shard to capacity while another logs occasionally
- **THEN** the occasional producer's calls keep succeeding between consumer batches, bounded only by its own shard's capacity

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

### Requirement: Consumer sink contract

The asynchronous logger's consumer sink SHALL satisfy `core::concepts::LifecycleSink<Sink,
Record>`, delivering each drained record through `on_event(const Record&) noexcept`, flushing
through `flush() noexcept -> core::Status`, and using `start`/`stop` for its lifecycle. The
previous duck-typed `handle`/`synchronize` names SHALL NOT remain.

The worker SHALL inspect the `Status` returned by `on_event`. The first non-OK status since the
preceding flush SHALL be remembered; the next `flush()` SHALL return that error and clear it. The
worker SHALL keep draining subsequent records after an event failure. If the subsequent
`Sink::flush()` also fails, the earlier event failure wins.

A sink MAY additionally expose `on_batch_end() noexcept`; the worker SHALL invoke it after every
non-empty bounded batch and after the shutdown drain. Sinks without the hook and the record
surface are unchanged.

#### Scenario: Sink is checked at compile time

- **WHEN** a logger is instantiated with a consumer sink
- **THEN** the sink is constrained by `core::concepts::LifecycleSink` and a missing member fails the
  build

#### Scenario: Delivery uses on_event

- **WHEN** the worker drains a record
- **THEN** it invokes `on_event(record)` and never `handle`

#### Scenario: Flush uses the shared name

- **WHEN** a flush barrier completes
- **THEN** the worker invokes `flush()` and surfaces its `core::Status`

#### Scenario: Start and stop are part of the contract

- **WHEN** a sink owns setup or teardown
- **THEN** the worker calls `start()` before the first record and `stop()` after the final drain

#### Scenario: Sink event failure is surfaced by the next flush

- **WHEN** `on_event()` returns a non-OK status for a drained record and a flush barrier follows
- **THEN** the flush returns that error, no later successful event masks it, and the failure is
  reported once

#### Scenario: Failure report is cleared and draining continues

- **WHEN** a flush reports an event failure and the sink accepts later records without a new
  failure
- **THEN** the next flush returns OK, and the later records were still delivered to the sink

#### Scenario: Batch-aware sink receives the batch boundary

- **WHEN** a sink exposes `on_batch_end()` and the worker drains a non-empty bounded batch
- **THEN** the hook is called once after the batch, and again after the final shutdown drain

### Requirement: Meter counters for accepted and dropped records

`ConsoleLogger`, `FileLogger`, and `Iceoryx2Logger` SHALL take the meter as
their last template parameter, defaulted to `core::NullMeter`, and create
`ConcurrencyPolicy::MultiThreaded` counters for `accepted`, for each drop cause
(`dropped.rate_limited`, `dropped.buffer_full`, `dropped.slot_exhausted`), and
for each suppression cause (`suppressed_repeat_total`, `suppressed_rate_total`).
A logger has many producer threads and every counter is recorded from all of
them, so a single-threaded cell is not a valid implementation. The existing
`dropped()` snapshot SHALL remain unchanged (suppression totals are exposed only
through the meter). When a meter is supplied, failure to create any counter
SHALL fail the logger `initialize`/`bind_meter` call with that provider error
instead of starting or continuing with a partially instrumented logger. A
`NullMeter` logger SHALL contain no counter code.

#### Scenario: Accepted record increments the counter

- **WHEN** a record is accepted into the producer shard
- **THEN** `accepted` advances by one

#### Scenario: Each drop cause has its own counter

- **WHEN** a record is dropped by the throttle, by a full shard, or by slot
  exhaustion
- **THEN** only the matching `dropped.*` counter advances

#### Scenario: Suppression causes have their own counters

- **WHEN** records are suppressed by repeat suppression or by the token bucket
- **THEN** `suppressed_repeat_total` and `suppressed_rate_total` advance for
  their own cause and the drop counters do not

#### Scenario: Snapshot and counters agree

- **WHEN** a test drops a known number of records per cause
- **THEN** the cumulative drop counters and the `dropped()` snapshot report the
  same totals

#### Scenario: Multi-threaded producers count without a race

- **WHEN** several producer threads record through one logger with a meter
- **THEN** the counters use multi-threaded storage, ThreadSanitizer reports no
  data race, and the aggregate equals the number of recorded events

#### Scenario: Counter creation failure fails initialization

- **WHEN** the supplied meter cannot create one of the required counters
- **THEN** logger initialization returns the provider error and the worker does
  not start

#### Scenario: Null meter removes counter code

- **WHEN** a logger is instantiated without an explicit meter
- **THEN** it uses `core::NullMeter` and the counter code compiles away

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
repeat-suppression tracking SHALL start empty, so a new thread never inherits
the previous owner's suppression state. The shard's pending drop cells and
cumulative drop totals SHALL be preserved across adoption, so drops that were
not yet reported by a summary survive and are reported exactly once by the next
summary. The thread-local cache SHALL be bound to the pool instance identity,
so an entry left by a destroyed pool SHALL never resolve to a slot of a
different pool created at the same address; a destructor whose pool is already
gone SHALL do nothing.

#### Scenario: New owner is not suppressed by the previous owner's repeats

- **WHEN** a thread with repeat suppression enabled logs the same message many
  times, exits, and a new thread with the same message adopts the slot
- **THEN** the new thread's first record is accepted and no suppression count
  from the previous owner leaks into its window

#### Scenario: Unreported throttled drops survive adoption

- **WHEN** a thread is throttled, exits before a summary reports the pending
  `throttled_count`, and a new thread adopts the slot
- **THEN** the pending throttled count is preserved, the next summary reports it
  exactly once, and the cumulative `dropped().throttled` total is unchanged

#### Scenario: Stale cache entry never adopts another pool's slot

- **WHEN** a pool is destroyed and a new pool is constructed at the same
  address, and the old thread-local entry is consulted
- **THEN** the stale entry is discarded and the new pool hands out its own slot,
  with no record routed into the destroyed pool's shard

#### Scenario: Destructor after pool destruction is a no-op

- **WHEN** a producer thread exits after its logger has been destroyed
- **THEN** the registration destructor performs no memory access through the
  destroyed pool and the process does not crash

### Requirement: Live-pool registration is unbounded

Every live `ShardPool` of one instantiation SHALL remain discoverable by TLS slot
release regardless of how many pools are alive. Registration SHALL NOT silently
drop entries at a fixed cap; destruction SHALL unregister the pool, and a stale
TLS entry SHALL NOT touch a destroyed pool. The registry SHALL remain cold-path;
producer steady state SHALL NOT access it.

#### Scenario: More than 64 live pools keep slot release

- **WHEN** more than 64 pools of the same instantiation are alive and a producer
  thread that claimed a slot in each exits
- **THEN** every pool observes the exited owner's slot as `Draining`, with no
  silently unregistered pool

#### Scenario: A destroyed pool is never touched by a stale TLS entry

- **WHEN** a pool is destroyed while a producer thread still holds its TLS
  registration and that thread later exits
- **THEN** the release path finds no live owner, performs no write into the
  destroyed pool, and no sanitizer reports a use-after-free

#### Scenario: Producer steady state stays registry-free

- **WHEN** a registered producer logs in a measured loop
- **THEN** no registry lock, head traversal, or registry mutation occurs on the
  enqueue path

### Requirement: Flush failures are bounded and diagnosable

`flush()` SHALL bound both the serialization wait and the barrier wait by one
deadline. A caller that cannot acquire the serialization lock before the
deadline SHALL return `SystemError` without waiting for the current owner. A
timeout, a busy caller, or a sink failure SHALL record a cold-path diagnostic;
a later successful flush SHALL clear it. A newer request SHALL supersede an
abandoned active target.

#### Scenario: A busy caller is bounded by its deadline

- **WHEN** one caller is blocked in the sink flush and a second caller attempts a
  flush with the same deadline
- **THEN** the second caller returns `SystemError` at its deadline without
  waiting indefinitely for the first, and the diagnostic names the busy/timeout
  condition

#### Scenario: Timeout is reported and then cleared

- **WHEN** a flush times out because the worker or sink does not publish before
  the deadline
- **THEN** `flush()` returns `SystemError`, the diagnostic names the timeout, and
  a later successful flush clears the diagnostic

#### Scenario: Sink failure is named

- **WHEN** the worker publishes a barrier whose sink flush failed
- **THEN** `flush()` returns that error and the diagnostic names the sink error
  code

#### Scenario: A newer barrier supersedes an abandoned target

- **WHEN** a barrier timed out and a later caller requests a new barrier while
  the worker still holds the old active target
- **THEN** the worker captures the newer target and satisfies that request
  without waiting for the abandoned target to finish

